#pragma once

#include "Engine/Graphics.hpp"

#include "Engine/Math.serial.hpp"
#include "Engine/Resource.serial.hpp"
#include "Engine/Containers/List.serial.hpp"
#include "Engine/Containers/HashMap.serial.hpp"

#include <cereal/cereal.hpp>
#include <cereal/access.hpp>
//#include <cereal/types/vector.hpp>
//#include <cereal/types/unordered_map.hpp>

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

#define TEST_SERIALIZE_SAVE(name, type) std::vector<type> name;\
name.resize(data.m_##name.Count());\
for (SizeType i = 0; i < data.m_##name.Count(); ++i)\
	name[i] = data.m_##name[i];\
ar(cereal::make_nvp(#name, name));

#define TEST_SERIALIZE_LOAD(name, type) std::vector<type> name;\
ar(cereal::make_nvp(#name, name));\
data.m_##name.Resize(name.size());\
for (SizeType i = 0; i < name.size(); ++i)\
	data.m_##name[i] = name[i];

class MeshSerial
{
public:
	template <class Archive>
	static void Save(Archive& ar, const Mesh& data)
	{
		//TEST_SERIALIZE_SAVE(vertices, Vec3);
		//TEST_SERIALIZE_SAVE(colors, Vec4);
		//TEST_SERIALIZE_SAVE(normals, Vec3);
		//TEST_SERIALIZE_SAVE(tangents, Vec3);
		//TEST_SERIALIZE_SAVE(uvs, Vec2);
		//TEST_SERIALIZE_SAVE(triangles, i32);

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
		//TEST_SERIALIZE_LOAD(vertices, Vec3);
		//TEST_SERIALIZE_LOAD(colors, Vec4);
		//TEST_SERIALIZE_LOAD(normals, Vec3);
		//TEST_SERIALIZE_LOAD(tangents, Vec3);
		//TEST_SERIALIZE_LOAD(uvs, Vec2);
		//TEST_SERIALIZE_LOAD(triangles, i32);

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
	void save(Archive& ar, const Mesh& data)
	{
		MeshSerial::Save(ar, data);
	}
	
	template<class Archive>
	void load(Archive& ar, Mesh& data)
	{
		MeshSerial::Load(ar, data);
	}
}