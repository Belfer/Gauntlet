#include "Game/Scripts/CharacterControllerScript.hpp"

#include <Framework/Scripts/Transform3DScript.hpp>
#include <Framework/Scripts/ModelScript.hpp>
#include <Framework/Scripts/Body3DScript.hpp>

#include "Game/Scripts/ProjectileScript.hpp"
#include "Game/Scripts/HealthScript.hpp"
#include "Game/Scripts/CollisionFlags.hpp"

using namespace Metro;

void CharacterControllerScript::Start()
{
	m_OriginalTint = GetModel(CharacterPart::BODY).albedo;
}

void CharacterControllerScript::Update(f32 dt)
{
	ResetTransforms();

	switch (m_State)
	{
	case CharacterState::IDLE: AnimateIdle(dt); break;
	case CharacterState::MOVING: AnimateMoving(dt); break;
	case CharacterState::MELEE: AnimateMelee(dt); break;
	case CharacterState::RANGE: AnimateRange(dt); break;
	case CharacterState::HURT: AnimateHurt(dt); break;
	}

	m_PrevState = m_State;
}

void CharacterControllerScript::Move(const vec3& move, const vec3& forward, f32 dt)
{
	auto& body = GetGameObject().GetScript<Body3DScript>();

	if (m_State == CharacterState::HURT)
	{
		body.SetVelocity(vec3(0.f));
		return;
	}

	body.SetVelocity(vec3(move.x, 0.f, move.z));

	auto& trx = GetGameObject().GetScript<Transform3DScript>();
	quat rot = Math::LookAt(forward, vec3(0.f, 1.f, 0.f));
	trx.SetRotation(Math::SmoothSlerp(trx.GetRotation(), rot, 0.999999f, dt));

	if (!(m_State == CharacterState::IDLE || m_State == CharacterState::MOVING))
		return;

	if (Math::SqLength(move) == 0)
		SetState(CharacterState::IDLE);
	else
		SetState(CharacterState::MOVING);
}

void CharacterControllerScript::MeleeAttack()
{
	if (!(m_State == CharacterState::IDLE || m_State == CharacterState::MOVING))
		return;

	SetState(CharacterState::MELEE);
}

void CharacterControllerScript::RangeAttack()
{
	if (!(m_State == CharacterState::IDLE || m_State == CharacterState::MOVING))
		return;

	SetState(CharacterState::RANGE);
}

void CharacterControllerScript::TakeDamage(Metro::f32 dmg)
{
	auto& health = GetGameObject().GetScript<HealthScript>();
	health.SetHealth(health.GetHealth() - dmg);

	SetState(CharacterState::HURT);
}

void CharacterControllerScript::BindModel(CharacterPart part, const std::string& name)
{
	m_CharacterParts[(i32)part] = name;
}

void CharacterControllerScript::SetProjectileFlags(i32 collisionFlags, i32 colliderFlags)
{
	m_CollisionFlags = collisionFlags;
	m_ColliderFlags = colliderFlags;
}

void CharacterControllerScript::SetState(CharacterState state)
{
	if (m_State != m_PrevState)
		return;

	if (m_State != state)
	{
		m_State = state;
		m_AnimTimer = 0.f;
	}
}

void CharacterControllerScript::ResetTransforms()
{
	GetModel(CharacterPart::LEFT_ARM).transform = mat4(1.f);
	GetModel(CharacterPart::RIGHT_ARM).transform = mat4(1.f);

	GetModel(CharacterPart::MELEE).transform = Math::Scale(vec3(0.1f));
	GetModel(CharacterPart::RANGE).transform = Math::Scale(vec3(0.1f));
	GetModel(CharacterPart::PROJECTILE).transform = Math::Scale(vec3(0.1f));
}

void CharacterControllerScript::AnimateIdle(f32 dt)
{
	static const mat4 PoseA = Math::Translate(vec3(0.f, 0.f, 0.f));
	static const mat4 PoseB = Math::Translate(vec3(0.f, 0.05f, 0.f));

	auto& model = GetGameObject().GetScript<ModelScript>();

	auto& leftArm = GetModel(CharacterPart::LEFT_ARM);
	auto& rightArm = GetModel(CharacterPart::RIGHT_ARM);

	m_AnimTimer += m_AnimDir * dt;

	leftArm.transform = Math::Interpolate(PoseA, PoseB, m_AnimTimer);
	rightArm.transform = Math::Interpolate(PoseA, PoseB, m_AnimTimer);

	if (m_AnimTimer <= 0.f || m_AnimTimer >= 1.f)
		m_AnimDir *= -1.f;
}

void CharacterControllerScript::AnimateMoving(f32 dt)
{
	static const mat4 LeftArmPoseA = Math::RotateAround(Math::FromAngles(vec3(-30.f, 0, -10.f)), vec3(0.f, 0.75f, 0.f));
	static const mat4 LeftArmPoseB = Math::RotateAround(Math::FromAngles(vec3(30.f, 0, -10.f)), vec3(0.f, 0.75f, 0.f));

	static const mat4 RightArmPoseA = Math::RotateAround(Math::FromAngles(vec3(30.f, 0, 10.f)), vec3(0.f, 0.75f, 0.f));
	static const mat4 RightArmPoseB = Math::RotateAround(Math::FromAngles(vec3(-30.f, 0, 10.f)), vec3(0.f, 0.75f, 0.f));

	auto& model = GetGameObject().GetScript<ModelScript>();

	auto& leftArm = GetModel(CharacterPart::LEFT_ARM);
	auto& rightArm = GetModel(CharacterPart::RIGHT_ARM);

	m_AnimTimer += m_AnimDir * dt * 5.f;

	leftArm.transform = Math::Interpolate(LeftArmPoseA, LeftArmPoseB, m_AnimTimer);
	rightArm.transform = Math::Interpolate(RightArmPoseA, RightArmPoseB, m_AnimTimer);

	if (m_AnimTimer <= 0.f || m_AnimTimer >= 1.f)
		m_AnimDir *= -1.f;
}

void CharacterControllerScript::AnimateMelee(f32 dt)
{
	static const mat4 RightArmPoseA = Math::RotateAround(Math::FromAngles(vec3(-120.f, 45, 0.f)), vec3(0.1f, 0.75f, 0.f));
	static const mat4 RightArmPoseB = Math::RotateAround(Math::FromAngles(vec3(-100.f, -80.f, 0.f)), vec3(0.1f, 0.75f, 0.f));

	static const mat4 MeleePoseA = RightArmPoseA * Math::Transform(vec3(0.9f, -0.4f, 0.f), Math::FromAngles(vec3(0.f, 190.f, 210.f)), vec3(1.f));
	static const mat4 MeleePoseB = RightArmPoseB * Math::Transform(vec3(0.9f, -0.4f, 0.f), Math::FromAngles(vec3(0.f, 190.f, 210.f)), vec3(1.f));

	auto& rightArm = GetModel(CharacterPart::RIGHT_ARM);
	auto& melee = GetModel(CharacterPart::MELEE);

	m_AnimTimer += dt * 5.0f;
	rightArm.transform = Math::Interpolate(RightArmPoseA, RightArmPoseB, m_AnimTimer);
	melee.transform = Math::Interpolate(MeleePoseA, MeleePoseB, m_AnimTimer);

	if (m_AnimTimer >= 1.f)
	{
		SetState(CharacterState::IDLE);
		SpawnMelee();
	}
}

void CharacterControllerScript::AnimateRange(f32 dt)
{
	static const mat4 LeftArmPoseA = Math::RotateAround(Math::FromAngles(vec3(-60.f, 30, 0.f)), vec3(-0.1f, 0.75f, 0.f));
	static const mat4 LeftArmPoseB = Math::RotateAround(Math::FromAngles(vec3(-60.f, 40.f, 0.f)), vec3(-0.1f, 0.75f, 0.f));

	static const mat4 RightArmPoseA = Math::RotateAround(Math::FromAngles(vec3(-90.f, -20, 0.f)), vec3(0.1f, 0.5f, 0.f));
	static const mat4 RightArmPoseB = Math::RotateAround(Math::FromAngles(vec3(-90.f, -30.f, 0.f)), vec3(0.1f, 0.5f, 0.f));

	static const mat4 RangePoseA = RightArmPoseA * Math::Transform(vec3(0.25f, 0.05f, 0.f), Math::FromAngles(vec3(90.f, 0.f, 20.f)), vec3(2.f));
	static const mat4 RangePoseB = RightArmPoseB * Math::Transform(vec3(0.25f, 0.15f, 0.f), Math::FromAngles(vec3(90.f, 0.f, 30.f)), vec3(2.f));

	auto& leftArm = GetModel(CharacterPart::LEFT_ARM);
	auto& rightArm = GetModel(CharacterPart::RIGHT_ARM);
	auto& range = GetModel(CharacterPart::RANGE);

	m_AnimTimer += dt * 5.0f;
	leftArm.transform = Math::Interpolate(LeftArmPoseA, LeftArmPoseB, m_AnimTimer);
	rightArm.transform = Math::Interpolate(RightArmPoseA, RightArmPoseB, m_AnimTimer);
	range.transform = Math::Interpolate(RangePoseA, RangePoseB, m_AnimTimer);

	if (m_AnimTimer >= 1.f)
	{
		SetState(CharacterState::IDLE);
		SpawnRange();
	}
}

void CharacterControllerScript::AnimateHurt(f32 dt)
{
	auto& leftArm = GetModel(CharacterPart::LEFT_ARM);
	auto& rightArm = GetModel(CharacterPart::RIGHT_ARM);
	auto& body = GetModel(CharacterPart::BODY);
	auto& head = GetModel(CharacterPart::HEAD);
	auto& hat = GetModel(CharacterPart::HAT);

	m_AnimTimer += dt * 5.f;

	vec3 col = Math::Lerp(vec3(0.f, 0.f, 0.f), m_OriginalTint, m_AnimTimer);
	leftArm.albedo = col;
	rightArm.albedo = col;
	body.albedo = col;
	head.albedo = col;
	hat.albedo = col;

	if (m_AnimTimer >= 1.f)
		SetState(CharacterState::IDLE);
}

void CharacterControllerScript::SpawnMelee()
{
	auto projectile = GetGameObject().GetGameObjectManager().CreateGameObject();
	{
		auto& parentTrx = GetGameObject().GetScript<Transform3DScript>();
		auto& trx = projectile.AddScript<Transform3DScript>();
		trx.SetPosition(parentTrx.GetPosition() + vec3(0.f, 0.75f, 0.f));
		trx.SetRotation(parentTrx.GetRotation());

		auto& body = projectile.AddScript<Body3DScript>();
		body.SetType(Body3DType::KINEMATIC);
		body.SetSize(vec3(1.0f));
		body.SetCollisionFlags(m_CollisionFlags, m_ColliderFlags);

		auto& proj = projectile.AddScript<ProjectileScript>();
		vec3 forward = parentTrx.GetRotation() * vec3(0.f, 0.f, 1.f);
		proj.SetLifetime(0.05f);
		proj.SetVelocity(forward * 50.f);
		proj.SetDamage(10.f);
		proj.SetOrigin(GetGameObject());
	}
}

void CharacterControllerScript::SpawnRange()
{
	auto& model = GetModel(CharacterPart::PROJECTILE);
	model.modelHandle;

	auto projectile = GetGameObject().GetGameObjectManager().CreateGameObject();
	{
		auto& parentTrx = GetGameObject().GetScript<Transform3DScript>();
		auto& trx = projectile.AddScript<Transform3DScript>();
		trx.SetPosition(parentTrx.GetPosition() + vec3(0.f, 0.75f, 0.f));
		trx.SetRotation(parentTrx.GetRotation());

		auto& body = projectile.AddScript<Body3DScript>();
		body.SetType(Body3DType::KINEMATIC);
		body.SetSize(vec3(0.25f));
		body.SetCollisionFlags(m_CollisionFlags, m_ColliderFlags);

		model.transform = Math::Scale(vec3(1.f));
		auto& mod = projectile.AddScript<ModelScript>();
		mod.AddModel("Projectile", model);

		auto& proj = projectile.AddScript<ProjectileScript>();
		vec3 forward = parentTrx.GetRotation() * vec3(0.f, 0.f, 1.f);
		proj.SetVelocity(forward * 50.f);
		proj.SetDamage(10.f);
		proj.SetOrigin(GetGameObject());
	}
}

Model& CharacterControllerScript::GetModel(CharacterPart part)
{
	auto& model = GetGameObject().GetScript<ModelScript>();
	return model.GetModel(m_CharacterParts[(i32)part]);
}
