#pragma once

class Application
{
public:
	static bool IsRunning();
	static void Close();

	static void Reload();

private:
	friend class Runtime;

	using SetupCallback = void(*)();
	using ConfigureCallback = void(*)();
	using InitializeCallback = void(*)();
	using UpdateCallback = void(*)();
	using RenderCallback = void(*)();

	static SetupCallback SetupImpl;
	static ConfigureCallback ConfigureImpl;
	static InitializeCallback InitializeImpl;
	static UpdateCallback UpdateImpl;
	static RenderCallback RenderImpl;
		
	template <typename TApp>
	static void Set()
	{
		SetupImpl = &TApp::Setup;
		ConfigureImpl = &TApp::Configure;
		InitializeImpl = &TApp::Initialize;
		UpdateImpl = &TApp::Update;
		RenderImpl = &TApp::Render;
	}

	static bool Initialize();
	static void Shutdown();

	static void PollEvents();
	static void Update();
	static void Render();
	static void Display();

	// Wrappers for callbacks
	static void Setup_();
	static void Configure_();
	static void Initialize_();
	static void Update_();
	static void Render_();
};