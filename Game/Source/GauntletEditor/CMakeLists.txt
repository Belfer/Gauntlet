cmake_minimum_required (VERSION 3.1)

include_directories (${CMAKE_CURRENT_SOURCE_DIR}/include)

set (GAUNTLET_EDITOR_SRCS
	"src/DummyEditor.cpp"
)

add_executable (GauntletEditor "GauntletEditor.cpp" ${GAUNTLET_EDITOR_SRCS})
target_link_libraries (GauntletEditor GauntletGame Editor)