cmake_minimum_required (VERSION 3.1)

project (Gauntlet)

set (CMAKE_CXX_STANDARD 17)
set (CMAKE_CXX_STANDARD_REQUIRED ON)

include_directories (${CMAKE_CURRENT_SOURCE_DIR}/Assets)
add_compile_definitions (ASSETS_PATH="${CMAKE_CURRENT_SOURCE_DIR}/Assets")

if (UNIX AND NOT APPLE)
	set(ENV{DISPLAY} ":1")
endif()

add_subdirectory (Project)