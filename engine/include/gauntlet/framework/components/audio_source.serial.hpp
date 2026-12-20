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
	}

	template <class Archive>
	static void Load(Archive& ar, AudioSource& data)
	{
	}
};

REGISTER_POLYMORPHIC_SERIAL(ComponentBase, AudioSource)