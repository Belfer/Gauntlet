#pragma once

#include "gauntlet/framework/resources/data_asset.hpp"

#include <gauntlet/framework/gameobject.serial.hpp>

#include <gauntlet/engine/core/serial.serial.hpp>
#include <gauntlet/engine/containers/string.serial.hpp>
#include <gauntlet/engine/containers/list.serial.hpp>

template <>
class Serial<DataAsset>
{
public:
	template<class Archive>
	static void Save(Archive& ar, const DataAsset& data)
	{
		ar(cereal::make_nvp("class", data.className));
		ar(cereal::make_nvp("values", data.values));
	}

	template<class Archive>
	static void Load(Archive& ar, DataAsset& data)
	{
		ar(cereal::make_nvp("class", data.className));
		try { ar(cereal::make_nvp("values", data.values)); }
		catch (const cereal::Exception&) { data.values.clear(); }
	}
};
REGISTER_SERIAL(DataAsset);
