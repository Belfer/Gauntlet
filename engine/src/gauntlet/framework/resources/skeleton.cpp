#include "gauntlet/framework/resources/skeleton.hpp"
#include "gauntlet/framework/resources/skeleton.serial.hpp"

#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/modules/graphics.hpp>

#include <cereal/archives/json.hpp>
#include <cereal/archives/portable_binary.hpp>
#include <cstring>
#include <fstream>
#include <sstream>

template<>
bool Resource<Skeleton>::Save(const String& filename, const Skeleton& data, const AssetHeader& header)
{
    // Serialize data
    std::ofstream stream(File::GetPath(filename), std::ios::binary);
    if (stream.fail())
        return false;

    AssetFile::WriteBinaryHeader(stream, header);

    cereal::PortableBinaryOutputArchive archive(stream);
    archive(cereal::make_nvp("skeleton", data));

    return true;
}

template<>
bool Resource<Skeleton>::Load(const String& filename, Skeleton& data)
{
    // Deserialize data
    std::ifstream stream(File::GetPath(filename), std::ios::binary);
    if (stream.fail())
        return false;

    // Skips the header; files from before headers have none.
    AssetFile::ReadBinaryHeader(stream, nullptr);

    cereal::PortableBinaryInputArchive archive(stream);
    archive(cereal::make_nvp("skeleton", data));

    return true;
}

template<>
void Resource<Skeleton>::Unload(const Skeleton& data)
{
}