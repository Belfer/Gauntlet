cmake_minimum_required (VERSION 3.1)

set (CMAKE_CXX_STANDARD 11)
set (CMAKE_CXX_STANDARD_REQUIRED ON)

if (${CMAKE_SYSTEM_NAME} STREQUAL "Windows")
	add_compile_definitions (PLATFORM_PC)
endif ()

if (${CMAKE_SYSTEM_NAME} STREQUAL "Linux")
	add_compile_definitions (PLATFORM_LINUX)
endif ()

if (${CMAKE_BUILD_TYPE} STREQUAL "Debug")
	add_compile_definitions (BUILD_DEBUG)
endif ()

add_subdirectory (extern)

set (ENGINE_SRCS
	"src/Engine/Application.cpp"
	"src/Engine/Audio.cpp"
	"src/Engine/Data.cpp"
	"src/Engine/File.cpp"
	"src/Engine/Graphics.cpp"
	"src/Engine/Log.cpp"
	"src/Engine/Memory.cpp"
	"src/Engine/Physics.cpp"
	"src/Engine/Profiler.cpp"
	"src/Engine/Resource.cpp"
	"src/Engine/Script.cpp"
	"src/Engine/Time.cpp"
	"src/Engine/Window.cpp"
)

add_library (Engine STATIC ${ENGINE_SRCS})
target_link_libraries (Engine ctti cereal fmt stb glm PortAudio glad glfw wren imgui assimp box2d bullet3)
target_include_directories (Engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)