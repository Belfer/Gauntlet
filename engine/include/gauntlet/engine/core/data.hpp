#pragma once

#include "gauntlet/engine/core/type.hpp"
#include "gauntlet/engine/core/guard.hpp"
#include "gauntlet/engine/containers/string.hpp"
#include "gauntlet/engine/containers/list.hpp"
#include "gauntlet/engine/containers/hash_map.hpp"

#include <initializer_list>
#include <variant>

// TODO: This whole things needs to be redone, it was taken from Bojan's xs project
// but it needs to be reworked whilst keeping the original intent of functionality.
// Aka, a central data storage for various kinds of settings.
// Note: If the serialization library can handle any abstract type then this may take advantage of that by not having to specify 
// a hashmap for every supported type. Possibly a generic abstract table?

#ifdef GAUNTLET_EDITOR_BUILD
ENUM(DataTarget,
	NONE = 0,
	SYSTEM = 1,
	GAME = 2,
	PLAYER = 3,
	DEBUG = 4,
	EDITOR = 5
	);
#else
ENUM(DataTarget,
	NONE = 0,
	SYSTEM = 1,
	GAME = 2,
	PLAYER = 3,
	DEBUG = 4
);
#endif

ENUM(DataType,
	NONE = 0,
	BOOL = 1,
	INT = 2,
	UINT = 3,
	FLOAT = 4,
	DOUBLE = 5,
	STRING = 6);

struct DataRecord
{
	String name = "";
	DataTarget target = DataTarget::NONE;
	DataType type = DataType::NONE;
	bool active = false;

	inline bool operator <(const DataRecord& other) const { return (name < other.name); }
	template <class Archive> void serialize(Archive& archive) { archive(name, target, type, active); }
};

// Any setting's value, whatever its type: the variant's index is its DataType minus one.
using DataValue = std::variant<bool, int, unsigned, float, double, String>;

inline DataType GetDataType(const DataValue& value) { return (DataType)(value.index() + 1); }

// A setting the code knows about: declared once by the code that owns it, so the Settings panel
// can describe it, reset it to its default and tell it apart from settings nothing uses anymore.
struct SettingInfo
{
	String name;
	DataTarget target = DataTarget::NONE;
	DataValue defaultValue;
	String description;

	DataType GetType() const { return GetDataType(defaultValue); }
};

class Database
{
public:
	template <typename T>
	HashMap<String, T>& GetStorage();
		
	template <class Archive> void serialize(Archive& archive) { archive(m_bools, m_ints, m_uints, m_floats, m_doubles, m_strings); }

private:
	HashMap<String, bool> m_bools;
	HashMap<String, int> m_ints;
	HashMap<String, unsigned> m_uints;
	HashMap<String, float> m_floats;
	HashMap<String, double> m_doubles;
	HashMap<String, String> m_strings;
};

template <>
inline HashMap<String, bool>& Database::GetStorage<bool>() { return m_bools; };

template <>
inline HashMap<String, int>& Database::GetStorage<int>() { return m_ints; };

template <>
inline HashMap<String, unsigned>& Database::GetStorage<unsigned>() { return m_uints; };

template <>
inline HashMap<String, float>& Database::GetStorage<float>() { return m_floats; };

template <>
inline HashMap<String, double>& Database::GetStorage<double>() { return m_doubles; };

template <>
inline HashMap<String, String>& Database::GetStorage<String>() { return m_strings; };

class Data
{
public:
	static void Save(DataTarget target);
	static void Load(DataTarget target);
	static void LoadFrom(DataTarget target, const String& path);
	// Reads settings from JSON text; path names it in messages.
	static void LoadText(DataTarget target, const String& text, const String& path);
	static const String& GetFilepath(DataTarget target);
	static bool IsReadOnly(DataTarget target);
	// Whether a settings file holds any settings (a .project file may hold only its name).
	static bool HasSettings(const String& path);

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
	static DataType GetType();

	// Declares a setting: its default (stored when the file doesn't have it yet) and what it's for.
	// Call it from the init of the code that owns the setting, after the settings are loaded.
	// A setting that was renamed keeps its value: list its old names.
	template <typename T>
	static void Declare(const String& name, T defaultValue, DataTarget target, const String& description,
		std::initializer_list<const char*> oldNames = {})
	{
		DeclareValue(name, DataValue(std::move(defaultValue)), target, description, oldNames);
	}
	static void DeclareValue(const String& name, DataValue defaultValue, DataTarget target, const String& description,
		std::initializer_list<const char*> oldNames = {});

	// The declaration of a setting of this type, or nullptr: a stored setting nothing declares is unused.
	static const SettingInfo* FindSetting(DataTarget target, DataType type, const String& name);
	// Whether the Settings panel calls a target's undeclared settings unused (not save games, whose
	// keys are up to the game's scripts).
	static bool TracksUsage(DataTarget target);

	// Any type, for tools: reads a stored value (false when missing), stores one, removes one.
	static bool GetValue(DataTarget target, DataType type, const String& name, DataValue& out);
	static void SetValue(DataTarget target, const String& name, const DataValue& value);
	static void Remove(DataTarget target, DataType type, const String& name);

	// For scripts: Data.declareBool(name, default, target, description) and so on.
	static void DeclareBool(const String& name, bool value, DataTarget target, const String& description) { Declare<bool>(name, value, target, description); }
	static void DeclareInt(const String& name, int value, DataTarget target, const String& description) { Declare<int>(name, value, target, description); }
	static void DeclareUInt(const String& name, unsigned value, DataTarget target, const String& description) { Declare<unsigned>(name, value, target, description); }
	static void DeclareFloat(const String& name, float value, DataTarget target, const String& description) { Declare<float>(name, value, target, description); }
	static void DeclareDouble(const String& name, double value, DataTarget target, const String& description) { Declare<double>(name, value, target, description); }
	static void DeclareString(const String& name, String value, DataTarget target, const String& description) { Declare<String>(name, std::move(value), target, description); }

	template <typename T>
	static T& Get(const String& name, T value, DataTarget target)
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
	static T& Set(const String& name, T value, DataTarget target)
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
	friend class Runtime;

	static void Initialize();
	static void Shutdown();
};

template <typename T>
inline DataType Data::GetType() { return DataType::NONE; }

template <>
inline DataType Data::GetType<bool>() { return DataType::BOOL; }

template <>
inline DataType Data::GetType<int>() { return DataType::INT; }

template <>
inline DataType Data::GetType<unsigned>() { return DataType::UINT; }

template <>
inline DataType Data::GetType<float>() { return DataType::FLOAT; }

template <>
inline DataType Data::GetType<double>() { return DataType::DOUBLE; }

template <>
inline DataType Data::GetType<String>() { return DataType::STRING; }