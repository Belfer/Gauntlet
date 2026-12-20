cmake_minimum_required (VERSION 3.22)

project (Gauntlet VERSION 0.2.0 LANGUAGES C CXX)

add_subdirectory (extern/bx)

include_directories (${CMAKE_CURRENT_SOURCE_DIR}/include)

# Builds Gauntlet (the game) and GauntletEditor, plus the package rules.
bx_add_game (Gauntlet
	PROJECT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/game"
	SOURCES
		"src/application.cpp"
		"src/framework/components/custom_cmp.cpp"
		"src/framework/systems/custom_sys.cpp"
	EDITOR_SOURCES
		"src/editor/inspector.cpp"
)

include (CPack)
