# Compiles a file's bytes into the engine, so games ship no file for it.
#
#   gauntlet_embed_binary (<target> <file> <name>)
#       Adds <name>.c to <target>, declared in <name>.h (in the target's include path) as
#           extern const unsigned char <name>_data[];
#           extern const unsigned <name>_size;
#
# The bytes go into an array rather than a string literal: MSVC caps string literals at 64 KB.
# FileEmbed.cmake does the same for the Wren modules, a byte at a time; this converts the whole
# file at once, which matters for files of a few hundred kilobytes (a font).

function (gauntlet_embed_binary TARGET INPUT NAME)
	set (out_dir "${CMAKE_BINARY_DIR}/embedded")
	file (MAKE_DIRECTORY "${out_dir}")
	file (WRITE "${out_dir}/${NAME}.h"
		"#pragma once\n#ifdef __cplusplus\nextern \"C\" {\n#endif\n"
		"extern const unsigned char ${NAME}_data[];\nextern const unsigned ${NAME}_size;\n"
		"#ifdef __cplusplus\n}\n#endif\n")

	add_custom_command (
		OUTPUT "${out_dir}/${NAME}.c"
		COMMAND ${CMAKE_COMMAND}
			"-DEMBED_BINARY_INPUT=${INPUT}"
			"-DEMBED_BINARY_OUTPUT=${out_dir}/${NAME}.c"
			"-DEMBED_BINARY_NAME=${NAME}"
			-P "${CMAKE_CURRENT_FUNCTION_LIST_FILE}"
		MAIN_DEPENDENCY "${INPUT}"
		DEPENDS "${CMAKE_CURRENT_FUNCTION_LIST_FILE}"
		COMMENT "Embedding ${NAME}"
		VERBATIM)

	target_sources (${TARGET} PRIVATE "${out_dir}/${NAME}.c")
	target_include_directories (${TARGET} PUBLIC "${out_dir}")
endfunction ()

# Script mode: the build step that writes <name>.c.
if (EMBED_BINARY_OUTPUT)
	file (READ "${EMBED_BINARY_INPUT}" hex HEX)
	string (LENGTH "${hex}" hex_length)
	math (EXPR size "${hex_length} / 2")
	# Bytes as C ("41" -> "0x41,"), 32 to a line so no line gets too long for a compiler.
	string (REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${hex}")
	string (REPEAT "0x[0-9a-f][0-9a-f]," 32 line)
	string (REGEX REPLACE "(${line})" "\\1\n" bytes "${bytes}")
	file (WRITE "${EMBED_BINARY_OUTPUT}"
		"#include \"${EMBED_BINARY_NAME}.h\"\n"
		"const unsigned char ${EMBED_BINARY_NAME}_data[] = {\n${bytes}0x00\n};\n"
		"const unsigned ${EMBED_BINARY_NAME}_size = ${size};\n")
endif ()
