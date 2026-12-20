#pragma once

#include "gauntlet/framework/resources/material.hpp"

#include <gauntlet/engine/core/ecs.hpp>
#include <gauntlet/engine/core/resource.hpp>
#include <gauntlet/engine/containers/list.hpp>

ENUM(ShadowCastingMode, OFF, ON, TWO_SIDED, SHADOWS_ONLY);

class MeshRenderer : public Component<MeshRenderer>
{
public:
	MeshRenderer();

	inline const List<Resource<Material>>& GetMaterials() const { return m_materials; }
	inline SizeType GetMaterialCount() const { return m_materials.size(); }

	inline void AddMaterial(const Resource<Material>& material)
	{
		m_materials.emplace_back(material);
	}

	inline const Resource<Material>& GetMaterial(SizeType index) const
	{
		GAUNTLET_ENSURE(index < m_materials.size());
		return m_materials[index];
	}

	inline void SetMaterial(SizeType index, const Resource<Material>& material)
	{
		GAUNTLET_ENSURE(index < m_materials.size());
		m_materials[index] = material;
	}

	inline void RemoveMaterial(SizeType index)
	{
		GAUNTLET_ENSURE(index < m_materials.size());
		m_materials.erase(m_materials.begin() + index);
	}

	inline ShadowCastingMode GetShadowCastingMode() const { return m_shadowCastingMode; }
	inline void SetShadowCastingMode(ShadowCastingMode mode) { m_shadowCastingMode = mode; }

	inline bool GetReceiveShadows() const { return m_receiveShadows; }
	inline void SetReceiveShadows(bool receiveShadows) { m_receiveShadows = receiveShadows; }

	inline bool GetContributeGI() const { return m_contributeGI; }
	inline void SetContributeGI(bool contributeGI) { m_contributeGI = contributeGI; }

	inline bool GetReceiveGI() const { return m_receiveGI; }
	inline void SetReceiveGI(bool receiveGI) { m_receiveGI = receiveGI; }

	// Runtime-only tint blended over the shaded colour: rgb colour, a amount.
	// Used for hit flashes and to make interactables glow. Not saved with the scene.
	inline const Vec4& GetHighlight() const { return m_highlight; }
	inline void SetHighlight(const Vec4& highlight) { m_highlight = highlight; }

	// Bit mask a render pipeline can filter on, e.g. to outline some renderers. Bit 0 is "default".
	inline u32 GetLayers() const { return m_layers; }
	inline void SetLayers(u32 layers) { m_layers = layers; }

	// Runtime-only material property values for this renderer, over its materials' own values
	// (e.g. a dissolve amount per enemy). Not saved with the scene.
	inline const HashMap<String, Vec4>& GetPropertyOverrides() const { return m_overrides; }
	inline void SetPropertyOverride(const String& name, const Vec4& value) { m_overrides[name] = value; }
	inline void ClearPropertyOverride(const String& name) { auto it = m_overrides.find(name); if (it != m_overrides.end()) m_overrides.erase(it); }
	inline void ClearPropertyOverrides() { m_overrides.clear(); }

private:
	template <typename T>
	friend class Serial;

	template <typename T>
	friend class Inspector;

	List<Resource<Material>> m_materials;

	ShadowCastingMode m_shadowCastingMode = ShadowCastingMode::ON;
	bool m_receiveShadows = true;
	bool m_contributeGI = true;
	bool m_receiveGI = true;

	Vec4 m_highlight = Vec4(0, 0, 0, 0);
	HashMap<String, Vec4> m_overrides;
	u32 m_layers = 1;
};