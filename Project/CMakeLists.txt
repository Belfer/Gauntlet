cmake_minimum_required (VERSION 3.1)

set (CMAKE_CXX_STANDARD 11)
set (CMAKE_CXX_STANDARD_REQUIRED ON)

add_compile_definitions (GRAPHICS_GL_BACKEND)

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
	"src/Engine/Application.cpp"
	"src/Engine/Audio.cpp"
	"src/Engine/Data.cpp"
	"src/Engine/Ecs.cpp"
	"src/Engine/File.cpp"
	"src/Engine/Graphics.cpp"
	"src/Engine/Graphics/Graphics_Gl.cpp"
	"src/Engine/Graphics/Graphics_Vk.cpp"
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

	"src/Framework/Systems/Renderer.cpp"
	"src/Framework/GameObject.cpp"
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