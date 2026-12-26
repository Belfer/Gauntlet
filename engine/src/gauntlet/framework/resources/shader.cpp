#include "gauntlet/framework/resources/shader.hpp"
#include "gauntlet/framework/resources/shader.serial.hpp"

#include <gauntlet/engine/core/asset_registry.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/log.hpp>
#include <gauntlet/engine/core/macros.hpp>
#include <gauntlet/engine/core/pack.hpp>
#include <gauntlet/engine/containers/hash_map.hpp>
#include <gauntlet/engine/modules/graphics.hpp>
#include <gauntlet/framework/systems/render_context.hpp>

#include <cereal/archives/json.hpp>
#include <cereal/archives/portable_binary.hpp>
#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <fstream>
#include <sstream>

template<>
bool Resource<Shader>::Save(const String& filename, const Shader& data, const AssetHeader& header)
{
    // The shader's text is the file itself (edited in the script view), and it has no header: it's
    // found by its file name. A header left from before stays until the project is converted, since
    // references written then still use the id in it.
    (void)data;
    (void)header;
    return File::Exists(filename);
}

namespace
{
	String Trim(const String& s)
	{
		const auto a = s.find_first_not_of(" \t\r");
		if (a == String::npos) return "";
		const auto b = s.find_last_not_of(" \t\r");
		return s.substr(a, b - a + 1);
	}

	// Numbers inside "(...)" or a bare number, e.g. "(1, 0.5, 0, 1)" or "0.25".
	List<f32> ParseNumbers(const String& text)
	{
		List<f32> out;
		String token;
		for (char c : text + " ")
		{
			if ((c >= '0' && c <= '9') || c == '.' || c == '-' || c == '+' || c == 'e')
				token += c;
			else if (!token.empty())
			{
				// strtof rather than std::stof: a token that isn't a number ("e" of "white") is
				// skipped without throwing.
				char* end = nullptr;
				errno = 0;
				const f32 value = std::strtof(token.c_str(), &end);
				if (end != token.c_str() && errno != ERANGE)
					out.push_back(value);
				token.clear();
			}
		}
		return out;
	}

	String Lower(String s)
	{
		for (auto& c : s) c = (char)std::tolower((unsigned char)c);
		return s;
	}
}

const ShaderProperty* Shader::FindProperty(const String& name) const
{
	for (const auto& prop : m_properties)
		if (prop.name == name)
			return &prop;
	return nullptr;
}

namespace
{
	// Reads one file of a shader: its #pragma directives, and its #include lines replaced by
	// the files they name. Each included file is wrapped in a guard of its own, so it's in at
	// most once per stage (a file can still be included in both the VERTEX and PIXEL parts).
	// #line markers keep the compiler's messages on the right file and line: "N:line" where
	// N is the file's index in Shader::GetSources().
	struct ShaderPreprocessor
	{
		List<String>& sources;
		std::function<void(const String& file, u32 line, const String& key, const String& rest)> directive;
		bool slang = false;			// Slang takes #line with a file name, GLSL a number
		List<String>* lines = nullptr;	// the #pragma lines read, as written
		String out;
		List<String> stack; // the files being read, to stop an include cycle

		String LineMarker(u32 number, const String& file)
		{
			if (slang)
				return "#line " + std::to_string(number) + " \"" + (file.empty() ? String("shader") : file) + "\"\n";
			return "#line " + std::to_string(number) + " " + std::to_string(IndexOf(sources, file)) + "\n";
		}

		static u32 IndexOf(List<String>& sources, const String& path)
		{
			auto it = std::find(sources.begin(), sources.end(), path);
			if (it != sources.end())
				return (u32)(it - sources.begin());
			sources.push_back(path);
			return (u32)sources.size() - 1;
		}

		void Add(const String& text, const String& path, u32 depth)
		{
			IndexOf(sources, path);
			stack.push_back(path);
			const String name = path.empty() ? String("shader") : path;
			bool warnedOld = false;

			std::istringstream lines(text);
			String line;
			u32 number = 0;
			while (std::getline(lines, line))
			{
				number++;
				if (!line.empty() && line.back() == '\r')
					line.pop_back();
				const String trimmed = Trim(line);

				if (!warnedOld && trimmed.rfind("// @", 0) == 0)
				{
					warnedOld = true;
					GAUNTLET_LOGW("{} line {}: '// @' lines aren't read any more: write '#pragma {}' instead.", name, number, Trim(trimmed.substr(4)));
				}

				if (trimmed.rfind("#include", 0) == 0)
				{
					const auto a = trimmed.find('"');
					const auto b = a == String::npos ? String::npos : trimmed.find('"', a + 1);
					if (b == String::npos)
					{
						GAUNTLET_LOGW("{} line {}: write #include \"file.glsl\"", name, number);
						out += "\n";
						continue;
					}
					const String file = Resolve(trimmed.substr(a + 1, b - a - 1), path);
					if (std::find(stack.begin(), stack.end(), file) != stack.end())
					{
						GAUNTLET_LOGW("{} line {}: {} includes itself", name, number, file);
						out += "\n";
						continue;
					}
					if (depth >= 16)
					{
						GAUNTLET_LOGW("{} line {}: includes nested too deep", name, number);
						out += "\n";
						continue;
					}
					InputFile streamFile = File::Open(file, false);
					std::istream& stream = streamFile.Stream();
					if (stream.fail())
					{
						GAUNTLET_LOGE("{} line {}: can't open {}", name, number, file);
						out += "\n";
						continue;
					}
					std::stringstream ss;
					ss << stream.rdbuf();
					const String guard = "GAUNTLET_INCLUDE_" + std::to_string(IndexOf(sources, file));
					out += "#ifndef " + guard + "\n#define " + guard + "\n";
					out += LineMarker(1, file);
					Add(ss.str(), file, depth + 1);
					out += "#endif\n";
					out += LineMarker(number + 1, path);
					continue;
				}

				if (trimmed.rfind("#pragma", 0) == 0)
				{
					std::istringstream words(trimmed.substr(7));
					String key;
					words >> key;
					if (key == "property" || key == "blend" || key == "cull" || key == "queue" || key == "depthwrite"
						|| key == "fallback" || key == "language" || key == "cooked")
					{
						String rest;
						std::getline(words, rest);
						directive(name, number, key, Trim(rest));
						if (this->lines)
							this->lines->push_back(trimmed);
						out += "\n"; // ours, not the compiler's; the line stays so numbers match
						continue;
					}
				}

				out += line + "\n";
			}
			stack.pop_back();
		}

		// A bare file name ("Gauntlet.slang") wherever it is in the project; "[assets]/..." as it is;
		// anything else next to the file that includes it.
		static String Resolve(const String& file, const String& from)
		{
			if (!file.empty() && file[0] == '[')
				return file;
			if (file.find_first_of("/\\") == String::npos)
			{
				if (const AssetRecord* rec = AssetRegistry::FindByName(file))
					return rec->path;
			}
			const auto slash = from.find_last_of("/\\");
			return slash == String::npos ? file : from.substr(0, slash + 1) + file;
		}
	};
}

String Shader::ReadDirectives(const String& source, const String& path, bool slang, List<String>* lines)
{
	m_properties.clear();
	m_includes.clear();
	m_blended = false;
	m_blend = PipelineBlend::ALPHA;
	m_cull = PipelineFaceCull::CCW;
	m_depthWrite = true;
	m_fallback = ShaderFallback();
	bool queueSet = false;
	bool depthWriteSet = false;
	u32 slot = 0;

	ShaderPreprocessor pre{ m_includes };
	pre.slang = slang;
	pre.lines = lines;
	pre.directive = [&](const String& file, u32 lineNumber, const String& key, const String& rest)
	{
		const String value = Lower(rest);

		if (key == "blend")
		{
			m_blended = true;
			m_blend = value.rfind("additive", 0) == 0 ? PipelineBlend::ADDITIVE : PipelineBlend::ALPHA;
		}
		else if (key == "cull")
		{
			m_cull = value == "none" ? PipelineFaceCull::NONE : value == "front" ? PipelineFaceCull::CW : PipelineFaceCull::CCW;
		}
		else if (key == "queue")
		{
			m_queue = value == "transparent" ? ShaderQueue::TRANSLUCENT : ShaderQueue::GEOMETRY;
			queueSet = true;
		}
		else if (key == "depthwrite")
		{
			m_depthWrite = value != "off";
			depthWriteSet = true;
		}
		else if (key == "fallback")
		{
			std::istringstream parts(rest);
			String part, name;
			parts >> part >> name;
			part = Lower(part);
			if (part == "texture") m_fallback.texture = name;
			else if (part == "color") m_fallback.color = name;
			else if (part == "emissive") m_fallback.emissive = name;
			else if (part == "lighting") m_fallback.lit = Lower(name) != "none";
			else if (part == "vertexcolor") m_fallback.vertexColor = Lower(name) != "off";
			else if (part == "opacity")
			{
				// A property or a number, then an optional scale.
				char* end = nullptr;
				const f32 number = std::strtof(name.c_str(), &end);
				if (!name.empty() && end && *end == '\0')
					m_fallback.opacityScale = number;
				else
				{
					m_fallback.opacity = name;
					f32 scale = 1.0f;
					if (parts >> scale)
						m_fallback.opacityScale = scale;
				}
			}
			else GAUNTLET_LOGW("{} line {}: unknown fallback part '{}' (texture, color, emissive, lighting, vertexcolor or opacity).", file, lineNumber, part);
		}
		else if (key == "property")
		{
			std::istringstream parts(rest);
			ShaderProperty prop;
			String type;
			parts >> prop.name >> type;
			type = Lower(type);
			String args;
			std::getline(parts, args);

			const auto rangeAt = Lower(args).find("range");
			const List<f32> numbers = ParseNumbers(rangeAt == String::npos ? args : args.substr(0, rangeAt));
			if (rangeAt != String::npos)
			{
				const List<f32> range = ParseNumbers(args.substr(rangeAt));
				if (range.size() >= 2) { prop.min = range[0]; prop.max = range[1]; }
			}

			if (type == "float") { prop.type = ShaderPropertyType::FLOAT; prop.value.x = numbers.empty() ? 0.0f : numbers[0]; }
			else if (type == "color" || type == "vector")
			{
				prop.type = type == "color" ? ShaderPropertyType::COLOR : ShaderPropertyType::VECTOR;
				prop.value = type == "color" ? Vec4(1, 1, 1, 1) : Vec4(0, 0, 0, 0);
				for (SizeType i = 0; i < numbers.size() && i < 4; i++)
					prop.value[(i32)i] = numbers[i];
			}
			else if (type == "texture")
			{
				prop.type = ShaderPropertyType::TEXTURE;
				prop.value = Lower(Trim(args)) == "black" ? Vec4(0, 0, 0, 0) : Vec4(1, 1, 1, 1);
			}
			else
			{
				GAUNTLET_LOGW("{} line {}: unknown property type '{}' (float, color, vector or texture).", file, lineNumber, type);
				return;
			}

			if (prop.name.empty() || FindProperty(prop.name))
				return;

			if (prop.type != ShaderPropertyType::TEXTURE)
			{
				if (slot >= MAX_MATERIAL_PARAMS)
				{
					GAUNTLET_LOGW("{} line {}: more than {} properties, '{}' ignored.", file, lineNumber, MAX_MATERIAL_PARAMS, prop.name);
					return;
				}
				prop.slot = slot++;
			}
			m_properties.push_back(prop);
		}
		// language and cooked are read by Build; they only need to be kept off the compiler.
	};
	pre.Add(source, path, 0);

	if (!queueSet)
		m_queue = m_blended ? ShaderQueue::TRANSLUCENT : ShaderQueue::GEOMETRY;
	if (!depthWriteSet)
		m_depthWrite = !m_blended;
	if (m_fallback.texture.empty())
		for (const auto& prop : m_properties)
			if (prop.type == ShaderPropertyType::TEXTURE)
			{
				m_fallback.texture = prop.name;
				break;
			}
	return pre.out;
}

namespace
{
	// The value of a "#pragma <key> <value>" line among the first lines of a shader, or "".
	String LeadingPragma(const String& source, const char* key)
	{
		std::istringstream lines(source);
		String line;
		for (int i = 0; i < 64 && std::getline(lines, line); ++i)
		{
			const String trimmed = Trim(line);
			if (trimmed.rfind("#pragma", 0) != 0)
				continue;
			std::istringstream words(trimmed.substr(7));
			String word, value;
			words >> word >> value;
			if (word == key)
				return Lower(value);
		}
		return String();
	}

	Shader::Cooker s_cooker;

	constexpr const char* BEGIN_SOURCE = "#pragma begin-source";
	constexpr const char* STAGE = "#pragma stage ";

	// What a shader that can't be built for this GPU draws as: flat magenta, so it's easy to spot.
	// Named, so a backend that doesn't take GLSL draws its own version of it.
	constexpr const char* PLACEHOLDER_GLSL = R"(
#ifdef VERTEX
layout (location = 0) in vec3 Position;
layout (std140) uniform ConstantBuffer { mat4 ViewMtx; mat4 ProjMtx; mat4 ViewProjMtx; vec4 FrameParams; };
layout (std140) uniform ModelBuffer { mat4 WorldMtx; mat4 MeshMtx; };
void main() { gl_Position = ViewProjMtx * (WorldMtx * (MeshMtx * vec4(Position, 1.0))); }
#endif
#ifdef PIXEL
layout (location = 0) out vec4 Out_Color;
void main() { Out_Color = vec4(1.0, 0.0, 1.0, 1.0); }
#endif
)";
}

const char* Shader::GetCookTarget()
{
	return "gles";
}

bool Shader::IsSlang(const String& source)
{
	return LeadingPragma(source, "language") == "slang";
}

String Shader::PrepareSlang(const String& source, const String& path)
{
	if (!IsSlang(source))
		return String();
	Shader shader;
	List<String> lines;
	const String code = shader.ReadDirectives(source, path, true, &lines);

	String prepared;
	for (const auto& line : lines)
		prepared += line + "\n";
	prepared += String(BEGIN_SOURCE) + "\n";
	// The properties, as the GLSL prelude declares them: values in MaterialBuffer, by name.
	prepared += "cbuffer MaterialBuffer { float4 MaterialParams[" + std::to_string(MAX_MATERIAL_PARAMS) + "]; };\n";
	for (const auto& prop : shader.m_properties)
	{
		if (prop.type == ShaderPropertyType::TEXTURE)
			prepared += "Sampler2D " + prop.name + ";\n";
		else if (prop.type == ShaderPropertyType::FLOAT)
			prepared += "#define " + prop.name + " (MaterialParams[" + std::to_string(prop.slot) + "].x)\n";
		else
			prepared += "#define " + prop.name + " (MaterialParams[" + std::to_string(prop.slot) + "])\n";
	}
	prepared += "#line 1 \"" + (path.empty() ? String("shader") : path) + "\"\n";
	return prepared + code;
}

String Shader::CookCacheName(const String& prepared, const String& target)
{
	const u64 hash = Pack::Hash(prepared.data(), prepared.size(), Pack::Hash(target.data(), target.size()));
	char name[96];
	std::snprintf(name, sizeof(name), "%016" PRIx64 "-%s-v%u.shader", hash, target.c_str(), SHADER_COOK_VERSION);
	return name;
}

String Shader::GetCookCacheDir()
{
	return File::GetProjectDir() + "/user/shader_cache";
}

void Shader::SetCooker(Cooker cooker)
{
	s_cooker = std::move(cooker);
}

bool Shader::Build(const String& source, const String& path)
{
	m_placeholder = false;
	if (IsFixedFunction())
	{
		ReadDirectives(source, path, IsSlang(source));
		m_source = source;
		return BuildFixedFunction(path);
	}
	if (!LeadingPragma(source, "cooked").empty())
		return BuildCooked(source, path);

	if (IsSlang(source))
	{
		m_source = source;
		const String target = GetCookTarget();
		const String prepared = PrepareSlang(source, path);
		String cooked, error;
		if (s_cooker)
		{
			if (!s_cooker(prepared, target, cooked, error))
				cooked.clear();
		}
		else
		{
			// A game run from the project: what the editor cooked, if it has.
			cooked = File::ReadTextFile(GetCookCacheDir() + "/" + CookCacheName(prepared, target));
			if (cooked.empty())
				error = "it isn't cooked for " + target + " (open the project in the editor, or package the game)";
		}
		if (!cooked.empty() && BuildCooked(cooked, path))
			return true;
		GAUNTLET_LOGE("{}: {}", path, error.empty() ? String("the cooked shader didn't build") : error);
		ReadDirectives(source, path, true);
		m_source = source;
		return BuildPlaceholder(path);
	}

	const String code = ReadDirectives(source, path, false);
	m_source = source;

	// Declarations for the properties, placed before the shader's own code.
	String prelude = "layout (std140) uniform MaterialBuffer\n{\n    vec4 MaterialParams[" + std::to_string(MAX_MATERIAL_PARAMS) + "];\n};\n";
	for (const auto& prop : m_properties)
	{
		if (prop.type == ShaderPropertyType::TEXTURE)
			prelude += "uniform sampler2D " + prop.name + ";\n";
		else if (prop.type == ShaderPropertyType::FLOAT)
			prelude += "#define " + prop.name + " (MaterialParams[" + std::to_string(prop.slot) + "].x)\n";
		else
			prelude += "#define " + prop.name + " (MaterialParams[" + std::to_string(prop.slot) + "])\n";
	}
	prelude += DISPLAY_TO_HDR_GLSL;
	// Keep the compiler's line numbers matching the file (file 0: the shader itself).
	prelude += "#line 1 0\n";
	const String full = prelude + code;

	if (m_vertex != INVALID_GRAPHICS_HANDLE) Graphics::DestroyShader(m_vertex);
	if (m_pixel != INVALID_GRAPHICS_HANDLE) Graphics::DestroyShader(m_pixel);
	if (m_instancedVertex != INVALID_GRAPHICS_HANDLE) Graphics::DestroyShader(m_instancedVertex);
	m_vertex = m_pixel = m_instancedVertex = INVALID_GRAPHICS_HANDLE;
	m_instancedTried = false;
	m_compiled = full;

	ShaderInfo shaderInfo;
	shaderInfo.source = full.c_str();

	shaderInfo.shaderType = ShaderType::VERTEX;
	m_vertex = Graphics::CreateShader(shaderInfo);

	shaderInfo.shaderType = ShaderType::PIXEL;
	m_pixel = Graphics::CreateShader(shaderInfo);

	const bool ok = m_vertex != INVALID_GRAPHICS_HANDLE && m_pixel != INVALID_GRAPHICS_HANDLE;
	if (!ok && m_includes.size() > 1)
	{
		// Messages say "N:line": which file N is.
		String files;
		for (SizeType i = 0; i < m_includes.size(); ++i)
			files += (i ? ", " : "") + std::to_string(i) + " = " + (m_includes[i].empty() ? String("the shader") : m_includes[i]);
		GAUNTLET_LOGE("Shader files in its messages: {}", files);
	}
	return ok;
}

bool Shader::BuildCooked(const String& cooked, const String& path)
{
	// The #pragma lines, then each stage after its "#pragma stage <name>" line.
	const SizeType first = cooked.find(STAGE);
	if (first == String::npos)
		return false;
	const String target = LeadingPragma(cooked, "cooked");
	ReadDirectives(cooked.substr(0, first), path, false);
	if (target != GetCookTarget())
	{
		GAUNTLET_LOGE("{}: cooked for {}, but this GPU takes {}.", path, target, GetCookTarget());
		return false;
	}

	HashMap<String, String> stages;
	SizeType at = first;
	while (at != String::npos)
	{
		const SizeType nameStart = at + std::strlen(STAGE);
		const SizeType lineEnd = cooked.find('\n', nameStart);
		if (lineEnd == String::npos)
			break;
		const String name = Trim(cooked.substr(nameStart, lineEnd - nameStart));
		const SizeType next = cooked.find(String("\n") + STAGE, lineEnd);
		stages[name] = cooked.substr(lineEnd + 1, next == String::npos ? String::npos : next + 1 - (lineEnd + 1));
		at = next == String::npos ? String::npos : next + 1;
	}
	if (stages.find("vertex") == stages.end() || stages.find("pixel") == stages.end())
	{
		GAUNTLET_LOGE("{}: the cooked shader has no vertex or pixel stage.", path);
		return false;
	}

	if (m_vertex != INVALID_GRAPHICS_HANDLE) Graphics::DestroyShader(m_vertex);
	if (m_pixel != INVALID_GRAPHICS_HANDLE) Graphics::DestroyShader(m_pixel);
	if (m_instancedVertex != INVALID_GRAPHICS_HANDLE) Graphics::DestroyShader(m_instancedVertex);
	m_vertex = m_pixel = m_instancedVertex = INVALID_GRAPHICS_HANDLE;
	m_instancedTried = false;
	m_compiled = stages["vertex"];

	ShaderInfo info;
	const String vertex = stages["vertex"], pixel = stages["pixel"];

	info.shaderType = ShaderType::VERTEX;
	info.source = vertex.c_str();
	m_vertex = Graphics::CreateShader(info);
	info.shaderType = ShaderType::PIXEL;
	info.source = pixel.c_str();
	m_pixel = Graphics::CreateShader(info);
	return m_vertex != INVALID_GRAPHICS_HANDLE && m_pixel != INVALID_GRAPHICS_HANDLE;
}

bool Shader::BuildPlaceholder(const String& path)
{
	(void)path;
	if (m_vertex != INVALID_GRAPHICS_HANDLE) Graphics::DestroyShader(m_vertex);
	if (m_pixel != INVALID_GRAPHICS_HANDLE) Graphics::DestroyShader(m_pixel);
	if (m_instancedVertex != INVALID_GRAPHICS_HANDLE) Graphics::DestroyShader(m_instancedVertex);
	m_vertex = m_pixel = m_instancedVertex = INVALID_GRAPHICS_HANDLE;
	m_instancedTried = true; // no instanced version
	m_compiled.clear();
	m_placeholder = true;

	ShaderInfo info;
	info.source = PLACEHOLDER_GLSL;
	info.shaderType = ShaderType::VERTEX;
	m_vertex = Graphics::CreateShader(info);
	info.shaderType = ShaderType::PIXEL;
	m_pixel = Graphics::CreateShader(info);
	// The shader still loads: what didn't build was logged, and fixing the file rebuilds it.
	return true;
}

namespace
{
	int s_fixedFunction = -1; // -1: not decided yet (the environment variable decides)

	// How a GPU without shaders draws a material (ShaderFallback), on one that has them: vertex
	// lighting from up to four of the object's lights, as the hardware lights of a PSP or a
	// GameCube would, the colours in display space (no HDR, no tonemapping), per-vertex fog, and
	// a pixel stage that only multiplies the texture by the vertex colour and adds the rest.
	// FF_TEXTURE, FF_COLOR, FF_EMISSIVE, FF_OPACITY, FF_LIT and FF_VERTEX_COLOR come from the fallback.
	constexpr const char* FIXED_FUNCTION_GLSL = R"(
#ifdef VERTEX
layout (location = 0) in vec3 Position;
layout (location = 1) in vec4 Color;
layout (location = 2) in vec3 Normal;
layout (location = 4) in vec2 UV;
layout (location = 5) in ivec4 Bones;
layout (location = 6) in vec4 Weights;

layout (std140) uniform ConstantBuffer { mat4 ViewMtx; mat4 ProjMtx; mat4 ViewProjMtx; vec4 FrameParams; };
layout (std140) uniform ModelBuffer { mat4 WorldMtx; mat4 MeshMtx; ivec4 LightIndices; vec4 ModelParams; vec4 ModelHighlight; };
layout (std140) uniform Animation { mat4 BoneMtx[100]; };

struct Light
{
    uint type; float intensity; int shadowMapIndex; float shadowStrength;
    vec3 position; float constant;
    vec3 direction; float linear_cutoff;
    vec3 color; float quadratic_outerCutoff;
};
layout (std140) uniform LightBuffer { Light Lights[32]; };

out vec2 Frag_UV;
out vec4 Frag_Modulate; // the texture is multiplied by this
out vec3 Frag_Add;      // then this is added
out float Frag_Fog;

const int FF_LIGHTS = 4; // hardware lights per object
const float FF_LIGHT_RANGE = 11.0; // the lit shaders' LIGHT_RANGE: the CPU drops lights beyond it
const vec3 FF_AMBIENT = vec3(0.045, 0.045, 0.06);
const float FF_FOG_DENSITY = 0.030;

void main()
{
    // Matrix palette skinning (the PSP and GameCube do it in hardware; static meshes have no weights).
    mat4 skin = mat4(1.0);
    if (Weights.x + Weights.y + Weights.z + Weights.w > 0.01)
    {
        skin = mat4(0.0);
        for (int i = 0; i < 4; i++)
            if (Bones[i] >= 0 && Bones[i] < 100)
                skin += Weights[i] * BoneMtx[Bones[i]];
    }
    mat4 world = WorldMtx * skin * MeshMtx;
    vec4 worldPos = world * vec4(Position, 1.0);
    vec3 N = normalize((world * vec4(Normal, 0.0)).xyz);
    gl_Position = ViewProjMtx * worldPos;
    Frag_UV = UV;

    vec4 base = FF_COLOR;
#if FF_VERTEX_COLOR
    base *= Color; // particles: their colour
#endif
    vec3 light = vec3(1.0);
#if FF_LIT
    light = FF_AMBIENT;
    int count = min(int(ModelParams.y + 0.5), FF_LIGHTS);
    for (int i = 0; i < count; i++)
    {
        int index = (LightIndices[i >> 2] >> ((i & 3) * 8)) & 255;
        vec3 toLight = Lights[index].position - worldPos.xyz;
        float dist = length(toLight);
        float NdotL = max(dot(N, toLight / max(dist, 0.0001)), 0.0);
        float attenuation = 1.0 / (Lights[index].constant + Lights[index].linear_cutoff * dist + Lights[index].quadratic_outerCutoff * dist * dist);
        float window = clamp(1.0 - pow(dist / FF_LIGHT_RANGE, 4.0), 0.0, 1.0);
        attenuation *= window * window;
        light += Lights[index].color * Lights[index].intensity * attenuation * NdotL;
    }
    // To display brightness, up to the 2x a modulating combiner gives.
    light = min(pow(light * 1.3, vec3(1.0 / 2.2)), vec3(2.0));
#endif
    Frag_Modulate = vec4(base.rgb * light, base.a * FF_OPACITY);
    Frag_Add = FF_EMISSIVE;
    // Hit flashes and highlights: the colour the hardware's material emission would take.
    Frag_Modulate.rgb *= 1.0 - ModelHighlight.a;
    Frag_Add = mix(Frag_Add, ModelHighlight.rgb, ModelHighlight.a);
    Frag_Fog = 1.0 - exp(-FF_FOG_DENSITY * length((ViewMtx * worldPos).xyz));
}
#endif

#ifdef PIXEL
in vec2 Frag_UV;
in vec4 Frag_Modulate;
in vec3 Frag_Add;
in float Frag_Fog;
layout (location = 0) out vec4 Out_Color;

const vec3 FF_FOG_COLOR = vec3(0.110, 0.100, 0.120); // the background colour

void main()
{
    vec4 color = FF_TEXTURE(Frag_UV) * Frag_Modulate;
    color.rgb += Frag_Add;
    color.rgb = mix(color.rgb, FF_FOG_COLOR, Frag_Fog);
    Out_Color = color;
}
#endif
)";
}

bool Shader::IsFixedFunction()
{
	if (s_fixedFunction < 0)
	{
		const char* value = std::getenv("GAUNTLET_FIXED_FUNCTION");
		s_fixedFunction = value && value[0] == '1' ? 1 : 0;
		if (s_fixedFunction)
			GAUNTLET_LOGW("GAUNTLET_FIXED_FUNCTION=1: every shader draws as its fixed-function fallback");
	}
	return s_fixedFunction == 1;
}

void Shader::SetFixedFunction(bool on)
{
	s_fixedFunction = on ? 1 : 0;
}

bool Shader::BuildFixedFunction(const String& path)
{
	if (m_vertex != INVALID_GRAPHICS_HANDLE) Graphics::DestroyShader(m_vertex);
	if (m_pixel != INVALID_GRAPHICS_HANDLE) Graphics::DestroyShader(m_pixel);
	if (m_instancedVertex != INVALID_GRAPHICS_HANDLE) Graphics::DestroyShader(m_instancedVertex);
	m_vertex = m_pixel = m_instancedVertex = INVALID_GRAPHICS_HANDLE;
	m_instancedTried = false;

	// The properties the fallback names, as the GLSL path declares them.
	String prelude = "layout (std140) uniform MaterialBuffer\n{\n    vec4 MaterialParams[" + std::to_string(MAX_MATERIAL_PARAMS) + "];\n};\n";
	auto Value = [&](const String& name, ShaderPropertyType& type) -> String
	{
		const ShaderProperty* prop = name.empty() ? nullptr : FindProperty(name);
		if (!prop)
		{
			if (!name.empty())
				GAUNTLET_LOGW("{}: the fallback names '{}', which is no property of the shader", path, name);
			return String();
		}
		type = prop->type;
		if (prop->type == ShaderPropertyType::TEXTURE)
			return prop->name;
		const String param = "MaterialParams[" + std::to_string(prop->slot) + "]";
		return prop->type == ShaderPropertyType::FLOAT ? param + ".x" : param;
	};

	ShaderPropertyType type = ShaderPropertyType::FLOAT;
	const String texture = Value(m_fallback.texture, type);
	if (!texture.empty() && type == ShaderPropertyType::TEXTURE)
		prelude += "uniform sampler2D " + texture + ";\n#define FF_TEXTURE(uv) texture(" + texture + ", uv)\n";
	else
		prelude += "#define FF_TEXTURE(uv) vec4(1.0)\n";

	type = ShaderPropertyType::FLOAT;
	const String color = Value(m_fallback.color, type);
	prelude += "#define FF_COLOR " + (color.empty() || type == ShaderPropertyType::TEXTURE ? String("vec4(1.0)")
		: type == ShaderPropertyType::FLOAT ? "vec4(vec3(" + color + "), 1.0)" : "vec4(" + color + ")") + "\n";

	type = ShaderPropertyType::FLOAT;
	const String emissive = Value(m_fallback.emissive, type);
	prelude += "#define FF_EMISSIVE " + (emissive.empty() || type == ShaderPropertyType::TEXTURE ? String("vec3(0.0)")
		: type == ShaderPropertyType::FLOAT ? "vec3(" + emissive + ")" : "(" + emissive + ").rgb") + "\n";

	type = ShaderPropertyType::FLOAT;
	const String opacity = Value(m_fallback.opacity, type);
	char scale[32];
	std::snprintf(scale, sizeof(scale), "%.6f", m_fallback.opacityScale); // a float literal: GLSL ES has no int to float
	prelude += "#define FF_OPACITY (" + (opacity.empty() || type == ShaderPropertyType::TEXTURE ? String("1.0") : "(" + opacity + ")" + (type == ShaderPropertyType::FLOAT ? "" : ".a")) + " * " + scale + ")\n";
	prelude += String("#define FF_LIT ") + (m_fallback.lit ? "1" : "0") + "\n";
	prelude += String("#define FF_VERTEX_COLOR ") + (m_fallback.vertexColor ? "1" : "0") + "\n";

	m_compiled = prelude + FIXED_FUNCTION_GLSL;
	ShaderInfo info;
	info.source = m_compiled.c_str();
	info.shaderType = ShaderType::VERTEX;
	m_vertex = Graphics::CreateShader(info);
	info.shaderType = ShaderType::PIXEL;
	m_pixel = Graphics::CreateShader(info);
	return m_vertex != INVALID_GRAPHICS_HANDLE && m_pixel != INVALID_GRAPHICS_HANDLE;
}

// The vertex source with its ModelBuffer block turned into an array of MAX_DRAW_INSTANCES entries,
// each member a #define reading the entry at gl_InstanceID; empty when the block isn't one the
// renderer can fill that way (see GetInstancedVertex).
// The same for a cooked shader (Slang, through SPIRV-Cross): its block is
// "layout(std140) uniform ModelBuffer { ... } ModelBuffer_ubo;", read as ModelBuffer_ubo.<member>,
// so the instance name becomes the entry at gl_InstanceID.
static String MakeInstancedCooked(const String& source)
{
	static const char* KEY = "uniform ModelBuffer";
	const SizeType at = source.find(KEY);
	if (at == String::npos || source.find(KEY, at + 1) != String::npos)
		return String();
	const SizeType lineStart = source.rfind('\n', at);
	const SizeType declStart = lineStart == String::npos ? 0 : lineStart + 1;
	const SizeType open = source.find('{', at);
	const SizeType close = open == String::npos ? String::npos : source.find('}', open);
	const SizeType end = close == String::npos ? String::npos : source.find(';', close);
	if (end == String::npos || Trim(source.substr(close + 1, end - close - 1)) != "ModelBuffer_ubo")
		return String();

	// All of the engine's ModelData (its stride is the struct's), matrices row-major or not.
	static const char* TYPES[] = { "mat4", "mat4", "ivec4", "vec4", "vec4" };
	String members;
	int count = 0, rowMajor = 0;
	std::istringstream decls(source.substr(open + 1, close - open - 1));
	String decl;
	while (std::getline(decls, decl, ';'))
	{
		std::istringstream words(decl);
		String word, type, name;
		while (words >> word)
		{
			if (word == "layout(row_major)") { rowMajor++; continue; }
			if (word == "highp" || word == "mediump" || word == "lowp") continue;
			if (type.empty()) type = word;
			else if (name.empty()) name = word;
			else return String();
		}
		if (type.empty())
			continue;
		if (count >= 5 || type != TYPES[count] || name.empty())
			return String();
		members += " " + type + " " + name + ";";
		count++;
	}
	if (count != 5 || (rowMajor != 0 && rowMajor != 2))
		return String();

	String block = "struct GauntletInstance {" + members + " }; layout(std140" + String(rowMajor ? ", row_major" : "")
		+ ") uniform ModelBuffer { GauntletInstance GauntletInstances[" + std::to_string(MAX_DRAW_INSTANCES) + "]; };";
	block += String((SizeType)std::count(source.begin() + declStart, source.begin() + end, '\n'), '\n');
	return "#define ModelBuffer_ubo GauntletInstances[gl_InstanceID]\n" + source.substr(0, declStart) + block + source.substr(end + 1);
}

static String MakeInstancedSource(const String& source)
{
	if (source.find("ModelBuffer_ubo") != String::npos)
		return MakeInstancedCooked(source);

	static const char* KEY = "uniform ModelBuffer";
	const SizeType at = source.find(KEY);
	if (at == String::npos || source.find(KEY, at + 1) != String::npos)
		return String();

	// The declaration runs from the start of its line ("layout (std140) uniform ...") to "};".
	const SizeType lineStart = source.rfind('\n', at);
	const SizeType declStart = lineStart == String::npos ? 0 : lineStart + 1;
	const SizeType open = source.find('{', at);
	const SizeType close = open == String::npos ? String::npos : source.find('}', open);
	const SizeType end = close == String::npos ? String::npos : source.find(';', close);
	if (end == String::npos)
		return String();

	// The members, without comments.
	String body;
	for (SizeType i = open + 1; i < close; ++i)
	{
		if (source[i] == '/' && i + 1 < close && source[i + 1] == '/')
		{
			while (i < close && source[i] != '\n') ++i;
			continue;
		}
		if (source[i] == '/' && i + 1 < close && source[i + 1] == '*')
		{
			const SizeType stop = source.find("*/", i + 2);
			if (stop == String::npos || stop > close)
				return String();
			i = stop + 1;
			continue;
		}
		body += source[i];
	}

	// The renderer writes the engine's ModelData: the block must be that, or the start of it.
	static const char* TYPES[] = { "mat4", "mat4", "ivec4", "vec4", "vec4" };
	List<String> names;
	std::istringstream decls(body);
	String decl;
	while (std::getline(decls, decl, ';'))
	{
		std::istringstream words(decl);
		String type, name, extra;
		if (!(words >> type))
			continue;
		if (!(words >> name) || (words >> extra) || names.size() >= 5 || type != TYPES[names.size()])
			return String();
		for (char c : name)
			if (!(std::isalnum((unsigned char)c) || c == '_'))
				return String();
		names.push_back(name);
	}
	if (names.empty())
		return String();

	// The array replaces the block on one line, padded so the lines after it keep their numbers;
	// the member names become #defines at the top (the struct's own members are m0..m4).
	String block = "struct GauntletInstance {";
	for (SizeType i = 0; i < 5; ++i)
		block += String(" ") + TYPES[i] + " m" + std::to_string(i) + ";";
	block += " }; layout (std140) uniform ModelBuffer { GauntletInstance GauntletInstances[" + std::to_string(MAX_DRAW_INSTANCES) + "]; };";
	block += String((SizeType)std::count(source.begin() + declStart, source.begin() + end, '\n'), '\n');

	String defines;
	for (SizeType i = 0; i < names.size(); ++i)
		defines += "#define " + names[i] + " (GauntletInstances[gl_InstanceID].m" + std::to_string(i) + ")\n";

	return defines + source.substr(0, declStart) + block + source.substr(end + 1);
}

GraphicsHandle Shader::GetInstancedVertex() const
{
	if (m_instancedTried)
		return m_instancedVertex;
	m_instancedTried = true;

	const String source = MakeInstancedSource(m_compiled);
	if (source.empty())
		return INVALID_GRAPHICS_HANDLE;

	ShaderInfo info;
	info.shaderType = ShaderType::VERTEX;
	info.source = source.c_str();
	m_instancedVertex = Graphics::CreateShader(info);
	return m_instancedVertex;
}

template<>
bool Resource<Shader>::Load(const String& filename, Shader& data)
{
    InputFile streamFile = File::Open(filename, false);
    std::istream& stream = streamFile.Stream();
    if (stream.fail())
        return false;

    std::stringstream ss;
    ss << stream.rdbuf();
    String text = ss.str();

    // The "// meta:" header line becomes an empty line, so error line numbers stay right.
    AssetHeader header;
    SizeType payloadStart = 0;
    if (AssetFile::ReadCommentHeader(text, header, &payloadStart) && payloadStart > 0)
        text.replace(0, payloadStart, "\n");

    if (!data.Build(text, filename))
        GAUNTLET_LOGE("Shader {} failed to compile.", filename);
    return true;
}

template<>
void Resource<Shader>::Unload(const Shader& data)
{
    Graphics::DestroyShader(data.m_vertex);
    Graphics::DestroyShader(data.m_pixel);
    if (data.m_instancedVertex != INVALID_GRAPHICS_HANDLE)
        Graphics::DestroyShader(data.m_instancedVertex);
}