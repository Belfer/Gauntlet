# The executables and the rules that package a project.
#
#   gauntlet_add_executables ()
#       Gauntlet        the game player: runs a project (Gauntlet <path/Name.project>), or the
#                       packaged game it ships as (its data next to it)
#       GauntletEditor  the editor (when GAUNTLET_BUILD_EDITOR is on): GauntletEditor <path/Name.project>,
#                       or the start screen without one
#
#   gauntlet_install_editor (<path/Name.project>)
#       Install rules (component "editor") for a release of the engine itself, with that
#       project as its sample; CPack makes the Windows installer from them (see the top
#       CMakeLists.txt and .github/workflows/build.yml):
#           <prefix>/GauntletEditor[.exe], Gauntlet[.exe]   the editor and the player it packages
#           <prefix>/engine/{resources,wren,fonts}          the engine's own files (File::GetEngineDir)
#           <prefix>/samples/<Name>/                         the sample project (File::GetDefaultProject)
#           <prefix>/tools/                                  slangc and spirv-cross, for cooking Slang shaders (ShaderTools.cmake)
#           <prefix>/LICENSE.txt, README.md
#
#   gauntlet_package_project (<path/Name.project>)
#       Install rules for one project, so CMake can package it too:
#           cmake --workflow --preset package
#       or install it somewhere:
#           cmake --install out/build/windows --config Release --component game --prefix <folder>
#
# A packaged game is laid out as (the editor's File > Package game makes the same):
#   <Title>/<Title>.exe      the player
#   <Title>/<Title>.project  the project file, with the project settings
#   <Title>/assets/...       everything except the "Package Exclude" patterns in the project settings
#   <Title>/*.dll            the MSVC runtime, so it runs without installing a redistributable


include (${CMAKE_CURRENT_LIST_DIR}/ShaderTools.cmake)

function (gauntlet_add_executables)
	set (sources
		"${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../src/gauntlet/runtime/application.cpp"
		"${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../src/gauntlet/runtime/player_key.cpp")
	if (WIN32)
		list (APPEND sources "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../resources/gauntlet.rc")
	endif ()

	# --- Player ---
	add_executable (Gauntlet ${sources})
	target_link_libraries (Gauntlet PRIVATE gauntlet)

	# --- Hardened player ---
	# A project's generated key code (GauntletEditor <path/Name.project> --harden <file.cpp>) builds
	# GauntletHardened next to the player: the same player, with no key slot, recovering that
	# project's pack key with code generated for it alone. File > Package game uses it when the
	# project's "Package Player" is "hardened". The file holds the key: keep it out of git.
	set (GAUNTLET_HARDENED_KEY "" CACHE FILEPATH "A project's generated key code (GauntletEditor <project> --harden <file.cpp>); builds GauntletHardened")
	if (GAUNTLET_HARDENED_KEY)
		if (NOT EXISTS "${GAUNTLET_HARDENED_KEY}")
			message (FATAL_ERROR "GAUNTLET_HARDENED_KEY: ${GAUNTLET_HARDENED_KEY} doesn't exist. Make it with GauntletEditor <project> --harden <file.cpp>.")
		endif ()
		add_executable (GauntletHardened ${sources} "${GAUNTLET_HARDENED_KEY}")
		target_link_libraries (GauntletHardened PRIVATE gauntlet)
		target_compile_definitions (GauntletHardened PRIVATE GAUNTLET_HARDENED_KEY)
		set_property (DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${GAUNTLET_HARDENED_KEY}")
	endif ()

	# The DLLs the executables need (SDL2, SDL2_net and the MSVC runtime): the SDL ones next to them so they
	# run from the build tree, and all of them in redist/ so the editor's packager ships them.
	set (CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP TRUE)
	include (InstallRequiredSystemLibraries)
	set (runtime_libs ${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS} ${GAUNTLET_SDL2_DLL})
	if (runtime_libs)
		add_custom_command (TARGET Gauntlet POST_BUILD
			COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:Gauntlet>/redist"
			COMMAND ${CMAKE_COMMAND} -E copy_if_different ${runtime_libs} "$<TARGET_FILE_DIR:Gauntlet>/redist"
			VERBATIM)
	endif ()
	if (GAUNTLET_SDL2_DLL)
		add_custom_command (TARGET Gauntlet POST_BUILD
			COMMAND ${CMAKE_COMMAND} -E copy_if_different ${GAUNTLET_SDL2_DLL} "$<TARGET_FILE_DIR:Gauntlet>"
			VERBATIM)
	endif ()
	set (GAUNTLET_RUNTIME_LIBS "${runtime_libs}" PARENT_SCOPE)

	# --- Editor ---
	if (GAUNTLET_BUILD_EDITOR)
		add_executable (GauntletEditor ${sources})
		target_link_libraries (GauntletEditor PRIVATE gauntlet_editor)
		# Tells the editor's packager which executable is the player.
		set (game_info "${CMAKE_CURRENT_BINARY_DIR}/gauntlet_game_info.cpp")
		file (GENERATE OUTPUT "${game_info}"
			CONTENT "extern const char* const g_gameExecutable = \"$<TARGET_FILE_NAME:Gauntlet>\";\n")
		target_sources (GauntletEditor PRIVATE "${game_info}")
		# Building the editor always builds the player it packages.
		add_dependencies (GauntletEditor Gauntlet)
		# Its own slangc and spirv-cross, in tools/ next to it (ShaderTools.cmake).
		gauntlet_copy_shader_tools (GauntletEditor)

		if (MSVC)
			set_property (DIRECTORY ${CMAKE_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT GauntletEditor)
		endif ()
	endif ()
endfunction ()

function (gauntlet_package_project PROJECT_FILE)
	get_filename_component (project_dir "${PROJECT_FILE}" DIRECTORY)
	set_property (DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${PROJECT_FILE}")

	# Package options come from the project settings, so the editor and CMake agree.
	get_filename_component (title "${PROJECT_FILE}" NAME_WE)
	set (excludes "")
	if (EXISTS "${PROJECT_FILE}")
		file (READ "${PROJECT_FILE}" settings_json)
		string (JSON value ERROR_VARIABLE err GET "${settings_json}" "string" "Title")
		if (NOT err)
			set (title "${value}")
		endif ()
		string (JSON value ERROR_VARIABLE err GET "${settings_json}" "string" "Package Exclude")
		if (NOT err)
			set (excludes "${value}")
		endif ()
	endif ()

	set (exclude_args "")
	foreach (pattern IN LISTS excludes)
		list (APPEND exclude_args PATTERN "${pattern}" EXCLUDE)
	endforeach ()

	# Files are named after the title without spaces (File::FileNameFromTitle).
	string (REGEX REPLACE "[ \t<>:\"/\\|?*]" "" title "${title}")

	install (PROGRAMS "$<TARGET_FILE:Gauntlet>" DESTINATION . RENAME "${title}${CMAKE_EXECUTABLE_SUFFIX}" COMPONENT game)
	install (DIRECTORY "${project_dir}/assets" DESTINATION . COMPONENT game ${exclude_args})
	install (FILES "${PROJECT_FILE}" DESTINATION . RENAME "${title}.project" COMPONENT game)
	if (GAUNTLET_RUNTIME_LIBS)
		install (PROGRAMS ${GAUNTLET_RUNTIME_LIBS} DESTINATION . COMPONENT game)
	endif ()

	if (WIN32)
		set (platform "win64")
	else ()
		string (TOLOWER "${CMAKE_SYSTEM_NAME}" platform)
	endif ()

	set (CPACK_PACKAGE_NAME "${title}" PARENT_SCOPE)
	set (CPACK_PACKAGE_VERSION "${PROJECT_VERSION}" PARENT_SCOPE)
	set (CPACK_PACKAGE_FILE_NAME "${title}-${PROJECT_VERSION}-${platform}" PARENT_SCOPE)
	set (CPACK_PACKAGE_DIRECTORY "${CMAKE_SOURCE_DIR}/out/package" PARENT_SCOPE)
	set (CPACK_INCLUDE_TOPLEVEL_DIRECTORY ON PARENT_SCOPE)
	set (CPACK_COMPONENT_INCLUDE_TOPLEVEL_DIRECTORY ON PARENT_SCOPE)
	set (CPACK_GENERATOR "ZIP" PARENT_SCOPE)
	# Third-party libraries add their own install rules; ship only the game.
	set (CPACK_COMPONENTS_ALL game PARENT_SCOPE)
	set (CPACK_ARCHIVE_COMPONENT_INSTALL ON PARENT_SCOPE)
	set (CPACK_COMPONENTS_GROUPING ALL_COMPONENTS_IN_ONE PARENT_SCOPE)
endfunction ()

function (gauntlet_install_editor PROJECT_FILE)
	get_filename_component (project_dir "${PROJECT_FILE}" DIRECTORY)
	get_filename_component (project_name "${PROJECT_FILE}" NAME_WE)
	set (engine_dir "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/..")

	install (TARGETS GauntletEditor Gauntlet RUNTIME DESTINATION . COMPONENT editor)
	# The MSVC runtime: next to the editor so it runs without a redistributable, and in
	# redist/ for the packager to ship with games.
	if (GAUNTLET_RUNTIME_LIBS)
		install (PROGRAMS ${GAUNTLET_RUNTIME_LIBS} DESTINATION . COMPONENT editor)
		install (PROGRAMS ${GAUNTLET_RUNTIME_LIBS} DESTINATION redist COMPONENT editor)
	endif ()

	install (DIRECTORY "${engine_dir}/resources" "${engine_dir}/wren" DESTINATION engine COMPONENT editor
		PATTERN "CMakeLists.txt" EXCLUDE PATTERN "*.rc" EXCLUDE)
	install (FILES ${GAUNTLET_EDITOR_FONTS} DESTINATION engine/fonts COMPONENT editor)

	# The sample, without its per-user editor state or packaged games.
	install (FILES "${PROJECT_FILE}" DESTINATION "samples/${project_name}" COMPONENT editor)
	install (DIRECTORY "${project_dir}/assets" DESTINATION "samples/${project_name}" COMPONENT editor)

	gauntlet_install_shader_tools ()

	install (FILES "${CMAKE_SOURCE_DIR}/LICENSE" DESTINATION . RENAME LICENSE.txt COMPONENT editor)
	install (FILES "${CMAKE_SOURCE_DIR}/README.md" DESTINATION . COMPONENT editor)
endfunction ()
