#pragma once

#include "gauntlet/framework/components/collider.hpp"

#include "gauntlet/framework/resources/mesh.serial.hpp"

#include <gauntlet/engine/core/serial.serial.hpp>
#include <gauntlet/engine/core/type.serial.hpp>
#include <gauntlet/engine/core/math.serial.hpp>
#include <gauntlet/engine/core/resource.serial.hpp>

template <>
struct Serial<Collider>
{
	template <class Archive>
	static void Save(Archive& ar, Collider const& data)
	{
		ar(cereal::make_nvp("shape", data.m_shape));
		ar(cereal::make_nvp("center", data.m_center));
		ar(cereal::make_nvp("size", data.m_size));
		ar(cereal::make_nvp("radius", data.m_radius));
		ar(cereal::make_nvp("height", data.m_height));
		ar(cereal::make_nvp("axis", data.m_axis));
		ar(cereal::make_nvp("scale", data.m_scale));
		ar(cereal::make_nvp("isConcave", data.m_isConcave));
		ar(cereal::make_nvp("mesh", data.m_mesh));
		ar(cereal::make_nvp("fitToMesh", data.m_fitToMesh));
	}

	template <class Archive>
	static void Load(Archive& ar, Collider& data)
	{
		ar(cereal::make_nvp("shape", data.m_shape));
		ar(cereal::make_nvp("center", data.m_center));
		ar(cereal::make_nvp("size", data.m_size));
		ar(cereal::make_nvp("radius", data.m_radius));
		ar(cereal::make_nvp("height", data.m_height));
		ar(cereal::make_nvp("axis", data.m_axis));
		ar(cereal::make_nvp("scale", data.m_scale));
		ar(cereal::make_nvp("isConcave", data.m_isConcave));
		ar(cereal::make_nvp("mesh", data.m_mesh));
		// Added later: older scenes don't have it.
		try { ar(cereal::make_nvp("fitToMesh", data.m_fitToMesh)); } catch (...) { data.m_fitToMesh = false; }
	}
};

REGISTER_POLYMORPHIC_SERIAL(ComponentBase, Collider)