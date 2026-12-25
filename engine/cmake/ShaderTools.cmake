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
# installed with the editor. Nothing needs to be set up:
#   Slang         the release below is downloaded when the build is configured (once per build
#                 folder, checked against its SHA-256), unless GAUNTLET_SLANG_DIR (or SLANG_DIR)
#                 names an unpacked Slang release to use instead
#   SPIRV-Cross   built from the engine/extern/SPIRV-Cross submodule, unless GAUNTLET_SPIRV_CROSS
#                 names a spirv-cross program to use instead

# Cached: the functions below run from the top folder, which doesn't see this file's variables.
set (GAUNTLET_SLANG_VERSION "2026.24.2" CACHE INTERNAL "The Slang release the editor ships with")
option (GAUNTLET_SLANG_DOWNLOAD "Download Slang ${GAUNTLET_SLANG_VERSION} for the editor when GAUNTLET_SLANG_DIR isn't set" ON)
set (GAUNTLET_SPIRV_CROSS "" CACHE FILEPATH "A spirv-cross program to ship with the editor instead of the one built from engine/extern/SPIRV-Cross")

# The files of a Slang release the editor ships, as pairs: file;destination folder under
# tools/slang. Only what slangc needs to make SPIR-V: the compiler, its core library and glslang
# (for spirv-opt), not slang-llvm (CPU targets, 80 MB) or the other programs; and the licences.
function (gauntlet_slang_files DIR OUT)
	set (files "")
	if (WIN32)
		foreach (name slangc.exe slang.dll slang-compiler.dll slang-glslang.dll)
			if (EXISTS "${DIR}/bin/${name}")
				list (APPEND files "${DIR}/bin/${name}" bin)
			endif ()
		endforeach ()
	else ()
		list (APPEND files "${DIR}/bin/slangc" bin)
		file (GLOB libs "${DIR}/lib/libslang.*" "${DIR}/lib/libslang-compiler.*" "${DIR}/lib/libslang-glslang*")
		foreach (lib ${libs})
			list (APPEND files "${lib}" lib)
		endforeach ()
	endif ()
	if (EXISTS "${DIR}/LICENSE")
		list (APPEND files "${DIR}/LICENSE" .)
	endif ()
	foreach (sub LICENSES third-party-notices)
		file (GLOB notices "${DIR}/${sub}/*")
		foreach (notice ${notices})
			list (APPEND files "${notice}" "${sub}")
		endforeach ()
	endforeach ()
	set (${OUT} "${files}" PARENT_SCOPE)
endfunction ()

# Slang's release for this platform, downloaded and unpacked into the build folder; sets OUT to
# the folder with bin/slangc, or to "" when there's no release for it or the download failed.
function (gauntlet_fetch_slang OUT)
	set (${OUT} "" PARENT_SCOPE)
	set (arch "${CMAKE_SYSTEM_PROCESSOR}")
	if (CMAKE_GENERATOR_PLATFORM)
		set (arch "${CMAKE_GENERATOR_PLATFORM}")
	endif ()
	string (TOLOWER "${arch}" arch)
	if (arch MATCHES "^(arm64|aarch64)$")
		set (arch aarch64)
	elseif (arch MATCHES "^(amd64|x86_64|x64)$")
		set (arch x86_64)
	endif ()

	# The files of the release and their SHA-256, as GitHub lists them.
	set (v "${GAUNTLET_SLANG_VERSION}")
	if (WIN32 AND arch STREQUAL "x86_64")
		set (asset "slang-${v}-windows-x86_64.zip")
		set (hash fb138ece3d9d67ecd34006a19cd08e60e089e3bbe2fab6949f6ae7f09bada757)
	elseif (WIN32 AND arch STREQUAL "aarch64")
		set (asset "slang-${v}-windows-aarch64.zip")
		set (hash 0f4e74481824491232c5c58b7c73a88893436747ff17436f89f7772686bea05c)
	elseif (APPLE AND arch STREQUAL "x86_64")
		set (asset "slang-${v}-macos-x86_64.tar.gz")
		set (hash dab1be5481d2cba650f731d48a93b25d3aee818393504a2be705a413465f90e0)
	elseif (APPLE AND arch STREQUAL "aarch64")
		set (asset "slang-${v}-macos-aarch64.tar.gz")
		set (hash e32ec16326f23a1fe707d8006c185497f74e85075645ecf87c628d7d7b1f362f)
	# The builds for older glibc, so the editor runs on older distributions too.
	elseif (UNIX AND arch STREQUAL "x86_64")
		set (asset "slang-${v}-linux-x86_64-glibc-2.27.tar.gz")
		set (hash 350ed550bc6f6628b76165aa68159deca4345a22ec68abfed328f7f3739fbe92)
	elseif (UNIX AND arch STREQUAL "aarch64")
		set (asset "slang-${v}-linux-aarch64-glibc-2.28.tar.gz")
		set (hash fd9cd662183037efcd58c477d2d72c946c9063faaff35d5f06c6ab8acb7a39ee)
	else ()
		message (WARNING "Slang has no release for ${CMAKE_SYSTEM_NAME} on ${arch}: set GAUNTLET_SLANG_DIR to a Slang built for it.")
		return ()
	endif ()

	set (dir "${CMAKE_BINARY_DIR}/_deps/slang-${v}")
	if (NOT EXISTS "${dir}/bin/slangc${CMAKE_EXECUTABLE_SUFFIX}")
		set (archive "${CMAKE_BINARY_DIR}/_deps/${asset}")
		message (STATUS "Downloading Slang ${v} for the editor's shader tools (${asset})")
		file (DOWNLOAD "https://github.com/shader-slang/slang/releases/download/v${v}/${asset}" "${archive}"
			EXPECTED_HASH SHA256=${hash} STATUS status)
		list (GET status 0 code)
		if (NOT code EQUAL 0)
			list (GET status 1 why)
			file (REMOVE "${archive}")
			message (WARNING "Couldn't download Slang (${why}): set GAUNTLET_SLANG_DIR to an unpacked Slang release.")
			return ()
		endif ()
		# Unpacked beside; only what the editor ships is kept (36 of the release's 185 MB).
		set (unpack "${dir}.unpack")
		file (REMOVE_RECURSE "${unpack}" "${dir}")
		file (ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${unpack}")
		file (GLOB_RECURSE found "${unpack}/*/slangc${CMAKE_EXECUTABLE_SUFFIX}")
		list (FILTER found INCLUDE REGEX "/bin/slangc${CMAKE_EXECUTABLE_SUFFIX}$")
		if (NOT found)
			message (WARNING "${asset} has no bin/slangc.")
			return ()
		endif ()
		list (GET found 0 slangc)
		get_filename_component (root "${slangc}" DIRECTORY)
		get_filename_component (root "${root}" DIRECTORY)
		gauntlet_slang_files ("${root}" keep)
		while (keep)
			list (POP_FRONT keep file dest)
			file (COPY "${file}" DESTINATION "${dir}/${dest}")
		endwhile ()
		file (REMOVE_RECURSE "${unpack}")
		file (REMOVE "${archive}")
	endif ()
	set (${OUT} "${dir}" PARENT_SCOPE)
endfunction ()

# Fills GAUNTLET_SLANG_FILES (pairs: file;destination folder under tools/slang) and
# GAUNTLET_SPIRV_CROSS_EXE (a path or a generator expression) in the caller's scope; empty when
# a tool isn't there.
function (gauntlet_find_shader_tools)
	set (dir "${GAUNTLET_SLANG_DIR}")
	if (NOT dir AND GAUNTLET_SLANG_DOWNLOAD)
		gauntlet_fetch_slang (dir)
	endif ()
	set (files "")
	if (dir AND EXISTS "${dir}/bin/slangc${CMAKE_EXECUTABLE_SUFFIX}")
		gauntlet_slang_files ("${dir}" files)
	endif ()
	set (GAUNTLET_SLANG_FILES "${files}" PARENT_SCOPE)

	if (GAUNTLET_SPIRV_CROSS)
		set (GAUNTLET_SPIRV_CROSS_EXE "${GAUNTLET_SPIRV_CROSS}" PARENT_SCOPE)
	elseif (TARGET spirv-cross)
		set (GAUNTLET_SPIRV_CROSS_EXE "$<TARGET_FILE:spirv-cross>" PARENT_SCOPE)
	else ()
		set (GAUNTLET_SPIRV_CROSS_EXE "" PARENT_SCOPE)
	endif ()
endfunction ()

# Copies the tools next to the editor after each build (tools/ beside GauntletEditor).
function (gauntlet_copy_shader_tools TARGET)
	gauntlet_find_shader_tools ()
	if (NOT GAUNTLET_SLANG_FILES)
		message (WARNING "The editor won't have its own slangc (no Slang: set GAUNTLET_SLANG_DIR, or turn GAUNTLET_SLANG_DOWNLOAD on), so Slang shaders draw magenta unless slangc is on the machine.")
	endif ()
	if (NOT GAUNTLET_SPIRV_CROSS_EXE)
		message (WARNING "The editor won't have its own spirv-cross (no engine/extern/SPIRV-Cross: run git submodule update --init), so Slang shaders draw magenta unless it is on the machine.")
	elseif (NOT GAUNTLET_SPIRV_CROSS AND TARGET spirv-cross)
		add_dependencies (${TARGET} spirv-cross)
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
