#include "Game/Scripts/MenuScript.hpp"

#include "Game/Levels/Level1.hpp"
#include "Game/Levels/Level2.hpp"
#include "Game/Levels/Level3.hpp"
#include "Game/Levels/LevelTest.hpp"

#include <imgui.h>

using namespace Metro;

void MenuScript::Update(f32 dt)
{
	auto& io = ImGui::GetIO();
	ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSize(ImVec2(500, 300));

	ImGui::Begin("Menu", 0, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground);

	switch (m_State)
	{
	case MenuState::MAIN:
		if (ImGui::Button("Start"))
			m_State = MenuState::LEVELS;

		if (ImGui::Button("Customize"))
			m_State = MenuState::CUSTOMIZE;

		if (ImGui::Button("Tutorial"))
			m_State = MenuState::TUTORIAL;

		if (ImGui::Button("Credits"))
			m_State = MenuState::CREDITS;

		ImGui::Separator();
		if (ImGui::Button("Exit"))
			GetGameObject().GetWindow().Close();

		break;

	case MenuState::LEVELS:
		if (ImGui::Button("Level 1"))
			GetGameObject().GetApplication().SetLevel(new Level1());

		if (ImGui::Button("Level 2"))
			GetGameObject().GetApplication().SetLevel(new Level2());

		if (ImGui::Button("Level 3"))
			GetGameObject().GetApplication().SetLevel(new Level3());

		ImGui::Separator();
		if (ImGui::Button("Level Test"))
			GetGameObject().GetApplication().SetLevel(new LevelTest());
		ImGui::Separator();

		if (ImGui::Button("Back"))
			m_State = MenuState::MAIN;

		break;

	case MenuState::CUSTOMIZE:
		ImGui::Text("There was sadly no more time left to");
		ImGui::Text("let you customize the character :(");
		ImGui::Separator();

		if (ImGui::Button("Back"))
			m_State = MenuState::MAIN;

		break;

	case MenuState::TUTORIAL:
		ImGui::Text("Use WASD to move around, and use the cursor to aim.");
		ImGui::Text("Left click to melee, and right click for ranged.");
		ImGui::Separator();
		ImGui::Text("The goal is to find the treasure to win the level.");
		ImGui::Text("In every level there is a goblet you need to collet,");
		ImGui::Text("in order to open the doors (blue walls).");
		ImGui::Separator();
		ImGui::Text("There are 2 enemies you need to watch out:");
		ImGui::Text("Green: Ranged attacker will avoid you if you get close.");
		ImGui::Text("Red: Melee attacker, berserker like, will rush to you.");
		ImGui::Separator();
		ImGui::Text("Have fun!");
		ImGui::Separator();

		if (ImGui::Button("Back"))
			m_State = MenuState::MAIN;

		break;

	case MenuState::CREDITS:
		ImGui::Text("Programmers:");
		ImGui::Separator();
		ImGui::Text("Cas Trines - Programmer");
		ImGui::Text("Cass van den Bos - Programmer");
		ImGui::Text("Lucas Zebeda - Gameplay/Engine");
		ImGui::Text("Maarten de Kloe - Gameplay/Engine");
		ImGui::Text("Jan Vijfhuizen - Graphics");
		ImGui::Text("Melvin Rother - Graphics & Switch port");
		ImGui::Text("Stefan Claasse - Engine/Graphics & Switch port");
		ImGui::Text("Conor Damery - Engine/Architecht");
		ImGui::Separator();
		ImGui::Text("Assets:");
		ImGui::Separator();
		ImGui::Text("Kay Lousberg (www.kaylousberg.com) - 3D Models");
		ImGui::Text("Vertex Frog (www.vertexfrog.itch.io) - 3D Models");
		ImGui::Text("Conor Damery - OST");
		ImGui::Separator();

		if (ImGui::Button("Back"))
			m_State = MenuState::MAIN;

		break;
	}

	ImGui::End();

	f32 rotX = (io.MousePos.x - io.DisplaySize.x * 0.5f) / io.DisplaySize.x;
	f32 rotY = (io.MousePos.y - io.DisplaySize.y * 0.5f) / io.DisplaySize.y;
	auto& camera = GetGameObject().GetCamera();
	camera.SetRotation(Math::FromAngles(vec3(0.f, rotY, rotX) * 60.f));
	camera.SetPosition(camera.GetRotation() * -camera.GetForwardVector());
}