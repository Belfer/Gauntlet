#include "Game/Application.hpp"

namespace Gaun
{
	struct Main
	{
		static int Run(int argc, char** argv)
		{
			auto pApp = new Gaun::Application();
			return pApp->Run(argc, argv);
		}
	};
}

int main(int argc, char** argv)
{
	return Gaun::Main::Run(argc, argv);
}