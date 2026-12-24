#pragma once

#include "gauntlet/engine/containers/list.hpp"
#include "gauntlet/engine/modules/graphics.hpp"

// Sizes of texture data and decoding of the block-compressed (BC) formats, for loading a cooked
// texture on a device without the format (Graphics::IsFormatSupported). The encoders are the
// editor's (texture_cook.hpp): the player only decodes.
//
// A texture's data is its mip levels one after the other, largest first; each level is
// max(1, width >> level) by max(1, height >> level) pixels. BC levels are whole 4x4 blocks.
namespace TextureCodec
{
	// Bytes in one 4x4 block, or 0 when the format isn't block-compressed.
	u32 BlockBytes(TextureFormat format);
	inline bool IsCompressed(TextureFormat format) { return BlockBytes(format) != 0; }

	// Bytes in one level (RGBA8 for the uncompressed formats), and in a whole chain of levels.
	u64 LevelBytes(TextureFormat format, u32 width, u32 height);
	u64 Bytes(TextureFormat format, u32 width, u32 height, u32 levels);

	// The levels of a full chain, down to 1x1.
	u32 FullMipCount(u32 width, u32 height);

	// Decodes block-compressed levels into RGBA8 levels, as the GPU would read them: BC1 opaque,
	// BC4 (r, 0, 0, 255), BC5 (r, g, 0, 255). False if data is short or the format isn't BC.
	bool Decode(TextureFormat format, u32 width, u32 height, u32 levels, const List<u8>& data, List<u8>& rgba);
}
