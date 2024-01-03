#pragma once

#include "Engine/Core/Resource.hpp"

class MeshFilter
{
public:
	inline const Resource& GetMesh() const { return m_mesh; }
	inline void SetMesh(const Resource& mesh) { m_mesh = mesh; }

private:
	Resource m_mesh;
};