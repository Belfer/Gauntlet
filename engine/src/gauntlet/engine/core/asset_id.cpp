#include "gauntlet/engine/core/asset_id.hpp"

#include <mutex>
#include <random>

namespace
{
	// splitmix64's finaliser: a strong 64-bit mix.
	u64 Mix(u64 x)
	{
		x += 0x9E3779B97F4A7C15ULL;
		x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
		x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
		return x ^ (x >> 31);
	}

	u64 Fnv1a(const void* data, SizeType size, u64 hash)
	{
		const u8* bytes = static_cast<const u8*>(data);
		for (SizeType i = 0; i < size; ++i)
		{
			hash ^= bytes[i];
			hash *= 1099511628211ULL;
		}
		return hash;
	}

	void SetVersion(AssetId& id, u64 version)
	{
		id.hi = (id.hi & ~0xF000ULL) | (version << 12);	// version nibble (bits 48-51 of the UUID)
		id.lo = (id.lo & 0x3FFFFFFFFFFFFFFFULL) | 0x8000000000000000ULL;	// RFC 9562 variant 10xx
	}

	int HexValue(char c)
	{
		if (c >= '0' && c <= '9') return c - '0';
		if (c >= 'a' && c <= 'f') return c - 'a' + 10;
		if (c >= 'A' && c <= 'F') return c - 'A' + 10;
		return -1;
	}

	// The namespace of ids derived from the paths of files without a header.
	constexpr AssetId LEGACY_NAMESPACE = AssetId(0x6761756E746C6574ULL, 0x2D6C656761637921ULL);
}

AssetId AssetId::Generate()
{
	// std::random_device is the OS generator on every platform we build for (RtlGenRandom on
	// Windows, getrandom or /dev/urandom elsewhere); never seeded from the clock.
	static std::mutex s_mutex;
	static std::random_device s_device;
	std::lock_guard<std::mutex> lock(s_mutex);

	AssetId id;
	do
	{
		id.hi = (u64(s_device()) << 32) | u64(s_device());
		id.lo = (u64(s_device()) << 32) | u64(s_device());
		SetVersion(id, 4);
	} while (!id.IsValid());
	return id;
}

AssetId AssetId::Derive(const AssetId& base, std::string_view key)
{
	const u64 parts[2] = { base.hi, base.lo };
	u64 a = Fnv1a(parts, sizeof(parts), 14695981039346656037ULL);
	a = Fnv1a(key.data(), key.size(), a);
	u64 b = Fnv1a(key.data(), key.size(), 0x84222325CBF29CE4ULL ^ Mix(base.lo));
	b = Fnv1a(parts, sizeof(parts), b);

	AssetId id(Mix(a ^ Mix(b)), Mix(b + 0x632BE59BD9B4E019ULL * a));
	SetVersion(id, 8);
	return id;
}

AssetId AssetId::FromLegacyPath(std::string_view path)
{
	// Paths compare case-sensitively and with '/' separators everywhere.
	String normal(path);
	for (char& c : normal)
		if (c == '\\')
			c = '/';
	return Derive(LEGACY_NAMESPACE, normal);
}

AssetId AssetId::FromName(std::string_view fileName)
{
	constexpr AssetId NAME_NAMESPACE = AssetId(0x6761756E746C6574ULL, 0x2D6E616D65642121ULL);
	String lower(fileName);
	for (char& c : lower)
		if (c >= 'A' && c <= 'Z')
			c = char(c - 'A' + 'a');
	return Derive(NAME_NAMESPACE, lower);
}

bool AssetId::Parse(std::string_view text, AssetId& out)
{
	out = AssetId();
	u64 halves[2] = { 0, 0 };
	int digits = 0;
	for (char c : text)
	{
		if (c == '-')
			continue;
		const int v = HexValue(c);
		if (v < 0 || digits >= 32)
			return false;
		halves[digits / 16] = (halves[digits / 16] << 4) | u64(v);
		digits++;
	}
	if (digits != 32)
		return false;
	out = AssetId(halves[0], halves[1]);
	return true;
}

String AssetId::ToString() const
{
	if (!IsValid())
		return String();

	static const char* hex = "0123456789abcdef";
	char buf[37];
	int pos = 0;
	for (int i = 0; i < 32; ++i)
	{
		if (i == 8 || i == 12 || i == 16 || i == 20)
			buf[pos++] = '-';
		const u64 half = i < 16 ? hi : lo;
		const int shift = (15 - (i % 16)) * 4;
		buf[pos++] = hex[(half >> shift) & 0xF];
	}
	buf[pos] = '\0';
	return String(buf, pos);
}
