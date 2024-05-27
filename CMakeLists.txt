cmake_minimum_required (VERSION 3.22)
message("CMake Version: ${CMAKE_VERSION}")

set (CMAKE_CXX_STANDARD 11)
set (CMAKE_CXX_STANDARD_REQUIRED ON)

add_compile_definitions (WINDOW_GLFW_BACKEND)
add_compile_definitions (GRAPHICS_GL_BACKEND)
#add_compile_definitions (GRAPHICS_VK_BACKEND)

project (Gauntlet)

add_compile_definitions (GAME_PATH="${CMAKE_CURRENT_SOURCE_DIR}/Game")

add_subdirectory (Project)
add_subdirectory (Game)