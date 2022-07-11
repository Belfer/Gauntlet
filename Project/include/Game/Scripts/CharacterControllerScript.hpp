#pragma once

#include "Framework/Scripts/ModelScript.hpp"

#include "Framework/Script.hpp"
#include "Core/Math.hpp"

enum struct CharacterPart
{
	LEFT_ARM = 0,
	RIGHT_ARM = 1,
	BODY = 2,
	HEAD = 3,
	HAT = 4,
	MELEE = 5,
	RANGE = 6,
	PROJECTILE = 7
};

enum struct CharacterState
{
	IDLE,
	MOVING,
	MELEE,
	RANGE,
	HURT
};

class CharacterControllerScript final : public Metro::Script
{
public:
	void Start() override;
	void Update(Metro::f32 dt) override;

	void Move(const Metro::vec3& move, const Metro::vec3& forward, Metro::f32 dt);
	void MeleeAttack();
	void RangeAttack();

	void TakeDamage(Metro::f32 dmg);

	void BindModel(CharacterPart part, const std::string& name);

	void SetProjectileFlags(Metro::i32 collisionFlags, Metro::i32 colliderFlags);

private:
	void SetState(CharacterState state);

	void ResetTransforms();
	void AnimateIdle(Metro::f32 dt);
	void AnimateMoving(Metro::f32 dt);
	void AnimateMelee(Metro::f32 dt);
	void AnimateRange(Metro::f32 dt);
	void AnimateHurt(Metro::f32 dt);

	void SpawnMelee();
	void SpawnRange();

	Metro::Model& GetModel(CharacterPart part);

	std::string m_CharacterParts[8];

	CharacterState m_State = CharacterState::IDLE;
	CharacterState m_PrevState = CharacterState::IDLE;
	Metro::f32 m_AnimTimer = 0.f;
	Metro::f32 m_AnimDir = 1.f;

	Metro::i32 m_CollisionFlags = 0;
	Metro::i32 m_ColliderFlags = 0;

	Metro::vec3 m_OriginalTint;
};