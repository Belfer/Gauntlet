cmake_minimum_required (VERSION 3.1)

include_directories (${CMAKE_CURRENT_SOURCE_DIR}/include)

set (GAUNTLET_GAME_SRCS
	"src/DummyGame.cpp"
)

add_library (GauntletGame STATIC ${GAUNTLET_GAME_SRCS})
target_link_libraries (GauntletGame Engine)
target_include_directories (GauntletGame PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

add_executable (Gauntlet "Gauntlet.cpp")
target_link_libraries (Gauntlet GauntletGame)