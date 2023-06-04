#pragma once

#include <string>
#include <vector>

namespace Engine
{
	class MeshRenderer
	{
	public:
		inline const std::vector<int>& GetMaterials() const { return m_materials; }
		
		inline void AddMaterial(int material) { m_materials.emplace_back(material); }
		inline void RemoveMaterial(std::size_t idx) { m_materials.erase(m_materials.begin() + idx); }
		inline void SetMaterial(std::size_t idx, int material) { m_materials[idx] = material; }

	private:
		std::vector<int> m_materials;
	};
}