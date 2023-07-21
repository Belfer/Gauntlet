#pragma once

#include "Engine/Enum.hpp"
#include "Engine/Guard.hpp"

#include <string>
#include <vector>
#include <unordered_map>

namespace Engine
{
	ENUM_STRUCT(DataTarget, int,
		NONE = 0,
		SYSTEM = 1,
		DEBUG = 2,
		GAME = 3,
		PLAYER = 4);

	ENUM_STRUCT(DataType, int,
		NONE = 0,
		BOOL = 1,
		INT = 2,
		UINT = 3,
		FLOAT = 4,
		DOUBLE = 5,
		STRING = 6);
}

ENUM_STRUCT_HASH(Engine::DataTarget)
ENUM_STRUCT_HASH(Engine::DataType)

namespace Engine
{
	struct DataRecord
	{
		std::string name = "";
		DataTarget target = DataTarget::NONE;
		DataType type = DataType::NONE;
		bool active = false;

		inline bool operator <(const DataRecord& other) const { return (name < other.name); }
		template <class Archive> void serialize(Archive& archive) { archive(name, target, type, active); }
	};

	class Database
	{
	public:
		template <typename T>
		std::unordered_map<std::string, T>& GetStorage();

		template <> std::unordered_map<std::string, bool>& GetStorage<bool>() { return m_bools; };
		template <> std::unordered_map<std::string, int>& GetStorage<int>() { return m_ints; };
		template <> std::unordered_map<std::string, unsigned>& GetStorage<unsigned>() { return m_uints; };
		template <> std::unordered_map<std::string, float>& GetStorage<float>() { return m_floats; };
		template <> std::unordered_map<std::string, double>& GetStorage<double>() { return m_doubles; };
		template <> std::unordered_map<std::string, std::string>& GetStorage<std::string>() { return m_strings; };
		
		template <class Archive> void serialize(Archive& archive) { archive(m_bools, m_ints, m_uints, m_floats, m_doubles, m_strings); }

	private:
		std::unordered_map<std::string, bool> m_bools;
		std::unordered_map<std::string, int> m_ints;
		std::unordered_map<std::string, unsigned> m_uints;
		std::unordered_map<std::string, float> m_floats;
		std::unordered_map<std::string, double> m_doubles;
		std::unordered_map<std::string, std::string> m_strings;
	};

	class Data
	{
	public:
		static void Save(DataTarget target);
		static void Load(DataTarget target);
		static const std::string& GetFilepath(DataTarget target);

		//static std::vector<DataRecord>& GetRecords()
		//{
		//	static std::vector<DataRecord> records;
		//	return records;
		//}

		static Database& GetDatabase(DataTarget target)
		{
			static std::unordered_map<DataTarget, Database> databases;
			return databases[target];
		}

		template <typename T>
		static DataType GetType() { return DataType::NONE; }
		template <> static DataType GetType<bool>() { return DataType::BOOL; }
		template <> static DataType GetType<int>() { return DataType::INT; }
		template <> static DataType GetType<unsigned>() { return DataType::UINT; }
		template <> static DataType GetType<float>() { return DataType::FLOAT; }
		template <> static DataType GetType<double>() { return DataType::DOUBLE; }
		template <> static DataType GetType<std::string>() { return DataType::STRING; }

		template <typename T>
		static T& Get(const std::string& name, T value, DataTarget target)
		{
			auto& database = GetDatabase(target);
			auto& storage = database.GetStorage<T>();
			auto it = storage.find(name);
			if (it == storage.end())
			{
				//DataRecord record;
				//record.name = name;
				//record.target = target;
				//record.type = GetType<T>();
				//record.active = false;
				//GetRecords().emplace_back(record);

				storage.insert(std::make_pair(name, value));
				return Get<T>(name, value, target);
			}
			return it->second;
		}

		template <typename T>
		static T& Set(const std::string& name, T value, DataTarget target)
		{
			auto& database = GetDatabase(target);
			auto& storage = database.GetStorage<T>();
			auto it = storage.find(name);
			if (it == storage.end())
			{
				//DataRecord record;
				//record.name = name;
				//record.target = target;
				//record.type = GetType<T>();
				//record.active = false;
				//GetRecords().emplace_back(record);

				storage.insert(std::make_pair(name, value));
				return Get<T>(name, value, target);
			}

			it->second = value;
			return it->second;
		}

		static bool& GetBool(const std::string& name, bool value, DataTarget target) { return Get<bool>(name, value, target); }
		static int& GetInt(const std::string& name, int value, DataTarget target) { return Get<int>(name, value, target); }
		static unsigned& GetUInt(const std::string& name, unsigned value, DataTarget target) { return Get<unsigned>(name, value, target); }
		static float& GetFloat(const std::string& name, float value, DataTarget target) { return Get<float>(name, value, target); }
		static double& GetDouble(const std::string& name, double value, DataTarget target) { return Get<double>(name, value, target); }
		static std::string& GetString(const std::string& name, std::string value, DataTarget target) { return Get<std::string>(name, value, target); }

		static bool& SetBool(const std::string& name, bool value, DataTarget target) { return Set<bool>(name, value, target); }
		static int& SetInt(const std::string& name, int value, DataTarget target) { return Set<int>(name, value, target); }
		static unsigned& SetUInt(const std::string& name, unsigned value, DataTarget target) { return Set<unsigned>(name, value, target); }
		static float& SetFloat(const std::string& name, float value, DataTarget target) { return Set<float>(name, value, target); }
		static double& SetDouble(const std::string& name, double value, DataTarget target) { return Set<double>(name, value, target); }
		static std::string& SetString(const std::string& name, std::string value, DataTarget target) { return Set<std::string>(name, value, target); }

	private:
		friend class Application;

		static void Initialize();
		static void Shutdown();
	};
}