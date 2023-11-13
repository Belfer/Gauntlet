#include "Engine/Runtime.hpp"
#include "GauntletGame.hpp"

int main(int argc, char** argv)
{
	return Runtime::Launch<GauntletGame>(argc, argv);
}