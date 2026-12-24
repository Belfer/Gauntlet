#include "gauntlet/engine/core/texture_codec.hpp"

#include <rgbcx.h>
#include <bc7decomp.h>

#include <algorithm>
#include <cstring>

u32 TextureCodec::BlockBytes(TextureFormat format)
{
	switch (format)
	{
	case TextureFormat::BC1_UNORM:
	case TextureFormat::BC4_UNORM: return 8;
	case TextureFormat::BC5_UNORM:
	case TextureFormat::BC7_UNORM: return 16;
	default: return 0;
	}
}

u64 TextureCodec::LevelBytes(TextureFormat format, u32 width, u32 height)
{
	const u32 block = BlockBytes(format);
	if (block)
		return u64((width + 3) / 4) * ((height + 3) / 4) * block;
	return u64(width) * height * 4;
}

u64 TextureCodec::Bytes(TextureFormat format, u32 width, u32 height, u32 levels)
{
	u64 total = 0;
	for (u32 level = 0; level < std::max(1u, levels); ++level)
		total += LevelBytes(format, std::max(1u, width >> level), std::max(1u, height >> level));
	return total;
}

u32 TextureCodec::FullMipCount(u32 width, u32 height)
{
	u32 levels = 1;
	for (u32 size = std::max(width, height); size > 1; size >>= 1)
		levels++;
	return levels;
}

bool TextureCodec::Decode(TextureFormat format, u32 width, u32 height, u32 levels, const List<u8>& data, List<u8>& rgba)
{
	const u32 blockBytes = BlockBytes(format);
	if (!blockBytes || data.size() < Bytes(format, width, height, levels))
		return false;

	rgba.resize(static_cast<size_t>(Bytes(TextureFormat::RGBA8_UNORM, width, height, levels)));
	const u8* src = data.data();
	u8* dstLevel = rgba.data();
	for (u32 level = 0; level < std::max(1u, levels); ++level)
	{
		const u32 w = std::max(1u, width >> level);
		const u32 h = std::max(1u, height >> level);
		for (u32 by = 0; by < h; by += 4)
		{
			for (u32 bx = 0; bx < w; bx += 4)
			{
				u8 block[16 * 4];
				for (int i = 0; i < 16; i++)
				{
					block[i * 4 + 0] = 0;
					block[i * 4 + 1] = 0;
					block[i * 4 + 2] = 0;
					block[i * 4 + 3] = 255;
				}
				switch (format)
				{
				case TextureFormat::BC1_UNORM: rgbcx::unpack_bc1(src, block, false); break;	// RGB: alpha stays 255
				case TextureFormat::BC4_UNORM: rgbcx::unpack_bc4(src, block, 4); break;
				case TextureFormat::BC5_UNORM: rgbcx::unpack_bc5(src, block, 0, 1, 4); break;
				case TextureFormat::BC7_UNORM: bc7decomp::unpack_bc7(src, reinterpret_cast<bc7decomp::color_rgba*>(block)); break;
				default: break;
				}
				src += blockBytes;
				// Blocks hang over the edge of levels that aren't a multiple of 4.
				for (u32 y = 0; y < 4 && by + y < h; y++)
					for (u32 x = 0; x < 4 && bx + x < w; x++)
						std::memcpy(dstLevel + ((size_t(by + y) * w) + bx + x) * 4, block + (y * 4 + x) * 4, 4);
			}
		}
		dstLevel += size_t(w) * h * 4;
	}
	return true;
}
