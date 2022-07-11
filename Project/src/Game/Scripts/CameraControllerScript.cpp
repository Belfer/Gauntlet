#include "Game/Scripts/CameraControllerScript.hpp"

#include <Framework/InputSystem.hpp>
#include <Framework/Camera.hpp>;
#include <Framework/Scripts/Transform3DScript.hpp>

using namespace Metro;

void CameraControllerScript::Start()
{
	// Initialize camera
	auto& camera = GetGameObject().GetCamera();

	camera.SetProjectionMode(ProjectionMode::PERSPECTIVE);
	camera.SetFov(60.f);

	ivec2 size = GetGameObject().GetWindow().GetSize();
	camera.Update(size.x, size.y);

	camera.SetPosition(vec3(0.f, 10.f, 0.f));
	camera.SetRotation(Math::FromAngles(vec3(45.f, 0.f, 0.f)));

	auto& input = GetGameObject().GetInputSystem();
}

void CameraControllerScript::Update(f32 dt)
{
	if (!m_Target.IsValid())
		return;

	auto& trx = m_Target.GetScript<Transform3DScript>();

	auto& camera = GetGameObject().GetCamera();
	vec3 forward = camera.GetRotation() * vec3(0, 0, 1);
	vec3 pos = trx.GetPosition() - forward * 30.f;

	camera.SetPosition(Math::SmoothLerp(camera.GetPosition(), pos, 0.99f, dt));
}

void CameraControllerScript::SetTarget(GameObject target)
{
	m_Target = target;
}
