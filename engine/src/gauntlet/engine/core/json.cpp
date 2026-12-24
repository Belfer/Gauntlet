#include "gauntlet/engine/core/json.hpp"
#include "gauntlet/engine/core/file.hpp"

#include <yyjson.h>
#include <fmt/format.h>
#include <cmath>

#include <filesystem>
#include <fstream>
#include <sstream>

// JsonValue ------------------------------------------------------------------

bool JsonValue::IsNull() const { return m_val && yyjson_is_null(m_val); }
bool JsonValue::IsObject() const { return m_val && yyjson_is_obj(m_val); }
bool JsonValue::IsArray() const { return m_val && yyjson_is_arr(m_val); }
bool JsonValue::IsString() const { return m_val && yyjson_is_str(m_val); }
bool JsonValue::IsNumber() const { return m_val && yyjson_is_num(m_val); }
bool JsonValue::IsBool() const { return m_val && yyjson_is_bool(m_val); }

JsonValue JsonValue::At(SizeType index) const
{
	if (!IsArray())
		return JsonValue();
	return JsonValue(yyjson_arr_get(m_val, index));
}

JsonValue JsonValue::operator[](std::string_view key) const
{
	if (!IsObject())
		return JsonValue();
	return JsonValue(yyjson_obj_getn(m_val, key.data(), key.size()));
}

SizeType JsonValue::Size() const
{
	if (IsObject())
		return yyjson_obj_size(m_val);
	if (IsArray())
		return yyjson_arr_size(m_val);
	return 0;
}

std::string_view JsonValue::GetStringView() const
{
	if (!IsString())
		return std::string_view();
	return std::string_view(yyjson_get_str(m_val), yyjson_get_len(m_val));
}

String JsonValue::GetString(const String& fallback) const
{
	if (!IsString())
		return fallback;
	return String(GetStringView());
}

f64 JsonValue::GetNumber(f64 fallback) const
{
	return IsNumber() ? yyjson_get_num(m_val) : fallback;
}

i64 JsonValue::GetInt(i64 fallback) const
{
	if (!m_val)
		return fallback;
	if (yyjson_is_int(m_val))
		return yyjson_get_sint(m_val);
	if (yyjson_is_real(m_val))
		return static_cast<i64>(yyjson_get_real(m_val));
	return fallback;
}

u64 JsonValue::GetUint(u64 fallback) const
{
	if (!m_val)
		return fallback;
	if (yyjson_is_uint(m_val))
		return yyjson_get_uint(m_val);
	if (yyjson_is_sint(m_val))
		return static_cast<u64>(yyjson_get_sint(m_val));
	return fallback;
}

bool JsonValue::GetBool(bool fallback) const
{
	return IsBool() ? yyjson_get_bool(m_val) : fallback;
}

void JsonValue::ForEachMember(const std::function<void(std::string_view, JsonValue)>& fn) const
{
	if (!IsObject())
		return;
	yyjson_obj_iter iter = yyjson_obj_iter_with(m_val);
	yyjson_val* key;
	while ((key = yyjson_obj_iter_next(&iter)))
	{
		yyjson_val* value = yyjson_obj_iter_get_val(key);
		fn(std::string_view(yyjson_get_str(key), yyjson_get_len(key)), JsonValue(value));
	}
}

void JsonValue::ForEachElement(const std::function<void(JsonValue)>& fn) const
{
	if (!IsArray())
		return;
	yyjson_arr_iter iter = yyjson_arr_iter_with(m_val);
	yyjson_val* value;
	while ((value = yyjson_arr_iter_next(&iter)))
		fn(JsonValue(value));
}

// JsonDocument ---------------------------------------------------------------

void JsonDocument::Deleter::operator()(yyjson_doc* doc) const
{
	yyjson_doc_free(doc);
}

JsonDocument JsonDocument::Parse(std::string_view text, String* error)
{
	JsonDocument result;
	yyjson_read_err err{};
	const yyjson_read_flag flags = YYJSON_READ_ALLOW_COMMENTS | YYJSON_READ_ALLOW_TRAILING_COMMAS | YYJSON_READ_ALLOW_INF_AND_NAN;
	yyjson_doc* doc = yyjson_read_opts(const_cast<char*>(text.data()), text.size(), flags, nullptr, &err);
	if (!doc)
	{
		if (error)
			*error = String(err.msg ? err.msg : "invalid JSON") + " at byte " + std::to_string(err.pos);
		return result;
	}
	result.m_doc = std::shared_ptr<yyjson_doc>(doc, Deleter());
	return result;
}

JsonDocument JsonDocument::ParseFile(const String& path, String* error)
{
	InputFile streamFile = File::Open(path);
	std::istream& stream = streamFile.Stream();
	if (!stream)
	{
		if (error)
			*error = "can't open " + path;
		return JsonDocument();
	}
	std::stringstream buffer;
	buffer << stream.rdbuf();
	const String text = buffer.str();
	return Parse(text, error);
}

JsonValue JsonDocument::Root() const
{
	return m_doc ? JsonValue(yyjson_doc_get_root(m_doc.get())) : JsonValue();
}

// JsonMutValue ---------------------------------------------------------------

static yyjson_mut_val* Key(yyjson_mut_doc* doc, std::string_view key)
{
	return yyjson_mut_strncpy(doc, key.data(), key.size());
}

JsonMutValue& JsonMutValue::Set(std::string_view key, std::string_view value)
{
	if (m_val)
		yyjson_mut_obj_add(m_val, Key(m_doc, key), yyjson_mut_strncpy(m_doc, value.data(), value.size()));
	return *this;
}

JsonMutValue& JsonMutValue::Set(std::string_view key, f64 value)
{
	if (m_val)
		yyjson_mut_obj_add(m_val, Key(m_doc, key), yyjson_mut_real(m_doc, value));
	return *this;
}

JsonMutValue& JsonMutValue::Set(std::string_view key, i64 value)
{
	if (m_val)
		yyjson_mut_obj_add(m_val, Key(m_doc, key), yyjson_mut_sint(m_doc, value));
	return *this;
}

JsonMutValue& JsonMutValue::Set(std::string_view key, u64 value)
{
	if (m_val)
		yyjson_mut_obj_add(m_val, Key(m_doc, key), yyjson_mut_uint(m_doc, value));
	return *this;
}

JsonMutValue& JsonMutValue::Set(std::string_view key, bool value)
{
	if (m_val)
		yyjson_mut_obj_add(m_val, Key(m_doc, key), yyjson_mut_bool(m_doc, value));
	return *this;
}

JsonMutValue& JsonMutValue::SetNull(std::string_view key)
{
	if (m_val)
		yyjson_mut_obj_add(m_val, Key(m_doc, key), yyjson_mut_null(m_doc));
	return *this;
}

JsonMutValue& JsonMutValue::SetCopy(std::string_view key, JsonValue value)
{
	if (m_val && value.Exists())
		yyjson_mut_obj_add(m_val, Key(m_doc, key), yyjson_val_mut_copy(m_doc, value.Raw()));
	return *this;
}

JsonMutValue JsonMutValue::AddObject(std::string_view key)
{
	if (!m_val)
		return JsonMutValue();
	yyjson_mut_val* obj = yyjson_mut_obj(m_doc);
	yyjson_mut_obj_add(m_val, Key(m_doc, key), obj);
	return JsonMutValue(m_doc, obj);
}

JsonMutValue JsonMutValue::AddArray(std::string_view key)
{
	if (!m_val)
		return JsonMutValue();
	yyjson_mut_val* arr = yyjson_mut_arr(m_doc);
	yyjson_mut_obj_add(m_val, Key(m_doc, key), arr);
	return JsonMutValue(m_doc, arr);
}

JsonMutValue& JsonMutValue::Push(std::string_view value)
{
	if (m_val)
		yyjson_mut_arr_append(m_val, yyjson_mut_strncpy(m_doc, value.data(), value.size()));
	return *this;
}

JsonMutValue& JsonMutValue::Push(f64 value)
{
	if (m_val)
		yyjson_mut_arr_append(m_val, yyjson_mut_real(m_doc, value));
	return *this;
}

JsonMutValue& JsonMutValue::Push(i64 value)
{
	if (m_val)
		yyjson_mut_arr_append(m_val, yyjson_mut_sint(m_doc, value));
	return *this;
}

JsonMutValue JsonMutValue::PushObject()
{
	if (!m_val)
		return JsonMutValue();
	yyjson_mut_val* obj = yyjson_mut_obj(m_doc);
	yyjson_mut_arr_append(m_val, obj);
	return JsonMutValue(m_doc, obj);
}

JsonMutValue JsonMutValue::PushArray()
{
	if (!m_val)
		return JsonMutValue();
	yyjson_mut_val* arr = yyjson_mut_arr(m_doc);
	yyjson_mut_arr_append(m_val, arr);
	return JsonMutValue(m_doc, arr);
}

// JsonWriter -----------------------------------------------------------------

JsonWriter::JsonWriter()
	: m_doc(yyjson_mut_doc_new(nullptr))
{
}

JsonWriter::~JsonWriter()
{
	yyjson_mut_doc_free(m_doc);
}

JsonMutValue JsonWriter::Root()
{
	if (!m_root)
	{
		m_root = yyjson_mut_obj(m_doc);
		yyjson_mut_doc_set_root(m_doc, m_root);
	}
	return JsonMutValue(m_doc, m_root);
}

String JsonValue::Write(bool pretty) const
{
	if (!m_val)
		return String();
	const yyjson_write_flag flags = pretty ? YYJSON_WRITE_PRETTY : YYJSON_WRITE_NOFLAG;
	size_t len = 0;
	char* json = yyjson_val_write(m_val, flags | YYJSON_WRITE_ALLOW_INF_AND_NAN, &len);
	if (!json)
		return String();
	String text(json, len);
	free(json);
	return text;
}

String JsonWriter::Write(bool pretty) const
{
	if (!m_root)
		return "{}";
	const yyjson_write_flag flags = pretty ? YYJSON_WRITE_PRETTY : YYJSON_WRITE_NOFLAG;
	size_t len = 0;
	char* json = yyjson_mut_write(m_doc, flags | YYJSON_WRITE_ALLOW_INF_AND_NAN, &len);
	if (!json)
		return String();
	String text(json, len);
	free(json);
	return text;
}

bool JsonWriter::WriteFile(const String& path, bool pretty) const
{
	String text = Write(pretty);
	text += "\n";
	return WriteFileAtomic(path, text);
}

bool WriteFileAtomic(const String& path, std::string_view text)
{
	namespace fs = std::filesystem;
	const fs::path target = fs::u8path(File::GetPath(path));
	fs::path temp = target;
	temp += ".tmp";
	{
		std::ofstream stream(temp, std::ios::binary | std::ios::trunc);
		if (!stream)
			return false;
		stream.write(text.data(), static_cast<std::streamsize>(text.size()));
		if (!stream)
			return false;
	}
	std::error_code ec;
	fs::rename(temp, target, ec);
	if (ec)
	{
		fs::remove(temp, ec);
		return false;
	}
	return true;
}

void Json::AppendNumber(String& out, f32 value)
{
	if (!std::isfinite(value))
		value = 0.0f;
	if (value == 0.0f)
		value = 0.0f; // no "-0"
	char buffer[32];
	const auto result = fmt::format_to_n(buffer, sizeof(buffer), "{}", value);
	out.append(buffer, result.size < sizeof(buffer) ? result.size : sizeof(buffer));
}

void Json::AppendString(String& out, std::string_view value)
{
	out += '"';
	for (char c : value)
	{
		switch (c)
		{
		case '"': out += "\\\""; break;
		case '\\': out += "\\\\"; break;
		case '\n': out += "\\n"; break;
		case '\r': out += "\\r"; break;
		case '\t': out += "\\t"; break;
		default:
			if ((unsigned char)c < 0x20)
				out += fmt::format("\\u{:04x}", (int)(unsigned char)c);
			else
				out += c;
		}
	}
	out += '"';
}
