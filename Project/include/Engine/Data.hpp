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
		PLAYER = 4,
	);

	ENUM_STRUCT(DataType, int,
		NONE = 0,
		BOOL = 1,
		INT = 2,
		UINT = 3,
		FLOAT = 4,
		DOUBLE = 5,
		STRING = 6,
	);

	struct DataRecord
	{
		std::string name = "";
		DataTarget target = DataTarget::NONE;
		DataType type = DataType::NONE;
		bool active = false;

		inline bool operator <(const DataRecord& other) const { return (name < other.name); }
		template <class Archive> void serialize(Archive& archive) { archive(name, target, type, active); }
	};

	/*class DataBase
	{
	public:
		void Save(const std::string& filename);
		void Load(const std::string& filename);

		inline const std::vector<DataRecord>& GetRecords() { return m_records; }

		inline bool GetBool(const std::string& name);
		inline int GetInt(const std::string& name);
		inline unsigned GetUInt(const std::string& name);
		inline float GetFloat(const std::string& name);
		inline double GetDouble(const std::string& name);
		inline const std::string& GetString(const std::string& name);

		inline bool GetSetBool(const std::string& name, bool value);
		inline int GetSetInt(const std::string& name, int value);
		inline unsigned GetSetUInt(const std::string& name, unsigned value);
		inline float GetSetFloat(const std::string& name, float value);
		inline double GetSetDouble(const std::string& name, double value);
		inline const std::string& GetSetString(const std::string& name, const std::string& value);

		inline void SetBool(const std::string& name, bool value);
		inline void SetInt(const std::string& name, int value);
		inline void SetUInt(const std::string& name, unsigned value);
		inline void SetFloat(const std::string& name, float value);
		inline void SetDouble(const std::string& name, double value);
		inline void SetString(const std::string& name, const std::string& value);

	private:
		std::vector<DataRecord> m_records;
		std::unordered_map<std::string, bool> m_boolMap;
		std::unordered_map<std::string, int> m_intMap;
		std::unordered_map<std::string, unsigned> m_uintMap;
		std::unordered_map<std::string, float> m_floatMap;
		std::unordered_map<std::string, double> m_doubleMap;
		std::unordered_map<std::string, std::string> m_stringMap;
	};*/

	class Data
	{
	public:
		static void Save(DataTarget target);
		static void Load(DataTarget target);
		static const std::string& GetFilepath(DataTarget target);

		static const std::vector<DataRecord>& GetRecords();
		
		static bool GetBool(const std::string& name, DataTarget target);
		static int GetInt(const std::string& name, DataTarget target);
		static unsigned GetUInt(const std::string& name, DataTarget target);
		static float GetFloat(const std::string& name, DataTarget target);
		static double GetDouble(const std::string& name, DataTarget target);		
		static const std::string& GetString(const std::string& name, DataTarget target);

		static bool GetSetBool(const std::string& name, bool value, DataTarget target);
		static int GetSetInt(const std::string& name, int value, DataTarget target);
		static unsigned GetSetUInt(const std::string& name, unsigned value, DataTarget target);
		static float GetSetFloat(const std::string& name, float value, DataTarget target);
		static double GetSetDouble(const std::string& name, double value, DataTarget target);
		static const std::string& GetSetString(const std::string& name, const std::string& value, DataTarget target);

		static void SetBool(const std::string& name, bool value, DataTarget target);
		static void SetInt(const std::string& name, int value, DataTarget target);
		static void SetUInt(const std::string& name, unsigned value, DataTarget target);
		static void SetFloat(const std::string& name, float value, DataTarget target);
		static void SetDouble(const std::string& name, double value, DataTarget target);
		static void SetString(const std::string& name, const std::string& value, DataTarget target);

	private:
		friend class Application;

		static void Initialize();
		static void Shutdown();
	};
}