#pragma once

#include "gauntlet/engine/core/asset_id.hpp"
#include "gauntlet/engine/containers/string.hpp"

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
	COMMENT,	// our text formats: a first line "// meta: {...}"
	SIDECAR,	// someone else's format (.fbx, .png, .ogg, .wren): "<file>.meta" next to it
};

// The metadata every asset carries. Plain JSON of strings and numbers, so tools (and the devl port)
// read it without cereal:
//   "meta": { "format": 2, "uuid": "…", "type": "Mesh", "version": 1,
//             "source": { "uuid": "…", "path": "[assets]/x.fbx", "key": "mesh/Body" },
//             "import": "[assets]/x.fbx.meta" }
struct AssetHeader
{
	static constexpr i32 CURRENT_FORMAT = 2;

	i32 format = CURRENT_FORMAT;
	AssetId id;
	String type;			// the resource type's name ("Mesh", "Material", "Model")
	i32 version = 1;		// the type's own payload version

	// The file this asset was made from, for imported outputs: its id decides, the path is a hint.
	AssetId sourceId;
	String sourcePath;
	String sourceKey;		// the importer's stable name for this output ("mesh/Body")

	// Where the import settings live: the source's sidecar.
	String import;

	bool IsValid() const { return id.IsValid(); }
	bool HasSource() const { return sourceId.IsValid() || !sourcePath.empty(); }

	void Write(JsonMutValue& object) const;
	static bool Read(const JsonValue& object, AssetHeader& out);

	// The header object alone as JSON text.
	String ToJson(bool pretty) const;
};

namespace AssetFile
{
	constexpr char BINARY_MAGIC[4] = { 'G', 'R', 'E', 'S' };
	constexpr const char* COMMENT_PREFIX = "// meta: ";
	constexpr const char* SIDECAR_EXT = ".meta";

	inline String SidecarPath(const String& path) { return path + SIDECAR_EXT; }
	inline bool IsSidecar(std::string_view path) { return path.size() > 5 && path.substr(path.size() - 5) == SIDECAR_EXT; }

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

	// Reads the header of [path] as stored for its [kind] (for SIDECAR, from "<path>.meta").
	// False when the file has none (or can't be read).
	bool ReadHeader(const String& path, AssetHeaderKind kind, AssetHeader& out);

	// Replaces only the header of [path], keeping the rest byte for byte (for JSON, by splicing
	// the "meta" member's text; for SIDECAR, the sidecar's "meta"). Adds one if there was none.
	bool RewriteHeader(const String& path, AssetHeaderKind kind, const AssetHeader& header);

	// Splices [header] into a JSON document's text as its first member, replacing any "meta"
	// member already first. Returns false if [text] doesn't start with an object.
	bool SpliceJsonHeader(String& text, const AssetHeader& header);

	// A hash of a file's bytes ("fnv1a64:<hex>"), stored in sidecars to notice a changed source
	// or recognise a source that was moved without its sidecar. "" if it can't be read.
	String ContentHash(const String& path);
}
