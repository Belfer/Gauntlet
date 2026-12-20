#include "gauntlet/engine/modules/audio.hpp"

#include "gauntlet/engine/core/file.hpp"
#include "gauntlet/engine/core/macros.hpp"
#include "gauntlet/engine/containers/hash_map.hpp"
#include "gauntlet/engine/containers/list.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <mutex>
#include <portaudio.h>

#include <stb_vorbis.c>

static constexpr i32 SAMPLE_RATE = 44100;
static constexpr i32 MAX_VOICES = 48;

// Distance falloff for positioned sounds, in metres.
static constexpr f32 FALLOFF_MIN = 2.0f;
static constexpr f32 FALLOFF_MAX = 28.0f;

// Mono samples at SAMPLE_RATE. Immutable once loaded, shared with the audio thread.
struct Clip
{
    List<f32> samples;
};
using ClipPtr = std::shared_ptr<const Clip>;

struct Voice
{
    ClipPtr clip;
    f64 cursor = 0.0;       // fractional sample position, so pitch can be any ratio
    f32 pitch = 1.0f;
    f32 gainL = 1.0f;
    f32 gainR = 1.0f;
    bool loop = false;

    // Linear fade: volume moves towards fadeTarget by fadeStep per sample.
    f32 volume = 1.0f;
    f32 fadeTarget = 1.0f;
    f32 fadeStep = 0.0f;
    bool stopAfterFade = false;
    bool isMusic = false;
};

static PaStream* g_stream = nullptr;
static std::mutex g_mutex;              // guards g_voices and g_masterVolume
static List<Voice> g_voices;
static f32 g_masterVolume = 0.8f;

// Main thread only.
static HashMap<String, ClipPtr> g_clips;
static Vec3 g_listenerPos = Vec3(0, 0, 0);
static Vec3 g_listenerRight = Vec3(1, 0, 0);

static ClipPtr LoadClip(const String& path)
{
    auto it = g_clips.find(path);
    if (it != g_clips.end())
        return it->second;

    int channels = 0;
    int rate = 0;
    short* pcm = nullptr;
    const int frames = stb_vorbis_decode_filename(File::GetPath(path).c_str(), &channels, &rate, &pcm);
    if (frames <= 0 || pcm == nullptr)
    {
        GAUNTLET_LOGE("Failed to load audio clip: {}", path);
        g_clips[path] = nullptr;
        return nullptr;
    }

    // Downmix to mono and resample to the output rate (linear interpolation is plenty for SFX).
    auto clip = std::make_shared<Clip>();
    const f64 ratio = (f64)rate / SAMPLE_RATE;
    const SizeType outFrames = (SizeType)(frames / ratio);
    clip->samples.resize(outFrames);

    auto monoAt = [&](int frame)
    {
        frame = std::min(frame, frames - 1);
        f32 sum = 0.0f;
        for (int c = 0; c < channels; ++c)
            sum += pcm[frame * channels + c];
        return sum / (channels * 32768.0f);
    };

    for (SizeType i = 0; i < outFrames; ++i)
    {
        const f64 src = i * ratio;
        const int i0 = (int)src;
        const f32 t = (f32)(src - i0);
        clip->samples[i] = monoAt(i0) * (1.0f - t) + monoAt(i0 + 1) * t;
    }
    free(pcm);

    g_clips[path] = clip;
    return clip;
}

static void AddVoice(Voice&& voice)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_voices.size() >= MAX_VOICES)
    {
        // Steal the oldest one-shot rather than dropping the new sound.
        auto it = std::find_if(g_voices.begin(), g_voices.end(), [](const Voice& v) { return !v.isMusic; });
        if (it == g_voices.end())
            return;
        g_voices.erase(it);
    }
    g_voices.emplace_back(std::move(voice));
}

static f32 FadeStep(f32 from, f32 to, f32 seconds)
{
    return seconds > 0.0f ? std::abs(to - from) / (seconds * SAMPLE_RATE) : 1.0f;
}

static int AudioCallback(
    const void* inputBuffer, void* outputBuffer,
    unsigned long framesPerBuffer,
    const PaStreamCallbackTimeInfo* timeInfo,
    PaStreamCallbackFlags statusFlags,
    void* userData)
{
    auto* out = static_cast<f32*>(outputBuffer);
    std::fill(out, out + framesPerBuffer * 2, 0.0f);

    std::lock_guard<std::mutex> lock(g_mutex);

    for (auto& voice : g_voices)
    {
        const auto& samples = voice.clip->samples;
        const f64 length = (f64)samples.size();

        for (unsigned long i = 0; i < framesPerBuffer; ++i)
        {
            if (voice.cursor >= length - 1)
            {
                if (!voice.loop)
                {
                    voice.stopAfterFade = true;
                    voice.volume = 0.0f;
                    break;
                }
                voice.cursor -= length - 1;
            }

            const SizeType i0 = (SizeType)voice.cursor;
            const f32 t = (f32)(voice.cursor - i0);
            const f32 s = samples[i0] * (1.0f - t) + samples[i0 + 1] * t;

            out[i * 2 + 0] += s * voice.volume * voice.gainL;
            out[i * 2 + 1] += s * voice.volume * voice.gainR;

            voice.cursor += voice.pitch;

            if (voice.volume < voice.fadeTarget)
                voice.volume = std::min(voice.volume + voice.fadeStep, voice.fadeTarget);
            else if (voice.volume > voice.fadeTarget)
                voice.volume = std::max(voice.volume - voice.fadeStep, voice.fadeTarget);
        }
    }

    // Drop finished voices and fully faded-out ones.
    g_voices.erase(std::remove_if(g_voices.begin(), g_voices.end(),
        [](const Voice& v) { return v.stopAfterFade && v.volume <= 0.0f; }), g_voices.end());

    // Master volume with a soft clip so stacked hits don't crackle.
    for (unsigned long i = 0; i < framesPerBuffer * 2; ++i)
        out[i] = std::tanh(out[i] * g_masterVolume);

    return paContinue;
}

bool Audio::Preload(const String& path)
{
    return LoadClip(path) != nullptr;
}

void Audio::Play(const String& path, f32 volume, f32 pitch)
{
    ClipPtr clip = LoadClip(path);
    if (!clip || g_stream == nullptr)
        return;

    Voice voice;
    voice.clip = clip;
    voice.pitch = std::max(pitch, 0.05f);
    voice.volume = voice.fadeTarget = volume;
    voice.gainL = voice.gainR = 0.7071f;
    AddVoice(std::move(voice));
}

void Audio::PlayAt(const String& path, const Vec3& position, f32 volume, f32 pitch)
{
    ClipPtr clip = LoadClip(path);
    if (!clip || g_stream == nullptr)
        return;

    const Vec3 toSound = position - g_listenerPos;
    const f32 distance = std::sqrt(Vec3::Dot(toSound, toSound));

    f32 attenuation = 1.0f - std::min(std::max((distance - FALLOFF_MIN) / (FALLOFF_MAX - FALLOFF_MIN), 0.0f), 1.0f);
    attenuation *= attenuation;
    if (attenuation <= 0.001f)
        return;

    // Constant-power pan, never fully one-sided.
    f32 pan = distance > 0.001f ? Vec3::Dot(toSound * (1.0f / distance), g_listenerRight) * 0.75f : 0.0f;
    const f32 angle = (pan + 1.0f) * 0.25f * 3.14159265f;

    Voice voice;
    voice.clip = clip;
    voice.pitch = std::max(pitch, 0.05f);
    voice.volume = voice.fadeTarget = volume * attenuation;
    voice.gainL = std::cos(angle);
    voice.gainR = std::sin(angle);
    AddVoice(std::move(voice));
}

void Audio::PlayMusic(const String& path, f32 volume, f32 fadeSeconds)
{
    ClipPtr clip = LoadClip(path);
    if (!clip || g_stream == nullptr)
        return;

    {
        std::lock_guard<std::mutex> lock(g_mutex);
        for (auto& voice : g_voices)
        {
            if (!voice.isMusic || voice.stopAfterFade)
                continue;

            // Same track already playing: just retarget its volume.
            if (voice.clip == clip)
            {
                voice.fadeTarget = volume;
                voice.fadeStep = FadeStep(voice.volume, volume, fadeSeconds);
                return;
            }

            voice.fadeTarget = 0.0f;
            voice.fadeStep = FadeStep(voice.volume, 0.0f, fadeSeconds);
            voice.stopAfterFade = true;
        }
    }

    Voice voice;
    voice.clip = clip;
    voice.loop = true;
    voice.isMusic = true;
    voice.volume = fadeSeconds > 0.0f ? 0.0f : volume;
    voice.fadeTarget = volume;
    voice.fadeStep = FadeStep(0.0f, volume, fadeSeconds);
    voice.gainL = voice.gainR = 0.7071f;
    AddVoice(std::move(voice));
}

void Audio::StopMusic(f32 fadeSeconds)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    for (auto& voice : g_voices)
    {
        if (!voice.isMusic)
            continue;

        voice.fadeTarget = 0.0f;
        voice.fadeStep = FadeStep(voice.volume, 0.0f, fadeSeconds);
        voice.stopAfterFade = true;
    }
}

void Audio::StopAll()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_voices.clear();
}

void Audio::SetListener(const Vec3& position, const Vec3& right)
{
    g_listenerPos = position;
    g_listenerRight = right;
}

void Audio::SetMasterVolume(f32 volume)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_masterVolume = volume;
}

bool Audio::Initialize()
{
    PaError err = Pa_Initialize();
    if (err != paNoError)
    {
        GAUNTLET_LOGE("Failed to initialize PortAudio: {}", Pa_GetErrorText(err));
        return false;
    }

    err = Pa_OpenDefaultStream(
        &g_stream,
        0,          // no input channels
        2,          // stereo output
        paFloat32,  // interleaved 32-bit float
        SAMPLE_RATE,
        256,        // frames per buffer
        AudioCallback,
        nullptr);

    if (err != paNoError)
    {
        GAUNTLET_LOGE("PortAudio failed to open default stream: {}", Pa_GetErrorText(err));
        g_stream = nullptr;
        return false;
    }

    err = Pa_StartStream(g_stream);
    if (err != paNoError)
    {
        GAUNTLET_LOGE("PortAudio failed to start stream: {}", Pa_GetErrorText(err));
        Pa_CloseStream(g_stream);
        g_stream = nullptr;
        return false;
    }

    return true;
}

void Audio::Shutdown()
{
    if (g_stream != nullptr)
    {
        PaError err = Pa_StopStream(g_stream);
        if (err != paNoError)
            GAUNTLET_LOGE("PortAudio failed to stop stream: {}", Pa_GetErrorText(err));

        err = Pa_CloseStream(g_stream);
        if (err != paNoError)
            GAUNTLET_LOGE("PortAudio failed to close stream: {}", Pa_GetErrorText(err));

        g_stream = nullptr;
    }

    Pa_Terminate();

    g_voices.clear();
    g_clips.clear();
}
