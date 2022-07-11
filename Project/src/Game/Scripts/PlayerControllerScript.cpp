#include "Game/Scripts/PlayerControllerScript.hpp"

#include <Framework/InputSystem.hpp>
#include <Framework/Camera.hpp>
#include <Framework/Scripts/Transform3DScript.hpp>
#include <Framework/Scripts/Body3DScript.hpp>

#include "Game/Scripts/CharacterControllerScript.hpp"
#include "Game/Scripts/HealthScript.hpp"
#include "Game/Scripts/CollisionFlags.hpp"
#include "Game/Scripts/KeyScript.hpp"
#include "Game/Scripts/TreasureScript.hpp"
#include "Game/Scripts/PotionScript.hpp"
#include "Game/Levels/LevelMenu.hpp"

#include <imgui.h>

using namespace Metro;

void PlayerControllerScript::Start()
{
	auto& charController = GetGameObject().GetScript<CharacterControllerScript>();
	charController.SetProjectileFlags(PLAYER_COLLISION_FLAGS, PLAYER_COLLIDER_FLAGS);

	auto& body = GetGameObject().GetScript<Body3DScript>();
	body.SetCollisionCallback(std::bind(&PlayerControllerScript::OnCollision, this, std::placeholders::_1));
}

static bool Intersects(vec3& p, const vec3& po, const vec3& pn, const vec3& ro, const vec3& rd)
{
	p = vec3(0.f);
	f32 denom = Math::Dot(pn, rd);
	f32 ep = 0.0001f;
	if (glm::abs(denom) > ep)
	{
		float t = Math::Dot(po - ro, pn) / denom;
		if (t >= 0.f)
		{
			p = ro + rd * t;
			return true;
		}
	}
	return false;
}

void PlayerControllerScript::Update(f32 dt)
{
	auto& health = GetGameObject().GetScript<HealthScript>();

	auto& io = ImGui::GetIO();
	ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 1.0f), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
	ImGui::SetNextWindowSize(ImVec2(200, 50));
	ImGui::Begin("Player", 0, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground);
	ImGui::Text("Health: %f", health.GetHealth());
	ImGui::Text("Score: %f", m_Score);
	ImGui::End();

	if (m_HasTreasure || health.GetHealth() <= 0.f)
		GetGameObject().GetApplication().SetLevel(new LevelMenu());

	auto& input = GetGameObject().GetInputSystem();
	auto& trx = GetGameObject().GetScript<Transform3DScript>();
	auto& charController = GetGameObject().GetScript<CharacterControllerScript>();

	vec3 move = vec3(0.f);
	vec3 forward = trx.GetRotation() * vec3(0.f, 0.f, 1.f);

	// Get mouse ray and hit on z = 0
	vec2 size = GetGameObject().GetWindow().GetSize();
	vec2 mousePos = input.GetActionVec2("MousePos");
	mousePos.x = ((mousePos.x / size.x) - 0.5f) * 2.f;
	mousePos.y = ((mousePos.y / size.y) - 0.5f) * 2.f;

	mat4 invVP = glm::inverse(GetGameObject().GetCamera().GetViewProjection());
	vec4 screenPos = vec4(mousePos.x, -mousePos.y, 1.0f, 1.0f);
	vec4 worldPos = invVP * screenPos;
	vec3 dir = Math::Normalize(vec3(worldPos));
	vec3 pos = GetGameObject().GetCamera().GetPosition();
	vec3 p = vec3(0.f);
	if (Intersects(p, vec3(0.f), vec3(0.f, -1.f, 0.f), pos, dir))
	{
		forward = p - trx.GetPosition();
		forward.y = 0.f;
		forward = Math::Normalize(forward);
	}

	// Get player movement
	move.x += input.GetActionBool("MovementX+");
	move.x -= input.GetActionBool("MovementX-");
	move.z += input.GetActionBool("MovementZ+");
	move.z -= input.GetActionBool("MovementZ-");
	if (Math::SqLength(move) > 0)
	{
		move = Math::Normalize(move);
	}
	
	charController.Move(move * m_MoveSpeed, forward, dt);
	
	if (input.GetActionBool("MeleeAttack"))
		charController.MeleeAttack();
	
	if (input.GetActionBool("RangeAttack"))
		charController.RangeAttack();
}

void PlayerControllerScript::OnCollision(Metro::GameObject other)
{
	if (other.HasScript<KeyScript>())
	{
		m_HasKey = true;
		other.DestroySelf();
	}

	if (other.HasScript<TreasureScript>())
	{
		m_HasTreasure = true;
		other.DestroySelf();
	}

	if (other.HasScript<PotionScript>())
	{
		auto& health = GetGameObject().GetScript<HealthScript>();
		health.SetHealth(health.GetHealth() + 50.f);
		other.DestroySelf();
	}
}
