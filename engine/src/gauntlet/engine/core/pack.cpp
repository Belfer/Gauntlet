#include "gauntlet/engine/core/pack.hpp"
#include "gauntlet/engine/core/file.hpp"
#include "gauntlet/engine/core/macros.hpp"

#include <monocypher.h>
#include <zstd.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <random>

namespace
{
	String Lower(String text)
	{
		for (auto& c : text)
			c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		return text;
	}

	String Normal(String path)
	{
		for (auto& c : path)
			if (c == '\\') c = '/';
		while (!path.empty() && path.front() == '/')
			path.erase(path.begin());
		while (!path.empty() && path.back() == '/')
			path.pop_back();
		return path;
	}
}

u64 Pack::Hash(const void* data, size_t size, u64 seed)
{
	const unsigned char* p = static_cast<const unsigned char*>(data);
	u64 h = seed;
	for (size_t i = 0; i < size; i++)
	{
		h ^= p[i];
		h *= 1099511628211ull;
	}
	return h;
}

void Pack::PutU16(::List<char>& out, u16 v) { for (int i = 0; i < 2; i++) out.push_back(static_cast<char>((v >> (8 * i)) & 0xFF)); }
void Pack::PutU32(::List<char>& out, u32 v) { for (int i = 0; i < 4; i++) out.push_back(static_cast<char>((v >> (8 * i)) & 0xFF)); }
void Pack::PutU64(::List<char>& out, u64 v) { for (int i = 0; i < 8; i++) out.push_back(static_cast<char>((v >> (8 * i)) & 0xFF)); }

u16 Pack::GetU16(const char* p)
{
	return static_cast<u16>(static_cast<u8>(p[0]) | (static_cast<u8>(p[1]) << 8));
}

u32 Pack::GetU32(const char* p)
{
	u32 v = 0;
	for (int i = 3; i >= 0; i--) v = (v << 8) | static_cast<u8>(p[i]);
	return v;
}

u64 Pack::GetU64(const char* p)
{
	u64 v = 0;
	for (int i = 7; i >= 0; i--) v = (v << 8) | static_cast<u8>(p[i]);
	return v;
}

// Keys and sealing -------------------------------------------------------------

namespace
{
	// The key slot: a 16-byte marker the packager searches the copied player for, then the key
	// masked with the mask after it. All zeros (as built) means no key. The marker's bytes exist
	// once in the player, here; the code below only knows them xor 0x5A, so it can't be found twice.
	constexpr size_t SLOT_MARKER_SIZE = 16;
	constexpr size_t SLOT_SIZE = SLOT_MARKER_SIZE + 32 + 32;
	constexpr u8 SLOT_MARKER_X[SLOT_MARKER_SIZE] = {
		0xC7 ^ 0x5A, 0x3A ^ 0x5A, 'G' ^ 0x5A, 'K' ^ 0x5A, 'e' ^ 0x5A, 'y' ^ 0x5A, 'S' ^ 0x5A, 'l' ^ 0x5A,
		'o' ^ 0x5A, 't' ^ 0x5A, 0x91 ^ 0x5A, 0x5E ^ 0x5A, 0x02 ^ 0x5A, 0xD4 ^ 0x5A, 0x6B ^ 0x5A, 0xA8 ^ 0x5A };

	Pack::Key KeyFromSlot(const u8* slot)
	{
		Pack::Key key;
		bool any = false;
		for (size_t i = 0; i < 32; i++)
		{
			const u8 mask = slot[SLOT_MARKER_SIZE + 32 + i];
			key.bytes[i] = slot[SLOT_MARKER_SIZE + i] ^ mask;
			any = any || mask != 0;
		}
		key.valid = any;
		return key;
	}
}

// Volatile, so the compiler reads the bytes the packager wrote instead of the zeros it built.
extern "C" volatile u8 g_gauntletKeySlot[SLOT_SIZE] = {
	0xC7, 0x3A, 'G', 'K', 'e', 'y', 'S', 'l', 'o', 't', 0x91, 0x5E, 0x02, 0xD4, 0x6B, 0xA8 };

Pack::Key Pack::PlayerKey()
{
	u8 slot[SLOT_SIZE];
	for (size_t i = 0; i < SLOT_SIZE; i++)
		slot[i] = g_gauntletKeySlot[i];
	Key key = KeyFromSlot(slot);
	crypto_wipe(slot, sizeof(slot));
	return key;
}

static size_t FindSlot(const ::List<char>& exe, size_t& count)
{
	u8 marker[SLOT_MARKER_SIZE];
	for (size_t i = 0; i < SLOT_MARKER_SIZE; i++)
		marker[i] = SLOT_MARKER_X[i] ^ 0x5A;
	size_t found = String::npos;
	count = 0;
	if (exe.size() < SLOT_SIZE)
		return found;
	for (size_t i = 0; i + SLOT_SIZE <= exe.size(); i++)
	{
		if (static_cast<u8>(exe[i]) == marker[0] && std::memcmp(exe.data() + i, marker, SLOT_MARKER_SIZE) == 0)
		{
			found = i;
			count++;
		}
	}
	return found;
}

bool Pack::WriteKeySlot(::List<char>& exe, const Key& key)
{
	size_t count = 0;
	const size_t at = FindSlot(exe, count);
	if (count != 1 || !key.valid)
		return false;
	u8 mask[32];
	do RandomBytes(mask, sizeof(mask)); while (std::all_of(mask, mask + 32, [](u8 b) { return b == 0; }));
	for (size_t i = 0; i < 32; i++)
	{
		exe[at + SLOT_MARKER_SIZE + i] = static_cast<char>(key.bytes[i] ^ mask[i]);
		exe[at + SLOT_MARKER_SIZE + 32 + i] = static_cast<char>(mask[i]);
	}
	crypto_wipe(mask, sizeof(mask));
	return true;
}

Pack::Key Pack::ReadKeySlot(const ::List<char>& exe)
{
	size_t count = 0;
	const size_t at = FindSlot(exe, count);
	if (count != 1)
		return Key();
	return KeyFromSlot(reinterpret_cast<const u8*>(exe.data() + at));
}

void Pack::RandomBytes(void* out, size_t size)
{
	// std::random_device is the OS generator on every platform we build for (RtlGenRandom on
	// Windows, getrandom or /dev/urandom elsewhere).
	static std::mutex s_mutex;
	static std::random_device s_device;
	std::lock_guard<std::mutex> lock(s_mutex);
	u8* p = static_cast<u8*>(out);
	for (size_t i = 0; i < size; i += 4)
	{
		const u32 r = s_device();
		for (size_t j = 0; j < 4 && i + j < size; j++)
			p[i + j] = static_cast<u8>(r >> (8 * j));
	}
}

Pack::Key Pack::Key::Generate()
{
	Key key;
	RandomBytes(key.bytes, sizeof(key.bytes));
	key.valid = true;
	return key;
}

Pack::Key Pack::Key::FromHex(const String& hex)
{
	Key key;
	String digits;
	for (char c : hex)
		if (!std::isspace(static_cast<unsigned char>(c)))
			digits += c;
	if (digits.size() != 64)
		return key;
	const auto nibble = [](char c) -> int
	{
		if (c >= '0' && c <= '9') return c - '0';
		if (c >= 'a' && c <= 'f') return c - 'a' + 10;
		if (c >= 'A' && c <= 'F') return c - 'A' + 10;
		return -1;
	};
	for (size_t i = 0; i < 32; i++)
	{
		const int hi = nibble(digits[2 * i]), lo = nibble(digits[2 * i + 1]);
		if (hi < 0 || lo < 0)
			return Key();
		key.bytes[i] = static_cast<u8>((hi << 4) | lo);
	}
	key.valid = true;
	return key;
}

String Pack::Key::ToHex() const
{
	static const char* DIGITS = "0123456789abcdef";
	String out;
	for (u8 b : bytes)
	{
		out += DIGITS[b >> 4];
		out += DIGITS[b & 15];
	}
	return out;
}

u32 Pack::Key::Check() const
{
	u8 hash[32];
	crypto_blake2b(hash, sizeof(hash), bytes, sizeof(bytes));
	return u32(hash[0]) | (u32(hash[1]) << 8) | (u32(hash[2]) << 16) | (u32(hash[3]) << 24);
}

void Pack::Seal(const Key& key, const String& ad, ::List<char>& data)
{
	::List<char> sealed(SEAL_OVERHEAD + data.size());
	u8* nonce = reinterpret_cast<u8*>(sealed.data());
	u8* mac = nonce + 24;
	RandomBytes(nonce, 24);
	crypto_aead_lock(mac + 16, mac, key.bytes, nonce, reinterpret_cast<const u8*>(ad.data()), ad.size(),
		reinterpret_cast<const u8*>(data.data()), data.size());
	data = std::move(sealed);
}

bool Pack::Unseal(const Key& key, const String& ad, ::List<char>& data)
{
	if (data.size() < SEAL_OVERHEAD)
		return false;
	const u8* nonce = reinterpret_cast<const u8*>(data.data());
	const u8* mac = nonce + 24;
	::List<char> plain(data.size() - SEAL_OVERHEAD);
	if (crypto_aead_unlock(reinterpret_cast<u8*>(plain.data()), mac, key.bytes, nonce, reinterpret_cast<const u8*>(ad.data()), ad.size(),
		mac + 16, plain.size()) != 0)
		return false;
	data = std::move(plain);
	return true;
}

// PackMount ----------------------------------------------------------------------

namespace
{
	// Turns a stored blob into its file: unseal, then decompress.
	bool Decode(const String& pack, const Pack::Entry& entry, const Pack::Key& key, const String& ad, ::List<char>& stored, ::List<char>& data)
	{
		if (entry.flags & Pack::ENTRY_ENCRYPTED)
		{
			if (!Pack::Unseal(key, ad, stored))
			{
				GAUNTLET_LOGE("{}: {} fails its check (damaged, changed, or the wrong key)", pack, entry.path);
				return false;
			}
		}
		switch (entry.codec)
		{
		case Pack::Codec::RAW:
			data = std::move(stored);
			return data.size() == entry.rawSize;

		case Pack::Codec::ZSTD:
		{
			data.resize(static_cast<size_t>(entry.rawSize));
			const size_t got = ZSTD_decompress(data.data(), data.size(), stored.data(), stored.size());
			if (ZSTD_isError(got) || got != data.size())
			{
				GAUNTLET_LOGE("{}: {} can't be decompressed ({})", pack, entry.path, ZSTD_isError(got) ? ZSTD_getErrorName(got) : "wrong size");
				data.clear();
				return false;
			}
			return true;
		}
		}
		GAUNTLET_LOGE("{}: {} uses codec {}, which this build doesn't know", pack, entry.path, static_cast<int>(entry.codec));
		return false;
	}
}

bool PackMount::Open(const String& filepath, const Pack::Key& key, String* error)
{
	const auto fail = [&](const String& why)
	{
		if (error)
			*error = filepath + ": " + why;
		m_entries.clear();
		m_byPath.clear();
		m_hidden.clear();
		m_folders.clear();
		return false;
	};

	m_filepath = filepath;
	m_key = key;
	m_stream.open(std::filesystem::u8path(File::GetPath(filepath)), std::ios::binary);
	if (!m_stream)
		return fail("can't open it");

	char header[Pack::HEADER_SIZE];
	if (!m_stream.read(header, sizeof(header)) || std::memcmp(header, Pack::MAGIC, 4) != 0)
		return fail("not a .gpak file");
	const u32 format = Pack::GetU32(header + 4);
	if (format != Pack::FORMAT)
		return fail("pack format " + std::to_string(format) + ", this build reads " + std::to_string(Pack::FORMAT));
	const u32 flags = Pack::GetU32(header + 8);
	const u32 count = Pack::GetU32(header + 12);
	const u64 tocOffset = Pack::GetU64(header + 16);
	const u64 tocStored = Pack::GetU64(header + 24);
	const u64 tocRaw = Pack::GetU64(header + 32);
	const auto tocCodec = static_cast<Pack::Codec>(Pack::GetU32(header + 40));
	const u32 keyCheck = Pack::GetU32(header + 44);
	if (flags & ~Pack::FLAG_ENCRYPTED)
		return fail("made by a newer engine (unknown flags)");
	m_encrypted = (flags & Pack::FLAG_ENCRYPTED) != 0;
	if (m_encrypted && !key.valid)
		return fail("it's encrypted, and there's no key for it");
	if (m_encrypted && key.Check() != keyCheck)
		return fail("it's encrypted with another key");

	m_stream.seekg(0, std::ios::end);
	const u64 fileSize = static_cast<u64>(m_stream.tellg());
	if (tocOffset + tocStored > fileSize || tocRaw > (u64(1) << 32))
		return fail("the table of contents is cut off");

	Pack::Entry tocEntry;
	tocEntry.path = "table of contents";
	tocEntry.offset = tocOffset;
	tocEntry.storedSize = tocStored;
	tocEntry.rawSize = tocRaw;
	tocEntry.codec = tocCodec;
	tocEntry.flags = m_encrypted ? Pack::ENTRY_ENCRYPTED : 0;
	::List<char> stored, toc;
	if (!ReadStored(tocOffset, tocStored, stored) || !Decode(m_filepath, tocEntry, m_key, "gpak-toc", stored, toc))
		return fail("the table of contents can't be read");

	m_entries.reserve(count);
	size_t at = 0;
	const auto need = [&](size_t n) { return at + n <= toc.size(); };
	for (u32 i = 0; i < count; i++)
	{
		if (!need(2))
			return fail("the table of contents is damaged");
		const u16 length = Pack::GetU16(toc.data() + at);
		at += 2;
		if (!need(length + 8 * 3 + 4 + 8))
			return fail("the table of contents is damaged");
		Pack::Entry entry;
		entry.path.assign(toc.data() + at, length);
		at += length;
		entry.offset = Pack::GetU64(toc.data() + at); at += 8;
		entry.storedSize = Pack::GetU64(toc.data() + at); at += 8;
		entry.rawSize = Pack::GetU64(toc.data() + at); at += 8;
		entry.codec = static_cast<Pack::Codec>(static_cast<u8>(toc[at]));
		entry.flags = static_cast<u8>(toc[at + 1]);
		at += 4;
		entry.hash = Pack::GetU64(toc.data() + at); at += 8;
		if (entry.offset + entry.storedSize > tocOffset)
			return fail("entry " + entry.path + " points outside the pack");
		if ((entry.flags & Pack::ENTRY_ENCRYPTED) && !key.valid)
			return fail("entry " + entry.path + " is encrypted, and there's no key for it");

		if (entry.flags & Pack::ENTRY_HIDDEN)
		{
			m_hidden[entry.path] = m_entries.size();
			m_entries.push_back(std::move(entry));
			continue;
		}

		const String lower = Lower(entry.path);
		m_byPath[lower] = m_entries.size();
		// Index each folder's children once, so listing (and finding scripts) doesn't scan the table.
		size_t start = 0;
		for (;;)
		{
			const size_t slash = lower.find('/', start);
			const String parent = start ? lower.substr(0, start - 1) : String();
			auto& children = m_folders[parent];
			FileHandle handle;
			handle.filename = entry.path.substr(start, (slash == String::npos ? lower.size() : slash) - start);
			handle.isDirectory = slash != String::npos;
			if (!handle.isDirectory || !m_folders.count(lower.substr(0, slash)))
				children.push_back(handle);
			if (slash == String::npos)
				break;
			m_folders[lower.substr(0, slash)];	// the folder exists from here on
			start = slash + 1;
		}
		m_entries.push_back(std::move(entry));
	}
	return true;
}

bool PackMount::ReadStored(u64 offset, u64 size, ::List<char>& stored) const
{
	stored.resize(static_cast<size_t>(size));
	std::lock_guard<std::mutex> lock(m_mutex);
	m_stream.clear();
	m_stream.seekg(static_cast<std::streamoff>(offset));
	return stored.empty() || static_cast<bool>(m_stream.read(stored.data(), static_cast<std::streamsize>(stored.size())));
}

bool PackMount::ReadEntry(const Pack::Entry& entry, ::List<char>& data) const
{
	::List<char> stored;
	return ReadStored(entry.offset, entry.storedSize, stored) && Decode(m_filepath, entry, m_key, entry.path, stored, data);
}

bool PackMount::ReadHidden(const String& name, ::List<char>& data) const
{
	const auto it = m_hidden.find(name);
	return it != m_hidden.end() && ReadEntry(m_entries[it->second], data);
}

bool PackMount::Verify(const Pack::Entry& entry) const
{
	::List<char> data;
	return ReadEntry(entry, data) && Pack::Hash(data.data(), data.size()) == entry.hash;
}

bool PackMount::Exists(const String& relative) const
{
	const String key = Lower(Normal(relative));
	return key.empty() || m_byPath.count(key) || m_folders.count(key);
}

bool PackMount::Read(const String& relative, ::List<char>& data) const
{
	const auto it = m_byPath.find(Lower(Normal(relative)));
	return it != m_byPath.end() && ReadEntry(m_entries[it->second], data);
}

void PackMount::List(const String& folder, ::List<FileHandle>& out) const
{
	const auto it = m_folders.find(Lower(Normal(folder)));
	if (it != m_folders.end())
		out.insert(out.end(), it->second.begin(), it->second.end());
}
