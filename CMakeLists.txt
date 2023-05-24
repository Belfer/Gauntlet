cmake_minimum_required (VERSION 3.1)

project (Gauntlet)

add_compile_definitions (GAME_PATH="${CMAKE_CURRENT_SOURCE_DIR}/Game")
include_directories (${GAME_PATH})

add_subdirectory (Project)

add_executable (GauntletGame "Game/Source/GauntletGame.cpp")
target_link_libraries (GauntletGame Engine)

add_executable (GauntletEditor "Game/Source/GauntletEditor.cpp")
target_link_libraries (GauntletEditor Editor)