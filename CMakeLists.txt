cmake_minimum_required (VERSION 3.1)

project (Gauntlet)

include_directories (${CMAKE_CURRENT_SOURCE_DIR}/Assets)
add_compile_definitions (ASSETS_PATH="${CMAKE_CURRENT_SOURCE_DIR}/Assets")

add_subdirectory (Project)

add_executable (Gauntlet "main.cpp")
target_link_libraries (Gauntlet Engine)
target_include_directories (Gauntlet PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)