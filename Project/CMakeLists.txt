cmake_minimum_required (VERSION 3.1)

add_subdirectory (extern)

set (GAME_SRCS
	"src/Game/Application.cpp"
)

add_executable (Gauntlet "src/main.cpp" ${GAME_SRCS})
target_link_libraries (Gauntlet LINK_PUBLIC glad fmt cereal glm stb glfw imgui tinyobjloader box2d bullet3)
target_include_directories (Gauntlet PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)