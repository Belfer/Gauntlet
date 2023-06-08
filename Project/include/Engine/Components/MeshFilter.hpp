#pragma once

#include "Engine/Graphics.hpp"
#include "Engine/Resource.hpp"
#include <string>

namespace Engine
{
	class MeshFilter
	{
	public:
		inline const Resource<Model>& GetMesh() const { return m_mesh; }
		inline void SetMesh(const Resource<Model>& mesh) { m_mesh = mesh; }

	private:
		Resource<Model> m_mesh;
	};
}