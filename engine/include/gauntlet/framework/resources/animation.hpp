#pragma once

#include <gauntlet/engine/core/math.hpp>
#include <gauntlet/engine/containers/string.hpp>
#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/containers/hash_map.hpp>

class Animation
{
public:
	struct PositionKey
	{
		Vec3 position;
		f32 timeStamp;
	};

	struct RotationKey
	{
		Quat rotation;
		f32 timeStamp;
	};

	struct ScaleKey
	{
		Vec3 scale;
		f32 timeStamp;
	};

	struct Keyframes
	{
		List<PositionKey> positionKeys;
		List<RotationKey> rotationKeys;
		List<ScaleKey> scaleKeys;
	};

	// A named moment in the clip (a footstep, the frame a swing hits), in seconds from its start.
	// Scripts see the events an Animator passed each frame. Events are ours, not the model's:
	// reimporting the model keeps them.
	struct Event
	{
		f32 time = 0.0f;
		String name;
	};

public:
	Animation() {}
	Animation(const String& name, f32 duration, f32 tps, const HashMap<String, Keyframes>& channels)
		: m_name(name)
		, m_duration(duration)
		, m_ticksPerSecond(tps)
		, m_channels(channels)
	{}

	inline const String& GetName() const { return m_name; }
	inline const HashMap<String, Keyframes>& GetChannels() const { return m_channels; }

	inline f32 GetDuration() const { return m_duration; }
	inline f32 GetTicksPerSecond() const { return m_ticksPerSecond; }
	// The clip's length in seconds.
	inline f32 GetLength() const { return m_ticksPerSecond > 0.0f ? m_duration / m_ticksPerSecond : m_duration; }

	inline const List<Event>& GetEvents() const { return m_events; }
	inline List<Event>& GetEvents() { return m_events; }
	inline void SetEvents(const List<Event>& events) { m_events = events; }

	// Which form the file is in: JSON text (the default, easy to read and write by hand or by
	// AI) or compact binary (for imported clips; "Binary Imported Animations" in the game
	// settings). Loading sets it and saving keeps it, so a file stays in the form it was made in.
	inline bool IsBinaryFile() const { return m_binaryFile; }
	inline void SetBinaryFile(bool binary) { m_binaryFile = binary; }

private:
	template <typename T>
	friend class Serial;

	template <typename T>
	friend class Resource;

	String m_name;
	f32 m_duration = 0.0f;
	f32 m_ticksPerSecond = 0.0f;
	HashMap<String, Keyframes> m_channels;
	List<Event> m_events;
	bool m_binaryFile = false;
};