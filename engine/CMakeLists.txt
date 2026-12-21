cmake_minimum_required (VERSION 3.22)
message(STATUS "CMake Version: ${CMAKE_VERSION}")
message(STATUS "C++ Compiler: ${CMAKE_CXX_COMPILER}")
message(STATUS "C++ Compiler Version: ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "C Compiler: ${CMAKE_C_COMPILER}")
message(STATUS "C Compiler Version: ${CMAKE_C_COMPILER_VERSION}")

project (GauntletEngine)

set (CMAKE_CXX_STANDARD 17)
set (CMAKE_CXX_STANDARD_REQUIRED ON)

# The game runtime (gauntlet) is always built. The editor (gauntlet_editor) is built next to it,
# so one build tree has both executables and the editor can package the game.
option (GAUNTLET_BUILD_EDITOR "Also build the editor" ON)

# Define options for window backend
set (GAUNTLET_WINDOW_BACKEND "GLFW" CACHE STRING "Choose the window backend: GLFW")
set_property (CACHE GAUNTLET_WINDOW_BACKEND PROPERTY STRINGS "GLFW")
message ("Gauntlet window backend: ${GAUNTLET_WINDOW_BACKEND}")

if (GAUNTLET_WINDOW_BACKEND STREQUAL "GLFW")
    message(STATUS "Using GLFW as the window backend")
    add_compile_definitions (GAUNTLET_WINDOW_GLFW_BACKEND)

else ()
    message(FATAL_ERROR "Unknown window backend: ${GAUNTLET_WINDOW_BACKEND}")
endif ()

# Define options for graphics backend
set (GAUNTLET_GRAPHICS_BACKEND "OpenGL" CACHE STRING "Choose the graphics backend: OpenGL, OpenGLES, Vulkan")
set_property (CACHE GAUNTLET_GRAPHICS_BACKEND PROPERTY STRINGS "OpenGL" "OpenGLES" "Vulkan")
message ("Gauntlet graphics backend: ${GAUNTLET_GRAPHICS_BACKEND}")

if (GAUNTLET_GRAPHICS_BACKEND STREQUAL "OpenGL")
    message(STATUS "Using OpenGL as the graphics backend")
    add_compile_definitions (GAUNTLET_GRAPHICS_OPENGL_BACKEND)

elseif (GAUNTLET_GRAPHICS_BACKEND STREQUAL "OpenGLES")
    message(STATUS "Using OpenGLES as the graphics backend")
    add_compile_definitions (GAUNTLET_GRAPHICS_OPENGLES_BACKEND)

elseif (GAUNTLET_GRAPHICS_BACKEND STREQUAL "Vulkan")
    message(STATUS "Using Vulkan as the graphics backend")
    add_compile_definitions (GAUNTLET_GRAPHICS_VULKAN_BACKEND)

else ()
    message(FATAL_ERROR "Unknown graphics backend: ${GRAPHICS_BACKEND}")
endif ()

# Define options for physics backend
set (GAUNTLET_PHYSICS_BACKEND "Bullet" CACHE STRING "Choose the physics backend: Bullet")
set_property (CACHE GAUNTLET_PHYSICS_BACKEND PROPERTY STRINGS "Bullet")
message ("Gauntlet physics backend: ${GAUNTLET_PHYSICS_BACKEND}")

if (GAUNTLET_PHYSICS_BACKEND STREQUAL "Bullet")
    message(STATUS "Using Bullet as the physics backend")
    add_compile_definitions (GAUNTLET_PHYSICS_BULLET_BACKEND)

else ()
    message(FATAL_ERROR "Unknown physics backend: ${WINDOW_BACKEND}")
endif ()

# Define options for audio backend
set (GAUNTLET_AUDIO_BACKEND "PortAudio" CACHE STRING "Choose the audio backend: PortAudio")
set_property (CACHE GAUNTLET_AUDIO_BACKEND PROPERTY STRINGS "PortAudio")
message ("Gauntlet audio backend: ${GAUNTLET_AUDIO_BACKEND}")

if (GAUNTLET_AUDIO_BACKEND STREQUAL "PortAudio")
    message(STATUS "Using PortAudio as the audio backend")
    add_compile_definitions (GAUNTLET_AUDIO_PORTAUDIO_BACKEND)

else ()
    message(FATAL_ERROR "Unknown audio backend: ${WINDOW_BACKEND}")
endif ()

# TODO: Use Platform.hpp for the future
message ("CMake system name: ${CMAKE_SYSTEM_NAME}")
if (CMAKE_SYSTEM_NAME STREQUAL "Windows")
	add_compile_definitions (GAUNTLET_PLATFORM_PC)
endif ()

if (CMAKE_SYSTEM_NAME STREQUAL "Linux")
	add_compile_definitions (GAUNTLET_PLATFORM_LINUX)
endif ()

# The version, from project(Gauntlet VERSION ...) (see core/version.hpp).
if (DEFINED Gauntlet_VERSION_MAJOR)
	add_compile_definitions (GAUNTLET_VERSION_MAJOR=${Gauntlet_VERSION_MAJOR} GAUNTLET_VERSION_MINOR=${Gauntlet_VERSION_MINOR} GAUNTLET_VERSION_DEV=${Gauntlet_VERSION_PATCH})
endif ()

# Per configuration, so multi-config generators (Visual Studio) get it right too.
add_compile_definitions ($<IF:$<CONFIG:Debug>,GAUNTLET_DEBUG_BUILD,GAUNTLET_RELEASE_BUILD>)

# The engine folder: its Wren modules and the editor's resources. A project's own data
# comes from its .project file (see File::SetProject).
add_compile_definitions (GAUNTLET_PATH="${CMAKE_CURRENT_SOURCE_DIR}")
if (GAUNTLET_DEFAULT_PROJECT)
	add_compile_definitions (GAUNTLET_DEFAULT_PROJECT="${GAUNTLET_DEFAULT_PROJECT}")
endif ()

add_subdirectory (extern)

set (CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/cmake)
add_subdirectory (wren)

include_directories (${CMAKE_CURRENT_SOURCE_DIR}/include)

# Setup common engine sources
set (GAUNTLET_SRCS
	"src/gauntlet/engine/core/crash.cpp"
	"src/gauntlet/engine/core/data.cpp"
	"src/gauntlet/engine/core/ecs.cpp"
	"src/gauntlet/engine/core/file.cpp"
	"src/gauntlet/engine/core/input.cpp"
	"src/gauntlet/engine/core/log.cpp"
	"src/gauntlet/engine/core/math.cpp"
	"src/gauntlet/engine/core/memory.cpp"
	"src/gauntlet/engine/core/module.cpp"
	"src/gauntlet/engine/core/object.cpp"
	"src/gauntlet/engine/core/profiler.cpp"
	"src/gauntlet/engine/core/resource.cpp"
	"src/gauntlet/engine/core/thread.cpp"
	"src/gauntlet/engine/core/time.cpp"
	"src/gauntlet/engine/core/uuid.cpp"

	"src/gauntlet/engine/modules/audio.cpp"
	"src/gauntlet/engine/modules/graphics.cpp"
	"src/gauntlet/engine/modules/physics.cpp"
	"src/gauntlet/engine/modules/script.cpp"
	"src/gauntlet/engine/modules/script_debug.cpp"
	"src/gauntlet/engine/modules/window.cpp"
	"src/gauntlet/engine/modules/imgui.cpp"
	
	"src/gauntlet/framework/components/animator.cpp"
	"src/gauntlet/framework/components/attributes.cpp"
	"src/gauntlet/framework/components/audio_listener.cpp"
	"src/gauntlet/framework/components/audio_source.cpp"
	"src/gauntlet/framework/components/camera.cpp"
	"src/gauntlet/framework/components/character_controller.cpp"
	"src/gauntlet/framework/components/collider.cpp"
	"src/gauntlet/framework/components/light.cpp"
	"src/gauntlet/framework/components/mesh_filter.cpp"
	"src/gauntlet/framework/components/mesh_renderer.cpp"
	"src/gauntlet/framework/components/rigidbody.cpp"
	"src/gauntlet/framework/components/spline.cpp"
	"src/gauntlet/framework/components/transform.cpp"
	"src/gauntlet/framework/resources/animation.cpp"
	"src/gauntlet/framework/resources/material.cpp"
	"src/gauntlet/framework/resources/mesh.cpp"
	"src/gauntlet/framework/resources/shader.cpp"
	"src/gauntlet/framework/resources/skeleton.cpp"
	"src/gauntlet/framework/resources/texture.cpp"
	"src/gauntlet/framework/systems/renderer.cpp"
	"src/gauntlet/framework/systems/particles.cpp"
	"src/gauntlet/framework/systems/ui.cpp"
	"src/gauntlet/framework/systems/dynamics.cpp"
	"src/gauntlet/framework/systems/acoustics.cpp"
	"src/gauntlet/framework/gameobject.cpp"
)

set (GAUNTLET_LIBS ctti wnaabi cereal fmt glm ImWren::Debugger imgui file_embed)

# Setup window backend
if (GAUNTLET_WINDOW_BACKEND STREQUAL "GLFW")
	set (GAUNTLET_SRCS ${GAUNTLET_SRCS}
		"src/gauntlet/engine/modules/window/backend/window_glfw.cpp"
	)

    set (GAUNTLET_LIBS ${GAUNTLET_LIBS} glfw imgui_glfw)
endif()

# Setup graphics backend
if (GAUNTLET_GRAPHICS_BACKEND STREQUAL "OpenGL")
	set (GAUNTLET_SRCS ${GAUNTLET_SRCS}
		"src/gauntlet/engine/modules/graphics/backend/graphics_opengl.cpp"
	)

    set (GAUNTLET_LIBS ${GAUNTLET_LIBS} glad imgui_opengl3)

elseif (GAUNTLET_GRAPHICS_BACKEND STREQUAL "Vulkan")
	set (GAUNTLET_SRCS ${GAUNTLET_SRCS}
		"src/gauntlet/engine/modules/graphics/backend/graphics_vulkan.cpp"
	)

    set (GAUNTLET_LIBS ${GAUNTLET_LIBS} vulkan glslang SPIRV)
endif ()

# Setup physics backend
if (GAUNTLET_PHYSICS_BACKEND STREQUAL "Bullet")
	set (GAUNTLET_SRCS ${GAUNTLET_SRCS}
		"src/gauntlet/engine/modules/physics/backend/physics_bullet.cpp"
	)

    set (GAUNTLET_LIBS ${GAUNTLET_LIBS} bullet3) #box2d
endif ()

# Setup audio backend
if (GAUNTLET_AUDIO_BACKEND STREQUAL "PortAudio")
	set (GAUNTLET_SRCS ${GAUNTLET_SRCS}
		"src/gauntlet/engine/modules/audio/backend/audio_portaudio.cpp"
	)

    set (GAUNTLET_LIBS ${GAUNTLET_LIBS} PortAudio stb)
endif ()

# Editor-only sources
set (GAUNTLET_EDITOR_SRCS
	"src/gauntlet/editor/core/asset_importer.cpp"
	"src/gauntlet/editor/core/assets.cpp"
	"src/gauntlet/editor/core/command.cpp"
	"src/gauntlet/editor/core/packager.cpp"
	"src/gauntlet/editor/core/projects.cpp"
	"src/gauntlet/editor/core/selection.cpp"
	"src/gauntlet/editor/core/toolbar.cpp"
	"src/gauntlet/editor/core/view.cpp"

	"src/gauntlet/editor/gizmos/spline_gizmo.cpp"
	"src/gauntlet/editor/gizmos/transform_gizmo.cpp"

	"src/gauntlet/editor/views/asset_inspector.cpp"
	"src/gauntlet/editor/views/assets_view.cpp"
	"src/gauntlet/editor/views/console_view.cpp"
	"src/gauntlet/editor/views/data_view.cpp"
	"src/gauntlet/editor/views/entity_view.cpp"
	"src/gauntlet/editor/views/game_view.cpp"
	"src/gauntlet/editor/views/gameobject_view.cpp"
	"src/gauntlet/editor/views/inspector_view.cpp"
	"src/gauntlet/editor/views/launcher_view.cpp"
	"src/gauntlet/editor/views/package_view.cpp"
	"src/gauntlet/editor/views/profiler_view.cpp"
	"src/gauntlet/editor/views/scene_view.cpp"
	"src/gauntlet/editor/views/script_view.cpp"
	"src/gauntlet/editor/views/settings_view.cpp"

	"src/gauntlet/runtime/editor_runtime.cpp"
)
set (GAUNTLET_EDITOR_LIBS assimp implot ImGuizmo texteditor ImWren::ImWren IconFontCppHeaders FontAwesome FreeFonts)

function (gauntlet_add_runtime NAME)
	cmake_parse_arguments (ARG "EDITOR" "" "SOURCES;LIBS" ${ARGN})

	add_library (${NAME} STATIC ${GAUNTLET_SRCS} ${ARG_SOURCES})
	target_link_libraries (${NAME} PUBLIC ${GAUNTLET_LIBS} ${ARG_LIBS})
	target_include_directories (${NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
	target_compile_definitions (${NAME} PUBLIC $<IF:$<CONFIG:Debug>,GAUNTLET_DEBUG_BUILD,GAUNTLET_RELEASE_BUILD>)
	if (ARG_EDITOR)
		target_compile_definitions (${NAME} PUBLIC GAUNTLET_EDITOR_BUILD)
	endif ()

	if (MSVC)
		# Edit and continue while debugging
		target_compile_options (${NAME} PUBLIC $<$<CONFIG:Debug>:/ZI>)
		target_link_options (${NAME} PUBLIC $<$<CONFIG:Debug>:/INCREMENTAL>)

		# Release builds keep their symbols (a .pdb next to the .exe), so crash reports in
		# the log name functions and lines.
		target_compile_options (${NAME} PUBLIC $<$<CONFIG:Release>:/Zi>)
		target_link_options (${NAME} INTERFACE $<$<CONFIG:Release>:/DEBUG> $<$<CONFIG:Release>:/OPT:REF> $<$<CONFIG:Release>:/OPT:ICF>)

		# Windowed app: no console window
		target_link_options (${NAME} INTERFACE "/SUBSYSTEM:WINDOWS" "/ENTRY:mainCRTStartup")
	endif ()
endfunction ()

gauntlet_add_runtime (gauntlet SOURCES "src/gauntlet/runtime/game_runtime.cpp")

if (GAUNTLET_BUILD_EDITOR)
	gauntlet_add_runtime (gauntlet_editor EDITOR SOURCES ${GAUNTLET_EDITOR_SRCS} LIBS ${GAUNTLET_EDITOR_LIBS})
endif ()

include (${CMAKE_CURRENT_LIST_DIR}/cmake/GauntletPackage.cmake)
