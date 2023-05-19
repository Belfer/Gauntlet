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

	class Data
	{
	public:
		static void Save(DataTarget target);
		static void Load(DataTarget target);
		static const std::string& Data::GetFilepath(DataTarget target);

		static const std::vector<DataRecord>& GetRecords();
		
		static bool GetBool(const std::string& name, DataTarget target);
		static int GetInt(const std::string& name, DataTarget target);
		static unsigned GetUInt(const std::string& name, DataTarget target);
		static float GetFloat(const std::string& name, DataTarget target);
		static double GetDouble(const std::string& name, DataTarget target);		
		static std::string GetString(const std::string& name, DataTarget target);

		static void SetBool(const std::string& name, bool value, DataTarget target);
		static void SetInt(const std::string& name, int value, DataTarget target);
		static void SetUInt(const std::string& name, unsigned value, DataTarget target);
		static void SetFloat(const std::string& name, float value, DataTarget target);
		static void SetDouble(const std::string& name, double value, DataTarget target);
		static void SetString(const std::string& name, std::string value, DataTarget target);

	private:
		friend class Application;

		static void Initialize();
		static void Shutdown();
	};
}