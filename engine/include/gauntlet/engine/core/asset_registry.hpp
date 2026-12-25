#pragma once

#include "gauntlet/engine/core/asset_header.hpp"
#include "gauntlet/engine/containers/list.hpp"
#include "gauntlet/engine/containers/string.hpp"

#include <functional>

// What the registry knows about one asset or subresource.
struct AssetRecord
{
	AssetId id;
	String type;					// "Mesh", "Material", "Model", "GameObject", ...
	String path;					// "[assets]/Props/Barrel.gameobject" (the container's, for a subresource)
	AssetHeaderKind kind = AssetHeaderKind::NONE;

	// A subresource lives inside [parent]'s file under [name].
	AssetId parent;
	String name;

	// Imported outputs: the file they were made from.
	String sourcePath;
	String sourceKey;

	// Found by name (AssetHeaderKind::NAMED) but still carrying the header it had before: the id in
	// it, which references written then still use. Find answers to it until the project is migrated.
	AssetId formerId;

	// One of our formats without a header yet: the id is derived from the path until converted.
	// (Someone else's formats and plain text files never have a header: see IsExternal.)
	bool legacy = false;

	u64 mtime = 0;
	u64 size = 0;

	List<AssetId> references;		// ids this asset points at
	List<String> pathReferences;	// paths it points at: old-style references, script literals
	List<AssetId> subresources;

	bool IsSubresource() const { return parent.IsValid(); }
	// Someone else's format (.fbx, .png, .ogg) or a plain text file (.wren): found by its path.
	bool IsExternal() const { return kind == AssetHeaderKind::EXTERNAL; }
	// Found by its path rather than by an id in the file.
	bool IsPathBased() const { return legacy || IsExternal(); }
	// Found by its file name (.shader, .glsl): see AssetHeaderKind::NAMED.
	bool IsNamed() const { return kind == AssetHeaderKind::NAMED; }
	// "[assets]/x.material", or "[assets]/x.gameobject#Glow" for a subresource.
	String DisplayPath() const { return IsSubresource() ? path + "#" + name : path; }
};

enum class AssetProblemKind : u8
{
	MISSING_REFERENCE,		// an id nothing in the project has
	MISSING_PATH,			// a path reference (old reference, script literal) to no file
	DUPLICATE_ID,			// two files claimed one id; the loser got a new one (or would, in the editor)
	MISSING_SOURCE,			// an imported output whose source file is gone
	BAD_HEADER,				// a header that doesn't parse
	PATH_LOOKUP_FAILED,		// a script or setting asked for a path that isn't there
	LOAD_FAILED,			// the file is there but its loader failed
	DUPLICATE_NAME,			// two files found by name (.shader, .glsl) have the same name; one is found
};

struct AssetProblem
{
	AssetProblemKind kind = AssetProblemKind::MISSING_REFERENCE;
	AssetId id;				// the asset concerned (the missing id for MISSING_REFERENCE)
	String path;			// the file concerned (the referencing file for MISSING_*)
	String detail;
};

const char* AssetProblemKindName(AssetProblemKind kind);

// The project's assets by id: built by scanning [assets] (with a cache in <project>/user so only
// changed files are read again), or read from the package's registry.json in a packaged game.
// Paths resolve through it too, so `GameObject.load("[assets]/...")` and an id reference reach the
// same asset. Main thread only; the editor's background rescans hand their result over in Update().
class AssetRegistry
{
public:
	// Which header an extension's files carry, and their type name. Resource types register theirs;
	// other assets (scenes, scripts, audio) are registered by the framework.
	static void RegisterExtension(const String& ext, const String& type, AssetHeaderKind kind);
	static AssetHeaderKind GetHeaderKind(const String& path);
	static String GetTypeForPath(const String& path);

	static void Initialize();
	static void Shutdown();

	// Rescans [assets] now (only files whose size or time changed are read).
	static void Scan();
	// Editor: starts a background rescan if none is running and the last was [minSeconds] ago,
	// and applies a finished one. Cheap to call every frame.
	static void Update(f64 minSeconds = 2.0);

	// The editor may fix files on disk (duplicate ids); a game never does.
	static void SetWritable(bool writable);

	static const AssetRecord* Find(const AssetId& id);
	static const AssetRecord* FindByPath(const String& path);
	// A file found by its name (.shader, .glsl), e.g. "Gauntlet.slang", case ignored.
	static const AssetRecord* FindByName(const String& fileName);
	// For a path to a file found by name: the other file that already has its name (the path it's
	// at), or empty when the name is free. Renaming a file to such a name is refused.
	static String NameTakenBy(const String& path);
	// The files that use a file, or anything in a folder, from outside it: by id, by a literal path
	// in a script, or (for shaders, includes and scripts) by a quoted file name in another one's
	// text ("Gauntlet.slang"). For a warning before it's deleted; sorted.
	static List<String> GetUsers(const String& path);

	// An id from "uuid:<id>", a bare id, a path ("[assets]/..."), or the name of a file found by name
	// ("Sky.shader"). A path to a file the last scan
	// didn't see (made since) is scanned on the spot. Nil when nothing matches.
	static AssetId Resolve(const String& pathOrId);
	// For references stored as a path plus an id (a GameObject's "asset", asset properties):
	// the id to write for [path] ("" for none, or a file without a header yet), and the path to use
	// when reading one back: the id's current path, or [pathHint] if the id is unknown.
	static String PersistentId(const String& path);
	static String FollowId(const String& uuid, const String& pathHint);

	// The display path of an id: "[assets]/x.mesh", "[assets]/y.gameobject#Glow", or "" if unknown.
	static String GetPath(const AssetId& id);

	static List<AssetId> GetReferencedBy(const AssetId& id);
	static List<AssetProblem> GetProblems();
	static void ForEach(const std::function<void(const AssetRecord&)>& fn);
	static SizeType GetCount();

	// Bumped on every change, so views know when to refresh.
	static u64 GetRevision();

	// The header to write when saving [path] as a [type]: the file's own id if it has one, a new
	// id otherwise (an old file without a header gets its first one).
	static AssetHeader HeaderForSave(const String& path, const String& type);

	// Editor operations keep the registry in step with the disk.
	static bool Move(const String& from, const String& to);	// file or folder

	// Called for every file a Move moved, after the registry has it at [to]: for what holds paths
	// rather than ids (project settings, the open scene's path, objects already loaded).
	using MoveListener = std::function<void(const String& from, const String& to)>;
	static void AddMoveListener(const MoveListener& listener);
	static void NotifySaved(const String& path);
	static void NotifyDeleted(const String& path);
	// An inline resource left its container (saved as a file, or moved into another container):
	// forget it there now, before the container is saved again, so its id isn't claimed twice.
	static void ForgetSubresource(const AssetId& id);

	// A path asked for at runtime that doesn't exist; listed with the problems.
	static void ReportPathLookupFailed(const String& path, const String& who);
	static void ReportLoadFailed(const AssetId& id, const String& path);

	// Packaging: every asset's id, type and path for the game, which then never scans.
	static bool WritePackageRegistry(const String& filename);

	static String NormalizePath(const String& path);
};
