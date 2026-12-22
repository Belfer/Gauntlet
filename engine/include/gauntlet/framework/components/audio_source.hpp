#pragma once

#include <gauntlet/engine/core/ecs.hpp>
#include <gauntlet/engine/core/math.hpp>
#include <gauntlet/engine/containers/string.hpp>

// Plays an Ogg clip from where its object is. Spatial sources fade out between the min and
// max distance from the listener and are panned; a source that isn't spatial plays at its
// volume everywhere, for ambience. The Acoustics system drives it while the game runs.
class AudioSource : public Component<AudioSource>
{
public:
	AudioSource();

	inline const String& GetClip() const { return m_clip; }
	inline void SetClip(const String& clip) { m_clip = clip; }

	inline f32 GetVolume() const { return m_volume; }
	inline void SetVolume(f32 volume) { m_volume = volume; }

	inline f32 GetPitch() const { return m_pitch; }
	inline void SetPitch(f32 pitch) { m_pitch = pitch; }

	inline bool GetLoop() const { return m_loop; }
	inline void SetLoop(bool loop) { m_loop = loop; }

	inline bool GetSpatial() const { return m_spatial; }
	inline void SetSpatial(bool spatial) { m_spatial = spatial; }

	inline f32 GetMinDistance() const { return m_minDistance; }
	inline void SetMinDistance(f32 distance) { m_minDistance = distance; }

	inline f32 GetMaxDistance() const { return m_maxDistance; }
	inline void SetMaxDistance(f32 distance) { m_maxDistance = distance; }

	inline bool GetPlayOnStart() const { return m_playOnStart; }
	inline void SetPlayOnStart(bool play) { m_playOnStart = play; }

	// From the start (again, if it's playing); the change is heard on the next update.
	void Play();
	void Stop();
	bool IsPlaying() const;

private:
	template <typename T>
	friend class Serial;

	template <typename T>
	friend class Inspector;

	friend class Acoustics;

	String m_clip;
	f32 m_volume = 1.0f;
	f32 m_pitch = 1.0f;
	bool m_loop = true;
	bool m_playOnStart = true;
	bool m_spatial = true;
	f32 m_minDistance = 2.0f;
	f32 m_maxDistance = 20.0f;

	// While the game runs
	u32 m_voice = 0;
	bool m_started = false;
	bool m_playRequested = false;
	bool m_stopRequested = false;
};
