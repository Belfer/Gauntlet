cmake_minimum_required (VERSION 3.22)

project (Gauntlet VERSION 1.0.1 LANGUAGES C CXX)

# The project the player runs when started without one, and the one the start screen lists
# on a fresh checkout.
set (GAUNTLET_DEFAULT_PROJECT "${CMAKE_CURRENT_SOURCE_DIR}/demo/GildedSin.project" CACHE FILEPATH "Project the player runs by default")
# A build folder configured before the demo was renamed (Dungeon.project) still caches the old path.
if (NOT EXISTS "${GAUNTLET_DEFAULT_PROJECT}")
	set (GAUNTLET_DEFAULT_PROJECT "${CMAKE_CURRENT_SOURCE_DIR}/demo/GildedSin.project" CACHE FILEPATH "Project the player runs by default" FORCE)
endif ()

# ctest runs the engine's tests (engine/tests).
enable_testing ()

add_subdirectory (engine)

# Builds Gauntlet (the player) and GauntletEditor.
gauntlet_add_executables ()

# What CPack packages: the demo game (`cmake --workflow --preset package`), or with
# GAUNTLET_PACKAGE_EDITOR a release of the engine: the editor, the player and the demo as its
# sample (on Windows an installer, with Inno Setup 6; see .github/workflows/build.yml).
option (GAUNTLET_PACKAGE_EDITOR "CPack packages the editor (a release) instead of the demo game" OFF)

gauntlet_package_project ("${CMAKE_CURRENT_SOURCE_DIR}/demo/GildedSin.project")
if (GAUNTLET_BUILD_EDITOR)
	gauntlet_install_editor ("${CMAKE_CURRENT_SOURCE_DIR}/demo/GildedSin.project")
endif ()

if (GAUNTLET_PACKAGE_EDITOR)
	set (CPACK_PACKAGE_NAME "Gauntlet")
	set (CPACK_PACKAGE_VENDOR "Conor Damery")
	set (CPACK_PACKAGE_DESCRIPTION_SUMMARY "Gauntlet: a small 3D game engine and editor, scripted in Wren")
	set (CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
	set (CPACK_PACKAGE_INSTALL_DIRECTORY "Gauntlet")
	set (CPACK_PACKAGE_FILE_NAME "Gauntlet-${PROJECT_VERSION}-windows-x64-setup")
	set (CPACK_PACKAGE_DIRECTORY "${CMAKE_BINARY_DIR}/cpack")
	set (CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
	set (CPACK_COMPONENTS_ALL editor)
	# The installer puts the files straight into the install folder.
	set (CPACK_INCLUDE_TOPLEVEL_DIRECTORY OFF)
	set (CPACK_COMPONENT_INCLUDE_TOPLEVEL_DIRECTORY OFF)
	set (CPACK_COMPONENT_EDITOR_DISPLAY_NAME "Gauntlet Editor")
	set (CPACK_COMPONENT_EDITOR_REQUIRED ON)
	set (CPACK_COMPONENT_EDITOR_HIDDEN ON)
	set (CPACK_PACKAGE_EXECUTABLES "GauntletEditor" "Gauntlet Editor")
	set (CPACK_CREATE_DESKTOP_LINKS "GauntletEditor")
	if (WIN32)
		set (CPACK_GENERATOR "INNOSETUP")
		set (CPACK_INNOSETUP_USE_MODERN_WIZARD ON)
		set (CPACK_INNOSETUP_ARCHITECTURE x64)
		set (CPACK_INNOSETUP_ICON_FILE "${CMAKE_CURRENT_SOURCE_DIR}/engine/resources/icon.ico")
		set (CPACK_INNOSETUP_SETUP_SetupIconFile "${CMAKE_CURRENT_SOURCE_DIR}/engine/resources/icon.ico")
		# The same id in every release, so a new version installs over the old one.
		set (CPACK_INNOSETUP_SETUP_AppId "Belfer.Gauntlet")
		# Just for the current user by default (no admin, and the sample stays writable);
		# the installer can still install for everyone.
		set (CPACK_INNOSETUP_SETUP_PrivilegesRequired "lowest")
		set (CPACK_INNOSETUP_SETUP_PrivilegesRequiredOverridesAllowed "dialog commandline")
		set (CPACK_INNOSETUP_INSTALL_ROOT "{autopf}")
		set (CPACK_INNOSETUP_RUN_EXECUTABLES "GauntletEditor")
		set (CPACK_INNOSETUP_SETUP_UninstallDisplayIcon "{app}\\GauntletEditor.exe")
	else ()
		set (CPACK_GENERATOR "TGZ")
	endif ()
endif ()

include (CPack)
