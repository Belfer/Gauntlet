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

# One backend per module: SDL2 for the window, input and audio, OpenGL ES 3.x graphics
# (3.2, 3.1 or 3.0, whichever the driver has) and Bullet physics.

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

# SDL's controller mappings, compiled in (Input loads them before opening any pad).
include (GamepadDb)
add_library (gamepad_db STATIC)
gauntlet_embed_gamepad_db (gamepad_db "${CMAKE_CURRENT_SOURCE_DIR}/extern/SDL_GameControllerDB/gamecontrollerdb.txt")

# The UI's text font when the project names none ("UI Font"), compiled in.
include (EmbedBinary)
add_library (ui_default_font STATIC)
gauntlet_embed_binary (ui_default_font "${CMAKE_CURRENT_SOURCE_DIR}/extern/free-fonts/Droid/Droid Sans/TTF/DroidSans-Bold.ttf" ui_default_font)

include_directories (${CMAKE_CURRENT_SOURCE_DIR}/include)

# Setup common engine sources
set (GAUNTLET_SRCS
	"src/gauntlet/engine/core/asset_header.cpp"
	"src/gauntlet/engine/core/asset_id.cpp"
	"src/gauntlet/engine/core/asset_registry.cpp"
	"src/gauntlet/engine/core/crash.cpp"
	"src/gauntlet/engine/core/benchmark.cpp"
	"src/gauntlet/engine/core/data.cpp"
	"src/gauntlet/engine/core/ecs.cpp"
	"src/gauntlet/engine/core/file.cpp"
	"src/gauntlet/engine/core/pack.cpp"
	"src/gauntlet/engine/core/secrets.cpp"
	"src/gauntlet/engine/core/texture_codec.cpp"
	"src/gauntlet/engine/core/input.cpp"
	"src/gauntlet/engine/core/input_map.cpp"
	"src/gauntlet/engine/core/json.cpp"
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
	"src/gauntlet/engine/modules/navigation.cpp"
	"src/gauntlet/engine/modules/physics.cpp"
	"src/gauntlet/engine/modules/script.cpp"
	"src/gauntlet/engine/modules/network.cpp"
	"src/gauntlet/engine/modules/network_script.cpp"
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
	"src/gauntlet/framework/components/particle_system.cpp"
	"src/gauntlet/framework/components/rigidbody.cpp"
	"src/gauntlet/framework/components/spline.cpp"
	"src/gauntlet/framework/components/transform.cpp"
	"src/gauntlet/framework/resources/animation.cpp"
	"src/gauntlet/framework/resources/data_asset.cpp"
	"src/gauntlet/framework/resources/material.cpp"
	"src/gauntlet/framework/resources/mesh.cpp"
	"src/gauntlet/framework/resources/particle_effect.cpp"
	"src/gauntlet/framework/resources/shader.cpp"
	"src/gauntlet/framework/resources/skeleton.cpp"
	"src/gauntlet/framework/resources/texture.cpp"
	"src/gauntlet/framework/resources/resource_types.cpp"
	"src/gauntlet/framework/systems/renderer.cpp"
	"src/gauntlet/framework/systems/particles.cpp"
	"src/gauntlet/framework/systems/ui.cpp"
	"src/gauntlet/framework/systems/dynamics.cpp"
	"src/gauntlet/framework/systems/acoustics.cpp"
	"src/gauntlet/framework/gameobject.cpp"
	"src/gauntlet/framework/placed_objects.cpp"
)

set (GAUNTLET_LIBS ctti wnaabi cereal yyjson zstd monocypher bcdec meshoptimizer fmt glm ImWren::Debugger imgui file_embed gamepad_db ui_default_font)

set (GAUNTLET_SRCS ${GAUNTLET_SRCS}
	"src/gauntlet/engine/modules/window/backend/window_sdl.cpp"
	"src/gauntlet/engine/modules/graphics/backend/graphics_opengl.cpp"
	"src/gauntlet/engine/modules/physics/backend/physics_bullet.cpp"
	"src/gauntlet/engine/modules/audio/backend/audio_sdl.cpp"
)

# Network transports (see MULTIPLAYER_PLAN.md): a library of their own, so the tests link them
# without the rest of the engine.
add_library (gauntlet_net STATIC
	"src/gauntlet/engine/network/lan_transport.cpp"
	"src/gauntlet/engine/network/session.cpp"
	"src/gauntlet/engine/network/input_stream.cpp"
	"src/gauntlet/engine/network/net_value.cpp"
)
target_include_directories (gauntlet_net PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries (gauntlet_net PUBLIC sdl2_net)
if (GAUNTLET_STEAM)
	target_sources (gauntlet_net PRIVATE "src/gauntlet/engine/network/steam_transport.cpp")
	target_link_libraries (gauntlet_net PUBLIC steam_api)
	target_compile_definitions (gauntlet_net PUBLIC GAUNTLET_STEAM)
endif ()

set (GAUNTLET_LIBS ${GAUNTLET_LIBS} sdl2 sdl2_net gauntlet_net imgui_sdl2 glad imgui_opengl3 bullet3 recast_detour stb)

# Editor-only sources
set (GAUNTLET_EDITOR_SRCS
	"src/gauntlet/editor/core/asset_importer.cpp"
	"src/gauntlet/editor/core/asset_migration.cpp"
	"src/gauntlet/editor/core/asset_picker.cpp"
	"src/gauntlet/editor/core/asset_selftest.cpp"
	"src/gauntlet/editor/core/assets.cpp"
	"src/gauntlet/editor/core/command.cpp"
	"src/gauntlet/editor/core/pack_writer.cpp"
	"src/gauntlet/editor/core/hardened_key.cpp"
	"src/gauntlet/editor/core/texture_cook.cpp"
	"src/gauntlet/editor/core/mesh_cook.cpp"
	"src/gauntlet/editor/core/anim_cook.cpp"
	"src/gauntlet/editor/core/shader_cook.cpp"
	"src/gauntlet/editor/core/packager.cpp"
	"src/gauntlet/editor/core/play_windows.cpp"
	"src/gauntlet/editor/core/preview_viewport.cpp"
	"src/gauntlet/editor/core/projects.cpp"
	"src/gauntlet/editor/core/selection.cpp"
	"src/gauntlet/editor/core/toolbar.cpp"
	"src/gauntlet/editor/core/view.cpp"

	"src/gauntlet/editor/gizmos/spline_gizmo.cpp"
	"src/gauntlet/editor/gizmos/transform_gizmo.cpp"

	"src/gauntlet/editor/views/asset_editor_view.cpp"
	"src/gauntlet/editor/views/asset_inspector.cpp"
	"src/gauntlet/editor/views/inputmap_inspector.cpp"
	"src/gauntlet/editor/views/assets_view.cpp"
	"src/gauntlet/editor/views/console_view.cpp"
	"src/gauntlet/editor/views/data_view.cpp"
	"src/gauntlet/editor/views/entity_view.cpp"
	"src/gauntlet/editor/views/game_view.cpp"
	"src/gauntlet/editor/views/gameobject_view.cpp"
	"src/gauntlet/editor/views/inspector_view.cpp"
	"src/gauntlet/editor/views/particle_inspector.cpp"
	"src/gauntlet/editor/views/launcher_view.cpp"
	"src/gauntlet/editor/views/package_view.cpp"
	"src/gauntlet/editor/views/profiler_view.cpp"
	"src/gauntlet/editor/views/resources_view.cpp"
	"src/gauntlet/editor/views/scene_view.cpp"
	"src/gauntlet/editor/views/script_view.cpp"
	"src/gauntlet/editor/views/settings_view.cpp"

	"src/gauntlet/runtime/editor_runtime.cpp"
)
set (GAUNTLET_EDITOR_LIBS bc7enc assimp implot ImGuizmo texteditor ImWren::ImWren IconFontCppHeaders FontAwesome FreeFonts)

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
	# Slang shaders are cooked with Slang's compiler. The editor ships with a copy (downloaded when
	# this isn't set; cmake/ShaderTools.cmake); a Slang given here is used instead, and the editor
	# also looks there when it has no copy of its own (editor/core/shader_cook.hpp).
	set (GAUNTLET_SLANG_DIR "$ENV{SLANG_DIR}" CACHE PATH "An unpacked Slang release (with bin/slangc) to use instead of downloading one")
	if (GAUNTLET_SLANG_DIR)
		target_compile_definitions (gauntlet_editor PRIVATE GAUNTLET_SLANG_DIR="${GAUNTLET_SLANG_DIR}")
	endif ()
endif ()

include (${CMAKE_CURRENT_LIST_DIR}/cmake/GauntletPackage.cmake)

# Unit tests, run by ctest (and CI's Test step).
option (GAUNTLET_BUILD_TESTS "Build the engine's tests" ON)
if (GAUNTLET_BUILD_TESTS)
	add_subdirectory (tests)
endif ()
