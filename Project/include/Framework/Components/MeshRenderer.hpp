#pragma once

#include "Engine/Resource.hpp"

namespace Engine
{
	class MeshRenderer
	{
	public:
		inline const Resource& GetMaterial() const { return m_material; }
		inline void SetMaterial(const Resource& material) { m_material = material; }

	private:
		Resource m_material;
	};
}