#pragma once

#include "gauntlet/framework/resources/shader.hpp"

#include <gauntlet/engine/core/serial.serial.hpp>
#include <gauntlet/engine/core/math.serial.hpp>
#include <gauntlet/engine/core/resource.serial.hpp>
#include <gauntlet/engine/containers/string.serial.hpp>
#include <gauntlet/engine/containers/list.serial.hpp>
#include <gauntlet/engine/containers/hash_map.serial.hpp>
#include <gauntlet/engine/containers/tree.serial.hpp>

template <>
class Serial<Shader>
{
public:
	template<class Archive>
	static void Save(Archive& ar, const Shader& data)
	{
		//ar(cereal::make_nvp("source", data.m_source));
	}

	template<class Archive>
	static void Load(Archive& ar, Shader& data)
	{
		//ar(cereal::make_nvp("source", data.m_source));
		//data.Build();
	}
};
REGISTER_SERIAL(Shader);