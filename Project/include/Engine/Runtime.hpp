#pragma once

#include "Engine/Application.hpp"

class Runtime
{
public:
	template <typename TApp>
	static int Launch(int argc, char** argv)
	{
		Application::Set<TApp>();
		return Run(argc, argv);
	}

private:
	static int Run(int argc, char** argv);
};