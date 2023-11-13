#include "Engine/Runtime.hpp"
#include "GauntletEditor.hpp"

int main(int argc, char** argv)
{
	return Runtime::Launch<GauntletEditor>(argc, argv);
}