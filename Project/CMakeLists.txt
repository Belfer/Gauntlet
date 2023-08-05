cmake_minimum_required (VERSION 3.1)

set (CMAKE_CXX_STANDARD 11)
set (CMAKE_CXX_STANDARD_REQUIRED ON)

add_compile_definitions (ENGINE_PATH="${CMAKE_CURRENT_SOURCE_DIR}")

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

set (CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/cmake)
add_subdirectory (wren)

include_directories (${CMAKE_CURRENT_SOURCE_DIR}/include)

set (ENGINE_SRCS
	"src/Engine/Systems/Renderer.cpp"
	"src/Engine/Application.cpp"
	"src/Engine/Audio.cpp"
	"src/Engine/Data.cpp"
	"src/Engine/Ecs.cpp"
	"src/Engine/File.cpp"
	"src/Engine/Graphics.cpp"
	"src/Engine/Graphics2.cpp"
	"src/Engine/Input.cpp"
	"src/Engine/Log.cpp"
	"src/Engine/Math.cpp"
	"src/Engine/Memory.cpp"
	"src/Engine/Module.cpp"
	"src/Engine/Physics.cpp"
	"src/Engine/Profiler.cpp"
	"src/Engine/Resource.cpp"
	"src/Engine/Script.cpp"
	"src/Engine/Thread.cpp"
	"src/Engine/Time.cpp"
	"src/Engine/Window.cpp"
)

add_library (Engine STATIC ${ENGINE_SRCS})
target_link_libraries (Engine ctti cereal fmt stb glm PortAudio glad glfw wren imgui assimp box2d bullet3 file_embed)
target_include_directories (Engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

set (EDITOR_SRCS
	"src/Editor/Application.cpp"
	"src/Editor/AssetsView.cpp"
	"src/Editor/Command.cpp"
	"src/Editor/DataView.cpp"
	"src/Editor/InspectorView.cpp"
	"src/Editor/ProfilerView.cpp"
	"src/Editor/SceneView.cpp"
	"src/Editor/Selection.cpp"
	"src/Editor/SettingsView.cpp"
	"src/Editor/View.cpp"
	"src/Editor/Widgets.cpp"
)

add_library (Editor STATIC ${EDITOR_SRCS})
target_link_libraries (Editor Engine implot ImGuizmo IconFontCppHeaders FontAwesome FreeFonts)
target_include_directories (Editor PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)