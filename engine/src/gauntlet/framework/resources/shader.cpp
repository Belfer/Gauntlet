#include "gauntlet/framework/resources/shader.hpp"
#include "gauntlet/framework/resources/shader.serial.hpp"

#include <gauntlet/engine/core/asset_registry.hpp>
#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/log.hpp>
#include <gauntlet/engine/core/macros.hpp>
#include <gauntlet/engine/modules/graphics.hpp>
#include <gauntlet/framework/systems/render_context.hpp>

#include <cereal/archives/json.hpp>
#include <cereal/archives/portable_binary.hpp>
#include <algorithm>
#include <cctype>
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
				try { out.push_back(std::stof(token)); } catch (...) {}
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
		String out;
		List<String> stack; // the files being read, to stop an include cycle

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
			const u32 index = IndexOf(sources, path);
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
					out += "#line 1 " + std::to_string(IndexOf(sources, file)) + "\n";
					Add(ss.str(), file, depth + 1);
					out += "#endif\n";
					out += "#line " + std::to_string(number + 1) + " " + std::to_string(index) + "\n";
					continue;
				}

				if (trimmed.rfind("#pragma", 0) == 0)
				{
					std::istringstream words(trimmed.substr(7));
					String key;
					words >> key;
					if (key == "property" || key == "blend" || key == "cull" || key == "queue" || key == "depthwrite")
					{
						String rest;
						std::getline(words, rest);
						directive(name, number, key, Trim(rest));
						out += "\n"; // ours, not the compiler's; the line stays so numbers match
						continue;
					}
				}

				out += line + "\n";
			}
			stack.pop_back();
		}

		// A bare file name ("Lighting.glsl") wherever it is in the project; "[assets]/..." as it is;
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

bool Shader::Build(const String& source, const String& path)
{
	m_properties.clear();
	m_includes.clear();
	m_blended = false;
	m_blend = PipelineBlend::ALPHA;
	m_cull = PipelineFaceCull::CCW;
	m_depthWrite = true;
	bool queueSet = false;
	bool depthWriteSet = false;
	u32 slot = 0;

	ShaderPreprocessor pre{ m_includes };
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
	};
	pre.Add(source, path, 0);
	m_source = source;

	if (!queueSet)
		m_queue = m_blended ? ShaderQueue::TRANSLUCENT : ShaderQueue::GEOMETRY;
	if (!depthWriteSet)
		m_depthWrite = !m_blended;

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
	const String full = prelude + pre.out;

	if (m_vertex != INVALID_GRAPHICS_HANDLE) Graphics::DestroyShader(m_vertex);
	if (m_pixel != INVALID_GRAPHICS_HANDLE) Graphics::DestroyShader(m_pixel);
	if (m_instancedVertex != INVALID_GRAPHICS_HANDLE) Graphics::DestroyShader(m_instancedVertex);
	m_instancedVertex = INVALID_GRAPHICS_HANDLE;
	m_instancedTried = false;
	m_compiled = full;

	ShaderInfo shaderInfo;
	shaderInfo.shaderType = ShaderType::VERTEX;
	shaderInfo.source = full.c_str();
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

// The vertex source with its ModelBuffer block turned into an array of MAX_DRAW_INSTANCES entries,
// each member a #define reading the entry at gl_InstanceID; empty when the block isn't one the
// renderer can fill that way (see GetInstancedVertex).
static String MakeInstancedSource(const String& source)
{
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