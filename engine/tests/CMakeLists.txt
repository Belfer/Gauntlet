# The engine's tests: plain executables that return non-zero on failure, run by ctest.

function (gauntlet_add_test NAME SOURCE)
	add_executable (${NAME} ${SOURCE})
	target_link_libraries (${NAME} PRIVATE gauntlet_net)
	if (WIN32 AND GAUNTLET_SDL2_DLL)
		# SDL2.dll and SDL2_net.dll next to the test, as next to the game.
		add_custom_command (TARGET ${NAME} POST_BUILD
			COMMAND ${CMAKE_COMMAND} -E copy_if_different ${GAUNTLET_SDL2_DLL} "$<TARGET_FILE_DIR:${NAME}>")
	endif ()
endfunction ()

gauntlet_add_test (gauntlet_net_tests "transport_tests.cpp")
add_test (NAME transport COMMAND gauntlet_net_tests)

gauntlet_add_test (gauntlet_session_tests "session_tests.cpp")
add_test (NAME session COMMAND gauntlet_session_tests)

gauntlet_add_test (gauntlet_input_stream_tests "input_stream_tests.cpp")
add_test (NAME input_stream COMMAND gauntlet_input_stream_tests)

gauntlet_add_test (gauntlet_net_value_tests "net_value_tests.cpp")
add_test (NAME net_value COMMAND gauntlet_net_value_tests)
