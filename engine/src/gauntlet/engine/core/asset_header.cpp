#include "gauntlet/engine/core/asset_header.hpp"
#include "gauntlet/engine/core/json.hpp"
#include "gauntlet/engine/core/file.hpp"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

// AssetHeader ----------------------------------------------------------------

void AssetHeader::Write(JsonMutValue& object) const
{
	object.Set("format", i64(format));
	object.Set("uuid", id.ToString());
	object.Set("type", type);
	object.Set("version", i64(version));
	if (HasSource())
	{
		JsonMutValue source = object.AddObject("source");
		source.Set("path", sourcePath);
		if (!sourceKey.empty())
			source.Set("key", sourceKey);
	}
	if (!import.empty())
	{
		JsonMutValue settings = object.AddObject("import");
		for (const auto& [key, value] : import)
			settings.Set(key, value);
	}
	if (!cook.empty())
	{
		JsonMutValue settings = object.AddObject("cook");
		for (const auto& [key, value] : cook)
			settings.Set(key, value);
	}
}

static String GetSetting(const List<std::pair<String, String>>& list, const String& key, const String& fallback)
{
	for (const auto& [k, v] : list)
		if (k == key)
			return v;
	return fallback;
}

static void SetSetting(List<std::pair<String, String>>& list, const String& key, const String& value)
{
	for (auto it = list.begin(); it != list.end(); ++it)
	{
		if (it->first != key)
			continue;
		if (value.empty())
			list.erase(it);
		else
			it->second = value;
		return;
	}
	if (!value.empty())
		list.emplace_back(key, value);
}

String AssetHeader::GetCook(const String& key, const String& fallback) const
{
	return GetSetting(cook, key, fallback);
}

void AssetHeader::SetCook(const String& key, const String& value)
{
	SetSetting(cook, key, value);
}

String AssetHeader::GetImport(const String& key, const String& fallback) const
{
	for (const auto& [k, v] : import)
		if (k == key)
			return v;
	return fallback;
}

void AssetHeader::SetImport(const String& key, const String& value)
{
	for (auto it = import.begin(); it != import.end(); ++it)
	{
		if (it->first != key)
			continue;
		if (value.empty())
			import.erase(it);
		else
			it->second = value;
		return;
	}
	if (!value.empty())
		import.emplace_back(key, value);
}

bool AssetHeader::Read(const JsonValue& object, AssetHeader& out)
{
	out = AssetHeader();
	if (!object.IsObject())
		return false;
	out.format = static_cast<i32>(object["format"].GetInt(CURRENT_FORMAT));
	AssetId::Parse(object["uuid"].GetStringView(), out.id);
	out.type = object["type"].GetString();
	out.version = static_cast<i32>(object["version"].GetInt(1));
	const JsonValue source = object["source"];
	if (source.IsObject())
	{
		out.sourcePath = source["path"].GetString();
		out.sourceKey = source["key"].GetString();
	}
	object["import"].ForEachMember([&](std::string_view key, JsonValue value)
		{
			out.import.emplace_back(String(key), value.IsString() ? value.GetString() : value.Write());
		});
	object["cook"].ForEachMember([&](std::string_view key, JsonValue value)
		{
			out.cook.emplace_back(String(key), value.IsString() ? value.GetString() : value.Write());
		});
	return out.id.IsValid();
}

String AssetHeader::ToJson(bool pretty) const
{
	JsonWriter writer;
	JsonMutValue root = writer.Root();
	Write(root);
	return writer.Write(pretty);
}

// Scanning JSON text ---------------------------------------------------------

namespace
{
	SizeType SkipSpace(std::string_view text, SizeType i)
	{
		while (i < text.size())
		{
			const char c = text[i];
			if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
				i++;
			else if (c == '/' && i + 1 < text.size() && text[i + 1] == '/')
			{
				while (i < text.size() && text[i] != '\n')
					i++;
			}
			else
				break;
		}
		return i;
	}

	// The end (one past) of the JSON value starting at [i], or npos.
	SizeType ValueEnd(std::string_view text, SizeType i)
	{
		if (i >= text.size())
			return String::npos;
		const char first = text[i];
		if (first == '"')
		{
			for (SizeType j = i + 1; j < text.size(); j++)
			{
				if (text[j] == '\\')
					j++;
				else if (text[j] == '"')
					return j + 1;
			}
			return String::npos;
		}
		if (first == '{' || first == '[')
		{
			int depth = 0;
			bool inString = false;
			for (SizeType j = i; j < text.size(); j++)
			{
				const char c = text[j];
				if (inString)
				{
					if (c == '\\')
						j++;
					else if (c == '"')
						inString = false;
				}
				else if (c == '"')
					inString = true;
				else if (c == '{' || c == '[')
					depth++;
				else if (c == '}' || c == ']')
				{
					if (--depth == 0)
						return j + 1;
				}
			}
			return String::npos;
		}
		// Number, true, false or null.
		SizeType j = i;
		while (j < text.size() && text[j] != ',' && text[j] != '}' && text[j] != ']' && text[j] != ' ' && text[j] != '\r' && text[j] != '\n' && text[j] != '\t')
			j++;
		return j;
	}

	struct MetaSpan
	{
		SizeType open = String::npos;		// the root object's '{'
		SizeType memberStart = String::npos;	// where "meta" starts, or where the first member is
		SizeType valueStart = String::npos;
		SizeType valueEnd = String::npos;
		bool found = false;
		bool emptyObject = false;
	};

	bool FindMeta(std::string_view text, MetaSpan& span)
	{
		SizeType i = 0;
		if (text.size() >= 3 && (u8)text[0] == 0xEF && (u8)text[1] == 0xBB && (u8)text[2] == 0xBF)
			i = 3;
		i = SkipSpace(text, i);
		if (i >= text.size() || text[i] != '{')
			return false;
		span.open = i;
		i = SkipSpace(text, i + 1);
		span.memberStart = i;
		if (i < text.size() && text[i] == '}')
		{
			span.emptyObject = true;
			return true;
		}
		static constexpr std::string_view key = "\"meta\"";
		if (text.substr(i, key.size()) != key)
			return true;
		SizeType j = SkipSpace(text, i + key.size());
		if (j >= text.size() || text[j] != ':')
			return true;
		j = SkipSpace(text, j + 1);
		const SizeType end = ValueEnd(text, j);
		if (end == String::npos)
			return false;
		span.valueStart = j;
		span.valueEnd = end;
		span.found = true;
		return true;
	}

	// The header as a member of a root object, indented like the engine's other JSON files.
	String HeaderMember(const AssetHeader& header, const String& newline)
	{
		const String json = header.ToJson(true);
		String out = "\"meta\": ";
		for (SizeType i = 0; i < json.size(); i++)
		{
			if (json[i] == '\n')
				out += newline + "    ";
			else
				out += json[i];
		}
		return out;
	}

	String ReadAll(const String& path)
	{
		InputFile streamFile = File::Open(path);
		std::istream& stream = streamFile.Stream();
		if (!stream)
			return String();
		std::stringstream buffer;
		buffer << stream.rdbuf();
		return buffer.str();
	}
}

// AssetFile ------------------------------------------------------------------

bool AssetFile::WriteBinaryHeader(std::ostream& stream, const AssetHeader& header)
{
	const String json = header.ToJson(false);
	const u32 length = static_cast<u32>(json.size());
	const u8 lengthBytes[4] = { u8(length), u8(length >> 8), u8(length >> 16), u8(length >> 24) };
	stream.write(BINARY_MAGIC, 4);
	stream.write(reinterpret_cast<const char*>(lengthBytes), 4);
	stream.write(json.data(), static_cast<std::streamsize>(json.size()));
	return bool(stream);
}

bool AssetFile::ReadBinaryHeader(std::istream& stream, AssetHeader* out)
{
	const std::streampos start = stream.tellg();
	char magic[4] = {};
	u8 lengthBytes[4] = {};
	if (!stream.read(magic, 4) || std::memcmp(magic, BINARY_MAGIC, 4) != 0
		|| !stream.read(reinterpret_cast<char*>(lengthBytes), 4))
	{
		stream.clear();
		stream.seekg(start);
		return false;
	}
	const u32 length = u32(lengthBytes[0]) | (u32(lengthBytes[1]) << 8) | (u32(lengthBytes[2]) << 16) | (u32(lengthBytes[3]) << 24);
	if (length > 1024 * 1024)
	{
		stream.clear();
		stream.seekg(start);
		return false;
	}
	String json(length, '\0');
	if (!stream.read(json.data(), length))
	{
		stream.clear();
		stream.seekg(start);
		return false;
	}
	if (out)
	{
		const JsonDocument doc = JsonDocument::Parse(json);
		AssetHeader::Read(doc.Root(), *out);
	}
	return true;
}

String AssetFile::CommentHeaderLine(const AssetHeader& header, const char* newline)
{
	return String(COMMENT_PREFIX) + header.ToJson(false) + newline;
}

bool AssetFile::ReadCommentHeader(std::string_view text, AssetHeader& out, SizeType* payloadStart)
{
	SizeType i = 0;
	if (text.size() >= 3 && (u8)text[0] == 0xEF && (u8)text[1] == 0xBB && (u8)text[2] == 0xBF)
		i = 3;
	const std::string_view prefix = COMMENT_PREFIX;
	if (text.substr(i, prefix.size()) != prefix)
	{
		if (payloadStart)
			*payloadStart = 0;
		return false;
	}
	SizeType end = text.find('\n', i);
	if (end == String::npos)
		end = text.size();
	const JsonDocument doc = JsonDocument::Parse(text.substr(i + prefix.size(), end - i - prefix.size()));
	if (payloadStart)
		*payloadStart = end < text.size() ? end + 1 : end;
	return AssetHeader::Read(doc.Root(), out);
}

bool AssetFile::ReadJsonHeader(std::string_view text, AssetHeader& out)
{
	// Only the "meta" object is parsed, so reading the header of a large scene is cheap.
	MetaSpan span;
	if (!FindMeta(text, span) || !span.found)
		return false;
	const JsonDocument doc = JsonDocument::Parse(text.substr(span.valueStart, span.valueEnd - span.valueStart));
	return AssetHeader::Read(doc.Root(), out);
}

bool AssetFile::ReadHeader(const String& path, AssetHeaderKind kind, AssetHeader& out)
{
	out = AssetHeader();
	switch (kind)
	{
	case AssetHeaderKind::JSON:
	{
		const String text = ReadAll(path);
		if (ReadJsonHeader(text, out))
			return true;
		// A file of a type that was binary before it was JSON, not converted yet: it keeps its id.
		if (text.size() >= 4 && std::memcmp(text.data(), BINARY_MAGIC, 4) == 0)
		{
			std::istringstream stream(text);
			return ReadBinaryHeader(stream, &out) && out.IsValid();
		}
		return false;
	}

	case AssetHeaderKind::BINARY:
	{
		InputFile streamFile = File::Open(path);
		std::istream& stream = streamFile.Stream();
		return stream && ReadBinaryHeader(stream, &out) && out.IsValid();
	}

	case AssetHeaderKind::COMMENT:
	{
		InputFile streamFile = File::Open(path);
		std::istream& stream = streamFile.Stream();
		String line;
		if (!stream || !std::getline(stream, line))
			return false;
		return ReadCommentHeader(line, out);
	}

	default:
		return false;
	}
}

bool AssetFile::InsertJsonMember(String& text, const String& name, const String& valueJson)
{
	MetaSpan span;
	if (!FindMeta(text, span))
		return false;
	const String newline = text.find("\r\n") != String::npos ? "\r\n" : "\n";

	// The value pretty-printed, each line indented one level more than the root's members.
	const JsonDocument doc = JsonDocument::Parse(valueJson);
	const String pretty = doc ? doc.Root().Write(true) : valueJson;
	String member = "\"" + name + "\": ";
	for (char c : pretty)
	{
		if (c == '\n')
			member += newline + "    ";
		else if (c != '\r')
			member += c;
	}

	if (span.emptyObject)
		text.replace(span.open, span.memberStart - span.open, "{" + newline + "    " + member + newline);
	else if (span.found)
		text.insert(span.valueEnd, "," + newline + "    " + member);
	else
		text.insert(span.memberStart, member + "," + newline + "    ");
	return true;
}

bool AssetFile::SpliceJsonHeader(String& text, const AssetHeader& header)
{
	MetaSpan span;
	if (!FindMeta(text, span))
		return false;
	const String newline = text.find("\r\n") != String::npos ? "\r\n" : "\n";
	const String member = HeaderMember(header, newline);
	if (span.found)
		text.replace(span.memberStart, span.valueEnd - span.memberStart, member);
	else if (span.emptyObject)
		text.replace(span.open, span.memberStart - span.open, "{" + newline + "    " + member + newline);
	else
	{
		// Keep the first member's indentation for the line after the header.
		const SizeType lineStart = text.rfind('\n', span.memberStart);
		const String indent = lineStart == String::npos || lineStart < span.open
			? String("    ") : text.substr(lineStart + 1, span.memberStart - lineStart - 1);
		text.insert(span.memberStart, member + "," + newline + indent);
	}
	return true;
}

bool AssetFile::RewriteHeader(const String& path, AssetHeaderKind kind, const AssetHeader& header)
{
	switch (kind)
	{
	case AssetHeaderKind::JSON:
	{
		String text = ReadAll(path);
		// Types with a text and a binary form (.animation, .skeleton): this file is binary.
		if (text.compare(0, 4, "GRES") == 0)
			return RewriteHeader(path, AssetHeaderKind::BINARY, header);
		if (text.empty() || !SpliceJsonHeader(text, header))
			return false;
		return WriteFileAtomic(path, text);
	}

	case AssetHeaderKind::BINARY:
	{
		InputFile inFile = File::Open(path);
		std::istream& in = inFile.Stream();
		if (!in)
			return false;
		ReadBinaryHeader(in, nullptr);	// skips an existing header, rewinds otherwise
		std::stringstream payload;
		payload << in.rdbuf();
		inFile = InputFile();	// closed before the file is replaced
		std::ostringstream out(std::ios::binary);
		WriteBinaryHeader(out, header);
		out << payload.str();
		return WriteFileAtomic(path, out.str());
	}

	case AssetHeaderKind::COMMENT:
	{
		const String text = ReadAll(path);
		AssetHeader old;
		SizeType payloadStart = 0;
		ReadCommentHeader(text, old, &payloadStart);
		// Keep the file's own line endings.
		const char* newline = text.find("\r\n") != String::npos ? "\r\n" : "\n";
		return WriteFileAtomic(path, CommentHeaderLine(header, newline) + text.substr(payloadStart));
	}

	default:
		return false;
	}
}
