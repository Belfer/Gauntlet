#pragma once

#include "gauntlet/engine/core/byte_types.hpp"
#include "gauntlet/engine/containers/string.hpp"

#include <functional>
#include <memory>
#include <string_view>

// A small reader and writer over yyjson for plain JSON: asset headers, the asset
// registry's cache and the package registry. Deliberately independent of cereal, so the files it
// writes keep their shape when the devl port drops cereal.

struct yyjson_doc;
struct yyjson_val;
struct yyjson_mut_doc;
struct yyjson_mut_val;

// A value in a parsed document; it is only valid while its JsonDocument lives. Looking up a
// member or element that isn't there gives an empty value, so lookups chain safely:
// doc.Root()["meta"]["uuid"].GetString().
class JsonValue
{
public:
	JsonValue() = default;
	explicit JsonValue(yyjson_val* val) : m_val(val) {}

	bool Exists() const { return m_val != nullptr; }
	explicit operator bool() const { return Exists(); }

	bool IsNull() const;
	bool IsObject() const;
	bool IsArray() const;
	bool IsString() const;
	bool IsNumber() const;
	bool IsBool() const;

	JsonValue operator[](std::string_view key) const;	// object member
	JsonValue At(SizeType index) const;					// array element
	SizeType Size() const;								// members of an object, elements of an array

	std::string_view GetStringView() const;
	String GetString(const String& fallback = String()) const;
	f64 GetNumber(f64 fallback = 0.0) const;
	i64 GetInt(i64 fallback = 0) const;
	u64 GetUint(u64 fallback = 0) const;
	bool GetBool(bool fallback = false) const;

	void ForEachMember(const std::function<void(std::string_view key, JsonValue value)>& fn) const;
	void ForEachElement(const std::function<void(JsonValue value)>& fn) const;

	// This value as JSON text.
	String Write(bool pretty = false) const;

	yyjson_val* Raw() const { return m_val; }

private:
	yyjson_val* m_val = nullptr;
};

class JsonDocument
{
public:
	JsonDocument() = default;

	// Parses [text]; an invalid document on failure, with the reason in [error] if given.
	// Comments and trailing commas are allowed, as people edit these files by hand.
	static JsonDocument Parse(std::string_view text, String* error = nullptr);
	static JsonDocument ParseFile(const String& path, String* error = nullptr);

	bool IsValid() const { return m_doc != nullptr; }
	explicit operator bool() const { return IsValid(); }

	JsonValue Root() const;

private:
	struct Deleter { void operator()(yyjson_doc* doc) const; };
	std::shared_ptr<yyjson_doc> m_doc;
};

class JsonWriter;

// For formats written by hand (compact keyframe arrays and the like): a number in its shortest
// form that reads back the same, and a quoted, escaped string.
namespace Json
{
	void AppendNumber(String& out, f32 value);
	void AppendString(String& out, std::string_view value);
}

// A value being built in a JsonWriter. Setters return the object so calls chain.
class JsonMutValue
{
public:
	JsonMutValue() = default;
	JsonMutValue(yyjson_mut_doc* doc, yyjson_mut_val* val) : m_doc(doc), m_val(val) {}

	bool Exists() const { return m_val != nullptr; }

	// Object members, in the order they are set.
	JsonMutValue& Set(std::string_view key, std::string_view value);
	JsonMutValue& Set(std::string_view key, const char* value) { return Set(key, std::string_view(value)); }
	JsonMutValue& Set(std::string_view key, const String& value) { return Set(key, std::string_view(value)); }
	JsonMutValue& Set(std::string_view key, f64 value);
	JsonMutValue& Set(std::string_view key, i64 value);
	JsonMutValue& Set(std::string_view key, i32 value) { return Set(key, i64(value)); }
	JsonMutValue& Set(std::string_view key, u64 value);
	JsonMutValue& Set(std::string_view key, bool value);
	JsonMutValue& SetNull(std::string_view key);
	// Copies a parsed value (and everything under it) in as a member.
	JsonMutValue& SetCopy(std::string_view key, JsonValue value);
	JsonMutValue AddObject(std::string_view key);
	JsonMutValue AddArray(std::string_view key);

	// Array elements.
	JsonMutValue& Push(std::string_view value);
	JsonMutValue& Push(const String& value) { return Push(std::string_view(value)); }
	JsonMutValue& Push(f64 value);
	JsonMutValue& Push(i64 value);
	JsonMutValue PushObject();
	JsonMutValue PushArray();

	yyjson_mut_val* Raw() const { return m_val; }

private:
	yyjson_mut_doc* m_doc = nullptr;
	yyjson_mut_val* m_val = nullptr;
};

class JsonWriter
{
public:
	JsonWriter();
	~JsonWriter();
	JsonWriter(const JsonWriter&) = delete;
	JsonWriter& operator=(const JsonWriter&) = delete;

	// The root object (made on first use).
	JsonMutValue Root();

	// Pretty prints with four-space indents, like the engine's other JSON files.
	String Write(bool pretty = true) const;
	bool WriteFile(const String& path, bool pretty = true) const;

private:
	yyjson_mut_doc* m_doc = nullptr;
	yyjson_mut_val* m_root = nullptr;
};

// Writes [text] to [path] through a temporary file and a rename, so a crash or a full disk never
// leaves half a file behind. [path] may use wildcards ([assets]/...).
bool WriteFileAtomic(const String& path, std::string_view text);
