#pragma once

#include "gauntlet/engine/core/asset_id.hpp"
#include "gauntlet/engine/containers/string.hpp"
#include "gauntlet/engine/containers/list.hpp"

#include <utility>

#include <iosfwd>
#include <string_view>

class JsonValue;
class JsonMutValue;

// Where an asset type keeps its header (see RESOURCE_SYSTEM.md, section 2).
enum class AssetHeaderKind : u8
{
	NONE,		// not an asset (license texts, editor files)
	JSON,		// our JSON formats: a top-level "meta" member, written first
	BINARY,		// our binary formats: "GRES", u32 length, the header JSON, then the payload
	COMMENT,	// a first line "// meta: {...}": what shaders had before they were found by name
	EXTERNAL,	// someone else's format (.fbx, .png, .ogg) or a plain text file (.wren): no header,
				// found by its path. Never a second file next to it.
	NAMED,		// our plain text formats (.shader, .glsl): no header, found by their file name, which
				// is unique in the project; the id is derived from it, so moving keeps it.
};

// The metadata every asset carries. Plain JSON of strings and numbers, so tools (and the devl port)
// read it without cereal:
//   "meta": { "format": 2, "uuid": "…", "type": "Mesh", "version": 1,
//             "source": { "path": "[assets]/x.fbx", "key": "mesh/Body" } }
struct AssetHeader
{
	static constexpr i32 CURRENT_FORMAT = 2;

	i32 format = CURRENT_FORMAT;
	AssetId id;
	String type;			// the resource type's name ("Mesh", "Material", "Model")
	i32 version = 1;		// the type's own payload version

	// The file this asset was made from, for imported outputs. Sources are someone else's format
	// and carry no header, so they are named by path.
	String sourcePath;
	String sourceKey;		// the importer's stable name for this output ("mesh/Body")

	// How the importer made this output, kept for reimports: "import": { "format": "binary" }.
	// Ordered as written. Values are strings.
	List<std::pair<String, String>> import;
	String GetImport(const String& key, const String& fallback = String()) const;
	void SetImport(const String& key, const String& value);	// "" removes it

	// How the packager cooks it for shipping, also kept for reimports: "cook": { "format": "bc7" }.
	// Empty values mean the project's default.
	List<std::pair<String, String>> cook;
	String GetCook(const String& key, const String& fallback = String()) const;
	void SetCook(const String& key, const String& value);	// "" removes it

	bool IsValid() const { return id.IsValid(); }
	bool HasSource() const { return !sourcePath.empty(); }

	void Write(JsonMutValue& object) const;
	static bool Read(const JsonValue& object, AssetHeader& out);

	// The header object alone as JSON text.
	String ToJson(bool pretty) const;
};

namespace AssetFile
{
	constexpr char BINARY_MAGIC[4] = { 'G', 'R', 'E', 'S' };
	constexpr const char* COMMENT_PREFIX = "// meta: ";

	// Binary formats. Writing puts the header first; reading leaves the stream at the payload.
	// A file without the magic is a file from before headers: Read returns false and rewinds,
	// so the payload is read from the start as before.
	bool WriteBinaryHeader(std::ostream& stream, const AssetHeader& header);
	bool ReadBinaryHeader(std::istream& stream, AssetHeader* out);

	// Text formats with line comments.
	String CommentHeaderLine(const AssetHeader& header, const char* newline = "\n");	// "// meta: {...}\n"
	bool ReadCommentHeader(std::string_view text, AssetHeader& out, SizeType* payloadStart = nullptr);

	// JSON formats: the "meta" member of the document's root object.
	bool ReadJsonHeader(std::string_view text, AssetHeader& out);

	// Reads the header of [path] as stored for its [kind].
	// False when the file has none (or can't be read, or is EXTERNAL).
	bool ReadHeader(const String& path, AssetHeaderKind kind, AssetHeader& out);

	// Replaces only the header of [path], keeping the rest byte for byte (for JSON, by splicing
	// the "meta" member's text). Adds one if there was none. False for EXTERNAL.
	bool RewriteHeader(const String& path, AssetHeaderKind kind, const AssetHeader& header);

	// Splices [header] into a JSON document's text as its first member, replacing any "meta"
	// member already first. Returns false if [text] doesn't start with an object.
	bool SpliceJsonHeader(String& text, const AssetHeader& header);

	// Inserts the member [name]: [valueJson] into a JSON document's root object, right after its
	// "meta" member (or first), indented like the rest. For sections written apart from cereal,
	// such as a container's "resources". Returns false if [text] doesn't start with an object.
	bool InsertJsonMember(String& text, const String& name, const String& valueJson);
}
