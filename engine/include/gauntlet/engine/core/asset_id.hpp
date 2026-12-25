#pragma once

#include "gauntlet/engine/core/byte_types.hpp"
#include "gauntlet/engine/containers/string.hpp"

#include <functional>
#include <string_view>

// The persistent identity of an asset or subresource: a 128-bit UUID, written as the canonical
// lower-case "8-4-4-4-12" text. References between assets are stored by id; a path is only a
// hint for display, lookup and recovery. The nil id (all zero) means "no asset".
struct AssetId
{
	u64 hi = 0;
	u64 lo = 0;

	constexpr AssetId() = default;
	constexpr AssetId(u64 hi, u64 lo) : hi(hi), lo(lo) {}

	// A fresh version-4 UUID from the OS random source.
	static AssetId Generate();

	// A version-8 UUID made from a hash of [base] and [key]: the same inputs always give the same
	// id. Imported outputs use (source id, output key) so reimporting keeps their ids, and files
	// that have no header yet use (legacy namespace, path).
	static AssetId Derive(const AssetId& base, std::string_view key);

	// The id a file without a header gets until it is converted: derived from its path, so it is
	// the same in every run and on every machine.
	static AssetId FromLegacyPath(std::string_view path);

	// The id of a file found by its name (AssetHeaderKind::NAMED): derived from the file name
	// ("Gauntlet.slang"), case ignored, so it doesn't change when the file moves to another folder.
	static AssetId FromName(std::string_view fileName);

	// Parses the canonical text form (dashes optional, either case). False and nil if malformed.
	static bool Parse(std::string_view text, AssetId& out);
	static AssetId FromString(std::string_view text) { AssetId id; Parse(text, id); return id; }

	String ToString() const;

	constexpr bool IsValid() const { return hi != 0 || lo != 0; }
	constexpr explicit operator bool() const { return IsValid(); }

	constexpr bool operator==(const AssetId& o) const { return hi == o.hi && lo == o.lo; }
	constexpr bool operator!=(const AssetId& o) const { return !(*this == o); }
	constexpr bool operator<(const AssetId& o) const { return hi < o.hi || (hi == o.hi && lo < o.lo); }
};

constexpr AssetId ASSET_ID_NONE = AssetId();

template <>
struct std::hash<AssetId>
{
	SizeType operator()(const AssetId& id) const noexcept
	{
		// Both halves are already uniformly random (or hashed).
		return static_cast<SizeType>(id.hi ^ (id.lo * 0x9E3779B97F4A7C15ULL));
	}
};
