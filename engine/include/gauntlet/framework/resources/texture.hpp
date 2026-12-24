#pragma once

#include <gauntlet/engine/core/math.hpp>
#include <gauntlet/engine/modules/graphics.hpp>

#include <iosfwd>

struct AssetHeader;

class Texture
{
public:
	i32 channels = 0;
	i32 width = 0;
	i32 height = 0;
	i32 depth = 0;
	// The mip levels one after the other, largest first (see TextureCodec). Imported textures are
	// one RGBA8 level; the packager cooks them into BC formats with mips (payload version 2).
	List<u8> pixels;
	TextureFormat format = TextureFormat::RGBA8_UNORM;
	i32 levels = 1;

	// The payload version that has format and levels.
	static constexpr i32 COOKED_VERSION = 2;

	// A .texture file's bytes: the header (version 2 when cooked) and the payload. Read checks the
	// data's size against the format, size and levels, and leaves the GPU texture alone.
	static bool Write(std::ostream& stream, const Texture& data, const AssetHeader& header);
	static bool Read(std::istream& stream, Texture& data, AssetHeader* header = nullptr);

	inline GraphicsHandle GetTexture() const { return m_texture; }

private:
	template <typename T>
	friend class Serial;

	template <typename T>
	friend class Resource;

	GraphicsHandle m_texture = INVALID_GRAPHICS_HANDLE;
};