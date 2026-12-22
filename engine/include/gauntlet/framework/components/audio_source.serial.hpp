#pragma once

#include "gauntlet/framework/components/audio_source.hpp"

#include <gauntlet/engine/core/serial.serial.hpp>
#include <gauntlet/engine/core/math.serial.hpp>

template <>
struct Serial<AudioSource>
{
	template <class Archive>
	static void Save(Archive& ar, AudioSource const& data)
	{
		ar(cereal::make_nvp("clip", data.m_clip));
		ar(cereal::make_nvp("volume", data.m_volume));
		ar(cereal::make_nvp("pitch", data.m_pitch));
		ar(cereal::make_nvp("loop", data.m_loop));
		ar(cereal::make_nvp("playOnStart", data.m_playOnStart));
		ar(cereal::make_nvp("spatial", data.m_spatial));
		ar(cereal::make_nvp("minDistance", data.m_minDistance));
		ar(cereal::make_nvp("maxDistance", data.m_maxDistance));
	}

	template <class Archive>
	static void Load(Archive& ar, AudioSource& data)
	{
		// Sources saved before these fields existed keep the defaults.
		try { ar(cereal::make_nvp("clip", data.m_clip)); } catch (...) { return; }
		ar(cereal::make_nvp("volume", data.m_volume));
		ar(cereal::make_nvp("pitch", data.m_pitch));
		ar(cereal::make_nvp("loop", data.m_loop));
		ar(cereal::make_nvp("playOnStart", data.m_playOnStart));
		ar(cereal::make_nvp("spatial", data.m_spatial));
		ar(cereal::make_nvp("minDistance", data.m_minDistance));
		ar(cereal::make_nvp("maxDistance", data.m_maxDistance));
	}
};

REGISTER_POLYMORPHIC_SERIAL(ComponentBase, AudioSource)
