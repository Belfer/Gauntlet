cmake_minimum_required (VERSION 3.1)

set (CMAKE_CXX_STANDARD 11)
set (CMAKE_CXX_STANDARD_REQUIRED ON)

add_subdirectory (extern)

set (ENGINE_SRCS
	"src/Engine/Application.cpp"
	"src/Engine/Audio.cpp"
	"src/Engine/Graphics.cpp"
	"src/Engine/Level.cpp"
	"src/Engine/Log.cpp"
	"src/Engine/Physics.cpp"
	"src/Engine/Profiler.cpp"
	"src/Engine/Resource.cpp"
	"src/Engine/Window.cpp"
)

add_library (Engine STATIC ${ENGINE_SRCS})
target_link_libraries (Engine ctti cereal fmt stb glm PortAudio glad glfw imgui tinyobjloader assimp box2d bullet3)
target_include_directories (Engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

set (GAME_SRCS
	"src/Game/EditorLevel.cpp"
	"src/Game/MenuLevel.cpp"
	"src/Game/GameLevel.cpp"
	"src/Game/TestLevel.cpp"
)

add_executable (Gauntlet "src/main.cpp" ${GAME_SRCS})
target_link_libraries (Gauntlet Engine)
target_include_directories (Gauntlet PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)