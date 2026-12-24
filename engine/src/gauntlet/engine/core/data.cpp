#include "gauntlet/engine/core/data.hpp"

#include "gauntlet/engine/core/log.hpp"
#include "gauntlet/engine/core/math.hpp"
#include "gauntlet/engine/core/file.hpp"
#include "gauntlet/engine/containers/hash_map.serial.hpp"


#include <cereal/external/rapidjson/document.h>
#include <cereal/external/rapidjson/prettywriter.h>
#include <cereal/external/rapidjson/stringbuffer.h>

#include <fmt/format.h>

#include <cstring>
#include <map>
#include <sstream>

// Settings files are plain JSON, one object per value type, keys sorted:
//
//   {
//       "bool":   { "Fullscreen": false },
//       "int":    { "Width": 1280 },
//       "string": { "Main Scene": "[assets]/main.scene" }
//   }
//
// Where each target lives:
//   GAME    <Name>.project         project settings, next to the project's name and engine version;
//                                  shipped with the game, only the editor writes it
//   SYSTEM  [save]/system.json     this user's window and device settings
//   PLAYER  [save]/player.json     save game
//   DEBUG   [save]/debug.json      debug toggles
//   EDITOR  [save]/editor.json     editor state (editor builds only)
// [save] is %APPDATA%/<Title> (without spaces) for a game and editor/user (git-ignored) for the editor.

namespace
{
	const char* const k_groups[] = { "bool", "int", "uint", "float", "double", "string" };

	bool IsGroup(const char* name)
	{
		for (const char* group : k_groups)
			if (std::strcmp(group, name) == 0)
				return true;
		return false;
	}

	template <typename T>
	void WriteGroup(rapidjson::PrettyWriter<rapidjson::StringBuffer>& writer, const char* name, const HashMap<String, T>& storage)
	{
		if (storage.empty())
			return;

		std::map<String, T> sorted(storage.begin(), storage.end());
		writer.Key(name);
		writer.StartObject();
		for (const auto& [key, value] : sorted)
		{
			writer.Key(key.c_str(), (rapidjson::SizeType)key.size());
			if constexpr (std::is_same_v<T, bool>) writer.Bool(value);
			else if constexpr (std::is_same_v<T, int>) writer.Int(value);
			else if constexpr (std::is_same_v<T, unsigned>) writer.Uint(value);
			// Shortest text that reads back as the same float, so 0.1f saves as 0.1.
			else if constexpr (std::is_same_v<T, float>) writer.Double(std::stod(fmt::format("{}", value)));
			else if constexpr (std::is_same_v<T, double>) writer.Double(value);
			else writer.String(value.c_str(), (rapidjson::SizeType)value.size());
		}
		writer.EndObject();
	}

	template <typename T>
	bool ReadValue(const rapidjson::Value& json, T& out)
	{
		if constexpr (std::is_same_v<T, bool>) { if (!json.IsBool()) return false; out = json.GetBool(); }
		else if constexpr (std::is_same_v<T, int>) { if (!json.IsInt()) return false; out = json.GetInt(); }
		else if constexpr (std::is_same_v<T, unsigned>) { if (!json.IsUint()) return false; out = json.GetUint(); }
		else if constexpr (std::is_same_v<T, float>) { if (!json.IsNumber()) return false; out = (float)json.GetDouble(); }
		else if constexpr (std::is_same_v<T, double>) { if (!json.IsNumber()) return false; out = json.GetDouble(); }
		else { if (!json.IsString()) return false; out = String(json.GetString(), json.GetStringLength()); }
		return true;
	}

	template <typename T>
	void ReadGroup(const rapidjson::Value& group, HashMap<String, T>& storage, const String& file)
	{
		if (!group.IsObject())
			return;
		for (auto it = group.MemberBegin(); it != group.MemberEnd(); ++it)
		{
			T value{};
			if (ReadValue(it->value, value))
				storage[String(it->name.GetString(), it->name.GetStringLength())] = value;
			else
				GAUNTLET_LOGW("Setting '{}' in {} has the wrong type, ignored.", it->name.GetString(), file);
		}
	}

	// The old cereal layout: { "value0": { "value0": [ {"key","value"} ], ... } }, groups in type order.
	template <typename T>
	void ReadLegacyGroup(const rapidjson::Value& root, const char* index, HashMap<String, T>& storage)
	{
		if (!root.HasMember(index) || !root[index].IsArray())
			return;
		for (const auto& entry : root[index].GetArray())
		{
			if (!entry.IsObject() || !entry.HasMember("key") || !entry.HasMember("value"))
				continue;
			T value{};
			if (ReadValue(entry["value"], value))
				storage[entry["key"].GetString()] = value;
		}
	}
}

void Data::Initialize()
{
	// Project settings first: the title names the per-user save folder.
	Load(DataTarget::GAME);
	File::SetSaveFolder(GetString("Title", "Gauntlet", DataTarget::GAME));

	Load(DataTarget::SYSTEM);
	Load(DataTarget::PLAYER);
	Load(DataTarget::DEBUG);
#ifdef GAUNTLET_EDITOR_BUILD
	// A fresh checkout starts from the editor defaults that ship with the engine (resources/editor.json).
	if (File::Exists(GetFilepath(DataTarget::EDITOR)))
		Load(DataTarget::EDITOR);
	else
		LoadFrom(DataTarget::EDITOR, "[editor]/editor.json");
#endif
}

void Data::Shutdown()
{
#ifdef GAUNTLET_EDITOR_BUILD
	Save(DataTarget::GAME);
#endif
	Save(DataTarget::SYSTEM);
	Save(DataTarget::PLAYER);
	Save(DataTarget::DEBUG);
#ifdef GAUNTLET_EDITOR_BUILD
	Save(DataTarget::EDITOR);
#endif
}

bool Data::IsReadOnly(DataTarget target)
{
#ifdef GAUNTLET_EDITOR_BUILD
	return target == DataTarget::NONE;
#else
	// A game never rewrites its own project settings.
	return target == DataTarget::GAME || target == DataTarget::NONE;
#endif
}

void Data::Save(DataTarget target)
{
	if (IsReadOnly(target))
		return;

	auto& db = GetDatabase(target);
	const auto& path = GetFilepath(target);
	if (path.empty())
		return;

	// A file can hold more than settings (the .project file's name and engine version): keep
	// those first, as they were.
	rapidjson::Document existing;
	if (File::Exists(path))
		existing.Parse(File::ReadTextFile(path).c_str());

	rapidjson::StringBuffer buffer;
	rapidjson::PrettyWriter<rapidjson::StringBuffer> writer(buffer);
	writer.SetIndent(' ', 4);
	writer.StartObject();
	if (!existing.HasParseError() && existing.IsObject())
	{
		for (auto it = existing.MemberBegin(); it != existing.MemberEnd(); ++it)
		{
			if (IsGroup(it->name.GetString()))
				continue;
			writer.Key(it->name.GetString(), it->name.GetStringLength());
			it->value.Accept(writer);
		}
	}
	WriteGroup(writer, k_groups[0], db.GetStorage<bool>());
	WriteGroup(writer, k_groups[1], db.GetStorage<int>());
	WriteGroup(writer, k_groups[2], db.GetStorage<unsigned>());
	WriteGroup(writer, k_groups[3], db.GetStorage<float>());
	WriteGroup(writer, k_groups[4], db.GetStorage<double>());
	WriteGroup(writer, k_groups[5], db.GetStorage<String>());
	writer.EndObject();

	String text(buffer.GetString(), buffer.GetSize());
	text += "\n";

	// Leave the file alone when nothing changed, so saving doesn't touch timestamps or git.
	if (File::Exists(path) && File::ReadTextFile(path) == text)
		return;

	if (!File::WriteTextFile(path, text))
		GAUNTLET_LOGE("Could not save settings to {}", File::GetPath(path));
}

void Data::Load(DataTarget target)
{
	if (target == DataTarget::GAME && !File::GetShippedProject().empty())
	{
		// A packed game: the settings come from its packs.
		LoadText(target, File::GetShippedProject(), "the packed project settings");
		return;
	}
	if (target == DataTarget::GAME)
	{
		// Projects made before the settings moved into the .project file keep them in
		// settings/game.json: read that, and the next save writes them into the .project file.
		const String legacy = "[project]/settings/game.json";
		if (!File::GetProjectFile().empty() && !HasSettings(GetFilepath(target)) && File::Exists(legacy))
		{
			GAUNTLET_LOGW("Reading the project settings from settings/game.json; save them to move them into {}.", File::GetProjectName() + ".project");
			LoadFrom(target, legacy);
			return;
		}
	}
	LoadFrom(target, GetFilepath(target));
}

bool Data::HasSettings(const String& path)
{
	if (path.empty() || !File::Exists(path))
		return false;
	rapidjson::Document doc;
	doc.Parse(File::ReadTextFile(path).c_str());
	if (doc.HasParseError() || !doc.IsObject())
		return false;
	for (const char* group : k_groups)
		if (doc.HasMember(group))
			return true;
	return false;
}

void Data::LoadFrom(DataTarget target, const String& path)
{
	if (path.empty() || !File::Exists(path))
		return;
	LoadText(target, File::ReadTextFile(path), File::GetPath(path));
}

void Data::LoadText(DataTarget target, const String& text, const String& path)
{
	rapidjson::Document doc;
	doc.Parse(text.c_str());
	if (doc.HasParseError() || !doc.IsObject())
	{
		GAUNTLET_LOGE("Could not read settings from {}, using defaults.", path);
		return;
	}

	auto& db = GetDatabase(target);
	if (doc.HasMember("value0") && doc["value0"].IsObject())
	{
		const auto& root = doc["value0"];
		ReadLegacyGroup(root, "value0", db.GetStorage<bool>());
		ReadLegacyGroup(root, "value1", db.GetStorage<int>());
		ReadLegacyGroup(root, "value2", db.GetStorage<unsigned>());
		ReadLegacyGroup(root, "value3", db.GetStorage<float>());
		ReadLegacyGroup(root, "value4", db.GetStorage<double>());
		ReadLegacyGroup(root, "value5", db.GetStorage<String>());
		return;
	}

	const auto get = [&](int i) -> const rapidjson::Value& {
		static const rapidjson::Value none;
		return doc.HasMember(k_groups[i]) ? doc[k_groups[i]] : none;
	};
	ReadGroup(get(0), db.GetStorage<bool>(), path);
	ReadGroup(get(1), db.GetStorage<int>(), path);
	ReadGroup(get(2), db.GetStorage<unsigned>(), path);
	ReadGroup(get(3), db.GetStorage<float>(), path);
	ReadGroup(get(4), db.GetStorage<double>(), path);
	ReadGroup(get(5), db.GetStorage<String>(), path);
}

const String& Data::GetFilepath(DataTarget target)
{
	static const String no_path = "";
	static const String system_path = "[save]/system.json";
	static const String player_path = "[save]/player.json";
	static const String debug_path = "[save]/debug.json";
#ifdef GAUNTLET_EDITOR_BUILD
	static const String editor_path = "[save]/editor.json";
#endif

	switch (target)
	{
	case DataTarget::GAME: return File::GetProjectFile();
	case DataTarget::SYSTEM: return system_path;
	case DataTarget::PLAYER: return player_path;
	case DataTarget::DEBUG: return debug_path;
#ifdef GAUNTLET_EDITOR_BUILD
	case DataTarget::EDITOR: return editor_path;
#endif
	case DataTarget::NONE:
	default: return no_path;
	}
}

// ---------------------------------------------------------------------------------------------
// Declarations

namespace
{
	HashMap<String, SettingInfo>& Declarations()
	{
		static HashMap<String, SettingInfo> declarations;
		return declarations;
	}

	String DeclarationKey(DataTarget target, DataType type, const String& name)
	{
		String key;
		key.reserve(name.size() + 2);
		key += (char)('0' + (int)target);
		key += (char)('0' + (int)type);
		key += name;
		return key;
	}

	template <typename T>
	bool GetTyped(DataTarget target, const String& name, DataValue& out)
	{
		const auto& storage = Data::GetDatabase(target).GetStorage<T>();
		const auto it = storage.find(name);
		if (it == storage.end())
			return false;
		out = it->second;
		return true;
	}
}

void Data::DeclareValue(const String& name, DataValue defaultValue, DataTarget target, const String& description,
	std::initializer_list<const char*> oldNames)
{
	const DataType type = GetDataType(defaultValue);

	// A renamed setting keeps the value saved under its old name.
	for (const char* oldName : oldNames)
	{
		DataValue value;
		if (!GetValue(target, type, oldName, value))
			continue;
		DataValue current;
		if (!GetValue(target, type, name, current))
		{
			SetValue(target, name, value);
			GAUNTLET_LOGI("Setting '{}' is now called '{}'.", oldName, name);
		}
		Remove(target, type, oldName);
	}

	DataValue current;
	if (!GetValue(target, type, name, current))
		SetValue(target, name, defaultValue);

	SettingInfo& info = Declarations()[DeclarationKey(target, type, name)];
	info.name = name;
	info.target = target;
	info.defaultValue = std::move(defaultValue);
	info.description = description;
}

const SettingInfo* Data::FindSetting(DataTarget target, DataType type, const String& name)
{
	const auto& declarations = Declarations();
	const auto it = declarations.find(DeclarationKey(target, type, name));
	return it == declarations.end() ? nullptr : &it->second;
}

bool Data::TracksUsage(DataTarget target)
{
	return target != DataTarget::NONE && target != DataTarget::PLAYER;
}

bool Data::GetValue(DataTarget target, DataType type, const String& name, DataValue& out)
{
	switch (type)
	{
	case DataType::BOOL: return GetTyped<bool>(target, name, out);
	case DataType::INT: return GetTyped<int>(target, name, out);
	case DataType::UINT: return GetTyped<unsigned>(target, name, out);
	case DataType::FLOAT: return GetTyped<float>(target, name, out);
	case DataType::DOUBLE: return GetTyped<double>(target, name, out);
	case DataType::STRING: return GetTyped<String>(target, name, out);
	default: return false;
	}
}

void Data::SetValue(DataTarget target, const String& name, const DataValue& value)
{
	std::visit([&](const auto& v) { Set<std::decay_t<decltype(v)>>(name, v, target); }, value);
}

void Data::Remove(DataTarget target, DataType type, const String& name)
{
	auto& db = GetDatabase(target);
	switch (type)
	{
	case DataType::BOOL: db.GetStorage<bool>().erase(name); break;
	case DataType::INT: db.GetStorage<int>().erase(name); break;
	case DataType::UINT: db.GetStorage<unsigned>().erase(name); break;
	case DataType::FLOAT: db.GetStorage<float>().erase(name); break;
	case DataType::DOUBLE: db.GetStorage<double>().erase(name); break;
	case DataType::STRING: db.GetStorage<String>().erase(name); break;
	default: break;
	}
}
