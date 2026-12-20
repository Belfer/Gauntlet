#include "gauntlet/framework/resources/shader.hpp"
#include "gauntlet/framework/resources/shader.serial.hpp"

#include <gauntlet/engine/core/file.hpp>
#include <gauntlet/engine/core/log.hpp>
#include <gauntlet/engine/core/macros.hpp>
#include <gauntlet/engine/modules/graphics.hpp>
#include <gauntlet/framework/systems/render_context.hpp>

#include <cereal/archives/json.hpp>
#include <cereal/archives/portable_binary.hpp>
#include <cstring>
#include <fstream>
#include <sstream>

template<>
bool Resource<Shader>::Save(const String& filename, const Shader& data)
{
    std::ofstream stream(File::GetPath(filename));
    if (stream.fail())
        return false;

    cereal::JSONOutputArchive archive(stream);
    archive(data);

    return true;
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

bool Shader::Build(const String& source)
{
	m_source = source;
	m_properties.clear();
	m_blended = false;
	m_blend = PipelineBlend::ALPHA;
	m_cull = PipelineFaceCull::CCW;
	m_depthWrite = true;
	bool queueSet = false;
	bool depthWriteSet = false;
	u32 slot = 0;

	std::istringstream lines(source);
	String line;
	u32 lineNumber = 0;
	while (std::getline(lines, line))
	{
		lineNumber++;
		const auto at = line.find("// @");
		if (at == String::npos)
			continue;

		std::istringstream words(line.substr(at + 4));
		String key;
		words >> key;
		String rest;
		std::getline(words, rest);
		rest = Trim(rest);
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
				GAUNTLET_LOGW("Shader line {}: unknown property type '{}' (float, color, vector or texture).", lineNumber, type);
				continue;
			}

			if (prop.name.empty() || FindProperty(prop.name))
				continue;

			if (prop.type != ShaderPropertyType::TEXTURE)
			{
				if (slot >= MAX_MATERIAL_PARAMS)
				{
					GAUNTLET_LOGW("Shader line {}: more than {} properties, '{}' ignored.", lineNumber, MAX_MATERIAL_PARAMS, prop.name);
					continue;
				}
				prop.slot = slot++;
			}
			m_properties.push_back(prop);
		}
	}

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
	// Keep the compiler's line numbers matching the file.
	prelude += "#line 1\n";
	const String full = prelude + m_source;

	if (m_vertex != INVALID_GRAPHICS_HANDLE) Graphics::DestroyShader(m_vertex);
	if (m_pixel != INVALID_GRAPHICS_HANDLE) Graphics::DestroyShader(m_pixel);

	ShaderInfo shaderInfo;
	shaderInfo.shaderType = ShaderType::VERTEX;
	shaderInfo.source = full.c_str();
	m_vertex = Graphics::CreateShader(shaderInfo);

	shaderInfo.shaderType = ShaderType::PIXEL;
	m_pixel = Graphics::CreateShader(shaderInfo);

	return m_vertex != INVALID_GRAPHICS_HANDLE && m_pixel != INVALID_GRAPHICS_HANDLE;
}

template<>
bool Resource<Shader>::Load(const String& filename, Shader& data)
{
    std::ifstream stream(File::GetPath(filename));
    if (stream.fail())
        return false;

    std::stringstream ss;
    ss << stream.rdbuf();

    if (!data.Build(ss.str()))
        GAUNTLET_LOGE("Shader {} failed to compile.", filename);
    return true;
}

template<>
void Resource<Shader>::Unload(const Shader& data)
{
    Graphics::DestroyShader(data.m_vertex);
    Graphics::DestroyShader(data.m_pixel);
}