#pragma once

#include "Engine/Graphics.hpp"
#include "Engine/Resource.hpp"
#include <string>

namespace Engine
{
	class MeshFilter
	{
	public:
		inline const Mesh& GetMesh() const { return m_mesh; }
		inline void SetMesh(const Mesh& mesh) { m_mesh = mesh; }

	private:
		Mesh m_mesh;
	};
}