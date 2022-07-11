cmake_minimum_required(VERSION 3.1)

project(Gauntlet)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_compile_definitions(ASSETSPATH="${CMAKE_CURRENT_SOURCE_DIR}/../Assets")

add_subdirectory (extern)

# Game runtime
set(GAME_LEVELS_SRCS
	"src/Game/Levels/Level1.cpp"
	"src/Game/Levels/Level2.cpp"
	"src/Game/Levels/Level3.cpp"
	"src/Game/Levels/LevelMenu.cpp"
	"src/Game/Levels/LevelTest.cpp"
)

set(GAME_SCRIPTS_SRCS
	"src/Game/Scripts/CameraControllerScript.cpp"
	"src/Game/Scripts/CharacterControllerScript.cpp"
	"src/Game/Scripts/DoorScript.cpp"
	"src/Game/Scripts/EnemyControllerScript.cpp"
	"src/Game/Scripts/EnemySpawnerScript.cpp"
	"src/Game/Scripts/FreeLookScript.cpp"
	"src/Game/Scripts/HudScript.cpp"
	"src/Game/Scripts/KeyScript.cpp"
	"src/Game/Scripts/MenuScript.cpp"
	"src/Game/Scripts/PlayerControllerScript.cpp"
	"src/Game/Scripts/PotionScript.cpp"
	"src/Game/Scripts/ProjectileScript.cpp"
	"src/Game/Scripts/TreasureScript.cpp"
)

add_executable (GauntletApp "src/Game/GauntletApp.cpp" "src/Game/PlayerSetup.cpp" ${GAME_LEVELS_SRCS} ${GAME_SCRIPTS_SRCS})
target_link_libraries (GauntletApp LINK_PUBLIC Engine)
target_include_directories (GauntletApp PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)