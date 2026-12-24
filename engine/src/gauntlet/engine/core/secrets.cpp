#include "gauntlet/engine/core/secrets.hpp"
#include "gauntlet/engine/core/file.hpp"
#include "gauntlet/engine/core/json.hpp"
#include "gauntlet/engine/core/macros.hpp"
#include "gauntlet/engine/containers/hash_map.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>

#if defined(GAUNTLET_PLATFORM_PC)
#include <windows.h>
#include <dpapi.h>
#pragma comment(lib, "Crypt32.lib")
#undef CreateDirectory
#elif defined(GAUNTLET_PLATFORM_LINUX)
#include <sys/stat.h>
#endif

namespace fs = std::filesystem;

namespace
{
	std::mutex s_mutex;
	String s_projectId;
	bool s_storeLoaded = false;
	HashMap<String, String> s_store;	// the per-user store, read once
	bool s_hasShipped = false;
	HashMap<String, String> s_shipped;	// a packaged game's secrets

	// The store on disk starts with this; then hex. On Windows the bytes are DPAPI-protected JSON.
	constexpr const char* STORE_DPAPI = "gauntlet-secrets-dpapi:";
	constexpr const char* STORE_PLAIN = "gauntlet-secrets:";

	String Hex(const String& bytes)
	{
		static const char* DIGITS = "0123456789abcdef";
		String out;
		out.reserve(bytes.size() * 2);
		for (unsigned char c : bytes)
		{
			out += DIGITS[c >> 4];
			out += DIGITS[c & 15];
		}
		return out;
	}

	bool Unhex(const String& hex, String& out)
	{
		if (hex.size() % 2)
			return false;
		out.clear();
		out.reserve(hex.size() / 2);
		for (size_t i = 0; i < hex.size(); i += 2)
		{
			int v = 0;
			for (int j = 0; j < 2; j++)
			{
				const char c = hex[i + j];
				v <<= 4;
				if (c >= '0' && c <= '9') v |= c - '0';
				else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10;
				else return false;
			}
			out += static_cast<char>(v);
		}
		return true;
	}

	bool Protect(const String& plain, String& out)
	{
#if defined(GAUNTLET_PLATFORM_PC)
		DATA_BLOB in{ static_cast<DWORD>(plain.size()), reinterpret_cast<BYTE*>(const_cast<char*>(plain.data())) };
		DATA_BLOB result{};
		if (!CryptProtectData(&in, L"Gauntlet secrets", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &result))
			return false;
		out = String(STORE_DPAPI) + Hex(String(reinterpret_cast<char*>(result.pbData), result.cbData));
		SecureZeroMemory(result.pbData, result.cbData);
		LocalFree(result.pbData);
		return true;
#else
		out = String(STORE_PLAIN) + Hex(plain);
		return true;
#endif
	}

	bool Unprotect(const String& text, String& plain)
	{
		String bytes;
		const String dpapi = STORE_DPAPI, open = STORE_PLAIN;
		if (text.compare(0, open.size(), open) == 0)
			return Unhex(text.substr(open.size()), plain);
		if (text.compare(0, dpapi.size(), dpapi) != 0 || !Unhex(text.substr(dpapi.size()), bytes))
			return false;
#if defined(GAUNTLET_PLATFORM_PC)
		DATA_BLOB in{ static_cast<DWORD>(bytes.size()), reinterpret_cast<BYTE*>(bytes.data()) };
		DATA_BLOB result{};
		if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &result))
			return false;
		plain.assign(reinterpret_cast<char*>(result.pbData), result.cbData);
		SecureZeroMemory(result.pbData, result.cbData);
		LocalFree(result.pbData);
		return true;
#else
		return false;	// made on Windows: only that account can read it
#endif
	}

	void ParseValues(const String& json, HashMap<String, String>& out)
	{
		out.clear();
		const JsonDocument doc = JsonDocument::Parse(json);
		const JsonValue root = doc.Root();
		if (!root.IsObject())
			return;
		root.ForEachMember([&](std::string_view name, JsonValue value)
		{
			if (value.IsString())
				out[String(name)] = value.GetString();
		});
	}

	void LoadStore()
	{
		if (s_storeLoaded)
			return;
		s_storeLoaded = true;
		s_store.clear();
		const String path = Secrets::StorePath();
		if (path.empty())
			return;
		std::ifstream in(fs::u8path(path), std::ios::binary);
		if (!in)
			return;
		std::stringstream buffer;
		buffer << in.rdbuf();
		String plain;
		if (!Unprotect(buffer.str(), plain))
		{
			GAUNTLET_LOGE("The secrets in {} can't be read (made by another user account?)", path);
			return;
		}
		ParseValues(plain, s_store);
	}

	bool SaveStore()
	{
		const String path = Secrets::StorePath();
		if (path.empty())
			return false;
		List<std::pair<String, String>> values(s_store.begin(), s_store.end());
		String protectedText;
		if (!Protect(Secrets::ToJson(values), protectedText))
			return false;
		std::error_code ec;
		fs::create_directories(fs::u8path(path).parent_path(), ec);
		const fs::path temp = fs::u8path(path + ".tmp");
		{
			std::ofstream out(temp, std::ios::binary | std::ios::trunc);
			if (!out || !(out << protectedText))
				return false;
		}
#if defined(GAUNTLET_PLATFORM_LINUX)
		chmod(temp.string().c_str(), S_IRUSR | S_IWUSR);
#endif
		fs::rename(temp, fs::u8path(path), ec);
		return !ec;
	}

	String Trim(const String& text)
	{
		size_t a = 0, b = text.size();
		while (a < b && std::isspace(static_cast<unsigned char>(text[a]))) a++;
		while (b > a && std::isspace(static_cast<unsigned char>(text[b - 1]))) b--;
		return text.substr(a, b - a);
	}
}

void Secrets::SetProject(const String& projectFile)
{
	String id;
	const JsonDocument doc = JsonDocument::ParseFile(projectFile);
	const JsonValue value = doc.Root()["string"]["Project Id"];
	if (value.IsString())
		id = value.GetString();
	SetProjectId(id);
}

const String& Secrets::GetProjectId()
{
	return s_projectId;
}

void Secrets::SetProjectId(const String& id)
{
	std::lock_guard<std::mutex> lock(s_mutex);
	s_projectId = id;
	s_storeLoaded = false;
}

void Secrets::Reload()
{
	std::lock_guard<std::mutex> lock(s_mutex);
	s_storeLoaded = false;
}

String Secrets::EnvironmentName(const String& name)
{
	String env = "GAUNTLET_SECRET_";
	for (char c : name)
		env += std::isalnum(static_cast<unsigned char>(c)) ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : '_';
	return env;
}

String Secrets::StorePath()
{
	// Only the id's own characters: it names a file.
	String id;
	for (char c : s_projectId)
		if (std::isalnum(static_cast<unsigned char>(c)) || c == '-')
			id += c;
	if (id.empty())
		return String();
	return File::GetUserDataDir("Gauntlet Editor") + "/secrets/" + id + ".json";
}

List<String> Secrets::ParseNames(const String& setting)
{
	List<String> names;
	String current;
	for (char c : setting + ";")
	{
		if (c == ';' || c == ',' || c == '\n')
		{
			const String name = Trim(current);
			if (!name.empty() && std::find(names.begin(), names.end(), name) == names.end())
				names.push_back(name);
			current.clear();
		}
		else
		{
			current += c;
		}
	}
	return names;
}

static bool FromEnvironment(const String& name, String& value)
{
#if defined(GAUNTLET_PLATFORM_PC)
	char* raw = nullptr;
	size_t len = 0;
	if (_dupenv_s(&raw, &len, Secrets::EnvironmentName(name).c_str()) != 0 || raw == nullptr)
		return false;
	value = raw;
	free(raw);
#else
	const char* raw = std::getenv(Secrets::EnvironmentName(name).c_str());
	if (raw == nullptr)
		return false;
	value = raw;
#endif
	return !value.empty();
}

bool Secrets::Get(const String& name, String& value)
{
	std::lock_guard<std::mutex> lock(s_mutex);
	if (s_hasShipped)
	{
		const auto it = s_shipped.find(name);
		if (it == s_shipped.end())
			return false;
		value = it->second;
		return true;
	}
	if (FromEnvironment(name, value))
		return true;
	LoadStore();
	const auto it = s_store.find(name);
	if (it == s_store.end() || it->second.empty())
		return false;
	value = it->second;
	return true;
}

String Secrets::Source(const String& name)
{
	std::lock_guard<std::mutex> lock(s_mutex);
	if (s_hasShipped)
		return s_shipped.count(name) ? "package" : "";
	String value;
	if (FromEnvironment(name, value))
		return "environment";
	LoadStore();
	const auto it = s_store.find(name);
	return it != s_store.end() && !it->second.empty() ? "this user" : "";
}

bool Secrets::Set(const String& name, const String& value)
{
	std::lock_guard<std::mutex> lock(s_mutex);
	LoadStore();
	s_store[name] = value;
	return SaveStore();
}

bool Secrets::Remove(const String& name)
{
	std::lock_guard<std::mutex> lock(s_mutex);
	LoadStore();
	if (!s_store.erase(name))
		return true;
	return SaveStore();
}

void Secrets::SetShipped(const String& json)
{
	std::lock_guard<std::mutex> lock(s_mutex);
	ParseValues(json, s_shipped);
	s_hasShipped = true;
}

bool Secrets::HasShipped()
{
	return s_hasShipped;
}

String Secrets::ToJson(const List<std::pair<String, String>>& values)
{
	JsonWriter writer;
	JsonMutValue root = writer.Root();
	for (const auto& [name, value] : values)
		root.Set(name, value);
	return writer.Write(false);
}
