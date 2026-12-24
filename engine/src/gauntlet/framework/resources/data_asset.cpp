#include "gauntlet/framework/resources/data_asset.hpp"
#include "gauntlet/framework/resources/data_asset.serial.hpp"

#include <gauntlet/engine/core/asset_header.serial.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/containers/hash_map.hpp>

#include <cereal/archives/json.hpp>
#include <algorithm>
#include <fstream>
#include <sstream>

namespace
{
	HashMap<String, List<GameObjectPropertyDecl>> s_classes;
	List<String> s_classNames;
}

const GameObjectProperty* DataAsset::FindOwn(const String& name) const
{
	for (const auto& value : values)
		if (value.name == name)
			return &value;
	return nullptr;
}

const GameObjectProperty* DataAsset::Get(const String& name) const
{
	const GameObjectPropertyDecl* decl = FindDecl(className, name);
	if (!decl)
		return nullptr;
	if (const GameObjectProperty* own = FindOwn(name))
		return own;
	return &decl->defaultValue;
}

void DataAsset::Set(const GameObjectProperty& value)
{
	for (auto& v : values)
	{
		if (v.name == value.name)
		{
			v = value;
			return;
		}
	}
	values.emplace_back(value);
}

void DataAsset::Clear(const String& name)
{
	values.erase(std::remove_if(values.begin(), values.end(),
		[&name](const GameObjectProperty& v) { return v.name == name; }), values.end());
}

void DataAsset::RegisterClass(const String& className, const List<GameObjectPropertyDecl>& properties)
{
	if (s_classes.find(className) == s_classes.end())
		s_classNames.emplace_back(className);
	s_classes[className] = properties;
}

void DataAsset::ClearClasses()
{
	s_classes.clear();
	s_classNames.clear();
}

bool DataAsset::IsRegistered(const String& className)
{
	return s_classes.find(className) != s_classes.end();
}

const List<String>& DataAsset::GetClasses()
{
	return s_classNames;
}

const List<GameObjectPropertyDecl>* DataAsset::GetClassProperties(const String& className)
{
	auto it = s_classes.find(className);
	return it == s_classes.end() ? nullptr : &it->second;
}

const GameObjectPropertyDecl* DataAsset::FindDecl(const String& className, const String& name)
{
	const List<GameObjectPropertyDecl>* decls = GetClassProperties(className);
	if (!decls)
		return nullptr;
	for (const auto& decl : *decls)
		if (decl.defaultValue.name == name)
			return &decl;
	return nullptr;
}

template<>
bool Resource<DataAsset>::Save(const String& filename, const DataAsset& data, const AssetHeader& header)
{
	std::ofstream stream(File::GetPath(filename));
	if (stream.fail())
		return false;

	cereal::JSONOutputArchive archive(stream);
	archive(cereal::make_nvp("meta", AssetHeaderNvp{ header }));
	archive(cereal::make_nvp("data", data));
	return true;
}

template<>
bool Resource<DataAsset>::Load(const String& filename, DataAsset& data)
{
	InputFile streamFile = File::Open(filename, false);
	std::istream& stream = streamFile.Stream();
	if (stream.fail())
		return false;

	cereal::JSONInputArchive archive(stream);
	archive(cereal::make_nvp("data", data));
	return true;
}

template<>
void Resource<DataAsset>::Unload(const DataAsset&)
{
}

void SaveDataAssetInline(cereal::JSONOutputArchive& ar, const void* data)
{
	ar(cereal::make_nvp("data", *static_cast<const DataAsset*>(data)));
}

bool LoadDataAssetInline(const String& dataJson, void* data)
{
	std::istringstream stream("{\"data\": " + dataJson + "}");
	cereal::JSONInputArchive archive(stream);
	archive(cereal::make_nvp("data", *static_cast<DataAsset*>(data)));
	return true;
}
