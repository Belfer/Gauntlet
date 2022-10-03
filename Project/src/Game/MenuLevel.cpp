#include "Game/MenuLevel.hpp"

#include "Engine/Log.hpp"
#include "Engine/Loader.hpp"
#include "Engine/Graphics.hpp"

using namespace Gaun;

#include <imgui.h>

void MenuLevel::Start()
{
	Shader shader = Graphics::CreateShader(Loader::Load("/Shaders/Debug.shader"));
}

void MenuLevel::Clean()
{
}

void MenuLevel::Update(float dt)
{
}

void MenuLevel::Render()
{
	ImGui::ShowDemoWindow();
}