# The engine's tests: plain executables that return non-zero on failure, run by ctest.

add_executable (gauntlet_net_tests "transport_tests.cpp")
target_link_libraries (gauntlet_net_tests PRIVATE gauntlet_net)
if (WIN32 AND GAUNTLET_SDL2_DLL)
	# SDL2.dll and SDL2_net.dll next to the test, as next to the game.
	add_custom_command (TARGET gauntlet_net_tests POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_if_different ${GAUNTLET_SDL2_DLL} "$<TARGET_FILE_DIR:gauntlet_net_tests>")
endif ()
add_test (NAME transport COMMAND gauntlet_net_tests)
