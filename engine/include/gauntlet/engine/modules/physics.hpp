#pragma once

#include "gauntlet/engine/core/type.hpp"
#include "gauntlet/engine/core/math.hpp"
#include "gauntlet/engine/core/macros.hpp"

using PhysicsHandle = u64;
constexpr PhysicsHandle PHYSICS_INVALID_HANDLE = -1;

ENUM(ColliderShape, PLANE, BOX, SPHERE, CAPSULE, MESH);
ENUM(ColliderAxis, AXIS_X, AXIS_Y, AXIS_Z);

ENUM(ColliderFlags,
	DYNAMIC = GAUNTLET_BIT(0),
	STATIC = GAUNTLET_BIT(1),
	KINEMATIC = GAUNTLET_BIT(2),
	CHARACTER = GAUNTLET_BIT(5),
);

ENUM(CollisionFlags,
	DEFAULT = GAUNTLET_BIT(1),
	STATIC = GAUNTLET_BIT(2),
	KINEMATIC = GAUNTLET_BIT(3),
	DEBRIS = GAUNTLET_BIT(4),
	TRIGGER = GAUNTLET_BIT(5),
	CHARACTER = GAUNTLET_BIT(6),
	ALL = -1
);

struct CastHitResult
{
	bool hasHit = false;

	u64 id = 0;
	Vec3 point = Vec3(0, 0, 0);
	Vec3 normal = Vec3(0, 0, 0);
};

struct ColliderInfo
{
	// User data
	u64 id = 0;

	// Common
	ColliderFlags colliderFlags = ColliderFlags::STATIC;
	CollisionFlags collisionGroup = CollisionFlags::STATIC;
	CollisionFlags collisionMask = CollisionFlags::ALL ^ CollisionFlags::STATIC;

	Mat4 matrix = Mat4::Identity();
	bool isObject = false;

	ColliderShape shape = ColliderShape::BOX;
	
	// Plane info
	Vec3 normal = Vec3(0, 1, 0);
	f32 constant = 1;

	// Box info
	Vec3 center = Vec3(0, 0, 0);
	Vec3 size = Vec3(1, 1, 1);

	// Sphere info
	f32 radius = 1;

	// Capsule info
	f32 height = 1;
	ColliderAxis axis = ColliderAxis::AXIS_Y;

	// Mesh info
	Vec3 scale = Vec3(1, 1, 1);
	bool isConcave = false;
	List<Vec3> vertices;
	// The vertices are already in the collider's space (Y-up, scaled). Otherwise they're a mesh
	// file's raw Z-up vertices, turned Y-up and multiplied by scale.
	bool verticesInColliderSpace = false;
};

struct RigidBodyInfo
{
	// User data
	u64 id = 0;

	Mat4 matrix = Mat4::Identity();
	PhysicsHandle collider = PHYSICS_INVALID_HANDLE;
};

struct CharacterControllerInfo
{
	// User data
	u64 id = 0;

	ColliderFlags colliderFlags = ColliderFlags::STATIC;
	CollisionFlags collisionGroup = CollisionFlags::CHARACTER;
	CollisionFlags collisionMask = CollisionFlags::DEFAULT | CollisionFlags::STATIC | CollisionFlags::CHARACTER;

	Mat4 matrix = Mat4::Identity();

	Vec3 offset = Vec3(0, 0, 0);
	Vec3 up = Vec3(0, 1, 0);

	f32 width = 0.5f;
	f32 height = 1.8f;

	f32 stepHeight = 0.35f;
};

// An axis-aligned box in world space.
struct PhysicsBox
{
	Vec3 min = Vec3(0, 0, 0);
	Vec3 max = Vec3(0, 0, 0);
};

class Physics
{
public:
	static void Tick();

	static void SetDebugDraw(bool enabled);
	static void DebugDraw();

	static CastHitResult RayCast(const Vec3& origin, const Vec3& direction, f32 distance, CollisionFlags group = CollisionFlags::DEFAULT, CollisionFlags mask = CollisionFlags::ALL);
	static List<CastHitResult> RayCastAll(const Vec3& origin, const Vec3& direction, f32 distance, CollisionFlags group = CollisionFlags::DEFAULT, CollisionFlags mask = CollisionFlags::ALL);
	static CastHitResult SphereCast(const Vec3& origin, const Vec3& direction, f32 distance, f32 radius, CollisionFlags group = CollisionFlags::DEFAULT, CollisionFlags mask = CollisionFlags::ALL);
	static List<CastHitResult> SphereCastAll(const Vec3& origin, const Vec3& direction, f32 distance, f32 radius, CollisionFlags group = CollisionFlags::DEFAULT, CollisionFlags mask = CollisionFlags::ALL);

	static PhysicsHandle CreateCollider(const ColliderInfo& info);
	static void DestroyCollider(const PhysicsHandle collider);
	static Mat4 GetColliderMatrix(const PhysicsHandle collider);
	static void SetColliderMatrix(const PhysicsHandle collider, const Mat4& matrix);
	// The Pose versions take position and rotation directly: no matrix to build or decompose.
	static void SetColliderPose(const PhysicsHandle collider, const Vec3& position, const Quat& rotation);

	static PhysicsHandle CreateRigidBody(const RigidBodyInfo& info);
	static void DestroyRigidBody(const PhysicsHandle rigidBody);
	static Mat4 GetRigidBodyMatrix(const PhysicsHandle rigidBody);
	static void GetRigidBodyPose(const PhysicsHandle rigidBody, Vec3& position, Quat& rotation);
	static void SetRigidBodyMatrix(const PhysicsHandle rigidBody, const Mat4& matrix, bool forceAwake = true);

	static PhysicsHandle CreateCharacterController(const CharacterControllerInfo& info);
	static void DestroyCharacterController(const PhysicsHandle characterController);
	static Mat4 GetCharacterControllerMatrix(const PhysicsHandle characterController);
	static void SetCharacterControllerMatrix(const PhysicsHandle characterController, const Mat4& matrix);
	static void GetCharacterControllerPose(const PhysicsHandle characterController, Vec3& position, Quat& rotation);
	static void SetCharacterControllerPose(const PhysicsHandle characterController, const Vec3& position, const Quat& rotation);
	static void SetCharacterControllerMove(const PhysicsHandle characterController, const Vec3& move);
	static void SetCharacterControllerVelocity(const PhysicsHandle characterController, const Vec3& velocity);
	static void SetCharacterControllerRotation(const PhysicsHandle characterController, const Quat& rotation);
	static void CharacterControllerApplyImpulse(const PhysicsHandle characterController, const Vec3& impulse);
	// Not solid: the capsule still stands on the level but other characters pass through it
	// (and casts for characters miss it), like a body lying on the floor.
	static void SetCharacterControllerSolid(const PhysicsHandle characterController, bool solid);

	// --- Level geometry, for navigation ---
	// The world-space triangles of every collider in the static group (the level and props a
	// script may move, not rigid bodies or characters), three indices each. With a box, only the
	// colliders whose bounds overlap it. Boxes are exact; other convex shapes are their hull.
	static void GetStaticTriangles(List<Vec3>& vertices, List<u32>& indices, const PhysicsBox* within = nullptr);
	// The bounds of every static collider together; false when there are none.
	static bool GetStaticBounds(PhysicsBox& bounds);
	// Each static collider's id and bounds (for diagnostics: what stretches the level's bounds).
	static void GetStaticBoxes(List<std::pair<u64, PhysicsBox>>& boxes);
	// Where static colliders were added, removed or moved since the last call (both the old and
	// the new place of a moved one), then forgets them. True when there were too many to list:
	// treat everything as changed.
	static bool ConsumeStaticChanges(List<PhysicsBox>& changes);

private:
	friend class Runtime;

	static void Initialize();
	static void Shutdown();
};

// Proposition to encapsulate handles in wrapper class for ease of use and more OO friendly code
// The following code would work exactly as calling them from Physics
//class PhysicsCollider
//{
//public:
//	void Create(const ColliderInfo& info) const { Physics::CreateCollider(info); }
//	void Destroy(PhysicsCollider collider) const;
//
//	const Mat4& GetMatrix() const;
//  void SetMatrix(const Mat4& matrix) const;
//	
//private:
//	PhysicsHandle m_collider;
//};