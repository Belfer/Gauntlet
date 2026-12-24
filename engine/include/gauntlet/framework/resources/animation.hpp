#pragma once

#include <gauntlet/engine/core/math.hpp>
#include <gauntlet/engine/containers/string.hpp>
#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/containers/hash_map.hpp>
#include <gauntlet/framework/resources/skeleton.hpp>

#include <iosfwd>

struct AssetHeader;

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
	// For tools that change keys (the packager's cook): forgets the bone tables built from them.
	inline HashMap<String, Keyframes>& EditChannels() { m_boneChannels.value.clear(); return m_channels; }

	// The payload version of a cooked clip: binary, with key times and positions as floats and
	// rotations in 7 bytes (the three smallest components in 16 bits each, and which one was
	// dropped). Written by the packager's cook (anim_cook.hpp); loading reads it like any clip.
	static constexpr i32 COOKED_VERSION = 2;
	static bool WriteCooked(std::ostream& stream, const Animation& data, const AssetHeader& header);
	// Reads a clip from bytes in any of its forms (JSON, binary, cooked).
	static bool Read(const List<char>& bytes, Animation& data, AssetHeader* header = nullptr);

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

	// This clip's channel for each bone of a skeleton, in the skeleton's flat order (null: the
	// clip doesn't animate that bone). Built once per skeleton instead of a lookup by bone name
	// for every bone each frame.
	inline const List<const Keyframes*>& GetBoneChannels(const Skeleton& skeleton) const
	{
		const auto& flat = skeleton.GetFlat();
		auto& tables = m_boneChannels.value;
		for (const auto& table : tables)
		{
			if (table.first == flat.id)
				return table.second;
		}

		if (tables.size() >= 8) // skeletons come and go (reloads): don't keep tables forever
			tables.clear();

		List<const Keyframes*> channels(flat.bones.size(), nullptr);
		for (SizeType i = 0; i < flat.bones.size(); ++i)
		{
			const auto it = m_channels.find(flat.bones[i].name);
			if (it != m_channels.end())
				channels[i] = &it->second;
		}
		tables.emplace_back(flat.id, std::move(channels));
		return tables.back().second;
	}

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
	mutable CopyResetCache<List<std::pair<u64, List<const Keyframes*>>>> m_boneChannels;
};