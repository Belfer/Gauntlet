#pragma once

#include "gauntlet/engine/core/type.hpp"
#include "gauntlet/engine/core/math.hpp"
#include "gauntlet/engine/containers/string.hpp"

// Small software mixer: clips are decoded once (OGG via stb_vorbis) and cached by path,
// then mixed into a stereo output stream. Everything here is called from the main thread;
// the backend guards what the audio thread reads.
class Audio
{
public:
	// Decodes and caches a clip. Returns false if the file can't be read.
	static bool Preload(const String& path);

	// Fire-and-forget sound, not positioned.
	static void Play(const String& path, f32 volume, f32 pitch);

	// Sound at a world position: fades with distance from the listener and is panned left/right.
	static void PlayAt(const String& path, const Vec3& position, f32 volume, f32 pitch);

	// Looping background track. Starting a new track crossfades from the old one.
	static void PlayMusic(const String& path, f32 volume, f32 fadeSeconds);
	static void StopMusic(f32 fadeSeconds);

	// Stops every sound, used when leaving play mode in the editor.
	static void StopAll();

	static void SetListener(const Vec3& position, const Vec3& right);
	static void SetMasterVolume(f32 volume);

private:
	friend class Runtime;

	static bool Initialize();
	static void Shutdown();
};
