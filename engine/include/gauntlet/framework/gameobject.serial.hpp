#pragma once

#include "gauntlet/framework/gameobject.hpp"

#include <gauntlet/engine/core/asset_registry.hpp>
#include <gauntlet/engine/core/serial.serial.hpp>
#include <gauntlet/engine/core/ecs.serial.hpp>
#include <gauntlet/engine/core/math.serial.hpp>

#include <cereal/external/base64.hpp>
#include <algorithm>

// One scene payload as it's written in the file: its bytes in base64.
struct ScenePayloadData
{
	String name;
	std::string data;
};

template<class Archive>
void serialize(Archive& ar, ScenePayloadData& data)
{
	ar(cereal::make_nvp("name", data.name));
	ar(cereal::make_nvp("data", data.data));
}

// An asset property keeps its path in "text" and the asset's id in "uuid", so it follows the
// asset when it moves.
template<class Archive>
void save(Archive& ar, const GameObjectProperty& data)
{
	ar(cereal::make_nvp("name", data.name));
	ar(cereal::make_nvp("value", data.value));
	ar(cereal::make_nvp("text", data.text));
	if (data.text.rfind("[assets]/", 0) == 0)
	{
		const String uuid = AssetRegistry::PersistentId(data.text);
		if (!uuid.empty())
			ar(cereal::make_nvp("uuid", uuid));
	}
}

template<class Archive>
void load(Archive& ar, GameObjectProperty& data)
{
	ar(cereal::make_nvp("name", data.name));
	ar(cereal::make_nvp("value", data.value));
	ar(cereal::make_nvp("text", data.text));
	String uuid;
	try { ar(cereal::make_nvp("uuid", uuid)); } catch (...) { uuid.clear(); }
	if (!uuid.empty())
		data.text = AssetRegistry::FollowId(uuid, data.text);
}

template<class Archive>
void serialize(Archive& ar, Box3& data)
{
	ar(cereal::make_nvp("min", data.min));
	ar(cereal::make_nvp("max", data.max));
}

template<class Archive>
void save(Archive& ar, const GameObjectData& data)
{
	ar(cereal::make_nvp("name", data.name));
	ar(cereal::make_nvp("className", data.className));
	ar(cereal::make_nvp("entity", data.entity));
	ar(cereal::make_nvp("components", data.components));
	ar(cereal::make_nvp("asset", data.asset));
	// The asset's id too, so the link survives the asset moving.
	const String assetUuid = AssetRegistry::PersistentId(data.asset);
	if (!assetUuid.empty())
		ar(cereal::make_nvp("assetUuid", assetUuid));
	ar(cereal::make_nvp("properties", data.properties));
	if (!data.folder.empty())
		ar(cereal::make_nvp("folder", data.folder));
	ar(cereal::make_nvp("bounds", data.bounds));
	ar(cereal::make_nvp("colliderBounds", data.colliderBounds));
}

template<class Archive>
void load(Archive& ar, GameObjectData& data)
{
	ar(cereal::make_nvp("name", data.name));
	ar(cereal::make_nvp("className", data.className));
	ar(cereal::make_nvp("entity", data.entity));
	ar(cereal::make_nvp("components", data.components));
	// Files written before properties existed have neither field.
	try { ar(cereal::make_nvp("asset", data.asset)); } catch (...) { data.asset.clear(); }
	String assetUuid;
	try { ar(cereal::make_nvp("assetUuid", assetUuid)); } catch (...) { assetUuid.clear(); }
	if (!assetUuid.empty())
		data.asset = AssetRegistry::FollowId(assetUuid, data.asset);
	try { ar(cereal::make_nvp("properties", data.properties)); } catch (...) { data.properties.clear(); }
	// Objects at the top of the hierarchy have no folder field.
	try { ar(cereal::make_nvp("folder", data.folder)); } catch (...) { data.folder.clear(); }
}

template <>
class Serial<Scene>
{
public:
	// Off for the editor's undo snapshots, which don't need the bounds tools read.
	static inline bool writeBounds = true;
	static inline bool writePayloads = true;

	template <class Archive>
	static void Save(Archive& ar, const Scene& data)
	{
		List<GameObjectData> gameObjs;
		gameObjs.reserve(data.m_gameObjects.size());
		for (const auto gameObj : data.m_gameObjects)
		{
			GameObjectData gameObjWrapper;
			gameObjWrapper.name = gameObj->m_name;
			gameObjWrapper.className = gameObj->m_className;
			gameObjWrapper.entity = gameObj->m_entity;
			gameObjWrapper.asset = gameObj->m_asset;
			gameObjWrapper.properties = gameObj->m_properties;
			gameObjWrapper.folder = gameObj->m_folder;
			if (writeBounds)
				gameObj->ComputeBounds(gameObjWrapper.bounds, gameObjWrapper.colliderBounds);

			const auto& cmpPtrs = gameObj->m_entity.GetComponents();
			gameObjWrapper.components.reserve(cmpPtrs.size());
			for (const auto cmpPtr : cmpPtrs)
			{
				gameObjWrapper.components.emplace_back(cmpPtr, [](ComponentBase*) {});
			}
			gameObjs.emplace_back(gameObjWrapper);
		}

		ar(cereal::make_nvp("gameObjects", gameObjs));
		ar(cereal::make_nvp("emptyFolders", data.m_emptyFolders));

		if (writePayloads && !data.m_payloads.empty())
		{
			// By name, so saving the same scene twice writes the same file.
			List<ScenePayloadData> payloads;
			for (const auto& [name, bytes] : data.m_payloads)
				payloads.push_back({ name, cereal::base64::encode(bytes.data(), bytes.size()) });
			std::sort(payloads.begin(), payloads.end(),
				[](const ScenePayloadData& a, const ScenePayloadData& b) { return a.name < b.name; });
			ar(cereal::make_nvp("payloads", payloads));
		}
	}

	template <class Archive>
	static void Load(Archive& ar, Scene& data)
	{
		List<GameObjectData> gameObjs;
		ar(cereal::make_nvp("gameObjects", gameObjs));
		data.m_emptyFolders.clear();
		try { ar(cereal::make_nvp("emptyFolders", data.m_emptyFolders)); } catch (...) { data.m_emptyFolders.clear(); }

		// Text without payloads (the editor's undo history) leaves the scene's own alone.
		List<ScenePayloadData> payloads;
		bool hasPayloads = true;
		try { ar(cereal::make_nvp("payloads", payloads)); } catch (...) { hasPayloads = false; }
		if (hasPayloads)
		{
			data.m_payloads.clear();
			for (const auto& payload : payloads)
			{
				const std::string decoded = cereal::base64::decode(payload.data);
				data.m_payloads[payload.name].assign(decoded.begin(), decoded.end());
			}
		}

		for (const auto& gameObj : gameObjs)
		{
			try
			{
				auto& obj = GameObject::NewFromData(data, gameObj);
				obj.Initialize(gameObj);
			}
			catch (std::exception& e)
			{
				GAUNTLET_LOGW("Failed to load gameobject: {}. {}", gameObj.className, e.what());
			}
		}
	}
};
REGISTER_SERIAL(Scene);