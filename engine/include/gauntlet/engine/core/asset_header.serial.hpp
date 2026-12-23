#pragma once

#include "gauntlet/engine/core/asset_header.hpp"

#include <cereal/cereal.hpp>
#include <cereal/types/string.hpp>

// Writes an AssetHeader through cereal, for asset files cereal writes (materials, .gameobject,
// scenes): the same plain JSON AssetHeader::Write produces, so yyjson reads it back.
// Use as: archive(cereal::make_nvp("meta", AssetHeaderNvp{ header })).
struct AssetHeaderNvp
{
	const AssetHeader& header;
};

struct AssetHeaderSourceNvp
{
	const AssetHeader& header;
};

template <class Archive>
void save(Archive& ar, const AssetHeaderSourceNvp& value)
{
	ar(cereal::make_nvp("path", value.header.sourcePath));
	if (!value.header.sourceKey.empty())
		ar(cereal::make_nvp("key", value.header.sourceKey));
}

struct AssetHeaderImportNvp
{
	const AssetHeader& header;
};

template <class Archive>
void save(Archive& ar, const AssetHeaderImportNvp& value)
{
	for (const auto& [key, setting] : value.header.import)
		ar(cereal::make_nvp(key.c_str(), setting));
}

template <class Archive>
void save(Archive& ar, const AssetHeaderNvp& value)
{
	const AssetHeader& h = value.header;
	ar(cereal::make_nvp("format", h.format));
	ar(cereal::make_nvp("uuid", h.id.ToString()));
	ar(cereal::make_nvp("type", h.type));
	ar(cereal::make_nvp("version", h.version));
	if (h.HasSource())
		ar(cereal::make_nvp("source", AssetHeaderSourceNvp{ h }));
	if (!h.import.empty())
		ar(cereal::make_nvp("import", AssetHeaderImportNvp{ h }));
}
