#pragma once

#include "gauntlet/framework/components/audio_listener.hpp"

#include <gauntlet/engine/core/serial.serial.hpp>
#include <gauntlet/engine/core/math.serial.hpp>

template <>
struct Serial<AudioListener>
{
	template <class Archive>
	static void Save(Archive& ar, AudioListener const& data)
	{
	}

	template <class Archive>
	static void Load(Archive& ar, AudioListener& data)
	{
	}
};

REGISTER_POLYMORPHIC_SERIAL(ComponentBase, AudioListener)