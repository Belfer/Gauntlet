#pragma once

#include "gauntlet/engine/core/file_mount.hpp"
#include "gauntlet/engine/core/file.hpp"

#include <fstream>
#include <mutex>

// A game's packed assets: one .gpak file holding a blob per file, each compressed (and, in an
// encrypted pack, encrypted) on its own so any file can be read without the others. Every number is
// little-endian, on every platform (the PS3 is big-endian), and every blob starts on a 16-byte
// boundary.
//
//   header (48 bytes)   "GPAK", u32 format, u32 flags, u32 entry count,
//                       u64 toc offset, u64 toc stored size, u64 toc raw size, u32 toc codec,
//                       u32 key check (encrypted packs: which key they need)
//   blobs               compressed as their entry's codec says, then sealed if the entry is encrypted
//   toc                 per entry: u16 path length, path (relative, '/', UTF-8), u64 offset,
//                       u64 stored size, u64 raw size, u8 codec, u8 flags, u16 0, u64 content hash
//
// A sealed blob is a 24-byte random nonce, a 16-byte tag, then the XChaCha20-Poly1305 ciphertext,
// with the entry's path as associated data so blobs can't be swapped between entries. In an
// encrypted pack the table of contents is sealed too (associated data "gpak-toc"), so not even the
// file names show. The table comes last, so the writer streams blobs out before it knows them all.
//
// What encryption is for: a key the game needs is inside the game, so this keeps assets out of
// archive tools and makes changed files fail to load. It doesn't stop someone determined.
namespace Pack
{
	constexpr char MAGIC[4] = { 'G', 'P', 'A', 'K' };
	constexpr u32 FORMAT = 1;
	constexpr u32 HEADER_SIZE = 48;
	constexpr u32 ALIGNMENT = 16;
	constexpr u32 SEAL_OVERHEAD = 24 + 16;

	constexpr u32 FLAG_ENCRYPTED = 1;	// header: the table and every blob are sealed

	constexpr u8 ENTRY_ENCRYPTED = 1;	// entry: its blob is sealed
	constexpr u8 ENTRY_HIDDEN = 2;		// entry: not a file; only the engine reads it (the shipped secrets)

	// The hidden entry with the project's client secrets (Secrets::Get in a packaged game).
	constexpr const char* SECRETS_ENTRY = "secrets";
	// The hidden entry with the project settings (the .project file, without the editor's own).
	constexpr const char* PROJECT_ENTRY = "project";

	enum class Codec : u8
	{
		RAW = 0,	// stored as is (already compressed data, such as .ogg)
		ZSTD = 1,
	};

	// A 256-bit pack key.
	struct Key
	{
		u8 bytes[32] = {};
		bool valid = false;

		static Key FromHex(const String& hex);	// 64 hex digits; invalid otherwise
		String ToHex() const;
		static Key Generate();
		// The first 4 bytes of BLAKE2b(key), stored in the header so a pack can say it needs another key.
		u32 Check() const;
	};

	// Bytes from the OS random source.
	void RandomBytes(void* out, size_t size);

	// Encrypts data in place into a sealed blob (nonce, tag, ciphertext), and back. Unseal is false
	// for the wrong key, other associated data, or any changed byte.
	void Seal(const Key& key, const String& ad, ::List<char>& data);
	bool Unseal(const Key& key, const String& ad, ::List<char>& data);

	// The key this player opens its packs with. A standard player has a key slot the packager writes
	// the key into; a hardened player (built with a project's generated key code) recovers it with
	// code made for that game alone. Invalid when there's none: the editor, and players packaged
	// without encryption. Defined per executable, in runtime/player_key.cpp.
	Key PlayerKey();
	// Whether this executable is a hardened player.
	bool IsHardenedPlayer();

	// The key slot: a 16-byte marker, the key masked with the 32-byte mask after it. All zeros (as
	// built) means no key.
	constexpr size_t SLOT_MARKER_SIZE = 16;
	constexpr size_t SLOT_SIZE = SLOT_MARKER_SIZE + 32 + 32;
	Key KeyFromSlotBytes(const u8* slot);
	// The key slot inside an executable's bytes: finds the marker (exactly once) and writes the key,
	// masked. False if the marker isn't there exactly once. The packager runs this on the copied
	// player; ReadKeySlot is its inverse, for the self-test.
	bool WriteKeySlot(::List<char>& executable, const Key& key);
	Key ReadKeySlot(const ::List<char>& executable);

	// The content hash in the table: FNV-1a 64 of the raw bytes. Also keys the cook cache.
	u64 Hash(const void* data, size_t size, u64 seed = 14695981039346656037ull);

	// Little-endian helpers shared by the reader and the writer.
	void PutU16(::List<char>& out, u16 value);
	void PutU32(::List<char>& out, u32 value);
	void PutU64(::List<char>& out, u64 value);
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
	// Opens the pack and reads its table. An encrypted pack needs its key. False (and the reason in
	// error) if it isn't a pack, is damaged, or the key is missing or wrong.
	bool Open(const String& filepath, const Pack::Key& key = Pack::Key(), String* error = nullptr);

	bool IsEncrypted() const { return m_encrypted; }
	// Every entry, hidden ones included (for --pak-list).
	const ::List<Pack::Entry>& GetEntries() const { return m_entries; }
	const String& GetFilepath() const { return m_filepath; }
	// Reads an entry and checks its content hash. For tools (--pak-list --verify) and the self-test.
	bool Verify(const Pack::Entry& entry) const;
	// Reads an entry, hidden ones included. For tools and the engine (the shipped secrets).
	bool ReadEntry(const Pack::Entry& entry, ::List<char>& data) const;
	// A hidden entry by name, such as Pack::SECRETS_ENTRY.
	bool ReadHidden(const String& name, ::List<char>& data) const;

	bool Exists(const String& relative) const override;
	bool Read(const String& relative, ::List<char>& data) const override;
	void List(const String& folder, ::List<FileHandle>& out) const override;

private:
	bool ReadStored(u64 offset, u64 size, ::List<char>& stored) const;

	String m_filepath;
	mutable std::ifstream m_stream;
	mutable std::mutex m_mutex;
	Pack::Key m_key;
	bool m_encrypted = false;
	::List<Pack::Entry> m_entries;
	HashMap<String, SizeType> m_byPath;	// lower-case path -> entry (files only)
	HashMap<String, SizeType> m_hidden;	// name -> entry
	HashMap<String, ::List<FileHandle>> m_folders;	// lower-case folder path ("" is the root) -> what's in it
};
