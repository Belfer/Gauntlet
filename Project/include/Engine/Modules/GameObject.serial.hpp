#pragma once

#include "Engine/Core/Serial.hpp"
#include "Engine/Modules/GameObject.hpp"

#include "Engine/Core/Math.serial.hpp"
#include "Engine/Core/Resource.serial.hpp"
#include "Engine/Containers/List.serial.hpp"
#include "Engine/Containers/HashMap.serial.hpp"

//template <>
//class Serial<GameObject>
//{
//public:
//	template <class Archive>
//	static void Save(Archive& ar, const GameObject& data)
//	{
//		ar(cereal::make_nvp("className", data.m_className));
//	}
//
//	template <class Archive>
//	static void Load(Archive& ar, GameObject& data)
//	{
//		ar(cereal::make_nvp("className", data.m_className));
//	}
//};
//
//DECLARE_SERIAL(GameObject)