#pragma once

#include <gauntlet/engine/core/math.hpp>
#include <gauntlet/engine/containers/string.hpp>
#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/containers/hash_map.hpp>
#include <gauntlet/engine/containers/tree.hpp>

#define SKELETON_MAX_BONES 4

// A cache worked out from the data that holds it: copying or moving the holder leaves the copy's
// cache empty, so it is built again from the copy's own data (no pointers into the original).
template <typename T>
struct CopyResetCache
{
	T value{};
	CopyResetCache() {}
	CopyResetCache(const CopyResetCache&) {}
	CopyResetCache& operator=(const CopyResetCache&) { value = T{}; return *this; }
};

class Skeleton
{
public:
	struct Bone
	{
		Mat4 local = Mat4::Identity();
		Mat4 offset = Mat4::Identity();
	};

public:
	Skeleton() {}
	Skeleton(const List<Bone>& bones, const HashMap<String, SizeType>& boneMap, const Tree<String>& boneTree)
		: m_bones(bones)
		, m_boneMap(boneMap)
		, m_boneTree(boneTree)
	{}

	inline const List<Bone>& GetBones() const { return m_bones; }
	inline const HashMap<String, SizeType>& GetBoneMap() const { return m_boneMap; }
	inline const Tree<String>& GetBoneTree() const { return m_boneTree; }

	// The bone tree flattened, parents before their children, built on first use: animating a
	// skeleton walks this list instead of the tree (no lookups by name or node id per bone).
	struct FlatBone
	{
		u32 bone;   // index in GetBones()
		i32 parent; // index in the flat list, -1 for the root
		String name;
	};

	struct Flat
	{
		u64 id = 0; // unique per built list, for caches keyed by skeleton (see Animation)
		List<FlatBone> bones;
	};

	inline const Flat& GetFlat() const
	{
		Flat& flat = m_flat.value;
		if (flat.id != 0)
			return flat;

		static u64 s_nextId = 1;
		flat.id = s_nextId++;
		flat.bones.clear();
		if (m_boneTree.GetRoot() == INVALID_TREENODE_ID)
			return flat;

		m_boneTree.RecurseParam<i32>(-1, m_boneTree.GetRoot(),
			[&](const i32& parent, TreeNodeId, const TreeNode<String>& node)
			{
				const auto it = m_boneMap.find(node.data);
				if (it == m_boneMap.end())
					return parent;
				flat.bones.push_back(FlatBone{ (u32)it->second, parent, node.data });
				return (i32)flat.bones.size() - 1;
			});
		return flat;
	}

private:
	template <typename T>
	friend class Serial;

	template <typename T>
	friend class Resource;

	List<Bone> m_bones;
	HashMap<String, SizeType> m_boneMap;
	Tree<String> m_boneTree;
	mutable CopyResetCache<Flat> m_flat;
};