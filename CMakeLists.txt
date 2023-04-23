cmake_minimum_required (VERSION 3.1)

project (Gauntlet)

include_directories (${CMAKE_CURRENT_SOURCE_DIR}/Assets)
add_compile_definitions (ASSETS_PATH="${CMAKE_CURRENT_SOURCE_DIR}/Assets")

# TODO: Use plaform detection (currently only PC is supported)
add_compile_definitions (PLATFORM_PC)

add_subdirectory (Project)