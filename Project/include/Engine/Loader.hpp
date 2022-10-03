#pragma once

#include "Engine/Resources.hpp"

#include <ctti/type_id.hpp>

#include <string>

namespace Gaun
{
	class Loader
	{
	public:
		static Resource Load(const std::string& filename);
		static void Unload(Resource resource);

		template<typename TData>
		static bool HasData(Resource resource)
		{
			return HasData(resource, ctti::type_id<TData>());
		}

		template<typename TData>
		static const TData& GetData(Resource resource)
		{
			return *((TData*)GetData(resource, ctti::type_id<TData>()));
		}

	private:
		static bool HasData(Resource resource, ctti::type_id_t type);
		static void* GetData(Resource resource, ctti::type_id_t type);
	};
}