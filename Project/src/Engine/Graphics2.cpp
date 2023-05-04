#include "opengl.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <log.h>
#include <string>

static void APIENTRY debug_callback_func(
	GLenum source,
	GLenum type,
	GLuint id,
	GLenum severity,
	GLsizei length,
	const GLchar* message,
	const GLvoid* userParam)
{
	// Skip some less useful info
	if (id == 131218)	// http://stackoverflow.com/questions/12004396/opengl-debug-context-performance-warning
		return;

	// UNUSED(length);
	// UNUSED(userParam);
	std::string source_string;
	std::string type_string;
	std::string severity_string;

	// The AMD variant of this extension provides a less detailed classification of the error,
	// which is why some arguments might be "Unknown".
	switch (source) {
	case GL_DEBUG_CATEGORY_API_ERROR_AMD:
	case GL_DEBUG_SOURCE_API: {
		source_string = "API";
		break;
	}
	case GL_DEBUG_CATEGORY_APPLICATION_AMD:
	case GL_DEBUG_SOURCE_APPLICATION: {
		source_string = "Application";
		break;
	}
	case GL_DEBUG_CATEGORY_WINDOW_SYSTEM_AMD:
	case GL_DEBUG_SOURCE_WINDOW_SYSTEM: {
		source_string = "Window System";
		break;
	}
	case GL_DEBUG_CATEGORY_SHADER_COMPILER_AMD:
	case GL_DEBUG_SOURCE_SHADER_COMPILER: {
		source_string = "Shader Compiler";
		break;
	}
	case GL_DEBUG_SOURCE_THIRD_PARTY: {
		source_string = "Third Party";
		break;
	}
	case GL_DEBUG_CATEGORY_OTHER_AMD:
	case GL_DEBUG_SOURCE_OTHER: {
		source_string = "Other";
		break;
	}
	default: {
		source_string = "Unknown";
		break;
	}
	}

	switch (type) {
	case GL_DEBUG_TYPE_ERROR: {
		type_string = "Error";
		break;
	}
	case GL_DEBUG_CATEGORY_DEPRECATION_AMD:
	case GL_DEBUG_TYPE_DEPRECATED_BEHAVIOR: {
		type_string = "Deprecated Behavior";
		break;
	}
	case GL_DEBUG_CATEGORY_UNDEFINED_BEHAVIOR_AMD:
	case GL_DEBUG_TYPE_UNDEFINED_BEHAVIOR: {
		type_string = "Undefined Behavior";
		break;
	}
	case GL_DEBUG_TYPE_PORTABILITY_ARB: {
		type_string = "Portability";
		break;
	}
	case GL_DEBUG_CATEGORY_PERFORMANCE_AMD:
	case GL_DEBUG_TYPE_PERFORMANCE: {
		type_string = "Performance";
		break;
	}
	case GL_DEBUG_CATEGORY_OTHER_AMD:
	case GL_DEBUG_TYPE_OTHER: {
		type_string = "Other";
		break;
	}
	default: {
		type_string = "Unknown";
		break;
	}
	}

	switch (severity) {
	case GL_DEBUG_SEVERITY_HIGH: {
		severity_string = "High";
		break;
	}
	case GL_DEBUG_SEVERITY_MEDIUM: {
		severity_string = "Medium";
		break;
	}
	case GL_DEBUG_SEVERITY_LOW: {
		severity_string = "Low";
		break;
	}
	default: {
		severity_string = "Unknown";
		return;
	}
	}

	xs::log::warn("GL Debug Callback:\n source: {}:{} \n type: {}:{} \n id: {} \n severity: {}:{} \n  message: {}",
		source, source_string.c_str(), type, type_string.c_str(), id, severity, severity_string.c_str(), message);
	// ASSERT(type != GL_DEBUG_TYPE_ERROR, "GL Error occurs.");
}

#if defined(PLATFORM_PC) && defined(DEBUG)
static void APIENTRY DebugCallbackFuncAMD(
	GLuint id,
	GLenum category,
	GLenum severity,
	GLsizei length,
	const GLchar* message,
	void* userParam)
{
	debug_callback_func(
		GL_DEBUG_CATEGORY_API_ERROR_AMD,
		category,
		id,
		severity,
		length,
		message,
		userParam);
}

void xs::init_debug_messages()
{
	// Query the OpenGL function to register your callback function.
	PFNGLDEBUGMESSAGECALLBACKPROC	 _glDebugMessageCallback = (PFNGLDEBUGMESSAGECALLBACKPROC)wglGetProcAddress("glDebugMessageCallback");
	PFNGLDEBUGMESSAGECALLBACKARBPROC _glDebugMessageCallbackARB = (PFNGLDEBUGMESSAGECALLBACKARBPROC)wglGetProcAddress("glDebugMessageCallbackARB");
	PFNGLDEBUGMESSAGECALLBACKAMDPROC _glDebugMessageCallbackAMD = (PFNGLDEBUGMESSAGECALLBACKAMDPROC)wglGetProcAddress("glDebugMessageCallbackAMD");

	glDebugMessageCallback(debug_callback_func, nullptr);

	// Register your callback function.
	if (_glDebugMessageCallback != nullptr)
	{
		_glDebugMessageCallback(debug_callback_func, nullptr);
	}
	else if (_glDebugMessageCallbackARB != nullptr)
	{
		_glDebugMessageCallbackARB(debug_callback_func, nullptr);
	}

	// Additional AMD support
	if (_glDebugMessageCallbackAMD != nullptr)
	{
		_glDebugMessageCallbackAMD(DebugCallbackFuncAMD, nullptr);
	}

	// Enable synchronous callback. This ensures that your callback function is called
	// right after an error has occurred. This capability is not defined in the AMD
	// version.
	if ((_glDebugMessageCallback != nullptr) || (_glDebugMessageCallbackARB != nullptr))
	{
		glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
	}

	glDebugMessageControl(
		GL_DONT_CARE,
		GL_DONT_CARE,
		GL_DEBUG_SEVERITY_LOW,
		0,
		nullptr,
		GL_FALSE);

	glDebugMessageControl(
		GL_DONT_CARE,
		GL_DONT_CARE,
		GL_DEBUG_SEVERITY_NOTIFICATION,
		0,
		nullptr,
		GL_FALSE);
}

#elif defined(PLATFORM_SWITCH)

void init_debug_messages()
{
	glDebugMessageCallback(debug_callback_func, NULL);
}
#endif

#include "render.h"
#include "render_internal.h"
#include "opengl.h"
#include "configuration.h"
#include "fileio.h"
#include "log.h"
#include "tools.h"
#include "device.h"
#include "profiler.h"
#include <ios>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <stb/stb_image.h>
#ifdef PLATFORM_SWITCH
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#include <stb/stb_easy_font.h>
#pragma clang diagnostic pop
#else
#include <stb/stb_easy_font.h>
#include <filesystem>
//#include <time>
#endif

using namespace glm;

namespace xs::render::internal
{
	void create_frame_buffers();
	//TODO: void delete_frame_buffers();
	void compile_draw_shader();
	void compile_sprite_shader();
	bool compile_shader(GLuint* shader, GLenum type, const GLchar* source);
	bool link_program(GLuint program);

	int width = -1;
	int height = -1;

	unsigned int render_fbo;
	unsigned int render_texture;

	vec4					current_color;
	struct vertex_format { vec3 position; vec4 color; };

	unsigned int			shader_program = 0;
	int const				lines_max = 16000;
	int						lines_count = 0;
	int						lines_begin_count = 0;
	vertex_format			vertex_array[lines_max * 2];
	unsigned int			lines_vao = 0;
	unsigned int			lines_vbo = 0;

	int const				triangles_max = 21800;
	int						triangles_count = 0;
	int						triangles_begin_count = 0;
	vertex_format			triangles_array[triangles_max * 3];
	unsigned int			triangles_vao = 0;
	unsigned int			triangles_vbo = 0;

	primitive				current_primitive = primitive::none;

	struct sprite_vtx_format
	{
		vec3 position;
		vec2 texture;
		vec4 add_color;
		vec4 mul_color;
		vec4 extra_color;
	};

	unsigned int			sprite_program = 0;
	int const				sprite_trigs_max = 21800;
	int						sprite_trigs_count = 0;
	sprite_vtx_format		sprite_trigs_array[sprite_trigs_max * 3];
	unsigned int			sprite_trigs_vao = 0;
	unsigned int			sprite_trigs_vbo = 0;
}

using namespace xs;
using namespace xs::render::internal;

void xs::render::initialize()
{
	width = configuration::width();
	height = configuration::height();

	internal::create_frame_buffers();
	internal::compile_draw_shader();
	internal::compile_sprite_shader();

	///////// Trigs //////////////////////
	glCreateVertexArrays(1, &lines_vao);
	glBindVertexArray(lines_vao);

	// Allocate VBO
	glGenBuffers(1, &lines_vbo);

	// Array buffer contains the attribute data
	glBindBuffer(GL_ARRAY_BUFFER, lines_vbo);

	// Allocate into VBO
	const auto size = sizeof(vertex_array);
	glBufferData(GL_ARRAY_BUFFER, size, &vertex_array[0], GL_STREAM_DRAW);

	glEnableVertexAttribArray(1);
	glVertexAttribPointer(
		1, 3, GL_FLOAT, GL_FALSE, sizeof(vertex_format),
		reinterpret_cast<void*>(offsetof(vertex_format, position)));

	glEnableVertexAttribArray(2);
	glVertexAttribPointer(
		2, 4, GL_FLOAT, GL_FALSE, sizeof(vertex_format),
		reinterpret_cast<void*>(offsetof(vertex_format, color)));

	XS_DEBUG_ONLY(glBindVertexArray(0));


	///////// Trigs //////////////////////
	glGenVertexArrays(1, &triangles_vao);
	glBindVertexArray(triangles_vao);

	// Allocate VBO
	glGenBuffers(1, &triangles_vbo);

	// Array buffer contains the attribute data
	glBindBuffer(GL_ARRAY_BUFFER, triangles_vbo);

	// Allocate into VBO
	const auto trigs_size = sizeof(triangles_array);
	glBufferData(GL_ARRAY_BUFFER, trigs_size, &triangles_array[0], GL_STREAM_DRAW);

	glEnableVertexAttribArray(1);
	glVertexAttribPointer(
		1, 3, GL_FLOAT, GL_FALSE, sizeof(vertex_format),
		reinterpret_cast<void*>(offsetof(vertex_format, position)));

	glEnableVertexAttribArray(2);
	glVertexAttribPointer(
		2, 4, GL_FLOAT, GL_FALSE, sizeof(vertex_format),
		reinterpret_cast<void*>(offsetof(vertex_format, color)));

	XS_DEBUG_ONLY(glBindVertexArray(0));


	///////// Sprite //////////////////////
	glGenVertexArrays(1, &sprite_trigs_vao);
	glBindVertexArray(sprite_trigs_vao);

	// Allocate VBO
	glGenBuffers(1, &sprite_trigs_vbo);

	// Array buffer contains the attribute data
	glBindBuffer(GL_ARRAY_BUFFER, sprite_trigs_vbo);

	// Allocate into VBO
	const auto sprite_trigs_size = sizeof(sprite_trigs_array);
	glBufferData(GL_ARRAY_BUFFER, sprite_trigs_size, &sprite_trigs_array[0], GL_STREAM_DRAW);

	glEnableVertexAttribArray(1);
	glVertexAttribPointer(
		1, 3, GL_FLOAT, GL_FALSE, sizeof(sprite_vtx_format),
		reinterpret_cast<void*>(offsetof(sprite_vtx_format, position)));

	glEnableVertexAttribArray(2);
	glVertexAttribPointer(
		2, 2, GL_FLOAT, GL_FALSE, sizeof(sprite_vtx_format),
		reinterpret_cast<void*>(offsetof(sprite_vtx_format, texture)));


	glEnableVertexAttribArray(3);
	glVertexAttribPointer(
		3, 4, GL_FLOAT, GL_FALSE, sizeof(sprite_vtx_format),
		reinterpret_cast<void*>(offsetof(sprite_vtx_format, mul_color)));

	glEnableVertexAttribArray(4);
	glVertexAttribPointer(
		4, 4, GL_FLOAT, GL_FALSE, sizeof(sprite_vtx_format),
		reinterpret_cast<void*>(offsetof(sprite_vtx_format, add_color)));

	glEnableVertexAttribArray(5);
	glVertexAttribPointer(
		5, 4, GL_FLOAT, GL_FALSE, sizeof(sprite_vtx_format),
		reinterpret_cast<void*>(offsetof(sprite_vtx_format, extra_color)));

	XS_DEBUG_ONLY(glBindVertexArray(0));

	adv_init();
}

void xs::render::shutdown()
{
	glDeleteProgram(shader_program);
	glDeleteVertexArrays(1, &lines_vao);
	glDeleteBuffers(1, &lines_vbo);

	// TODO: Delete all images
	// TODO: Delete frame buffer
}

void xs::render::render(float time, float dt)
{
	XS_PROFILE_SECTION("xs::render::render");
	auto w = width / 2.0f;
	auto h = height / 2.0f;
	mat4 p = ortho(-w, w, -h, h, -100.0f, 100.0f);
	mat4 v = lookAt(vec3(0.0f, 0.0f, 100.0f), vec3(0.0f, 0.0f, 0.0f), vec3(0.0f, 1.0f, 0.0f));
	mat4 vp = p * v;

	glDisable(GL_CULL_FACE);
	glDisable(GL_DEPTH_TEST);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

	//glUseProgram(sprite_program);
	//glUniformMatrix4fv(1, 1, false, value_ptr(vp));

	std::stable_sort(sprite_queue.begin(), sprite_queue.end(),
		[](const sprite_queue_entry& lhs, const sprite_queue_entry& rhs) {
			return lhs.z < rhs.z;
		});

	int count = 0;
	for (auto i = 0; i < sprite_queue.size(); i++)
	{
		const auto& spe = sprite_queue[i];
		const auto& sprite = sprites[spe.sprite_id];
		const auto& image = images[sprite.image_id];

		auto from_x = 0.0;
		auto from_y = 0.0;
		auto to_x = image.width * (sprite.to.x - sprite.from.x) * spe.sx;
		auto to_y = image.height * (sprite.to.y - sprite.from.y) * spe.sy;

		auto from_u = sprite.from.x;
		auto from_v = sprite.from.y;
		auto to_u = sprite.to.x;
		auto to_v = sprite.to.y;

		if (tools::check_bit_flag_overlap(spe.flags, unsigned(xs::render::sprite_flags::flip_x)))
			std::swap(from_u, to_u);

		if (tools::check_bit_flag_overlap(spe.flags, unsigned(xs::render::sprite_flags::flip_y)))
			std::swap(from_v, to_v);

		vec4 add_color = to_vec4(spe.add_color);
		vec4 mul_color = to_vec4(spe.mul_color);
		vec4 extra_color = to_vec4(spe.extra_color);

		sprite_trigs_array[count + 0].position = { from_x, from_y, 0.0 };
		sprite_trigs_array[count + 1].position = { from_x, to_y, 0.0 };
		sprite_trigs_array[count + 2].position = { to_x, to_y, 0.0 };
		sprite_trigs_array[count + 3].position = { to_x, to_y, 0.0 };
		sprite_trigs_array[count + 4].position = { to_x, from_y, 0.0 };
		sprite_trigs_array[count + 5].position = { from_x, from_y, 0.0 };

		sprite_trigs_array[count + 0].texture = { from_u,	to_v };
		sprite_trigs_array[count + 1].texture = { from_u,	from_v };
		sprite_trigs_array[count + 2].texture = { to_u,		from_v };
		sprite_trigs_array[count + 3].texture = { to_u,		from_v };
		sprite_trigs_array[count + 4].texture = { to_u,		to_v };
		sprite_trigs_array[count + 5].texture = { from_u,	to_v };

		for (int i = 0; i < 6; ++i)
		{
			sprite_trigs_array[count + i].add_color = add_color;
			sprite_trigs_array[count + i].mul_color = mul_color;
			sprite_trigs_array[count + i].extra_color = extra_color;
		}

		vec3 anchor(0.0f, 0.0f, 0.0f);
		if (tools::check_bit_flag_overlap(spe.flags, unsigned(xs::render::sprite_flags::center_x)))
			anchor.x = (float)((to_x - from_x) * 0.5);
		if (tools::check_bit_flag_overlap(spe.flags, unsigned(xs::render::sprite_flags::center_y)))
			anchor.y = (float)((to_y - from_y) * 0.5);
		else if (tools::check_bit_flag_overlap(spe.flags, unsigned(xs::render::sprite_flags::top)))
			anchor.y = (float)(to_y - from_y);

		if (anchor.x != 0.0f || anchor.y != 0.0f)
		{
			for (int i = 0; i < 6; i++)
				sprite_trigs_array[count + i].position -= anchor;
		}

		if (spe.rotation != 0.0)
		{
			for (int i = 0; i < 6; i++)
				rotate_vector3d(sprite_trigs_array[count + i].position, (float)spe.rotation);
		}

		for (int i = 0; i < 6; i++)
		{
			sprite_trigs_array[count + i].position.x += (float)spe.x;
			sprite_trigs_array[count + i].position.y += (float)spe.y;
		}
		count += 6;

		bool render_batch = false;
		if (i < sprite_queue.size() - 1)
		{
			const auto& nspe = sprite_queue[i + 1];
			const auto& nsprite = sprites[nspe.sprite_id];
			render_batch = nsprite.image_id != sprite.image_id || nspe.shader_id != nspe.shader_id;
		}
		else
		{
			render_batch = true;
		}

		if (render_batch)
		{
			if (spe.shader_id != -1)
			{
				const auto& sdr = shaders[spe.shader_id];
				glUseProgram(sdr.program);
			}
			else
			{
				glUseProgram(sprite_program);
			}

			glUniformMatrix4fv(1, 1, false, value_ptr(vp));
			glUniform1f(2, (float)time);

			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, image.texture);

			glBindVertexArray(sprite_trigs_vao);
			glBindBuffer(GL_ARRAY_BUFFER, sprite_trigs_vbo);
			glBufferData(GL_ARRAY_BUFFER, sizeof(sprite_vtx_format) * count, &sprite_trigs_array[0], GL_DYNAMIC_DRAW);
			glDrawArrays(GL_TRIANGLES, 0, count);
			count = 0;
		}
	}

	XS_DEBUG_ONLY(glBindBuffer(GL_ARRAY_BUFFER, 0));
	XS_DEBUG_ONLY(glUseProgram(0));
	XS_DEBUG_ONLY(glBindVertexArray(0));

	glUseProgram(shader_program);
	glUniformMatrix4fv(1, 1, false, value_ptr(vp));

	if (triangles_count > 0)
	{
		glBindVertexArray(triangles_vao);
		glBindBuffer(GL_ARRAY_BUFFER, triangles_vbo);
		glBufferData(GL_ARRAY_BUFFER, sizeof(vertex_format) * triangles_count * 3, &triangles_array[0], GL_DYNAMIC_DRAW);
		glDrawArrays(GL_TRIANGLES, 0, triangles_count * 3);
		XS_DEBUG_ONLY(glBindBuffer(GL_ARRAY_BUFFER, 0));
	}

	if (lines_count > 0)
	{
		glBindVertexArray(lines_vao);
		glBindBuffer(GL_ARRAY_BUFFER, lines_vbo);
		glBufferData(GL_ARRAY_BUFFER, sizeof(vertex_format) * lines_count * 2, &vertex_array[0], GL_DYNAMIC_DRAW);
		glDrawArrays(GL_LINES, 0, lines_count * 2);
		XS_DEBUG_ONLY(glBindBuffer(GL_ARRAY_BUFFER, 0));
	}


	XS_DEBUG_ONLY(glBindBuffer(GL_ARRAY_BUFFER, 0));
	XS_DEBUG_ONLY(glUseProgram(0));
	XS_DEBUG_ONLY(glBindVertexArray(0));

	// Blit render result screen
	const auto& screen_to_game = xs::configuration::get_scale_to_game(xs::device::get_width(), xs::device::get_height());

	//glBindFramebuffer(GL_READ_FRAMEBUFFER, render_fbo);
	//glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
	//glBlitFramebuffer(0, 0, width, height, screen_to_game.xmin, screen_to_game.ymin, screen_to_game.xmax, screen_to_game.ymax, GL_COLOR_BUFFER_BIT, GL_NEAREST);
	//glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void xs::render::clear()
{
	//glBindFramebuffer(GL_FRAMEBUFFER, render_fbo);
	glViewport(0, 0, width, height);
	glClearColor(0.0, 0.0, 0.0, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

	lines_count = 0;
	triangles_count = 0;
	sprite_queue.clear();
}

void xs::render::internal::create_texture_with_data(xs::render::internal::image& img, uchar* data)
{
	GLint format = GL_INVALID_VALUE;
	GLint usage = GL_INVALID_VALUE;
	switch (img.channels)
	{
	case 1:
		format = GL_R8;
		usage = GL_RED;
		break;
	case 4:
		format = GL_RGBA;
		usage = GL_RGBA;
		break;
	case 3:
		format = GL_RGB;
		usage = GL_RGBA;
		break;
	default:
		assert(false);
	}

	glGenTextures(1, &img.texture);
	glBindTexture(GL_TEXTURE_2D, img.texture);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

	glTexImage2D(
		GL_TEXTURE_2D,						// What (target)
		0,									// Mip-map level
		format,								// Internal format
		img.width,							// Width
		img.height,							// Height
		0,									// Border
		usage,								// Format (how to use)
		GL_UNSIGNED_BYTE,					// Type   (how to interpret)
		data);								// Data
}

void xs::render::begin(primitive p)
{
	if (current_primitive == primitive::none)
	{
		current_primitive = p;
		triangles_begin_count = 0;
		lines_begin_count = 0;
	}
	else
	{
		log::error("Renderer begin()/end() mismatch! Primitive already active in begin().");
	}
}

void xs::render::vertex(float x, float y)
{
	if (current_primitive == primitive::triangles && triangles_count < triangles_max - 1)
	{
		const uint idx = triangles_count * 3;
		triangles_array[idx + triangles_begin_count].position = { x, y, 0.0f };
		triangles_array[idx + triangles_begin_count].color = current_color;
		triangles_begin_count++;
		if (triangles_begin_count == 3)
		{
			triangles_begin_count = 0;
			triangles_count++;
		}
	}
	else if (current_primitive == primitive::lines && lines_count < lines_max)
	{
		if (lines_begin_count == 0)
		{
			vertex_array[lines_count * 2].position = { x, y, 0.0f };
			vertex_array[lines_count * 2].color = current_color;
			lines_begin_count++;
		}
		else if (lines_begin_count == 1)
		{
			vertex_array[lines_count * 2 + 1].position = { x, y, 0.0f };
			vertex_array[lines_count * 2 + 1].color = current_color;
			lines_begin_count++;
			lines_count++;
		}
		else
		{
			// assert(lines_begin_count > 1 && lines_count > 1);
			vertex_array[lines_count * 2].position = vertex_array[lines_count * 2 - 1].position;
			vertex_array[lines_count * 2].color = vertex_array[lines_count * 2 - 1].color;
			vertex_array[lines_count * 2 + 1].position = { x, y, 0.0f };
			vertex_array[lines_count * 2 + 1].color = current_color;
			lines_begin_count++;
			lines_count++;
		}
	}
}

void xs::render::end()
{
	if (current_primitive == primitive::none)
	{
		log::error("Renderer begin()/end() mismatch! No primitive active in end().");
		return;
	}

	current_primitive = primitive::none;
	if (triangles_begin_count != 0 /* TODO: lines */)
	{
		log::error("Renderer vertex()/end() mismatch!");
	}
}

void xs::render::set_color(float r, float g, float b, float a)
{
	current_color.r = r;
	current_color.g = g;
	current_color.b = b;
	current_color.a = a;
}

void xs::render::set_color(color c)
{
	current_color.r = c.r / 255.0f;
	current_color.g = c.g / 255.0f;
	current_color.b = c.b / 255.0f;
	current_color.a = c.a / 255.0f;
}

void xs::render::line(float x0, float y0, float x1, float y1)
{
	if (lines_count < lines_max)
	{
		vertex_array[lines_count * 2].position = { x0, y0, 0.0f };
		vertex_array[lines_count * 2 + 1].position = { x1, y1, 0.0f };
		vertex_array[lines_count * 2].color = current_color;
		vertex_array[lines_count * 2 + 1].color = current_color;
		++lines_count;
	}
}

void xs::render::text(const std::string& text, float x, float y, float size)
{
	struct stbVec
	{
		float x;
		float y;
		float z;
		unsigned char color[4];
	};

	static stbVec vertexBuffer[2048];

	const auto n = text.length();
	char* asChar = new char[n + 1];
	strcpy(asChar, text.c_str());
	const int numQuads = stb_easy_font_print(0, 0, asChar, nullptr, vertexBuffer, sizeof(vertexBuffer));
	delete[] asChar;

	const vec3 origin(x, y, 0.0f);
	const auto s = static_cast<float>(size);
	for (int i = 0; i < numQuads; i++)
	{
		const auto& v0 = vertexBuffer[i * 4 + 0];
		const auto& v1 = vertexBuffer[i * 4 + 1];
		const auto& v2 = vertexBuffer[i * 4 + 2];
		const auto& v3 = vertexBuffer[i * 4 + 3];

		const uint idx = triangles_count * 3;
		triangles_array[idx + 0].position = s * vec3(v0.x, -v0.y, v0.z) + origin;
		triangles_array[idx + 2].position = s * vec3(v1.x, -v1.y, v1.z) + origin;
		triangles_array[idx + 1].position = s * vec3(v2.x, -v2.y, v2.z) + origin;
		triangles_array[idx + 3].position = s * vec3(v2.x, -v2.y, v2.z) + origin;
		triangles_array[idx + 4].position = s * vec3(v3.x, -v3.y, v3.z) + origin;
		triangles_array[idx + 5].position = s * vec3(v0.x, -v0.y, v0.z) + origin;

		triangles_array[idx + 0].color = current_color;
		triangles_array[idx + 1].color = current_color;
		triangles_array[idx + 2].color = current_color;

		triangles_array[idx + 3].color = current_color;
		triangles_array[idx + 4].color = current_color;
		triangles_array[idx + 5].color = current_color;

		triangles_count += 2;

		if (triangles_count >= triangles_max)
			return;
	}
}

void xs::render::internal::create_frame_buffers()
{
	glCreateFramebuffers(1, &render_fbo);
	glBindFramebuffer(GL_FRAMEBUFFER, render_fbo);
	glGenTextures(1, &render_texture);
	glBindTexture(GL_TEXTURE_2D, render_texture);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, render_texture, 0);
	unsigned int attachments[1] = { GL_COLOR_ATTACHMENT0 };
	glDrawBuffers(1, attachments);

	//unsigned int rbo;
	//glGenRenderbuffers(1, &rbo);
	//glBindRenderbuffer(GL_RENDERBUFFER, rbo);
	//glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width, height);
	//glBindRenderbuffer(GL_RENDERBUFFER, 0);
	//glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, rbo);

	if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
		assert(false);
	XS_DEBUG_ONLY(glBindFramebuffer(GL_FRAMEBUFFER, 0));
}

void xs::render::internal::compile_sprite_shader()
{
	auto vs_str = xs::fileio::read_text_file("[games]/shared/shaders/sprite.vert");
	auto fs_str = xs::fileio::read_text_file("[games]/shared/shaders/sprite.frag");
	const char* const vs_source = vs_str.c_str();
	const char* const fs_source = fs_str.c_str();

	GLuint vert_shader = 0;
	GLuint frag_shader = 0;

	sprite_program = glCreateProgram();

	GLboolean res = compile_shader(&vert_shader, GL_VERTEX_SHADER, vs_source);
	if (!res)
	{
		log::error("Renderer failed to compile sprite vertex shader");
		return;
	}

	res = compile_shader(&frag_shader, GL_FRAGMENT_SHADER, fs_source);
	if (!res)
	{
		log::error("Renderer failed to compile sprite fragment shader");
		return;
	}

	glAttachShader(sprite_program, vert_shader);
	glAttachShader(sprite_program, frag_shader);

	if (!link_program(sprite_program))
	{
		glDeleteShader(vert_shader);
		glDeleteShader(frag_shader);
		glDeleteProgram(sprite_program);
		log::error("Renderer failed to link sprite shader program");
		return;
	}

	glDeleteShader(vert_shader);
	glDeleteShader(frag_shader);
}

void xs::render::internal::compile_draw_shader()
{
	const auto* const vs_source =
		"#version 460 core												\n\
		layout (location = 1) in vec3 a_position;						\n\
		layout (location = 2) in vec4 a_color;							\n\
		layout (location = 1) uniform mat4 u_worldviewproj;				\n\
		out vec4 v_color;												\n\
																		\n\
		void main()														\n\
		{																\n\
			v_color = a_color;											\n\
			gl_Position = u_worldviewproj * vec4(a_position, 1.0);		\n\
		}";

	const auto* const fs_source =
		"#version 460 core												\n\
		in vec4 v_color;												\n\
		out vec4 frag_color;											\n\
																		\n\
		void main()														\n\
		{																\n\
			frag_color = v_color;										\n\
		}";

	GLuint vert_shader = 0;
	GLuint frag_shader = 0;

	shader_program = glCreateProgram();

	GLboolean res = compile_shader(&vert_shader, GL_VERTEX_SHADER, vs_source);
	if (!res)
	{
		log::error("Renderer failed to compile vertex shader");
		return;
	}

	res = compile_shader(&frag_shader, GL_FRAGMENT_SHADER, fs_source);
	if (!res)
	{
		log::error("Renderer failed to compile fragment shader");
		return;
	}

	glAttachShader(shader_program, vert_shader);
	glAttachShader(shader_program, frag_shader);

	if (!link_program(shader_program))
	{
		glDeleteShader(vert_shader);
		glDeleteShader(frag_shader);
		glDeleteProgram(shader_program);
		log::error("Renderer failed to link shader program");
		return;
	}

	glDeleteShader(vert_shader);
	glDeleteShader(frag_shader);

}

bool xs::render::internal::compile_shader(GLuint* shader, GLenum type, const GLchar* source)
{
	GLint status;

	if (!source)
	{
		xs::log::error("Failed to compile empty shader");
		return false;
	}

	*shader = glCreateShader(type);
	glShaderSource(*shader, 1, &source, nullptr);

	glCompileShader(*shader);

	//#if defined(DEBUG)
	GLint log_length = 0;
	glGetShaderiv(*shader, GL_INFO_LOG_LENGTH, &log_length);
	if (log_length > 1)
	{
		GLchar* log = static_cast<GLchar*>(malloc(log_length));
		glGetShaderInfoLog(*shader, log_length, &log_length, log);
		if (log)
			xs::log::error("Program compile log: {}", log);
		free(log);
	}
	//#endif

	glGetShaderiv(*shader, GL_COMPILE_STATUS, &status);
	if (status == 0)
	{
		glDeleteShader(*shader);
		return false;
	}

	return true;
}

bool xs::render::internal::link_program(GLuint program)
{
	GLint status;

	glLinkProgram(program);

	//#if defined(DEBUG)
	GLint logLength = 0;
	glGetProgramiv(program, GL_INFO_LOG_LENGTH, &logLength);
	if (logLength > 1)
	{
		GLchar* log = static_cast<GLchar*>(malloc(logLength));
		glGetProgramInfoLog(program, logLength, &logLength, log);
		if (log)
			xs::log::error("Program link log: {}", log);
		free(log);
	}
	//#endif

	glGetProgramiv(program, GL_LINK_STATUS, &status);
	return status != 0;
}

namespace xs::render::internal
{
	struct draw_ctx
	{
		u32 vao = 0;
		u32 vbo = 0;
		u32 ebo = 0;

		std::vector<model_data::vertex> vertices;
		std::vector<model_data::triangle> triangles;
	};

	struct draw_cmd
	{
		u32 prim_count = 0;
		u32 instance_count = 0;
		u32 first_index = 0;
		u32 base_vertex = 0;
		u32 base_instance = 0;
	};

	struct draw_batch
	{
		bool bound = false;
		int base_instance = 0;

		uint dbo = 0;
		std::vector<float> data;

		uint cbo = 0;
		std::vector<draw_cmd> cmds;
	};

	static draw_ctx ctx;
	static draw_batch batch;
}

void xs::render::adv_init()
{
	glGenVertexArrays(1, &ctx.vao);
	glGenBuffers(1, &ctx.vbo);
	glGenBuffers(1, &ctx.ebo);

	glGenBuffers(1, &batch.dbo);
	glGenBuffers(1, &batch.cbo);

	glBindVertexArray(ctx.vao);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ctx.ebo);

	glBindBuffer(GL_ARRAY_BUFFER, ctx.vbo);
	for (i32 i = 0; i < 8; i++)
	{
		glEnableVertexAttribArray(i);
		glVertexAttribPointer(i, 4, GL_FLOAT, GL_FALSE, sizeof(model_data::vertex), (GLvoid*)(i * sizeof(vec4)));
	}
	glBindBuffer(GL_ARRAY_BUFFER, 0);

	glBindBuffer(GL_ARRAY_BUFFER, batch.dbo);
	for (i32 i = 0; i < 8; i++)
	{
		glEnableVertexAttribArray(8 + i);
		glVertexAttribPointer(8 + i, 4, GL_FLOAT, GL_FALSE, 32 * sizeof(float), (GLvoid*)(i * sizeof(vec4)));
		glVertexAttribDivisor(8 + i, 1);
	}
	glBindBuffer(GL_ARRAY_BUFFER, 0);

	glBindVertexArray(0);
}

void xs::render::internal::create_shader_with_data(xs::render::internal::shader& sdr, const char* data)
{
	auto src = xs::fileio::read_text_file(data);

	auto vs_str = std::string("#version 460 core\n#define vert\n") + src;
	auto fs_str = std::string("#version 460 core\n#define frag\n") + src;

	const char* const vs_source = vs_str.c_str();
	const char* const fs_source = fs_str.c_str();

	GLuint vert_shader = 0;
	GLuint frag_shader = 0;

	int program = glCreateProgram();

	GLboolean res = compile_shader(&vert_shader, GL_VERTEX_SHADER, vs_source);
	if (!res)
	{
		log::error("Renderer failed to compile sprite vertex shader");
		return;
	}

	res = compile_shader(&frag_shader, GL_FRAGMENT_SHADER, fs_source);
	if (!res)
	{
		log::error("Renderer failed to compile sprite fragment shader");
		return;
	}

	glAttachShader(program, vert_shader);
	glAttachShader(program, frag_shader);

	if (!link_program(program))
	{
		glDeleteShader(vert_shader);
		glDeleteShader(frag_shader);
		glDeleteProgram(program);
		log::error("Renderer failed to link sprite shader program");
		return;
	}

	glDeleteShader(vert_shader);
	glDeleteShader(frag_shader);

	sdr.program = program;
}

void xs::render::internal::create_model_with_data(xs::render::internal::model& mdl, const model_data& data)
{
	std::size_t vertex_idx = ctx.vertices.size();
	ctx.vertices.resize(ctx.vertices.size() + data.vertices.size());
	memcpy(&ctx.vertices[vertex_idx], data.vertices.data(), data.vertices.size() * sizeof(model_data::vertex));

	std::size_t tri_idx = ctx.triangles.size();
	ctx.triangles.resize(ctx.triangles.size() + data.triangles.size());
	memcpy(&ctx.triangles[tri_idx], data.triangles.data(), data.triangles.size() * sizeof(model_data::triangle));

	mdl.prim_count = (u32)data.triangles.size() * 3;
	mdl.first_index = (u32)tri_idx * 3;
	mdl.base_vertex = (u32)vertex_idx;

	glBindBuffer(GL_ARRAY_BUFFER, ctx.vbo);
	glBufferData(GL_ARRAY_BUFFER, ctx.vertices.size() * sizeof(model_data::vertex), ctx.vertices.data(), GL_STATIC_DRAW);
	glBindBuffer(GL_ARRAY_BUFFER, 0);

	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ctx.ebo);
	glBufferData(GL_ELEMENT_ARRAY_BUFFER, ctx.triangles.size() * sizeof(model_data::triangle), ctx.triangles.data(), GL_STATIC_DRAW);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}

void xs::render::batch_begin()
{
	batch.bound = true;
	batch.base_instance = 0;

	batch.data.clear();
	batch.cmds.clear();
}

void xs::render::batch_instance(float m[16], float e[16])
{
	std::size_t idx = batch.data.size();
	batch.data.resize(batch.data.size() + 32);
	memcpy(&batch.data[idx], m, 16 * sizeof(float));
	memcpy(&batch.data[idx + 16], e, 16 * sizeof(float));
}

void xs::render::batch_draw(int model_id, int count)
{
	const auto& model = models[model_id];

	draw_cmd cmd;
	cmd.prim_count = model.prim_count;
	cmd.first_index = model.first_index;
	cmd.base_vertex = model.base_vertex;
	cmd.instance_count = (u32)count;
	cmd.base_instance = batch.base_instance;

	batch.base_instance += cmd.instance_count;
	batch.cmds.emplace_back(cmd);
}

void xs::render::batch_end()
{
	glBindBuffer(GL_ARRAY_BUFFER, batch.dbo);
	glBufferData(GL_ARRAY_BUFFER, batch.data.size() * sizeof(float), batch.data.data(), GL_DYNAMIC_DRAW);
	glBindBuffer(GL_ARRAY_BUFFER, 0);

	glBindBuffer(GL_DRAW_INDIRECT_BUFFER, batch.cbo);
	glBufferData(GL_DRAW_INDIRECT_BUFFER, batch.cmds.size() * sizeof(draw_cmd), batch.cmds.data(), GL_DYNAMIC_DRAW);
	glBindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);
}

void xs::render::draw_begin(int shader_id)
{
	glEnable(GL_CULL_FACE);
	glCullFace(GL_FRONT);
	glFrontFace(GL_CCW);

	glEnable(GL_DEPTH_TEST);
	glDepthMask(GL_TRUE);
	glDepthFunc(GL_LEQUAL);

	const auto& shader = shaders[shader_id];
	glUseProgram(shader.program);
}

void xs::render::draw_set_f(int i, float f)
{
	glUniform1f(i, f);
}

void xs::render::draw_set_f2(int i, float f2[2])
{
	glUniform2fv(i, 1, f2);
}

void xs::render::draw_set_f3(int i, float f3[3])
{
	glUniform3fv(i, 1, f3);
}

void xs::render::draw_set_f4(int i, float f4[4])
{
	glUniform4fv(i, 1, f4);
}

void xs::render::draw_set_f16(int i, float f16[16])
{
	glUniformMatrix4fv(i, 1, GL_FALSE, f16);
}

#define GL_BACKEND

void xs::render::draw_end(primitive p)
{
	glBindBuffer(GL_DRAW_INDIRECT_BUFFER, batch.cbo);
	glBindVertexArray(ctx.vao);

#if defined GL_BACKEND
	glMultiDrawElementsIndirect(GL_TRIANGLES, GL_UNSIGNED_INT, (void*)0, (GLsizei)batch.cmds.size(), 0);
#elif defined GLES_BACKEND
	for (u32 i = 0; i < pipeline.commands.size(); i++)
		glDrawElementsIndirect(GL_TRIANGLES, GL_UNSIGNED_SHORT, (void*)(i * sizeof(Pipeline::DrawCommand)));
#endif

	glBindVertexArray(0);
	glBindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);

	glUseProgram(0);
}