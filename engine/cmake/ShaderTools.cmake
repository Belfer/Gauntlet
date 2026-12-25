# The shader tools the editor runs to cook Slang shaders (editor/core/shader_cook.hpp): Slang's
# compiler and SPIRV-Cross. The editor ships with its own copies, so nobody installs them:
#
#   tools/slang/bin/slangc        Slang's compiler and the libraries it loads for SPIR-V
#   tools/slang/lib/...           (on Linux and macOS; Windows keeps them in bin/)
#   tools/slang/LICENSE ...       Slang's licences and third-party notices
#   tools/spirv-cross             SPIRV-Cross's command line program
#   tools/spirv-cross-LICENSE.txt its licence (Apache 2.0)
#
# They are copied next to the editor when it builds, so a build runs as a release does, and
# installed with the editor. Where they come from:
#   GAUNTLET_SLANG_DIR    an unpacked Slang release (the folder with bin/slangc), or SLANG_DIR
#   GAUNTLET_SPIRV_CROSS  the spirv-cross program; found in the Vulkan SDK or on PATH if not given
# Without them the editor still builds, with a warning, and looks for the tools on the machine.

set (GAUNTLET_SPIRV_CROSS "" CACHE FILEPATH "The spirv-cross program to ship with the editor (default: the Vulkan SDK's, or PATH)")

# Fills GAUNTLET_SLANG_FILES (pairs: file;destination folder under tools/slang) and
# GAUNTLET_SPIRV_CROSS_EXE in the caller's scope; empty when a tool isn't there.
function (gauntlet_find_shader_tools)
	set (files "")
	set (dir "${GAUNTLET_SLANG_DIR}")
	if (dir AND EXISTS "${dir}/bin/slangc${CMAKE_EXECUTABLE_SUFFIX}")
		# Only what slangc needs to make SPIR-V: the compiler, its core library and glslang (for
		# spirv-opt). Not slang-llvm (CPU targets, 80 MB) or the other programs.
		if (WIN32)
			foreach (name slangc.exe slang.dll slang-compiler.dll slang-glslang.dll)
				if (EXISTS "${dir}/bin/${name}")
					list (APPEND files "${dir}/bin/${name}" bin)
				endif ()
			endforeach ()
		else ()
			list (APPEND files "${dir}/bin/slangc" bin)
			file (GLOB libs "${dir}/lib/libslang.*" "${dir}/lib/libslang-compiler.*" "${dir}/lib/libslang-glslang*")
			foreach (lib ${libs})
				list (APPEND files "${lib}" lib)
			endforeach ()
		endif ()
		if (EXISTS "${dir}/LICENSE")
			list (APPEND files "${dir}/LICENSE" .)
		endif ()
		foreach (sub LICENSES third-party-notices)
			file (GLOB notices "${dir}/${sub}/*")
			foreach (notice ${notices})
				list (APPEND files "${notice}" "${sub}")
			endforeach ()
		endforeach ()
	endif ()
	set (GAUNTLET_SLANG_FILES "${files}" PARENT_SCOPE)

	set (cross "${GAUNTLET_SPIRV_CROSS}")
	if (NOT cross)
		find_program (GAUNTLET_SPIRV_CROSS_FOUND spirv-cross HINTS "$ENV{VULKAN_SDK}/Bin" "$ENV{VULKAN_SDK}/bin")
		if (GAUNTLET_SPIRV_CROSS_FOUND)
			set (cross "${GAUNTLET_SPIRV_CROSS_FOUND}")
		endif ()
	endif ()
	set (GAUNTLET_SPIRV_CROSS_EXE "${cross}" PARENT_SCOPE)
endfunction ()

# Copies the tools next to the editor after each build (tools/ beside GauntletEditor).
function (gauntlet_copy_shader_tools TARGET)
	gauntlet_find_shader_tools ()
	if (NOT GAUNTLET_SLANG_FILES)
		message (WARNING "Slang isn't found (set GAUNTLET_SLANG_DIR to an unpacked Slang release): the editor won't have its own slangc, so Slang shaders draw magenta unless slangc is on the machine.")
	endif ()
	if (NOT GAUNTLET_SPIRV_CROSS_EXE)
		message (WARNING "spirv-cross isn't found (set GAUNTLET_SPIRV_CROSS, or install the Vulkan SDK): the editor won't have its own, so Slang shaders draw magenta unless it is on the machine.")
	endif ()
	set (tools "$<TARGET_FILE_DIR:${TARGET}>/tools")
	set (commands "")
	while (GAUNTLET_SLANG_FILES)
		list (POP_FRONT GAUNTLET_SLANG_FILES file dest)
		list (APPEND commands COMMAND ${CMAKE_COMMAND} -E make_directory "${tools}/slang/${dest}"
			COMMAND ${CMAKE_COMMAND} -E copy_if_different "${file}" "${tools}/slang/${dest}")
	endwhile ()
	if (GAUNTLET_SPIRV_CROSS_EXE)
		list (APPEND commands COMMAND ${CMAKE_COMMAND} -E make_directory "${tools}"
			COMMAND ${CMAKE_COMMAND} -E copy_if_different "${GAUNTLET_SPIRV_CROSS_EXE}" "${tools}/spirv-cross${CMAKE_EXECUTABLE_SUFFIX}"
			COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/licenses/SPIRV-Cross-LICENSE.txt" "${tools}/spirv-cross-LICENSE.txt")
	endif ()
	if (commands)
		add_custom_command (TARGET ${TARGET} POST_BUILD ${commands} VERBATIM)
	endif ()
endfunction ()

# Installs the tools with the editor (component editor).
function (gauntlet_install_shader_tools)
	gauntlet_find_shader_tools ()
	while (GAUNTLET_SLANG_FILES)
		list (POP_FRONT GAUNTLET_SLANG_FILES file dest)
		if (dest STREQUAL "bin" OR dest STREQUAL "lib")
			install (PROGRAMS "${file}" DESTINATION "tools/slang/${dest}" COMPONENT editor)
		else ()
			install (FILES "${file}" DESTINATION "tools/slang/${dest}" COMPONENT editor)
		endif ()
	endwhile ()
	if (GAUNTLET_SPIRV_CROSS_EXE)
		install (PROGRAMS "${GAUNTLET_SPIRV_CROSS_EXE}" DESTINATION tools RENAME "spirv-cross${CMAKE_EXECUTABLE_SUFFIX}" COMPONENT editor)
		install (FILES "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/licenses/SPIRV-Cross-LICENSE.txt" DESTINATION tools RENAME spirv-cross-LICENSE.txt COMPONENT editor)
	endif ()
endfunction ()
