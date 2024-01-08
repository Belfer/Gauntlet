#pragma once

#include "Engine/Core/Serial.hpp"
#include "Framework/Components/Transform.hpp"

#include "Engine/Core/Math.serial.hpp"
//#include "Engine/Core/Containers/String.serial.hpp"

#include <cereal/types/string.hpp>

template <>
class Serial<Transform>
{
public:
	template <class Archive>
	static void Save(Archive& ar, const Transform& data)
	{
		ar(cereal::make_nvp("name", data.m_name));
		ar(cereal::make_nvp("position", data.m_position));
		ar(cereal::make_nvp("rotation", data.m_rotation));
		ar(cereal::make_nvp("scale", data.m_scale));
	}

	template <class Archive>
	static void Load(Archive& ar, Transform& data)
	{
		ar(cereal::make_nvp("name", data.m_name));
		ar(cereal::make_nvp("position", data.m_position));
		ar(cereal::make_nvp("rotation", data.m_rotation));
		ar(cereal::make_nvp("scale", data.m_scale));

		data.Update();
	}
};

DECLARE_SERIAL(Transform)