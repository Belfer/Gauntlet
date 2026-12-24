#pragma once

#include "gauntlet/engine/core/byte_types.hpp"
#include "gauntlet/engine/containers/hash_map.hpp"
#include "gauntlet/engine/containers/list.hpp"
#include "gauntlet/engine/containers/string.hpp"

#include <istream>
#include <memory>
#include <streambuf>

struct FileHandle;

// A source of read-only files under a root such as "[assets]": a pack, or files held in memory.
// File::Open, ReadBinaryFile, ReadTextFile, Exists and ListFiles look in the mounts on a root
// (highest priority first) before the folder on disk, which File::SetLooseFiles can turn off.
// Paths given to a mount are relative to its root, with '/' separators and no leading slash.
// Writes always go to disk.
class FileMount
{
public:
	virtual ~FileMount() = default;

	virtual bool Exists(const String& relative) const = 0;
	// The whole file. False if the mount doesn't have it.
	virtual bool Read(const String& relative, ::List<char>& data) const = 0;
	// The files and folders directly in a folder ("" is the root), as names in FileHandle::filename.
	virtual void List(const String& folder, ::List<FileHandle>& out) const = 0;
};

// Files held in memory, by relative path (case ignored, as on Windows). Used by the self-test to
// load every asset without the disk, and as the shape a pack mount follows.
class MemoryMount final : public FileMount
{
public:
	void Add(const String& relative, ::List<char> data);
	size_t Count() const { return m_files.size(); }

	bool Exists(const String& relative) const override;
	bool Read(const String& relative, ::List<char>& data) const override;
	void List(const String& folder, ::List<FileHandle>& out) const override;

private:
	struct Entry { String path; ::List<char> data; };
	HashMap<String, Entry> m_files; // by lower-case path
};

// A file opened for reading through the mounts, or from disk.
// Use Stream() like the std::ifstream it replaces; seeking works either way.
class InputFile
{
public:
	InputFile() = default;
	InputFile(InputFile&&) noexcept;
	InputFile& operator=(InputFile&&) noexcept;
	~InputFile();

	explicit operator bool() const { return m_stream != nullptr && !m_stream->fail(); }
	bool IsOpen() const { return m_stream != nullptr; }
	// Not open: a stream that fails every read, so `if (!stream)` checks keep working.
	std::istream& Stream();
	// Where the file came from: true for a mount, false for the folder on disk.
	bool FromMount() const { return m_fromMount; }

private:
	friend class File;
	std::unique_ptr<std::istream> m_stream;
	bool m_fromMount = false;
};
