cmake_minimum_required (VERSION 3.1)

include_directories (${CMAKE_CURRENT_SOURCE_DIR}/include)

set (GAUNTLET_EDITOR_SRCS
	"src/GauntletEditor.cpp"
	"src/DummyView.cpp"
)

add_executable (GauntletEditor "GauntletEditorMain.cpp" ${GAUNTLET_EDITOR_SRCS})
target_link_libraries (GauntletEditor GauntletGame Editor)