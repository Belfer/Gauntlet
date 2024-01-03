#pragma once

#include "Engine/Core/Resource.hpp"

#include <cereal/types/string.hpp>
#include <cereal/cereal.hpp>

namespace cereal
{
	/*template<class Archive, typename TData>
	void save(Archive& archive, const Engine::Resource<TData>& data)
	{
		archive(cereal::make_nvp("hash", data.GetHash()));
		archive(cereal::make_nvp("valid", data.IsValid()));

		if (data.IsValid())
		{
			archive(cereal::make_nvp("filename", data.GetFilename()));
			//archive(cereal::make_nvp("storage", data.GetStorageType()));
			//if (data.GetStorageType() == Engine::ResourceStorage::MEMORY)
			//{
			//	archive(cereal::make_nvp("data", data.GetData()));
			//}
		}
	}

	template<class Archive, typename TData>
	void load(Archive& archive, Engine::Resource<TData>& data)
	{
		std::size_t hash;
		bool valid;
		
		archive(cereal::make_nvp("hash", hash));
		archive(cereal::make_nvp("valid", valid));

		if (valid)
		{
			std::string filename;
			//Engine::ResourceStorage storage;
			//TData data;

			archive(cereal::make_nvp("filename", filename));
			//archive(cereal::make_nvp("storage", storage));
			//if (storage == Engine::ResourceStorage::MEMORY)
			//{
			//	archive(cereal::make_nvp("data", data));
			//}

			data = Resource<TData>(filename);
		}
	}*/
}