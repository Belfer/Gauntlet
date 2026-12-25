# Ctti lib
add_subdirectory (ctti)

# Wnaabi lib
#add_subdirectory (wnaabi)
add_library (wnaabi INTERFACE)
set_property(TARGET wnaabi APPEND PROPERTY INTERFACE_INCLUDE_DIRECTORIES ${CMAKE_CURRENT_SOURCE_DIR}/wnaabi/include)

# Cereal lib
set (BUILD_DOC OFF)
set (BUILD_SANDBOX OFF)
set (SKIP_PERFORMANCE_COMPARISON ON)

add_subdirectory (cereal)

# yyjson 0.12.0: asset headers, sidecars and the asset registry (the same revision devl's
# serialization module vendors)
add_library (yyjson STATIC "yyjson/src/yyjson.c")
target_include_directories (yyjson PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/yyjson/src)
set_target_properties (yyjson PROPERTIES POSITION_INDEPENDENT_CODE ON)

# zstd 1.5.7: compression of the blobs in a game's .gpak packs. The player only decompresses;
# the compressor is linked only where it's used (the editor's packager).
file (GLOB ZSTD_SOURCES
	"${CMAKE_CURRENT_SOURCE_DIR}/zstd/lib/common/*.c"
	"${CMAKE_CURRENT_SOURCE_DIR}/zstd/lib/compress/*.c"
	"${CMAKE_CURRENT_SOURCE_DIR}/zstd/lib/decompress/*.c")
add_library (zstd STATIC ${ZSTD_SOURCES})
target_include_directories (zstd PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/zstd/lib)
# The x86-64 assembly decoder needs a GNU assembler; the C one is used everywhere instead.
target_compile_definitions (zstd PRIVATE ZSTD_DISABLE_ASM)
set_target_properties (zstd PROPERTIES POSITION_INDEPENDENT_CODE ON)

# Monocypher 4.0.2: XChaCha20-Poly1305 for encrypted packs and BLAKE2b for key checks. One portable
# C file (big-endian PS3 included).
add_library (monocypher STATIC "monocypher/src/monocypher.c")
target_include_directories (monocypher PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/monocypher/src)
set_target_properties (monocypher PROPERTIES POSITION_INDEPENDENT_CODE ON)

# bc7enc_rdo (MIT): BC1, BC4, BC5 (rgbcx) and BC7 for cooked textures. The decoders are in every
# runtime (a device without a format decodes it at load); the BC7 encoder only in the editor.
add_library (bcdec STATIC "bc7enc_rdo/rgbcx.cpp" "bc7enc_rdo/bc7decomp.cpp")
target_include_directories (bcdec PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/bc7enc_rdo)
set_target_properties (bcdec PROPERTIES POSITION_INDEPENDENT_CODE ON)
add_library (bc7enc STATIC "bc7enc_rdo/bc7enc.cpp")
target_include_directories (bc7enc PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/bc7enc_rdo)
set_target_properties (bc7enc PROPERTIES POSITION_INDEPENDENT_CODE ON)

# meshoptimizer 1.3 (MIT): the packager's mesh cook (vertex cache, overdraw and fetch order) and
# the vertex and index codecs cooked meshes are stored with, which every runtime decodes.
file (GLOB MESHOPT_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/meshoptimizer/src/*.cpp")
add_library (meshoptimizer STATIC ${MESHOPT_SOURCES})
target_include_directories (meshoptimizer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/meshoptimizer/src)
set_target_properties (meshoptimizer PROPERTIES POSITION_INDEPENDENT_CODE ON)

# SPIRV-Cross (Apache 2.0), vulkan-sdk-1.4.370.0: its command line program turns the SPIR-V Slang
# makes into each backend's language. The editor runs it to cook Slang shaders and ships it in its
# tools/ folder (cmake/ShaderTools.cmake); nothing links it.
if (GAUNTLET_BUILD_EDITOR)
	set (SPIRV_CROSS_CLI ON CACHE BOOL "" FORCE)
	set (SPIRV_CROSS_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
	set (SPIRV_CROSS_SHARED OFF CACHE BOOL "" FORCE)
	set (SPIRV_CROSS_SKIP_INSTALL ON CACHE BOOL "" FORCE)
	add_subdirectory (SPIRV-Cross EXCLUDE_FROM_ALL)
endif ()

# FMT lib
#set(FMT_MODULE ON)

add_subdirectory (fmt)

# GLM lib
add_subdirectory (glm)

# SDL2: window, OpenGL ES context, input, gamepads and audio. Windows uses the official
# 2.32 development package in SDL2/ (the same one devl uses); elsewhere the system's SDL2
# (libsdl2-dev on Debian and Ubuntu, sdl2 from Homebrew).
if (WIN32)
	set (SDL2_DIR "${CMAKE_CURRENT_SOURCE_DIR}/SDL2/cmake")
	find_package (SDL2 REQUIRED CONFIG)
	set (GAUNTLET_SDL2_DLL "${CMAKE_CURRENT_SOURCE_DIR}/SDL2/lib/x64/SDL2.dll" CACHE INTERNAL "")
else ()
	find_package (SDL2 REQUIRED)
	set (GAUNTLET_SDL2_DLL "" CACHE INTERNAL "")
endif ()
add_library (sdl2 INTERFACE)
if (TARGET SDL2::SDL2)
	target_link_libraries (sdl2 INTERFACE SDL2::SDL2)
else ()
	# Older SDL2 packages only set variables.
	target_include_directories (sdl2 INTERFACE ${SDL2_INCLUDE_DIRS})
	target_link_libraries (sdl2 INTERFACE ${SDL2_LIBRARIES})
endif ()
# Gauntlet has its own main().
target_compile_definitions (sdl2 INTERFACE SDL_MAIN_HANDLED)

# SDL2_net 2.2.0: UDP sockets for the LAN network transport, the same copy devl uses. Windows
# uses the official development package (SDL2_net.dll ships next to SDL2.dll); elsewhere it is
# built from the vendored source into the executables, so players need no extra package (Ubuntu
# 22.04 only has 2.0.1 anyway).
add_library (sdl2_net INTERFACE)
if (WIN32)
	set (SDL2_net_DIR "${CMAKE_CURRENT_SOURCE_DIR}/SDL2_net/cmake")
	find_package (SDL2_net REQUIRED CONFIG)
	target_link_libraries (sdl2_net INTERFACE SDL2_net::SDL2_net)
	set (GAUNTLET_SDL2_DLL "${GAUNTLET_SDL2_DLL};${CMAKE_CURRENT_SOURCE_DIR}/SDL2_net/lib/x64/SDL2_net.dll" CACHE INTERNAL "")
else ()
	add_library (sdl2_net_static STATIC
		"SDL2_net/src/SDLnet.c"
		"SDL2_net/src/SDLnetTCP.c"
		"SDL2_net/src/SDLnetUDP.c"
		"SDL2_net/src/SDLnetselect.c")
	target_include_directories (sdl2_net_static PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/SDL2_net/include")
	target_link_libraries (sdl2_net_static PRIVATE sdl2)
	set_target_properties (sdl2_net_static PROPERTIES POSITION_INDEPENDENT_CODE ON C_VISIBILITY_PRESET hidden)
	target_link_libraries (sdl2_net INTERFACE sdl2_net_static)
endif ()
target_link_libraries (sdl2_net INTERFACE sdl2)

# Steamworks: the "steam" network transport, when GAUNTLET_STEAM is on. The SDK isn't in the
# repository (Valve's terms): point STEAMWORKS_SDK_DIR at an unpacked copy (the folder with
# public/ and redistributable_bin/). Its steam_api library ships next to the executables, like
# SDL2's.
option (GAUNTLET_STEAM "Build the Steam network transport (needs the Steamworks SDK)" OFF)
set (STEAMWORKS_SDK_DIR "$ENV{STEAMWORKS_SDK}" CACHE PATH "The unpacked Steamworks SDK (with public/ and redistributable_bin/)")
if (GAUNTLET_STEAM)
	if (NOT EXISTS "${STEAMWORKS_SDK_DIR}/public/steam/steam_api.h")
		message (FATAL_ERROR "GAUNTLET_STEAM is on, but STEAMWORKS_SDK_DIR (\"${STEAMWORKS_SDK_DIR}\") isn't the Steamworks SDK")
	endif ()
	add_library (steam_api INTERFACE)
	target_include_directories (steam_api INTERFACE "${STEAMWORKS_SDK_DIR}/public")
	if (WIN32)
		target_link_libraries (steam_api INTERFACE "${STEAMWORKS_SDK_DIR}/redistributable_bin/win64/steam_api64.lib")
		set (GAUNTLET_SDL2_DLL "${GAUNTLET_SDL2_DLL};${STEAMWORKS_SDK_DIR}/redistributable_bin/win64/steam_api64.dll" CACHE INTERNAL "")
	elseif (APPLE)
		target_link_libraries (steam_api INTERFACE "${STEAMWORKS_SDK_DIR}/redistributable_bin/osx/libsteam_api.dylib")
	else ()
		target_link_libraries (steam_api INTERFACE "${STEAMWORKS_SDK_DIR}/redistributable_bin/linux64/libsteam_api.so")
	endif ()
endif ()


# ImGui lib
set (imgui_src STATIC
	"imgui/imgui.cpp"
	"imgui/imgui_demo.cpp"
	"imgui/imgui_draw.cpp"
	"imgui/imgui_tables.cpp"
	"imgui/imgui_widgets.cpp"
	"imgui/misc/cpp/imgui_stdlib.cpp"
)
add_library (imgui STATIC ${imgui_src})
target_include_directories (imgui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/imgui)

# Bullet3 lib
set (USE_DOUBLE_PRECISION OFF CACHE INTERNAL "")
set (USE_GRAPHICAL_BENCHMARK OFF CACHE INTERNAL "")
set (USE_SOFT_BODY_MULTI_BODY_DYNAMICS_WORLD ON CACHE INTERNAL "")
set (USE_OPENVR OFF CACHE INTERNAL "")
set (BUILD_SHARED_LIBS OFF CACHE INTERNAL "")
set (ENABLE_VHACD OFF CACHE INTERNAL "")
set (BULLET2_MULTITHREADING OFF CACHE INTERNAL "")
set (BUILD_CPU_DEMOS OFF CACHE INTERNAL "")
set (USE_GLUT OFF CACHE INTERNAL "")
set (BUILD_BULLET3 ON CACHE INTERNAL "")
set (BUILD_PYBULLET OFF CACHE INTERNAL "")
set (BUILD_ENET ON CACHE INTERNAL "")
set (BUILD_CLSOCKET ON CACHE INTERNAL "")
set (BUILD_EGL OFF CACHE INTERNAL "")
set (BUILD_OPENGL3_DEMOS OFF CACHE INTERNAL "")
set (BUILD_BULLET2_DEMOS OFF CACHE INTERNAL "")
set (BUILD_EXTRAS OFF CACHE INTERNAL "")
set (INSTALL_LIBS OFF CACHE INTERNAL "")
set (INSTALL_EXTRA_LIBS OFF CACHE INTERNAL "")
set (BUILD_UNIT_TESTS OFF CACHE INTERNAL "")
set (INSTALL_CMAKE_FILES OFF CACHE INTERNAL "")

add_subdirectory (bullet3)
add_library (bullet3 STATIC "bullet3/src/btBulletCollisionAll.cpp" "bullet3/src/btBulletDynamicsAll.cpp")# "bullet3/src/btLinearMathAll.cpp")
target_link_libraries(bullet3 Bullet3Collision Bullet3Dynamics LinearMath)
target_include_directories (bullet3 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/bullet3/src)

# Recast & Detour (v1.6.0, zlib licence): navigation meshes. Recast builds them from the level's
# colliders, Detour finds paths on them. Only these two parts are built, not the demo or tools.
file (GLOB RECAST_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/recastnavigation/Recast/Source/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/recastnavigation/Detour/Source/*.cpp")
add_library (recast_detour STATIC ${RECAST_SOURCES})
target_include_directories (recast_detour PUBLIC
	${CMAKE_CURRENT_SOURCE_DIR}/recastnavigation/Recast/Include
	${CMAKE_CURRENT_SOURCE_DIR}/recastnavigation/Detour/Include)


# ImGui SDL2
add_library (imgui_sdl2 STATIC "imgui/backends/imgui_impl_sdl2.cpp")
target_link_libraries (imgui_sdl2 PUBLIC sdl2)
target_include_directories (imgui_sdl2 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/imgui)

# GLAD lib (OpenGL ES 3.2 and every extension; the renderer checks at runtime what it got)
add_subdirectory (glad)

# ImGui OpenGL3 (detects the ES context at runtime)
add_library (imgui_opengl3 STATIC "imgui/backends/imgui_impl_opengl3.cpp")
target_include_directories (imgui_opengl3 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/imgui)

# STB lib (stb_vorbis is used by the audio module, stb_image by the editor importer)
add_library (stb INTERFACE)
set_property(TARGET stb APPEND PROPERTY INTERFACE_INCLUDE_DIRECTORIES ${CMAKE_CURRENT_SOURCE_DIR}/stb)

if (GAUNTLET_BUILD_EDITOR)

	# Assimp (without its own unit tests: ctest runs Gauntlet's)
	set (ASSIMP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
	add_subdirectory (assimp)

	# ImPlot lib
	add_library (implot STATIC "implot/implot.cpp" "implot/implot_demo.cpp" "implot/implot_items.cpp")
	target_link_libraries (implot imgui)
	target_include_directories (implot PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/implot)

	# ImGuizmo lib
	add_library (ImGuizmo STATIC "ImGuizmo/src/GraphEditor.cpp" "ImGuizmo/src/ImCurveEdit.cpp" "ImGuizmo/src/ImGradient.cpp" "ImGuizmo/src/ImGuizmo.cpp" "ImGuizmo/src/ImSequencer.cpp")
	target_link_libraries (ImGuizmo imgui)
	target_include_directories (ImGuizmo PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/ImGuizmo/src)

	# Code editor widget (goossens/ImGuiColorTextEdit), used by the script editor
	add_library (texteditor STATIC "ImGuiColorTextEdit/TextEditor.cpp")
	target_include_directories (texteditor PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/ImGuiColorTextEdit)
	target_link_libraries (texteditor PUBLIC imgui)
	if (MSVC)
		target_compile_options (texteditor PRIVATE /utf-8)
	endif ()

	# IconFontCppHeaders lib
	add_library (IconFontCppHeaders INTERFACE)
	set_property (TARGET IconFontCppHeaders APPEND PROPERTY INTERFACE_INCLUDE_DIRECTORIES ${CMAKE_CURRENT_SOURCE_DIR}/IconFontCppHeaders)

	# Font-Awesome
	add_library (FontAwesome INTERFACE)
	target_compile_definitions (FontAwesome INTERFACE FONT_AWESOME_6_BRANDS_REGULAR_400="${CMAKE_CURRENT_SOURCE_DIR}/Font-Awesome/otfs/Font Awesome 6 Brands-Regular-400.otf")
	target_compile_definitions (FontAwesome INTERFACE FONT_AWESOME_6_FREE_REGULAR_400="${CMAKE_CURRENT_SOURCE_DIR}/Font-Awesome/otfs/Font Awesome 6 Free-Regular-400.otf")
	target_compile_definitions (FontAwesome INTERFACE FONT_AWESOME_6_FREE_SOLID_900="${CMAKE_CURRENT_SOURCE_DIR}/Font-Awesome/otfs/Font Awesome 6 Free-Solid-900.otf")

	# free-fonts
	add_library (FreeFonts INTERFACE)
	target_compile_definitions (FreeFonts INTERFACE FREE_FONTS_DROID_SANS="${CMAKE_CURRENT_SOURCE_DIR}/free-fonts/Droid/Droid Sans/TTF/DroidSans.ttf")
	target_compile_definitions (FreeFonts INTERFACE FREE_FONTS_DROID_SANS_BOLD="${CMAKE_CURRENT_SOURCE_DIR}/free-fonts/Droid/Droid Sans/TTF/DroidSans-Bold.ttf")
	target_compile_definitions (FreeFonts INTERFACE FREE_FONTS_DROID_SANS_MONO="${CMAKE_CURRENT_SOURCE_DIR}/free-fonts/Droid/Droid Sans Mono/TTF/DroidSansMono.ttf")

	# The fonts the editor loads, for a release (engine/fonts, see gauntlet_install_editor).
	set (GAUNTLET_EDITOR_FONTS
		"${CMAKE_CURRENT_SOURCE_DIR}/Font-Awesome/otfs/Font Awesome 6 Free-Solid-900.otf"
		"${CMAKE_CURRENT_SOURCE_DIR}/Font-Awesome/LICENSE.txt"
		"${CMAKE_CURRENT_SOURCE_DIR}/free-fonts/Droid/Droid Sans/TTF/DroidSans.ttf"
		"${CMAKE_CURRENT_SOURCE_DIR}/free-fonts/Droid/Droid Sans/TTF/DroidSans-Bold.ttf"
		"${CMAKE_CURRENT_SOURCE_DIR}/free-fonts/Droid/Droid Sans Mono/TTF/DroidSansMono.ttf"
		CACHE INTERNAL "")

endif ()

# Wren: the wren submodule, Belfer/wren on branch dev (upstream Wren plus the debugger hooks,
# GC fixes, WeakRef and signals); ImWren tracks its main branch, which pins the same dev. ImWren (Belfer/ImWren) builds it as ImWren::Wren, which the engine links
# through ImWren::Debugger, so the engine and ImWren share one Wren and configuring downloads
# nothing. In the editor ImWren::ImWren adds the script editor and debug panel (on our imgui
# and texteditor targets).
set (FETCHCONTENT_SOURCE_DIR_WREN "${CMAKE_CURRENT_SOURCE_DIR}/wren" CACHE PATH "" FORCE)
set (IMWREN_IMGUI_TARGET imgui CACHE STRING "" FORCE)
set (IMWREN_TEXTEDITOR_TARGET texteditor CACHE STRING "" FORCE)
set (IMWREN_BUILD_UI ${GAUNTLET_BUILD_EDITOR} CACHE BOOL "" FORCE)
set (IMWREN_FETCH_DEPS OFF CACHE BOOL "" FORCE)
set (IMWREN_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set (IMWREN_BUILD_EXAMPLE OFF CACHE BOOL "" FORCE)
add_subdirectory (ImWren)
