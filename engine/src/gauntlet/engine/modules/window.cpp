#include "gauntlet/engine/modules/window.hpp"

#include "gauntlet/engine/core/log.hpp"
#include "gauntlet/engine/core/data.hpp"
#include "gauntlet/engine/core/profiler.hpp"

#include <stdlib.h>

static int screenWidth = 1;
static int screenHeight = 1;

static int overrideWidth = 0;
static int overrideHeight = 0;

int Screen::GetWidth()
{
	return overrideWidth > 0 ? overrideWidth : screenWidth;
}

int Screen::GetHeight()
{
	return overrideHeight > 0 ? overrideHeight : screenHeight;
}

void Screen::SetOverride(int width, int height)
{
	overrideWidth = width > 0 ? width : 1;
	overrideHeight = height > 0 ? height : 1;
}

void Screen::ClearOverride()
{
	overrideWidth = overrideHeight = 0;
}

static bool quitRequested = false;

void Screen::RequestQuit()
{
	quitRequested = true;
}

bool Screen::ConsumeQuitRequest()
{
	const bool requested = quitRequested;
	quitRequested = false;
	return requested;
}

void Screen::SetWidth(int width)
{
	screenWidth = width;
	Data::SetInt("Width", width, DataTarget::SYSTEM);
}

void Screen::SetHeight(int height)
{
	screenHeight = height;
	Data::SetInt("Height", height, DataTarget::SYSTEM);
}