#pragma once

#include "Engine/Graphics.hpp"

#include "Engine/Math.serial.hpp"
#include "Engine/Resource.serial.hpp"

#include <cereal/cereal.hpp>
#include <cereal/access.hpp>
#include <cereal/types/vector.hpp>
#include <cereal/types/unordered_map.hpp>

namespace Engine
{
	//struct MaterialSerial
	//{
	//	template <class Archive>
	//	static void Save(Archive& ar, const Material& data)
	//	{
	//		ar(cereal::make_nvp("shader", data.m_shader));
	//		ar(cereal::make_nvp("floats", data.m_floats));
	//		ar(cereal::make_nvp("vec4s", data.m_vec4s));
	//		ar(cereal::make_nvp("colors", data.m_colors));
	//		ar(cereal::make_nvp("textures2d", data.m_textures2d));
	//	}
	//	
	//	template <class Archive>
	//	static void Load(Archive& ar, Material& data)
	//	{
	//		ar(cereal::make_nvp("shader", data.m_shader));
	//		ar(cereal::make_nvp("floats", data.m_floats));
	//		ar(cereal::make_nvp("vec4s", data.m_vec4s));
	//		ar(cereal::make_nvp("colors", data.m_colors));
	//		ar(cereal::make_nvp("textures2d", data.m_textures2d));
	//	}
	//};
}

namespace cereal
{
	//template<class Archive>
	//void save(Archive& ar, const Engine::Material& data)
	//{
	//	Engine::MaterialSerial::Save(ar, data);
	//}
	//
	//template<class Archive>
	//void load(Archive& ar, Engine::Material& data)
	//{
	//	Engine::MaterialSerial::Load(ar, data);
	//}
}