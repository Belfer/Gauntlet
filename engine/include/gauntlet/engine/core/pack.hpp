#pragma once

#include "gauntlet/engine/core/file_mount.hpp"
#include "gauntlet/engine/core/file.hpp"

#include <fstream>
#include <mutex>

// A game's packed assets: one .gpak file holding a blob per file, each compressed on its own so any
// file can be read without the others. Every number is little-endian, on every platform (the PS3 is
// big-endian), and every blob starts on a 16-byte boundary.
//
//   header (48 bytes)   "GPAK", u32 format, u32 flags, u32 entry count,
//                       u64 toc offset, u64 toc stored size, u64 toc raw size, u32 toc codec, u32 0
//   blobs               stored as their entry's codec says
//   toc                 per entry: u16 path length, path (relative, '/', UTF-8), u64 offset,
//                       u64 stored size, u64 raw size, u8 codec, u8 flags, u16 0, u64 content hash
//
// The table of contents comes last, so the writer streams blobs out before it knows them all.
namespace Pack
{
	constexpr char MAGIC[4] = { 'G', 'P', 'A', 'K' };
	constexpr u32 FORMAT = 1;
	constexpr u32 HEADER_SIZE = 48;
	constexpr u32 ALIGNMENT = 16;

	enum class Codec : u8
	{
		RAW = 0,	// stored as is (already compressed data, such as .ogg)
		ZSTD = 1,
	};

	// The content hash in the table: FNV-1a 64 of the raw bytes. Also keys the cook cache.
	u64 Hash(const void* data, size_t size, u64 seed = 14695981039346656037ull);

	// Little-endian helpers shared by the reader and the writer.
	void PutU16(List<char>& out, u16 value);
	void PutU32(List<char>& out, u32 value);
	void PutU64(List<char>& out, u64 value);
	u16 GetU16(const char* p);
	u32 GetU32(const char* p);
	u64 GetU64(const char* p);

	struct Entry
	{
		String path;
		u64 offset = 0;
		u64 storedSize = 0;
		u64 rawSize = 0;
		Codec codec = Codec::RAW;
		u8 flags = 0;
		u64 hash = 0;
	};
}

// A .gpak mounted under a root (File::Mount). Reads are thread-safe.
class PackMount final : public FileMount
{
public:
	// Opens the pack and reads its table. False (and the reason in error) if it isn't one.
	bool Open(const String& filepath, String* error = nullptr);

	const ::List<Pack::Entry>& GetEntries() const { return m_entries; }
	const String& GetFilepath() const { return m_filepath; }
	// Reads an entry and checks its content hash. For tools (--pak-list --verify) and the self-test.
	bool Verify(const Pack::Entry& entry) const;

	bool Exists(const String& relative) const override;
	bool Read(const String& relative, ::List<char>& data) const override;
	void List(const String& folder, ::List<FileHandle>& out) const override;

private:
	bool ReadEntry(const Pack::Entry& entry, ::List<char>& data) const;

	String m_filepath;
	mutable std::ifstream m_stream;
	mutable std::mutex m_mutex;
	::List<Pack::Entry> m_entries;
	HashMap<String, SizeType> m_byPath;	// lower-case path -> entry
	HashMap<String, ::List<FileHandle>> m_folders;	// lower-case folder path ("" is the root) -> what's in it
};
