# bx_add_game: the game executable, the editor executable (when BX_BUILD_EDITOR is on),
# and the rules that package the game.
#
#   bx_add_game (Gauntlet
#       SOURCES      game sources, built into both executables
#       EDITOR_SOURCES  extra sources for the editor only
#       PROJECT_DIR  folder holding assets/ and settings/game.json)
#
# A packaged game is laid out as:
#   <Title>/<game>.exe
#   <Title>/assets/...       everything except the "Package Exclude" patterns in game.json
#   <Title>/settings/game.json
#   <Title>/*.dll            the MSVC runtime, so it runs without installing a redistributable
#
# Package from the editor (File > Package Game), or from the command line:
#   cmake --workflow --preset package
# or install just the game somewhere:
#   cmake --install out/build/windows --config Release --component game --prefix <folder>

function (bx_add_game NAME)
	cmake_parse_arguments (ARG "" "PROJECT_DIR" "SOURCES;EDITOR_SOURCES" ${ARGN})

	set (settings_file "${ARG_PROJECT_DIR}/settings/game.json")
	set_property (DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${settings_file}")

	# Package options come from the project settings, so the editor and CMake agree.
	set (title "${NAME}")
	set (excludes "")
	if (EXISTS "${settings_file}")
		file (READ "${settings_file}" settings_json)
		string (JSON value ERROR_VARIABLE err GET "${settings_json}" "string" "Title")
		if (NOT err)
			set (title "${value}")
		endif ()
		string (JSON value ERROR_VARIABLE err GET "${settings_json}" "string" "Package Exclude")
		if (NOT err)
			set (excludes "${value}")
		endif ()
	endif ()

	# --- Game ---
	add_executable (${NAME} ${ARG_SOURCES})
	target_link_libraries (${NAME} PRIVATE bx)

	# The MSVC runtime DLLs, copied next to the game so the editor's packager can ship them.
	set (CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP TRUE)
	include (InstallRequiredSystemLibraries)
	if (CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS)
		add_custom_command (TARGET ${NAME} POST_BUILD
			COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:${NAME}>/redist"
			COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS} "$<TARGET_FILE_DIR:${NAME}>/redist"
			VERBATIM)
	endif ()

	# --- Editor ---
	if (BX_BUILD_EDITOR)
		add_executable (${NAME}Editor ${ARG_SOURCES} ${ARG_EDITOR_SOURCES})
		target_link_libraries (${NAME}Editor PRIVATE bx_editor)
		# Tells the editor's packager which executable is the game.
		set (game_info "${CMAKE_CURRENT_BINARY_DIR}/${NAME}_game_info.cpp")
		file (GENERATE OUTPUT "${game_info}"
			CONTENT "extern const char* const g_bxGameExecutable = \"$<TARGET_FILE_NAME:${NAME}>\";\n")
		target_sources (${NAME}Editor PRIVATE "${game_info}")
		# Building the editor always builds the game it packages.
		add_dependencies (${NAME}Editor ${NAME})

		if (MSVC)
			set_property (DIRECTORY ${CMAKE_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT ${NAME}Editor)
			set_target_properties (${NAME}Editor PROPERTIES VS_DEBUGGER_WORKING_DIRECTORY "${ARG_PROJECT_DIR}")
		endif ()
	endif ()

	if (MSVC)
		set_target_properties (${NAME} PROPERTIES VS_DEBUGGER_WORKING_DIRECTORY "${ARG_PROJECT_DIR}")
	endif ()

	# --- Install / package ---
	set (exclude_args "")
	foreach (pattern IN LISTS excludes)
		list (APPEND exclude_args PATTERN "${pattern}" EXCLUDE)
	endforeach ()

	install (TARGETS ${NAME} RUNTIME DESTINATION . COMPONENT game)
	install (DIRECTORY "${ARG_PROJECT_DIR}/assets" DESTINATION . COMPONENT game ${exclude_args})
	install (FILES "${settings_file}" DESTINATION settings COMPONENT game)
	if (CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS)
		install (PROGRAMS ${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS} DESTINATION . COMPONENT game)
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
