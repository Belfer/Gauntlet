#pragma once

#include "gauntlet/framework/resources/material.hpp"

#include "gauntlet/framework/resources/shader.serial.hpp"
#include "gauntlet/framework/resources/texture.serial.hpp"

#include <gauntlet/engine/core/serial.serial.hpp>
#include <gauntlet/engine/core/math.serial.hpp>
#include <gauntlet/engine/core/resource.serial.hpp>
#include <gauntlet/engine/containers/string.serial.hpp>
#include <gauntlet/engine/containers/list.serial.hpp>
#include <gauntlet/engine/containers/hash_map.serial.hpp>
#include <gauntlet/engine/containers/tree.serial.hpp>

template <>
class Serial<Material>
{
public:
	template<class Archive>
	static void Save(Archive& ar, const Material& data)
	{
		ar(cereal::make_nvp("shader", data.m_shader));
		ar(cereal::make_nvp("textures", data.m_textures));
		ar(cereal::make_nvp("properties", data.m_values));
	}

	template<class Archive>
	static void Load(Archive& ar, Material& data)
	{
		ar(cereal::make_nvp("shader", data.m_shader));
		ar(cereal::make_nvp("textures", data.m_textures));
		// Older materials have no property values.
		try { ar(cereal::make_nvp("properties", data.m_values)); }
		catch (const cereal::Exception&) { data.m_values.clear(); }
	}
};
REGISTER_SERIAL(Material);