#include "Engine/Runtime.hpp"
#include "GauntletGame.hpp"

using namespace Engine;
using namespace Gauntlet;

int main(int argc, char** argv)
{
	return Runtime::Launch<GauntletGame>(argc, argv);
}