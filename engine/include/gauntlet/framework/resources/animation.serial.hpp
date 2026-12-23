#pragma once

#include "gauntlet/framework/resources/animation.hpp"

#include <gauntlet/engine/core/serial.serial.hpp>
#include <gauntlet/engine/core/math.serial.hpp>
#include <gauntlet/engine/core/resource.serial.hpp>
#include <gauntlet/engine/containers/string.serial.hpp>
#include <gauntlet/engine/containers/list.serial.hpp>
#include <gauntlet/engine/containers/hash_map.serial.hpp>
#include <gauntlet/engine/containers/tree.serial.hpp>

template<class Archive>
void serialize(Archive& ar, Animation::PositionKey& data)
{
	ar(cereal::make_nvp("position", data.position));
	ar(cereal::make_nvp("timeStamp", data.timeStamp));
}

template<class Archive>
void serialize(Archive& ar, Animation::RotationKey& data)
{
	ar(cereal::make_nvp("rotation", data.rotation));
	ar(cereal::make_nvp("timeStamp", data.timeStamp));
}

template<class Archive>
void serialize(Archive& ar, Animation::ScaleKey& data)
{
	ar(cereal::make_nvp("scale", data.scale));
	ar(cereal::make_nvp("timeStamp", data.timeStamp));
}

template<class Archive>
void serialize(Archive& ar, Animation::Keyframes& data)
{
	ar(cereal::make_nvp("positionKeys", data.positionKeys));
	ar(cereal::make_nvp("rotationKeys", data.rotationKeys));
	ar(cereal::make_nvp("scaleKeys", data.scaleKeys));
}

template<class Archive>
void serialize(Archive& ar, Animation::Event& data)
{
	ar(cereal::make_nvp("time", data.time));
	ar(cereal::make_nvp("name", data.name));
}

// The binary form. Events came later: files from before them end after the channels.
template <>
class Serial<Animation>
{
public:
	template<class Archive>
	static void Save(Archive& ar, const Animation& data)
	{
		ar(cereal::make_nvp("name", data.m_name));
		ar(cereal::make_nvp("duration", data.m_duration));
		ar(cereal::make_nvp("ticksPerSecond", data.m_ticksPerSecond));
		ar(cereal::make_nvp("channels", data.m_channels));
		ar(cereal::make_nvp("events", data.m_events));
	}

	template<class Archive>
	static void Load(Archive& ar, Animation& data)
	{
		ar(cereal::make_nvp("name", data.m_name));
		ar(cereal::make_nvp("duration", data.m_duration));
		ar(cereal::make_nvp("ticksPerSecond", data.m_ticksPerSecond));
		ar(cereal::make_nvp("channels", data.m_channels));
		data.m_events.clear();
		try { ar(cereal::make_nvp("events", data.m_events)); } catch (cereal::Exception&) { data.m_events.clear(); }
	}
};
REGISTER_SERIAL(Animation);