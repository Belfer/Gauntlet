#include "Engine/Data.hpp"
#include "Engine/Log.hpp"
#include "Engine/Math.hpp"
#include "Engine/File.hpp"
//#include "json/json.hpp"
#include <fstream>

using namespace Engine;

void Data::Initialize()
{
	Load(DataTarget::GAME);
	Load(DataTarget::SYSTEM);
	Load(DataTarget::PLAYER);
	Load(DataTarget::DEBUG);
}

void Data::Shutdown()
{
}

void Data::Save(DataTarget target)
{
	//nlohmann::json j;
	//for (auto& itr : reg)
	//{
	//	if (itr.second.type == type)
	//	{
	//		auto val_double = std::get_if<double>(&itr.second.value);
	//		auto val_bool = std::get_if<bool>(&itr.second.value);
	//		auto val_uint32_t = std::get_if<uint32_t>(&itr.second.value);
	//		auto val_string = std::get_if<string>(&itr.second.value);
	//
	//		if (val_double)
	//		{
	//			j[itr.first]["value"] = *val_double;
	//			j[itr.first]["type"] = "number";
	//		}
	//		else if (val_bool)
	//		{
	//			j[itr.first]["value"] = *val_bool;
	//			j[itr.first]["type"] = "bool";
	//		}
	//		else if (val_uint32_t)
	//		{
	//			j[itr.first]["value"] = *val_uint32_t;
	//			j[itr.first]["type"] = "color";
	//		}
	//		else if (val_string)
	//		{
	//			j[itr.first]["value"] = *val_string;
	//			j[itr.first]["type"] = "string";
	//		}
	//	}
	//}
	//
	//auto filename = fileio::get_path(get_file_path(type));
	//std::ofstream ofs;
	//ofs.open(filename);
	//if (ofs.is_open())
	//{
	//	auto str = j.dump(4);
	//	ofs << str;
	//	ofs.close();
	//}
	//
	//edited[type] = false;
}

void Data::Load(DataTarget target)
{
	auto filename = File::GetPath(GetFilepath(target));
	std::ifstream ifs;
	ifs.open(filename);
	if (ifs.is_open())
	{
		//nlohmann::json j = nlohmann::json::parse(ifs);
		//for (auto it = j.begin(); it != j.end(); ++it)
		//{
		//	auto name = it.key();
		//	auto entry = it.value();
		//	auto value = entry["value"];
		//	auto etype = entry["type"];
		//	if (etype == "color")
		//		set_color(name, (uint32_t)value, type);
		//	else if (etype == "bool")
		//		set_bool(name, (bool)value, type);
		//	else if (etype == "number")
		//		set_number(name, (double)value, type);
		//	else if (etype == "string")
		//		set_string(name, value, type);
		//}
	}
}

const std::string& Data::GetFilepath(DataTarget target)
{
	static const std::string game_path = "[game]/game.json";
	static const std::string player_path = "[save]/player.json";
	static const std::string system_path = "[game]/system.json";
	static const std::string debug_path = "[save]/debug.json";
	static const std::string no_path = "";

	switch (target)
	{
	case DataTarget::NONE:
		return no_path;
	case DataTarget::SYSTEM:
		return system_path;
	case DataTarget::DEBUG:
		return debug_path;
	case DataTarget::GAME:
		return game_path;
	case DataTarget::PLAYER:
		return player_path;
	}

	return no_path;
}

template <typename T>
static std::unordered_map<std::string, T>& GetStorage();
template <> static std::unordered_map<std::string, bool>& GetStorage() { static std::unordered_map<std::string, bool> map; return map; }
template <> static std::unordered_map<std::string, int>& GetStorage() { static std::unordered_map<std::string, int> map; return map; }
template <> static std::unordered_map<std::string, unsigned>& GetStorage() { static std::unordered_map<std::string, unsigned> map; return map; }
template <> static std::unordered_map<std::string, float>& GetStorage() { static std::unordered_map<std::string, float> map; return map; }
template <> static std::unordered_map<std::string, double>& GetStorage() { static std::unordered_map<std::string, double> map; return map; }
template <> static std::unordered_map<std::string, std::string>& GetStorage() { static std::unordered_map<std::string, std::string> map; return map; }

static std::vector<DataRecord> records;
const std::vector<DataRecord>& Data::GetRecords() { return records; }

template <typename T>
static DataType GetType() { return DataType::NONE; }
template <> static DataType GetType<bool>() { return DataType::BOOL; }
template <> static DataType GetType<int>() { return DataType::INT; }
template <> static DataType GetType<unsigned>() { return DataType::UINT; }
template <> static DataType GetType<float>() { return DataType::FLOAT; }
template <> static DataType GetType<double>() { return DataType::DOUBLE; }
template <> static DataType GetType<std::string>() { return DataType::STRING; }

template <typename T>
T Get(const std::string& name, DataTarget target)
{
	auto& storage = GetStorage<T>();
	auto it = storage.find(name);
	if (it == storage.end())
	{
		records.emplace_back(DataRecord{ name, target, GetType<T>(), false });
		storage.insert(std::make_pair(name, T{}));
		return Get<T>(name, target);
	}
	return it->second;
}

template <typename T>
void Set(const std::string& name, T value, DataTarget target)
{
	auto& storage = GetStorage<T>();
	auto it = storage.find(name);
	if (it == storage.end())
	{
		records.emplace_back(DataRecord{ name, target, GetType<T>(), false });
		storage.insert(std::make_pair(name, T{}));
		return Set<T>(name, value, target);
	}
	it->second = value;
}

bool Data::GetBool(const std::string& name, DataTarget target) { return Get<bool>(name, target); }
int Data::GetInt(const std::string& name, DataTarget target) { return Get<int>(name, target); }
unsigned Data::GetUInt(const std::string& name, DataTarget target) { return Get<unsigned>(name, target); }
float Data::GetFloat(const std::string& name, DataTarget target) { return Get<float>(name, target); }
double Data::GetDouble(const std::string& name, DataTarget target) { return Get<double>(name, target); }
std::string Data::GetString(const std::string& name, DataTarget target) { return Get<std::string>(name, target); }
void Data::SetBool(const std::string& name, bool value, DataTarget target) { Set(name, value, target); }
void Data::SetInt(const std::string& name, int value, DataTarget target) { Set(name, value, target); }
void Data::SetUInt(const std::string& name, unsigned value, DataTarget target) { Set(name, value, target); }
void Data::SetFloat(const std::string& name, float value, DataTarget target) { Set(name, value, target); }
void Data::SetDouble(const std::string& name, double value, DataTarget target) { Set(name, value, target); }
void Data::SetString(const std::string& name, std::string value, DataTarget target) { Set(name, value, target); }