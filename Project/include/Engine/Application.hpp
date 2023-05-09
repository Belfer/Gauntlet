#pragma once

#include "Engine/Utils.hpp"

namespace Engine
{
	enum struct DataTarget
	{
		NONE = 1,
		SYSTEM = 2,
		DEBUG = 3,
		GAME = 4,
		PLAYER = 5,
	};

	class Data
	{
	public:
		//void Initialize();
		//void Shutdown();
		//void Inspect(bool& show);
		//bool HasChages();
		//
		//double GetNumber(const char* name, DataTarget target);
		//unsigned GetColor(const char* name, DataTarget target);
		//bool GetBool(const char* name, DataTarget target);
		//const char* GetString(const char* name, DataTarget target);
		//
		//void SetNumber(const char* name, double value, DataTarget target);
		//void SetColor(const char* name, unsigned value, DataTarget target);
		//void SetBool(const char* name, bool value, DataTarget target);
		//void SetString(const char* name, const char* value, DataTarget target);
	};

	class Application
	{
	public:
		static int Run(int argc, char** argv);

	private:
		friend class EditorApplication;

		static bool Initialize();
		static void Shutdown();

		static bool IsRunning();
		static void PollEvents();
		static void Update();
		static void Render();
		static void Display();
	};
}