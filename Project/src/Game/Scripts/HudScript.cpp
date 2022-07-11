#include "Game/Scripts/HudScript.hpp"

#include "Game/Levels/LevelMenu.hpp"

#include <imgui.h>

using namespace Metro;

void HudScript::Update(f32 dt)
{
	auto& io = ImGui::GetIO();
	ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.f, io.DisplaySize.y * 0.f), ImGuiCond_Always, ImVec2(0.f, 0.f));
	ImGui::SetNextWindowSize(ImVec2(100, 100));

	ImGui::Begin("Hud", 0, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground);
	if (ImGui::Button("Back"))
		GetGameObject().GetApplication().SetLevel(new LevelMenu());
	ImGui::End();
}