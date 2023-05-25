cmake_minimum_required (VERSION 3.1)

project (Gauntlet)

add_compile_definitions (GAME_PATH="${CMAKE_CURRENT_SOURCE_DIR}/Game")

add_subdirectory (Project)
add_subdirectory (Game)