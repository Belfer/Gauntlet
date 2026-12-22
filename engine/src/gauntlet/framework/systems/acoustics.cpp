#include "gauntlet/framework/systems/acoustics.hpp"
#include <gauntlet/engine/core/profiler.hpp>

#include "gauntlet/framework/components/audio_listener.hpp"
#include "gauntlet/framework/components/audio_source.hpp"
#include "gauntlet/framework/components/transform.hpp"

#include <gauntlet/engine/modules/audio.hpp>

#include <unordered_set>

// The voices AudioSources are playing, so one whose object is gone (destroyed, or a new
// scene) can be stopped.
static std::unordered_set<u32> s_voices;

void Acoustics::Initialize()
{
}

void Acoustics::Shutdown()
{
    s_voices.clear();
}

void Acoustics::Update()
{
    PROFILE_SCOPE("Acoustics", ProfileCategory::AUDIO);
    // The (first) entity with an AudioListener is the ears of the scene.
    bool found = false;
    EntityManager::ForEach<AudioListener, Transform>(
        [&](const Entity& entity, const AudioListener& listener, const Transform& trx)
        {
            if (found)
                return;
            found = true;

            const Mat4& m = trx.GetMatrix();
            const Vec3 position(m.data[12], m.data[13], m.data[14]);
            // Views look down local +Z with a right-handed LookAt, so screen-right is local -X.
            Vec3 right(-m.data[0], -m.data[1], -m.data[2]);
            Audio::SetListener(position, right.Normalized());
        });

    std::unordered_set<u32> live;
    EntityManager::ForEach<AudioSource, Transform>(
        [&](const Entity& entity, AudioSource& src, const Transform& trx)
        {
            if (!src.m_started)
            {
                src.m_started = true;
                src.m_playRequested = src.m_playOnStart;
            }
            if (src.m_stopRequested || src.m_playRequested)
            {
                if (src.m_voice != 0)
                    Audio::StopSource(src.m_voice, 0.05f);
                src.m_voice = 0;
                src.m_stopRequested = false;
            }
            if (src.m_playRequested)
            {
                src.m_playRequested = false;
                if (!src.m_clip.empty())
                {
                    src.m_voice = Audio::StartSource(src.m_clip, src.m_volume, src.m_pitch, src.m_loop);
                    GAUNTLET_LOGD("Audio source {}: {}", src.m_voice, src.m_clip);
                }
            }
            if (src.m_voice == 0)
                return;
            if (!Audio::IsSourcePlaying(src.m_voice))
            {
                src.m_voice = 0;
                return;
            }

            const Mat4& m = trx.GetMatrix();
            Audio::UpdateSource(src.m_voice, src.m_volume, src.m_pitch, src.m_spatial,
                Vec3(m.data[12], m.data[13], m.data[14]), src.m_minDistance, src.m_maxDistance);
            live.insert(src.m_voice);
        });

    for (u32 voice : s_voices)
        if (live.find(voice) == live.end())
            Audio::StopSource(voice, 0.1f);
    s_voices = std::move(live);
}

void Acoustics::Render()
{
}
