#include "gauntlet/framework/resources/texture.hpp"
#include "gauntlet/framework/resources/texture.serial.hpp"

#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/log.hpp>
#include <gauntlet/engine/core/texture_codec.hpp>
#include <gauntlet/engine/modules/graphics.hpp>

#include <cereal/archives/json.hpp>
#include <cereal/archives/portable_binary.hpp>
#include <cstring>
#include <fstream>
#include <sstream>

bool Texture::Write(std::ostream& stream, const Texture& data, const AssetHeader& header)
{
    // Format and levels follow the pixels in version 2, written only when they aren't the
    // imported form, so plain textures stay version 1.
    const bool cooked = data.format != TextureFormat::RGBA8_UNORM || data.levels > 1;
    AssetHeader written = header;
    written.version = cooked ? Texture::COOKED_VERSION : 1;
    if (written.type.empty())
        written.type = "Texture";
    AssetFile::WriteBinaryHeader(stream, written);

    cereal::PortableBinaryOutputArchive archive(stream);
    archive(cereal::make_nvp("texture", data));
    if (cooked)
    {
        const i32 format = static_cast<i32>(static_cast<TextureFormat::Value>(data.format));
        archive(format, data.levels);
    }
    return static_cast<bool>(stream);
}

bool Texture::Read(std::istream& stream, Texture& data, AssetHeader* header)
{
    if (stream.fail())
        return false;

    // Skips the header; files from before headers have none.
    AssetHeader read;
    const bool hasHeader = AssetFile::ReadBinaryHeader(stream, &read);
    if (header)
        *header = read;

    try
    {
        cereal::PortableBinaryInputArchive archive(stream);
        archive(cereal::make_nvp("texture", data));
        data.format = TextureFormat::RGBA8_UNORM;
        data.levels = 1;
        if (hasHeader && read.version >= Texture::COOKED_VERSION)
        {
            i32 format = 0;
            archive(format, data.levels);
            data.format = TextureFormat(format);
        }
    }
    catch (std::exception&)
    {
        return false;
    }
    return data.width > 0 && data.height > 0 && data.levels >= 1
        && data.pixels.size() >= TextureCodec::Bytes(data.format, data.width, data.height, data.levels);
}

template<>
bool Resource<Texture>::Save(const String& filename, const Texture& data, const AssetHeader& header)
{
    std::ofstream stream(File::GetPath(filename), std::ios::binary);
    if (stream.fail())
        return false;
    return Texture::Write(stream, data, header);
}

template<>
bool Resource<Texture>::Load(const String& filename, Texture& data)
{
    InputFile streamFile = File::Open(filename);
    if (!Texture::Read(streamFile.Stream(), data))
    {
        GAUNTLET_LOGE("{}: not a texture, or its data is shorter than its size says", filename);
        return false;
    }

    // A device without the cooked format gets it decoded (ARM GPUs have no BC formats).
    if (TextureCodec::IsCompressed(data.format) && !Graphics::IsFormatSupported(data.format))
    {
        List<u8> rgba;
        if (!TextureCodec::Decode(data.format, data.width, data.height, data.levels, data.pixels, rgba))
            return false;
        data.pixels = std::move(rgba);
        data.format = TextureFormat::RGBA8_UNORM;
    }

    // Build graphic components
    TextureInfo textureInfo;
    textureInfo.width = data.width;
    textureInfo.height = data.height;
    textureInfo.format = data.format;
    textureInfo.flags = TextureFlags::SHADER_RESOURCE;
    textureInfo.mipLevels = static_cast<u32>(data.levels);

    BufferData bufferData;
    bufferData.dataSize = static_cast<u32>(data.pixels.size());
    bufferData.pData = data.pixels.data();

    data.m_texture = Graphics::CreateTexture(textureInfo, bufferData);

    return true;
}

template<>
void Resource<Texture>::Unload(const Texture& data)
{
    Graphics::DestroyTexture(data.m_texture);
}