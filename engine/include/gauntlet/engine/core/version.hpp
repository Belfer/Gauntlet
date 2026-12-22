#pragma once

#include "gauntlet/engine/core/macros.hpp"

// Set by CMake from project(Gauntlet VERSION ...) in the top CMakeLists.txt.
#ifndef GAUNTLET_VERSION_MAJOR
#define GAUNTLET_VERSION_MAJOR 0
#define GAUNTLET_VERSION_MINOR 0
#define GAUNTLET_VERSION_DEV 0
#endif

#define GAUNTLET_VERSION_STR \
GAUNTLET_XSTR(GAUNTLET_VERSION_MAJOR) "." \
GAUNTLET_XSTR(GAUNTLET_VERSION_MINOR) "." \
GAUNTLET_XSTR(GAUNTLET_VERSION_DEV)