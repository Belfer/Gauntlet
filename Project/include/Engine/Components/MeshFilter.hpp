#pragma once

#include <string>

namespace Engine
{
	class MeshFilter
	{
	public:
		inline int GetMesh() const { return m_mesh; }
		inline void SetMesh(int mesh) { m_mesh = mesh; }

	private:
		int m_mesh = -1;
	};
}