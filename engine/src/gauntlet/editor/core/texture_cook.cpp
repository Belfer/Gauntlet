#include "gauntlet/editor/core/texture_cook.hpp"

#include <gauntlet/engine/core/asset_header.hpp>
#include <gauntlet/engine/core/data.hpp>
#include <gauntlet/engine/core/texture_codec.hpp>
#include <gauntlet/framework/resources/texture.hpp>

#include <bc7enc.h>
#include <rgbcx.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>
#include <sstream>

namespace
{
	void InitEncoders()
	{
		static std::once_flag once;
		std::call_once(once, []
			{
				rgbcx::init();
				bc7enc_compress_block_init();
			});
	}

	// Area-weighted downscale of RGBA8 pixels: each output pixel is the average of the source
	// area it covers, so halving is a 2x2 box and odd sizes still weigh every source pixel.
	void Downscale(const u8* src, u32 w, u32 h, u32 nw, u32 nh, List<u8>& out)
	{
		out.assign(size_t(nw) * nh * 4, 0);
		const double sx = double(w) / nw, sy = double(h) / nh;
		for (u32 y = 0; y < nh; y++)
		{
			const double y0 = y * sy, y1 = (y + 1) * sy;
			for (u32 x = 0; x < nw; x++)
			{
				const double x0 = x * sx, x1 = (x + 1) * sx;
				double sum[4] = {}, total = 0;
				for (u32 iy = static_cast<u32>(y0); iy < std::min<double>(h, std::ceil(y1)); iy++)
				{
					const double wy = std::min<double>(iy + 1, y1) - std::max<double>(iy, y0);
					for (u32 ix = static_cast<u32>(x0); ix < std::min<double>(w, std::ceil(x1)); ix++)
					{
						const double weight = wy * (std::min<double>(ix + 1, x1) - std::max<double>(ix, x0));
						const u8* p = src + (size_t(iy) * w + ix) * 4;
						for (int c = 0; c < 4; c++)
							sum[c] += p[c] * weight;
						total += weight;
					}
				}
				u8* d = out.data() + (size_t(y) * nw + x) * 4;
				for (int c = 0; c < 4; c++)
					d[c] = static_cast<u8>(std::clamp(std::lround(sum[c] / std::max(total, 1e-9)), 0L, 255L));
			}
		}
	}

	// Encodes one RGBA8 level into blocks; edge blocks repeat the last row and column.
	void EncodeLevel(TextureFormat format, const u8* rgba, u32 w, u32 h, u8* out)
	{
		bc7enc_compress_block_params bc7;
		if (format == TextureFormat::BC7_UNORM)
		{
			bc7enc_compress_block_params_init(&bc7);
			bc7.m_uber_level = 1;
		}
		const u32 blockBytes = TextureCodec::BlockBytes(format);
		for (u32 by = 0; by < h; by += 4)
		{
			for (u32 bx = 0; bx < w; bx += 4)
			{
				u8 block[16 * 4];
				for (u32 y = 0; y < 4; y++)
					for (u32 x = 0; x < 4; x++)
						std::memcpy(block + (y * 4 + x) * 4, rgba + ((size_t(std::min(by + y, h - 1)) * w) + std::min(bx + x, w - 1)) * 4, 4);
				switch (format)
				{
				case TextureFormat::BC1_UNORM: rgbcx::encode_bc1(10, out, block, false, false); break;
				case TextureFormat::BC4_UNORM: rgbcx::encode_bc4(out, block, 4); break;
				case TextureFormat::BC5_UNORM: rgbcx::encode_bc5(out, block, 0, 1, 4); break;
				case TextureFormat::BC7_UNORM: bc7enc_compress_block(out, block, &bc7); break;
				default: break;
				}
				out += blockBytes;
			}
		}
	}

	String Lower(String text)
	{
		for (auto& c : text)
			c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		return text;
	}
}

String TextureCookSettings::Key() const
{
	return "tex1-" + format + (mips ? "-mips" : "") + (maxSize > 0 ? "-max" + std::to_string(maxSize) : "");
}

const List<const char*>& TextureCook::FormatNames()
{
	static const List<const char*> names = { "auto", "bc7", "bc1", "bc4", "bc5", "rgba8" };
	return names;
}

TextureCookSettings TextureCook::ProjectDefaults()
{
	TextureCookSettings settings;
	settings.format = Lower(Data::GetString("Cook Texture Format", "auto", DataTarget::GAME));
	settings.mips = Data::GetBool("Cook Texture Mips", false, DataTarget::GAME);
	settings.maxSize = std::max(0, static_cast<i32>(Data::GetInt("Cook Texture Max Size", 0, DataTarget::GAME)));
	return settings;
}

TextureCookSettings TextureCook::Resolve(const AssetHeader& header, const TextureCookSettings& defaults)
{
	TextureCookSettings settings = defaults;
	const String format = Lower(header.GetCook("format"));
	if (!format.empty())
		settings.format = format;
	const String mips = Lower(header.GetCook("mips"));
	if (mips == "on" || mips == "true")
		settings.mips = true;
	else if (mips == "off" || mips == "false")
		settings.mips = false;
	const String maxSize = header.GetCook("maxSize");
	if (!maxSize.empty())
		settings.maxSize = std::max(0, std::atoi(maxSize.c_str()));
	return settings;
}

TextureFormat TextureCook::Choose(const Texture& texture, const String& format)
{
	const String name = Lower(format);
	if (name == "rgba8" || texture.width % 4 != 0 || texture.height % 4 != 0)
		return TextureFormat::RGBA8_UNORM;
	if (name == "bc1") return TextureFormat::BC1_UNORM;
	if (name == "bc4") return TextureFormat::BC4_UNORM;
	if (name == "bc5") return TextureFormat::BC5_UNORM;
	return TextureFormat::BC7_UNORM;	// auto, bc7, and anything unknown
}

bool TextureCook::Cook(const Texture& source, const TextureCookSettings& settings, Texture& out, String& error)
{
	if (source.format != TextureFormat::RGBA8_UNORM || source.levels != 1)
		return error = "it's cooked already", false;
	if (source.width <= 0 || source.height <= 0 || source.pixels.size() < size_t(source.width) * source.height * 4)
		return error = "its pixels are shorter than its size", false;

	// Scaled down by halves until it fits.
	u32 w = static_cast<u32>(source.width), h = static_cast<u32>(source.height);
	List<u8> base(source.pixels.begin(), source.pixels.begin() + size_t(w) * h * 4);
	while (settings.maxSize > 0 && std::max(w, h) > static_cast<u32>(settings.maxSize) && std::max(w, h) > 1)
	{
		const u32 nw = std::max(1u, w / 2), nh = std::max(1u, h / 2);
		List<u8> smaller;
		Downscale(base.data(), w, h, nw, nh, smaller);
		base = std::move(smaller);
		w = nw;
		h = nh;
	}

	out = Texture();
	out.channels = source.channels;
	out.depth = source.depth;
	out.width = static_cast<i32>(w);
	out.height = static_cast<i32>(h);
	out.format = Choose(out, settings.format);
	out.levels = static_cast<i32>(settings.mips ? TextureCodec::FullMipCount(w, h) : 1);
	out.pixels.resize(static_cast<size_t>(TextureCodec::Bytes(out.format, w, h, out.levels)));

	InitEncoders();
	List<u8> level = std::move(base);
	u8* dst = out.pixels.data();
	for (i32 l = 0; l < out.levels; l++)
	{
		const u32 lw = std::max(1u, w >> l), lh = std::max(1u, h >> l);
		if (l > 0)
		{
			List<u8> next;
			Downscale(level.data(), std::max(1u, w >> (l - 1)), std::max(1u, h >> (l - 1)), lw, lh, next);
			level = std::move(next);
		}
		if (TextureCodec::IsCompressed(out.format))
			EncodeLevel(out.format, level.data(), lw, lh, dst);
		else
			std::memcpy(dst, level.data(), level.size());
		dst += TextureCodec::LevelBytes(out.format, lw, lh);
	}
	return true;
}

bool TextureCook::CookFile(List<char>& bytes, const TextureCookSettings& defaults, String& error)
{
	Texture source;
	AssetHeader header;
	{
		std::istringstream in(std::string(bytes.data(), bytes.size()), std::ios::binary);
		if (!Texture::Read(in, source, &header))
			return error = "not a texture, or its data is shorter than its size", false;
	}
	// Files from before headers, and cooked ones, ship as they are.
	if (!header.IsValid() || source.format != TextureFormat::RGBA8_UNORM || source.levels != 1)
		return true;

	const TextureCookSettings settings = Resolve(header, defaults);
	Texture cooked;
	if (!Cook(source, settings, cooked, error))
		return false;
	if (cooked.format == TextureFormat::RGBA8_UNORM && cooked.levels == 1 && cooked.width == source.width && cooked.height == source.height)
		return true;

	std::ostringstream out(std::ios::binary);
	if (!Texture::Write(out, cooked, header))
		return error = "can't write the cooked texture", false;
	const std::string text = out.str();
	bytes.assign(text.begin(), text.end());
	return true;
}
