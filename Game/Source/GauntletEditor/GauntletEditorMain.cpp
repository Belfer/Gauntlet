#include "Engine/Runtime.hpp"
#include "GauntletEditor.hpp"

using namespace Engine;
using namespace Gauntlet;

int main(int argc, char** argv)
{
	return Runtime::Launch<GauntletEditor>(argc, argv);
}