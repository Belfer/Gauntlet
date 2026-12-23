#pragma once

#include "gauntlet/engine/core/resource.hpp"
#include "gauntlet/engine/core/asset_registry.hpp"
#include "gauntlet/engine/core/asset_header.serial.hpp"

#include "gauntlet/engine/core/serial.serial.hpp"
#include "gauntlet/engine/containers/string.serial.hpp"

#include <cereal/details/traits.hpp>

// A reference is written as { "uuid": "...", "path": "..." }: the id decides, the path is a hint
// for people reading the file and for recovery. A reference to a file without a header yet has
// an empty uuid and is found by path. No reference: both empty. Files from before ids,
// { "storage": 1, "filename": "..." }, still load.
template <typename TData>
class Serial<Resource<TData>>
{
public:
	template<class Archive>
	static void Save(Archive& ar, const Resource<TData>& res)
	{
		String uuid;
		String path;
		if (res.HasReference())
		{
			path = res.GetPath();
			const AssetId id = res.GetId();
			const AssetRecord* rec = AssetRegistry::Find(id);
			if (res.GetOrigin() == ResourceOrigin::MEMORY)
			{
				// Made at runtime and never saved: there is nothing a file could point at.
				GAUNTLET_LOGW("A reference to {} (made at runtime, not saved) can't be written; it's left empty", path);
				path.clear();
			}
			else if (!rec || !rec->legacy)
				uuid = id.ToString();	// includes missing ids, so saving never loses a reference
		}
		ar(cereal::make_nvp("uuid", uuid));
		ar(cereal::make_nvp("path", path));
	}

	template<class Archive>
	static void Load(Archive& ar, Resource<TData>& res)
	{
		String uuid;
		String path;
		if constexpr (cereal::traits::is_text_archive<Archive>::value)
		{
			try
			{
				ar(cereal::make_nvp("uuid", uuid));
			}
			catch (const cereal::Exception&)
			{
				LoadLegacy(ar, res);
				return;
			}
		}
		else
		{
			ar(cereal::make_nvp("uuid", uuid));
		}
		ar(cereal::make_nvp("path", path));

		const AssetId id = AssetId::FromString(uuid);
		if (id.IsValid())
			res = Resource<TData>(id, path);
		else if (!path.empty())
			res = Resource<TData>(path);
		else
			res = Resource<TData>();
	}

private:
	template<class Archive>
	static void LoadLegacy(Archive& ar, Resource<TData>& res)
	{
		int storage = 0;
		ar(cereal::make_nvp("storage", storage));
		String filename;
		if (storage == 1)	// on disk
			ar(cereal::make_nvp("filename", filename));
		res = filename.empty() ? Resource<TData>() : Resource<TData>(filename);
	}
};

REGISTER_SERIAL_T(Resource)
