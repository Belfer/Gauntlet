#pragma once

#include <gauntlet/engine/core/math.hpp>
#include <gauntlet/engine/containers/string.hpp>
#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/containers/hash_map.hpp>
#include <gauntlet/framework/resources/skeleton.hpp>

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
	mutable CopyResetCache<List<std::pair<u64, List<const Keyframes*>>>> m_boneChannels;
};