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

# FMT lib
#set(FMT_MODULE ON)

add_subdirectory (fmt)

# GLM lib
add_subdirectory (glm)

# Portaudio lib
add_subdirectory (portaudio)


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

# Box2D lib
set (BOX2D_BUILD_UNIT_TESTS OFF CACHE INTERNAL "")
set (BOX2D_BUILD_TESTBED OFF CACHE INTERNAL "")
set (BOX2D_BUILD_DOCS OFF CACHE INTERNAL "")
set (BOX2D_USER_SETTINGS OFF CACHE INTERNAL "")
set (BUILD_SHARED_LIBS OFF CACHE INTERNAL "")

add_subdirectory (box2d)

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


if (GAUNTLET_WINDOW_BACKEND STREQUAL "GLFW")
	if (CMAKE_SYSTEM_NAME STREQUAL "Linux")
		set (GLFW_BUILD_WAYLAND OFF)
	endif ()

    # GLFW lib
	add_subdirectory (glfw)

	# ImGui GLFW
	add_library (imgui_glfw STATIC "imgui/backends/imgui_impl_glfw.cpp")
	target_link_libraries (imgui_glfw glfw)
	target_include_directories (imgui_glfw PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/imgui)

endif ()

if (GAUNTLET_GRAPHICS_BACKEND STREQUAL "OpenGL")
    # GLAD lib
	add_subdirectory (glad)

	# ImGui OpenGL3
	add_library (imgui_opengl3 STATIC "imgui/backends/imgui_impl_opengl3.cpp")
	target_include_directories (imgui_opengl3 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/imgui)

elseif (GAUNTLET_GRAPHICS_BACKEND STREQUAL "Vulkan")
    # Vulkan
	find_package(Vulkan REQUIRED)
	add_library(vulkan INTERFACE)
	target_link_libraries(vulkan INTERFACE Vulkan::Vulkan)# Vulkan::glslang Vulkan::glslang-spirv)
	
	# Glslang
	#set (ENABLE_OPT OFF)
	#set (BUILD_EXTERNAL OFF)
	#set (BUILD_SHARED_LIBS OFF)
	add_subdirectory (glslang)

endif ()

# STB lib (stb_vorbis is used by the audio module, stb_image by the editor importer)
add_library (stb INTERFACE)
set_property(TARGET stb APPEND PROPERTY INTERFACE_INCLUDE_DIRECTORIES ${CMAKE_CURRENT_SOURCE_DIR}/stb)

if (GAUNTLET_BUILD_EDITOR)

	# Assimp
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

# Wren: the wren submodule, Belfer/wren on branch debugger-hooks (upstream Wren plus the
# debugger hooks). ImWren (Belfer/ImWren) builds it as ImWren::Wren, which the engine links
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

# GoogleTest
set (gtest_force_shared_crt ON)
add_subdirectory (googletest)