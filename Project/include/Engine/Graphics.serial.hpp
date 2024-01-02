#pragma once

#include "Engine/Serial.hpp"
#include "Engine/Graphics.hpp"

#include "Engine/Math.serial.hpp"
#include "Engine/Resource.serial.hpp"
#include "Engine/Containers/List.serial.hpp"
#include "Engine/Containers/HashMap.serial.hpp"

#include <cereal/cereal.hpp>
#include <cereal/access.hpp>

//class MaterialSerial
//{
//public:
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

template <>
class Serial<Texture>
{
public:
	template <class Archive>
	static void Save(Archive& ar, const Texture& data)
	{
		ar(cereal::make_nvp("channels", data.channels));
		ar(cereal::make_nvp("width", data.width));
		ar(cereal::make_nvp("height", data.height));
		ar(cereal::make_nvp("depth", data.depth));
		ar(cereal::make_nvp("pixels", data.pixels));
	}
	
	template <class Archive>
	static void Load(Archive& ar, Texture& data)
	{
		ar(cereal::make_nvp("channels", data.channels));
		ar(cereal::make_nvp("width", data.width));
		ar(cereal::make_nvp("height", data.height));
		ar(cereal::make_nvp("depth", data.depth));
		ar(cereal::make_nvp("pixels", data.pixels));
	}
};

template <>
class Serial<Mesh>
{
public:
	template <class Archive>
	static void Save(Archive& ar, const Mesh& data)
	{
		ar(cereal::make_nvp("vertices", data.m_vertices));
		ar(cereal::make_nvp("colors", data.m_colors));
		ar(cereal::make_nvp("normals", data.m_normals));
		ar(cereal::make_nvp("tangents", data.m_tangents));
		ar(cereal::make_nvp("uvs", data.m_uvs));
		ar(cereal::make_nvp("triangles", data.m_triangles));
	}
	
	template <class Archive>
	static void Load(Archive& ar, Mesh& data)
	{
		ar(cereal::make_nvp("vertices", data.m_vertices));
		ar(cereal::make_nvp("colors", data.m_colors));
		ar(cereal::make_nvp("normals", data.m_normals));
		ar(cereal::make_nvp("tangents", data.m_tangents));
		ar(cereal::make_nvp("uvs", data.m_uvs));
		ar(cereal::make_nvp("triangles", data.m_triangles));
	}
};

namespace cereal
{
	//template<class Archive>
	//void save(Archive& ar, const Material& data)
	//{
	//	MaterialSerial::Save(ar, data);
	//}
	//
	//template<class Archive>
	//void load(Archive& ar, Material& data)
	//{
	//	MaterialSerial::Load(ar, data);
	//}

	template<class Archive>
	void save(Archive& ar, const Texture& data)
	{
		Serial<Texture>::Save(ar, data);
	}

	template<class Archive>
	void load(Archive& ar, Texture& data)
	{
		Serial<Texture>::Load(ar, data);
	}

	template<class Archive>
	void save(Archive& ar, const Mesh& data)
	{
		Serial<Mesh>::Save(ar, data);
	}
	
	template<class Archive>
	void load(Archive& ar, Mesh& data)
	{
		Serial<Mesh>::Load(ar, data);
	}
}