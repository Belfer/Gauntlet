cmake_minimum_required (VERSION 3.1)

set (CMAKE_CXX_STANDARD 11)
set (CMAKE_CXX_STANDARD_REQUIRED ON)

add_compile_definitions (WINDOW_GLFW_BACKEND)
add_compile_definitions (GRAPHICS_VK_BACKEND)

# TODO: Use Platform.hpp for the future
if (${CMAKE_SYSTEM_NAME} STREQUAL "Windows")
	add_compile_definitions (PLATFORM_PC)
endif ()

if (${CMAKE_SYSTEM_NAME} STREQUAL "Linux")
	add_compile_definitions (PLATFORM_LINUX)
endif ()

if (${CMAKE_BUILD_TYPE} STREQUAL "Debug")
	add_compile_definitions (ENGINE_PATH="${CMAKE_CURRENT_SOURCE_DIR}")
	add_compile_definitions (DEBUG_BUILD)
endif ()
# ---------------------------------------

add_subdirectory (extern)

set (CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/cmake)
add_subdirectory (wren)

include_directories (${CMAKE_CURRENT_SOURCE_DIR}/include)

set (ENGINE_SRCS
	"src/Engine/Core/Data.cpp"
	"src/Engine/Core/Ecs.cpp"
	"src/Engine/Core/File.cpp"
	"src/Engine/Core/Input.cpp"
	"src/Engine/Core/Log.cpp"
	"src/Engine/Core/Math.cpp"
	"src/Engine/Core/Memory.cpp"
	"src/Engine/Core/Module.cpp"
	"src/Engine/Core/Object.cpp"
	"src/Engine/Core/Profiler.cpp"
	"src/Engine/Core/Resource.cpp"
	"src/Engine/Core/Thread.cpp"
	"src/Engine/Core/Time.cpp"

	"src/Engine/Modules/Audio.cpp"
	"src/Engine/Modules/GameObject.cpp"
	"src/Engine/Modules/Graphics.cpp"
	"src/Engine/Modules/Physics.cpp"
	"src/Engine/Modules/Script.cpp"
	"src/Engine/Modules/Window.cpp"
	"src/Engine/Modules/ImGui.cpp"

	"src/Engine/Modules/Graphics/Graphics_Gl.cpp"
	"src/Engine/Modules/Graphics/Graphics_Vk.cpp"

	"src/Engine/Modules/Window/Window_Glfw.cpp"

	"src/Engine/Application.cpp"

	"src/Framework/Systems/Renderer.cpp"
)

set (ENGINE_LIBS ctti wnaabi cereal fmt glm PortAudio glad glfw wren imgui box2d bullet3 file_embed)

add_library (Engine STATIC "src/Engine/Runtime.cpp" ${ENGINE_SRCS})
target_link_libraries (Engine ${ENGINE_LIBS})
target_include_directories (Engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

set (EDITOR_SRCS
	"src/Editor/AssetImporter.cpp"
	"src/Editor/AssetsView.cpp"
	"src/Editor/Command.cpp"
	"src/Editor/DataView.cpp"
	"src/Editor/GameObjectView.cpp"
	"src/Editor/ConsoleView.cpp"
	"src/Editor/InspectorView.cpp"
	"src/Editor/ProfilerView.cpp"
	"src/Editor/SceneView.cpp"
	"src/Editor/Selection.cpp"
	"src/Editor/SettingsView.cpp"
	"src/Editor/Toolbar.cpp"
	"src/Editor/View.cpp"
	"src/Editor/Widgets.cpp"
)

set (EDITOR_LIBS stb assimp implot ImGuizmo IconFontCppHeaders FontAwesome FreeFonts)

add_library (Editor STATIC "src/Editor/Runtime.cpp" ${EDITOR_SRCS} ${ENGINE_SRCS})
target_link_libraries (Editor ${EDITOR_LIBS} ${ENGINE_LIBS})
target_include_directories (Editor PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_compile_definitions (Editor PUBLIC EDITOR_BUILD)

if (MSVC)
	target_compile_options(Engine PUBLIC "/ZI")
	target_link_options(Engine PUBLIC "/INCREMENTAL")

	target_compile_options(Editor PUBLIC "/ZI")
	target_link_options(Editor PUBLIC "/INCREMENTAL")
endif ()

#add_subdirectory (tests)