#pragma once

#include "gauntlet/framework/components/transform.hpp"

#include <gauntlet/engine/core/serial.serial.hpp>
#include <gauntlet/engine/core/math.serial.hpp>
#include <gauntlet/engine/containers/string.serial.hpp>

template <>
struct Serial<Transform>
{
	template <class Archive>
	static void Save(Archive& ar, Transform const& data)
	{
		ar(cereal::make_nvp("position", data.m_position));
		ar(cereal::make_nvp("rotation", data.m_rotation));
		ar(cereal::make_nvp("scale", data.m_scale));
	}

	template <class Archive>
	static void Load(Archive& ar, Transform& data)
	{
		ar(cereal::make_nvp("position", data.m_position));
		ar(cereal::make_nvp("rotation", data.m_rotation));
		ar(cereal::make_nvp("scale", data.m_scale));
		data.m_isDirty = true;
		data.m_matrixStale = true;
		data.Update();
	}
};

REGISTER_POLYMORPHIC_SERIAL(ComponentBase, Transform)