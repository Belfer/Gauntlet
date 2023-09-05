#pragma once

#include "Engine/Graphics.hpp"
#include "Engine/Resource.hpp"
#include <string>
#include <vector>

namespace Engine
{
	class MeshRenderer
	{
	public:
		//inline const std::vector<Resource<Material>>& GetMaterials() const { return m_materials; }
		//
		//inline const Resource<Material>& GetMaterial(std::size_t idx) { return m_materials[idx]; }
		//inline void AddMaterial(const Resource<Material>& material) { m_materials.emplace_back(material); }
		//inline void RemoveMaterial(std::size_t idx) { m_materials.erase(m_materials.begin() + idx); }
		//inline void SetMaterial(std::size_t idx, const Resource<Material>& material) { m_materials[idx] = material; }

	private:
		//std::vector<Resource<Material>> m_materials;
	};
}