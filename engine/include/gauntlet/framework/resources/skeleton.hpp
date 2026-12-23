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

	// A named point on a bone to attach things to (a weapon in the hand), as in Unreal: an
	// offset from the bone, made in the skeleton's view of the Asset Editor. Sockets are ours,
	// not the model's: reimporting the model keeps them.
	struct Socket
	{
		String name;
		String bone;
		Vec3 position = Vec3(0, 0, 0);
		Quat rotation = Quat(0, 0, 0, 1);
		Vec3 scale = Vec3(1, 1, 1);

		Mat4 GetLocalMatrix() const { return Mat4::TRS(position, rotation, scale); }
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

	// The bone's name for an index into GetBones(); "" if there is none.
	const String& GetBoneName(SizeType index) const;
	// The bone's parent's name; "" for the root.
	String GetParentName(const String& bone) const;

	inline const List<Socket>& GetSockets() const { return m_sockets; }
	inline List<Socket>& GetSockets() { return m_sockets; }
	inline void SetSockets(const List<Socket>& sockets) { m_sockets = sockets; }
	const Socket* FindSocket(const String& name) const;

	// Which form the file is in: JSON text (the default, easy to read and write by hand or by
	// AI) or compact binary (for imported rigs; "Binary Imported Animations" in the game
	// settings). Loading sets it and saving keeps it, so a file stays in the form it was made in.
	inline bool IsBinaryFile() const { return m_binaryFile; }
	inline void SetBinaryFile(bool binary) { m_binaryFile = binary; }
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
	List<Socket> m_sockets;
	bool m_binaryFile = false;
	mutable CopyResetCache<Flat> m_flat;
};