#pragma once

#include "gauntlet/framework/components/particle_system.hpp"

#include "gauntlet/framework/resources/particle_effect.serial.hpp"

#include <gauntlet/engine/core/serial.serial.hpp>
#include <gauntlet/engine/core/resource.serial.hpp>

template <>
struct Serial<ParticleSystem>
{
	template <class Archive>
	static void Save(Archive& ar, ParticleSystem const& data)
	{
		ar(cereal::make_nvp("effect", data.m_effect));
		ar(cereal::make_nvp("playOnStart", data.m_playOnStart));
		ar(cereal::make_nvp("simulationSpeed", data.m_simulationSpeed));
		ar(cereal::make_nvp("destroyWhenDone", data.m_destroyWhenDone));
	}

	template <class Archive>
	static void Load(Archive& ar, ParticleSystem& data)
	{
		particle_serial::Opt(ar, "effect", data.m_effect);
		particle_serial::Opt(ar, "playOnStart", data.m_playOnStart);
		particle_serial::Opt(ar, "simulationSpeed", data.m_simulationSpeed);
		particle_serial::Opt(ar, "destroyWhenDone", data.m_destroyWhenDone);
	}
};

REGISTER_POLYMORPHIC_SERIAL(ComponentBase, ParticleSystem)
