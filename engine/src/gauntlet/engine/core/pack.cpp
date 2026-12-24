#include "gauntlet/engine/core/pack.hpp"
#include "gauntlet/engine/core/file.hpp"
#include "gauntlet/engine/core/macros.hpp"

#include <zstd.h>

#include <cctype>
#include <cstring>
#include <filesystem>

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

bool PackMount::Open(const String& filepath, String* error)
{
	const auto fail = [&](const String& why)
	{
		if (error)
			*error = filepath + ": " + why;
		m_entries.clear();
		m_byPath.clear();
		m_folders.clear();
		return false;
	};

	m_filepath = filepath;
	m_stream.open(std::filesystem::u8path(File::GetPath(filepath)), std::ios::binary);
	if (!m_stream)
		return fail("can't open it");

	char header[Pack::HEADER_SIZE];
	if (!m_stream.read(header, sizeof(header)) || std::memcmp(header, Pack::MAGIC, 4) != 0)
		return fail("not a .gpak file");
	const u32 format = Pack::GetU32(header + 4);
	if (format != Pack::FORMAT)
		return fail("pack format " + std::to_string(format) + ", this build reads " + std::to_string(Pack::FORMAT));
	const u32 count = Pack::GetU32(header + 12);
	const u64 tocOffset = Pack::GetU64(header + 16);
	const u64 tocStored = Pack::GetU64(header + 24);
	const u64 tocRaw = Pack::GetU64(header + 32);
	const auto tocCodec = static_cast<Pack::Codec>(Pack::GetU32(header + 40));

	m_stream.seekg(0, std::ios::end);
	const u64 fileSize = static_cast<u64>(m_stream.tellg());
	if (tocOffset + tocStored > fileSize || tocRaw > (u64(1) << 32))
		return fail("the table of contents is cut off");

	Pack::Entry tocEntry;
	tocEntry.offset = tocOffset;
	tocEntry.storedSize = tocStored;
	tocEntry.rawSize = tocRaw;
	tocEntry.codec = tocCodec;
	::List<char> toc;
	if (!ReadEntry(tocEntry, toc))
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

		const String key = Lower(entry.path);
		m_byPath[key] = m_entries.size();
		// Index each folder's children once, so listing (and finding scripts) doesn't scan the table.
		size_t start = 0;
		for (;;)
		{
			const size_t slash = key.find('/', start);
			const String parent = start ? key.substr(0, start - 1) : String();
			auto& children = m_folders[parent];
			FileHandle handle;
			handle.filename = entry.path.substr(start, (slash == String::npos ? key.size() : slash) - start);
			handle.isDirectory = slash != String::npos;
			if (!handle.isDirectory || !m_folders.count(key.substr(0, slash)))
				children.push_back(handle);
			if (slash == String::npos)
				break;
			m_folders[key.substr(0, slash)];	// the folder exists from here on
			start = slash + 1;
		}
		m_entries.push_back(std::move(entry));
	}
	return true;
}

bool PackMount::ReadEntry(const Pack::Entry& entry, ::List<char>& data) const
{
	::List<char> stored(static_cast<size_t>(entry.storedSize));
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		m_stream.clear();
		m_stream.seekg(static_cast<std::streamoff>(entry.offset));
		if (!stored.empty() && !m_stream.read(stored.data(), static_cast<std::streamsize>(stored.size())))
			return false;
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
			GAUNTLET_LOGE("{}: {} can't be decompressed ({})", m_filepath, entry.path, ZSTD_isError(got) ? ZSTD_getErrorName(got) : "wrong size");
			data.clear();
			return false;
		}
		return true;
	}
	}
	GAUNTLET_LOGE("{}: {} uses codec {}, which this build doesn't know", m_filepath, entry.path, static_cast<int>(entry.codec));
	return false;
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
