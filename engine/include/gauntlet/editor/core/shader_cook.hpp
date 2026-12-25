#pragma once

#include <gauntlet/engine/containers/string.hpp>

// Cooks Slang shaders (shader.hpp) into the programs a backend runs, with two command line tools:
// Slang's compiler (slangc) makes SPIR-V, and SPIRV-Cross turns that into the backend's language.
//   gles   GLSL ES 3.00 for the GL backend: varyings renamed by location so the stages link, and
//          the uniform blocks named as the engine binds them (ConstantBuffer, ModelBuffer, ...).
// The tools are found through GAUNTLET_SLANGC and GAUNTLET_SPIRV_CROSS (environment), then the
// editor's own copies (tools/slang/bin/slangc and tools/spirv-cross next to it), then SLANG_DIR,
// where the editor was built to look (GAUNTLET_SLANG_DIR) and VULKAN_SDK, then PATH. Cooked shaders are kept in a
// cache by their prepared source and target, so each is cooked once.
namespace ShaderCook
{
	// prepared: Shader::PrepareSlang's output. target: "gles". cacheDir: empty for none.
	bool Cook(const String& prepared, const String& target, const String& cacheDir, String& cooked, String& error);

	// The tools, or why they're missing.
	bool FindTools(String& slangc, String& spirvCross, String& error);
}
