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
static std::unordered_map<std::string, T>& GetStorage();
template <> std::unordered_map<std::string, bool>& GetStorage() { static std::unordered_map<std::string, bool> map; return map; }
template <> std::unordered_map<std::string, int>& GetStorage() { static std::unordered_map<std::string, int> map; return map; }
template <> std::unordered_map<std::string, unsigned>& GetStorage() { static std::unordered_map<std::string, unsigned> map; return map; }
template <> std::unordered_map<std::string, float>& GetStorage() { static std::unordered_map<std::string, float> map; return map; }
template <> std::unordered_map<std::string, double>& GetStorage() { static std::unordered_map<std::string, double> map; return map; }
template <> std::unordered_map<std::string, std::string>& GetStorage() { static std::unordered_map<std::string, std::string> map; return map; }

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
T Get(const std::string& name, DataTarget target)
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
std::string Data::GetString(const std::string& name, DataTarget target) { return Get<std::string>(name, target); }
void Data::SetBool(const std::string& name, bool value, DataTarget target) { Set(name, value, target); }
void Data::SetInt(const std::string& name, int value, DataTarget target) { Set(name, value, target); }
void Data::SetUInt(const std::string& name, unsigned value, DataTarget target) { Set(name, value, target); }
void Data::SetFloat(const std::string& name, float value, DataTarget target) { Set(name, value, target); }
void Data::SetDouble(const std::string& name, double value, DataTarget target) { Set(name, value, target); }
void Data::SetString(const std::string& name, std::string value, DataTarget target) { Set(name, value, target); }