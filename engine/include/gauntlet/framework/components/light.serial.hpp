#pragma once

#include "gauntlet/framework/components/light.hpp"

#include <gauntlet/engine/core/serial.serial.hpp>
#include <gauntlet/engine/core/math.serial.hpp>

template <>
struct Serial<Light>
{
	template <class Archive>
	static void Save(Archive& ar, Light const& data)
	{
		ar(cereal::make_nvp("intensity", data.m_intensity));
		ar(cereal::make_nvp("constant", data.m_constant));
		ar(cereal::make_nvp("linear", data.m_linear));
		ar(cereal::make_nvp("quadratic", data.m_quadratic));
		ar(cereal::make_nvp("cutoff", data.m_cutoff));
		ar(cereal::make_nvp("outerCutoff", data.m_outerCutoff));
		ar(cereal::make_nvp("color", data.m_color));
		ar(cereal::make_nvp("shadowIgnoreLayers", data.m_shadowIgnoreLayers));
	}

	template <class Archive>
	static void Load(Archive& ar, Light& data)
	{
		ar(cereal::make_nvp("intensity", data.m_intensity));
		ar(cereal::make_nvp("constant", data.m_constant));
		ar(cereal::make_nvp("linear", data.m_linear));
		ar(cereal::make_nvp("quadratic", data.m_quadratic));
		ar(cereal::make_nvp("cutoff", data.m_cutoff));
		ar(cereal::make_nvp("outerCutoff", data.m_outerCutoff));
		ar(cereal::make_nvp("color", data.m_color));
		// Added later: older scenes don't have it.
		try { ar(cereal::make_nvp("shadowIgnoreLayers", data.m_shadowIgnoreLayers)); } catch (...) { data.m_shadowIgnoreLayers = 0; }
	}
};

REGISTER_POLYMORPHIC_SERIAL(ComponentBase, Light)