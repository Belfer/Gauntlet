#pragma once

namespace Gaun
{
	class Application
	{
	public:
		~Application();

	private:
		bool Initialize();
		void Shutdown();

		void Update();
		void Render();

	private:
		bool m_running = false;

		struct Impl;
		Impl* m_pImpl;

	private:
		friend struct Main;
		Application();
		int Run(int argc, char** argv);
	};
}