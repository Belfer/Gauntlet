#pragma once

namespace Engine
{
	struct Game
	{
		using SetupCallback = void(*)();
		using ConfigCallback = void(*)();
		using InitCallback = void(*)();
		using UpdateCallback = void(*)();
		using RenderCallback = void(*)();

		SetupCallback setup = nullptr;
		ConfigCallback config = nullptr;
		InitCallback init = nullptr;
		UpdateCallback update = nullptr;
		RenderCallback render = nullptr;
	};

	class Application
	{
	public:
		template <typename TGame>
		static void SetGame()
		{
			Game game;
			game.setup = &TGame::Setup;
			game.config = &TGame::Config;
			game.init = &TGame::Init;
			game.update = &TGame::Update;
			game.render = &TGame::Render;
			SetGame(game);
		}

		static bool IsRunning();
		static void Close();

		static void Reload();

	private:
		friend class Runtime;

		static void SetGame(Game game);

		static bool Initialize();
		static void Shutdown();

		static void PollEvents();
		static void Update();
		static void Render();
		static void Display();
	};
}