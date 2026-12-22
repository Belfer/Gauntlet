# Compiles SDL's controller mapping database into the engine, so games ship no file for it.
#
#   gauntlet_embed_gamepad_db (<target> <gamecontrollerdb.txt>)
#       Adds gamecontrollerdb.c to <target>: the mappings for the platform being built, as
#           extern const unsigned char gamecontrollerdb_data[];
#           extern const unsigned gamecontrollerdb_size;
#       declared in gamecontrollerdb.h (in the target's include path).
#
# Only the platform's own lines are kept (SDL skips the others anyway), about a third of the file.
# The bytes go into an array rather than a string literal: MSVC caps string literals at 64 KB.

function (gauntlet_embed_gamepad_db TARGET DB_FILE)
	if (WIN32)
		set (platform "Windows")
	elseif (APPLE)
		set (platform "Mac OS X")
	elseif (ANDROID)
		set (platform "Android")
	else ()
		set (platform "Linux")
	endif ()

	set (out_dir "${CMAKE_BINARY_DIR}/gamepad_db")
	file (MAKE_DIRECTORY "${out_dir}")
	file (WRITE "${out_dir}/gamecontrollerdb.h"
		"#pragma once\n#ifdef __cplusplus\nextern \"C\" {\n#endif\n"
		"extern const unsigned char gamecontrollerdb_data[];\nextern const unsigned gamecontrollerdb_size;\n"
		"#ifdef __cplusplus\n}\n#endif\n")

	add_custom_command (
		OUTPUT "${out_dir}/gamecontrollerdb.c"
		COMMAND ${CMAKE_COMMAND}
			"-DGAMEPAD_DB_INPUT=${DB_FILE}"
			"-DGAMEPAD_DB_OUTPUT=${out_dir}/gamecontrollerdb.c"
			"-DGAMEPAD_DB_PLATFORM=${platform}"
			-P "${CMAKE_CURRENT_FUNCTION_LIST_FILE}"
		MAIN_DEPENDENCY "${DB_FILE}"
		DEPENDS "${CMAKE_CURRENT_FUNCTION_LIST_FILE}"
		COMMENT "Embedding the ${platform} controller mappings"
		VERBATIM)

	target_sources (${TARGET} PRIVATE "${out_dir}/gamecontrollerdb.c")
	target_include_directories (${TARGET} PUBLIC "${out_dir}")
endfunction ()

# Script mode: the build step that writes gamecontrollerdb.c.
if (GAMEPAD_DB_OUTPUT)
	file (STRINGS "${GAMEPAD_DB_INPUT}" lines REGEX "platform:${GAMEPAD_DB_PLATFORM},")
	list (LENGTH lines count)
	string (JOIN "\n" text ${lines})
	string (REPLACE "\r" "" text "${text}")
	string (APPEND text "\n")

	# Bytes as hex, then as C: "41" -> "0x41,".
	string (HEX "${text}" hex)
	string (LENGTH "${hex}" hex_length)
	math (EXPR size "${hex_length} / 2")
	string (REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${hex}")
	# One source line per mapping, so no line gets too long for a compiler.
	string (REPLACE "0x0a," "0x0a,\n" bytes "${bytes}")

	file (WRITE "${GAMEPAD_DB_OUTPUT}"
		"/* Generated from gamecontrollerdb.txt: ${count} ${GAMEPAD_DB_PLATFORM} mappings. Don't edit. */\n"
		"#include \"gamecontrollerdb.h\"\n"
		"const unsigned char gamecontrollerdb_data[] = {\n${bytes}0x00\n};\n"
		"const unsigned gamecontrollerdb_size = ${size};\n")
endif ()
