#pragma once

#include <gauntlet/engine/core/math.hpp>
#include <gauntlet/engine/containers/string.hpp>
#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/containers/hash_map.hpp>
#include <gauntlet/engine/containers/tree.hpp>

#define SKELETON_MAX_BONES 4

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
};