cmake_minimum_required(VERSION 3.1)

project(CySam)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_compile_definitions(ASSETSPATH="${CMAKE_CURRENT_SOURCE_DIR}/../Assets")

add_subdirectory (extern)

# Game runtime
set(SCRIPTS_SRCS
	"src/Game/Scripts/FreeLookScript.cpp"
)

add_executable (CySamApp "src/Game/CySamApp.cpp" ${SCRIPTS_SRCS})
target_link_libraries (CySamApp LINK_PUBLIC Engine)
target_include_directories (CySamApp PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

# Server runtime
add_executable (CySamServer "src/Server/CySamServer.cpp")
target_link_libraries (CySamServer LINK_PUBLIC Engine)
target_include_directories (CySamServer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)