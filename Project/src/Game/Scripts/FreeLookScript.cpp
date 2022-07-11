#include "Game/Scripts/FreeLookScript.hpp"

#include <Framework/InputSystem.hpp>
#include <Framework/Camera.hpp>;

#include <imgui.h>

using namespace Metro;

void FreeLookScript::Start()
{
	// Initialize camera
	auto& camera = GetGameObject().GetCamera();

	camera.SetProjectionMode(ProjectionMode::PERSPECTIVE);
	camera.SetFov(60.f);

	ivec2 size = GetGameObject().GetWindow().GetSize();
	camera.Update(size.x, size.y);

	//m_Angles = vec3(25.f, 135.f, 0.f);
	//camera.SetRotation(Math::FromAngles(m_Angles));
	//camera.SetPosition(vec3(0.f, 10.f, 0.f));
	//camera.SetPosition(vec3(0.f, 0.f, -1.f));

	//camera.SetPosition(vec3(0.f, 10.f, 0.f));
	//camera.SetRotation(Math::FromAngles(vec3(89.f, 0.f, 0.f)));

	auto& input = GetGameObject().GetInputSystem();
	m_PrevLook = input.GetActionVec2("CameraLook");
}

void FreeLookScript::Update(f32 dt)
{
	//ImGui::Begin("FreeLook", 0);
	//ImGui::DragFloat3("Angles", &m_Angles[0]);
	//ImGui::End();

	auto& camera = GetGameObject().GetCamera();

	if (m_UseControls)
	{
		auto& input = GetGameObject().GetInputSystem();

		vec2 look = input.GetActionVec2("CameraLook") - m_PrevLook;
		m_PrevLook = input.GetActionVec2("CameraLook");

		if (!input.GetActionBool("CameraActive"))
			return;

		vec3 move = vec3(0.f);
		move.x -= input.GetActionBool("CameraX+") ? 1.f : 0.f;
		move.x += input.GetActionBool("CameraX-") ? 1.f : 0.f;
		move.y += input.GetActionBool("CameraY+") ? 1.f : 0.f;
		move.y -= input.GetActionBool("CameraY-") ? 1.f : 0.f;
		move.z += input.GetActionBool("CameraZ+") ? 1.f : 0.f;
		move.z -= input.GetActionBool("CameraZ-") ? 1.f : 0.f;
		Math::Normalize(move);
		move *= m_MoveSpeed;

		look *= m_LookSpeed;
		m_Angles.x += look.y;
		m_Angles.y += look.x;
		m_Angles.z = 0.f;

		m_Angles.x = Math::Clamp(m_Angles.x, -89.f, 89.f);

		camera.SetRotation(Math::FromAngles(m_Angles));
		camera.SetPosition(camera.GetPosition() + camera.GetRotation() * move * dt);
	}
	else
	{
		camera.SetRotation(Math::FromAngles(m_Angles));
		camera.SetPosition(camera.GetRotation() * -camera.GetForwardVector());
	}
}