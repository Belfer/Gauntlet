#pragma once

#include "Engine/Core/Serial.hpp"
#include "Engine/Modules/Graphics.hpp"

#include "Engine/Core/Math.serial.hpp"
#include "Engine/Core/Resource.serial.hpp"
#include "Engine/Containers/List.serial.hpp"
#include "Engine/Containers/HashMap.serial.hpp"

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

DECLARE_SERIAL(Texture)
DECLARE_SERIAL(Mesh)