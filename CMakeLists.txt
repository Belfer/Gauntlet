cmake_minimum_required (VERSION 3.22)

project (Gauntlet VERSION 0.2.0 LANGUAGES C CXX)

# The project the player runs when started without one, and the one the start screen lists
# on a fresh checkout.
set (GAUNTLET_DEFAULT_PROJECT "${CMAKE_CURRENT_SOURCE_DIR}/demo/Dungeon.project" CACHE FILEPATH "Project the player runs by default")

add_subdirectory (engine)

# Builds Gauntlet (the player) and GauntletEditor.
gauntlet_add_executables ()

# `cmake --workflow --preset package` packages the demo.
gauntlet_package_project ("${CMAKE_CURRENT_SOURCE_DIR}/demo/Dungeon.project")

include (CPack)
