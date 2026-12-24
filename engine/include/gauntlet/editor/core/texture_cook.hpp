#pragma once

#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/containers/string.hpp>
#include <gauntlet/engine/modules/graphics.hpp>

class Texture;
struct AssetHeader;

// How the packager cooks a texture: the GPU format it ships in, its mips and its largest size.
// The project's defaults are the "Cook Texture ..." settings; a texture's own are its header's
// "cook" member (Inspector > Cook), where an empty value means the project's.
struct TextureCookSettings
{
	// auto: BC7 (RGBA, close to the source); bc1: RGB at half BC7's size (colours to 5:6:5 bits);
	// bc4: one channel (red); bc5: two (red, green), for normal maps whose shader rebuilds z;
	// rgba8: as imported, for UI and pixel art that must stay exact.
	String format = "auto";
	bool mips = false;	// a full mip chain; off keeps one level, as the editor draws them
	i32 maxSize = 0;	// scaled down (by halves) until neither side is larger; 0 keeps the size

	String Key() const;	// part of the cook cache's key
	bool operator==(const TextureCookSettings& other) const { return format == other.format && mips == other.mips && maxSize == other.maxSize; }
};

namespace TextureCook
{
	// The formats a setting can name, for the inspector: "" (the project's), then these.
	const List<const char*>& FormatNames();

	// The project's defaults, read from its settings (main thread).
	TextureCookSettings ProjectDefaults();
	// A texture's settings: its header's cook values over the project's.
	TextureCookSettings Resolve(const AssetHeader& header, const TextureCookSettings& defaults);

	// The format a setting gives this texture: BC formats only when both sides are multiples of 4.
	TextureFormat Choose(const Texture& texture, const String& format);

	// Cooks an imported (RGBA8, one level) texture. False with the reason in error.
	bool Cook(const Texture& source, const TextureCookSettings& settings, Texture& out, String& error);

	// Cooks a .texture file's bytes in place. A file it has nothing to do to (already cooked, or
	// cooked as rgba8 with no mips or resize) is left as it is. False only if it can't be read.
	bool CookFile(List<char>& bytes, const TextureCookSettings& defaults, String& error);
}
