#include "Engine/Data.hpp"
#include "Engine/Log.hpp"
#include "Engine/Math.hpp"
#include "Engine/File.hpp"
#include <cereal/cereal.hpp>
#include <cereal/archives/json.hpp>
#include <cereal/types/vector.hpp>
#include <cereal/types/unordered_map.hpp>
#include <fstream>

using namespace Engine;

template <typename T>
static std::unordered_map<std::string, T>& GetStorage() { static std::unordered_map<std::string, T> map; return map; }

static std::vector<DataRecord> records;
const std::vector<DataRecord>& Data::GetRecords() { return records; }

template <typename T>
static DataType GetType() { return DataType::NONE; }
template <> DataType GetType<bool>() { return DataType::BOOL; }
template <> DataType GetType<int>() { return DataType::INT; }
template <> DataType GetType<unsigned>() { return DataType::UINT; }
template <> DataType GetType<float>() { return DataType::FLOAT; }
template <> DataType GetType<double>() { return DataType::DOUBLE; }
template <> DataType GetType<std::string>() { return DataType::STRING; }

void Data::Initialize()
{
	Load(DataTarget::GAME);
	Load(DataTarget::SYSTEM);
	Load(DataTarget::PLAYER);
	Load(DataTarget::DEBUG);
}

void Data::Shutdown()
{
	Save(DataTarget::GAME);
	Save(DataTarget::SYSTEM);
	Save(DataTarget::PLAYER);
	Save(DataTarget::DEBUG);
}

void Data::Save(DataTarget target)
{
	auto filepath = File::GetPath(GetFilepath(target));
	std::ofstream ofs(filepath);
	if (!ofs.is_open())
		return;

	cereal::JSONOutputArchive archive(ofs);
	archive(records);
	archive(GetStorage<bool>());
	archive(GetStorage<int>());
	archive(GetStorage<unsigned>());
	archive(GetStorage<float>());
	archive(GetStorage<double>());
	archive(GetStorage<std::string>());
}

void Data::Load(DataTarget target)
{
	auto filepath = File::GetPath(GetFilepath(target));
	std::ifstream ifs(filepath);
	if (!ifs.is_open())
		return;

	cereal::JSONInputArchive archive(ifs);
	archive(records);
	archive(GetStorage<bool>());
	archive(GetStorage<int>());
	archive(GetStorage<unsigned>());
	archive(GetStorage<float>());
	archive(GetStorage<double>());
	archive(GetStorage<std::string>());
}

const std::string& Data::GetFilepath(DataTarget target)
{
	static const std::string no_path = "";
	static const std::string system_path = "[settings]/system.json";
	static const std::string debug_path = "[save]/debug.json";
	static const std::string game_path = "[settings]/game.json";
	static const std::string player_path = "[save]/player.json";
	
	switch (target)
	{
	case DataTarget::SYSTEM:
		return system_path;
	case DataTarget::DEBUG:
		return debug_path;
	case DataTarget::GAME:
		return game_path;
	case DataTarget::PLAYER:
		return player_path;

	case DataTarget::NONE:
	default: return no_path;
	}
}

template <typename T>
const T& GetSet(const std::string& name, const T& value, DataTarget target)
{
	auto& storage = GetStorage<T>();
	auto it = storage.find(name);
	if (it == storage.end())
	{
		DataRecord record;
		record.name = name;
		record.target = target;
		record.type = GetType<T>();
		record.active = false;

		records.emplace_back(record);
		storage.insert(std::make_pair(name, value));
		return GetSet<T>(name, value, target);
	}
	return it->second;
}

template <typename T>
const T& Get(const std::string& name, DataTarget target)
{
	T value{};
	return GetSet(name, value, target);
}

template <typename T>
void Set(const std::string& name, const T& value, DataTarget target)
{
	auto& storage = GetStorage<T>();
	auto it = storage.find(name);
	if (it == storage.end())
	{
		DataRecord record;
		record.name = name;
		record.target = target;
		record.type = GetType<T>();
		record.active = false;

		records.emplace_back(record);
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
const std::string& Data::GetString(const std::string& name, DataTarget target) { return Get<std::string>(name, target); }

bool Data::GetSetBool(const std::string& name, bool value, DataTarget target) { return GetSet<bool>(name, value, target); }
int Data::GetSetInt(const std::string& name, int value, DataTarget target) { return GetSet<int>(name, value, target); }
unsigned Data::GetSetUInt(const std::string& name, unsigned value, DataTarget target) { return GetSet<unsigned>(name, value, target); }
float Data::GetSetFloat(const std::string& name, float value, DataTarget target) { return GetSet<float>(name, value, target); }
double Data::GetSetDouble(const std::string& name, double value, DataTarget target) { return GetSet<double>(name, value, target); }
const std::string& Data::GetSetString(const std::string& name, const std::string& value, DataTarget target) { return GetSet<std::string>(name, value, target); }

void Data::SetBool(const std::string& name, bool value, DataTarget target) { Set(name, value, target); }
void Data::SetInt(const std::string& name, int value, DataTarget target) { Set(name, value, target); }
void Data::SetUInt(const std::string& name, unsigned value, DataTarget target) { Set(name, value, target); }
void Data::SetFloat(const std::string& name, float value, DataTarget target) { Set(name, value, target); }
void Data::SetDouble(const std::string& name, double value, DataTarget target) { Set(name, value, target); }
void Data::SetString(const std::string& name, const std::string& value, DataTarget target) { Set(name, value, target); }