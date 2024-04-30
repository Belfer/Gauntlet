#pragma once

#include "Engine/Core/Type.hpp"
#include "Engine/Core/Guard.hpp"

#include "Engine/Containers/String.hpp"
#include "Engine/Containers/List.hpp"
#include "Engine/Containers/HashMap.hpp"

// TODO: This whole things needs to be redone, it was taken from Bojan's xs project
// but it needs to be reworked whilst keeping the original intent of functionality.
// Aka, a central data storage for various kinds of settings.
// Note: If the serialization library can handle any abstract type then this may take advantage of that by not having to specify 
// a hashmap for every supported type. Possibly a generic abstract table?

#ifdef EDITOR_BUILD
ENUM(DataTarget, int,
	NONE = 0,
	SYSTEM = 1,
	GAME = 2,
	PLAYER = 3,
	DEBUG = 4,
	EDITOR = 5
	);
#else
ENUM(DataTarget, int,
	NONE = 0,
	SYSTEM = 1,
	GAME = 2,
	PLAYER = 3,
	DEBUG = 4
);
#endif

ENUM(DataType, int,
	NONE = 0,
	BOOL = 1,
	INT = 2,
	UINT = 3,
	FLOAT = 4,
	DOUBLE = 5,
	STRING = 6);

ENUM_HASH(DataTarget)
ENUM_HASH(DataType)

struct DataRecord
{
	String name = "";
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
	HashMap<String, T>& GetStorage();

	template <> HashMap<String, bool>& GetStorage<bool>() { return m_bools; };
	template <> HashMap<String, int>& GetStorage<int>() { return m_ints; };
	template <> HashMap<String, unsigned>& GetStorage<unsigned>() { return m_uints; };
	template <> HashMap<String, float>& GetStorage<float>() { return m_floats; };
	template <> HashMap<String, double>& GetStorage<double>() { return m_doubles; };
	template <> HashMap<String, String>& GetStorage<String>() { return m_strings; };
		
	template <class Archive> void serialize(Archive& archive) { archive(m_bools, m_ints, m_uints, m_floats, m_doubles, m_strings); }

private:
	HashMap<String, bool> m_bools;
	HashMap<String, int> m_ints;
	HashMap<String, unsigned> m_uints;
	HashMap<String, float> m_floats;
	HashMap<String, double> m_doubles;
	HashMap<String, String> m_strings;
};

class Data
{
public:
	static void Save(DataTarget target);
	static void Load(DataTarget target);
	static const String& GetFilepath(DataTarget target);

	//static std::vector<DataRecord>& GetRecords()
	//{
	//	static std::vector<DataRecord> records;
	//	return records;
	//}

	static Database& GetDatabase(DataTarget target)
	{
		static HashMap<DataTarget, Database> databases;
		return databases[target];
	}

	template <typename T>
	static DataType GetType() { return DataType::NONE; }
	template <> static DataType GetType<bool>() { return DataType::BOOL; }
	template <> static DataType GetType<int>() { return DataType::INT; }
	template <> static DataType GetType<unsigned>() { return DataType::UINT; }
	template <> static DataType GetType<float>() { return DataType::FLOAT; }
	template <> static DataType GetType<double>() { return DataType::DOUBLE; }
	template <> static DataType GetType<String>() { return DataType::STRING; }

	template <typename T>
	static T& Get(const String& name, T value, DataTarget target)
	{
		auto& database = GetDatabase(target);
		auto& storage = database.GetStorage<T>();
		auto it = storage.Find(name);
		if (it == storage.end())
		{
			//DataRecord record;
			//record.name = name;
			//record.target = target;
			//record.type = GetType<T>();
			//record.active = false;
			//GetRecords().emplace_back(record);

			storage.Insert(name, value);
			return Get<T>(name, value, target);
		}
		return it->value;
	}

	template <typename T>
	static T& Set(const String& name, T value, DataTarget target)
	{
		auto& database = GetDatabase(target);
		auto& storage = database.GetStorage<T>();
		auto it = storage.Find(name);
		if (it == storage.end())
		{
			//DataRecord record;
			//record.name = name;
			//record.target = target;
			//record.type = GetType<T>();
			//record.active = false;
			//GetRecords().emplace_back(record);

			storage.Insert(name, value);
			return Get<T>(name, value, target);
		}

		it->value = value;
		return it->value;
	}

	// TODO: Don't use String, use StringView
	static bool& GetBool(const String& name, bool value, DataTarget target) { return Get<bool>(name, value, target); }
	static int& GetInt(const String& name, int value, DataTarget target) { return Get<int>(name, value, target); }
	static unsigned& GetUInt(const String& name, unsigned value, DataTarget target) { return Get<unsigned>(name, value, target); }
	static float& GetFloat(const String& name, float value, DataTarget target) { return Get<float>(name, value, target); }
	static double& GetDouble(const String& name, double value, DataTarget target) { return Get<double>(name, value, target); }
	static String& GetString(const String& name, String value, DataTarget target) { return Get<String>(name, value, target); }

	static bool& SetBool(const String& name, bool value, DataTarget target) { return Set<bool>(name, value, target); }
	static int& SetInt(const String& name, int value, DataTarget target) { return Set<int>(name, value, target); }
	static unsigned& SetUInt(const String& name, unsigned value, DataTarget target) { return Set<unsigned>(name, value, target); }
	static float& SetFloat(const String& name, float value, DataTarget target) { return Set<float>(name, value, target); }
	static double& SetDouble(const String& name, double value, DataTarget target) { return Set<double>(name, value, target); }
	static String& SetString(const String& name, String value, DataTarget target) { return Set<String>(name, value, target); }

private:
	friend class Application;

	static void Initialize();
	static void Shutdown();
};