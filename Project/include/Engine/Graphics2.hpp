#pragma once

#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace xs::render
{
	using  uchar = unsigned char;
	struct color
	{
		union
		{
			uchar rgba[4];
			struct { uchar a, b, g, r; };
			uint32_t integer_value;
		};
	};

	enum struct sprite_flags
	{
		bottom = 1 << 1,
		top = 1 << 2,
		center_x = 1 << 3,
		center_y = 1 << 4,
		flip_x = 1 << 5,
		flip_y = 1 << 6,
		overlay = 1 << 7,
		center = center_x | center_y
	};

	void initialize();
	void shutdown();
	void render(float time, float dt);
	void clear();

#if defined(PLATFORM_PC) && (defined(DEBUG) || defined(PROFILE))
	void reload();
	void reload_resources();
#endif

	void set_offset(float x, float y);

	int load_image(const std::string& image_file);
	int load_font(const std::string& font_file, float size);
	int get_image_width(int image_id);
	int get_image_height(int image_id);

	// Sprite rendering
	int create_sprite(int image_id, float x0, float y0, float x1, float y1);
	void render_sprite(
		int sprite_id,
		float x,
		float y,
		float z,
		float size,
		float rotation,
		color mutiply,
		color add,
		unsigned int flags);

	// Text rendering
	void render_text(
		int font_id,
		const std::string& text,
		float x,
		float y,
		color mutiply,
		color add,
		unsigned int flags);

	// Primitive rendering
	enum struct primitive { none = 0, points = 1, lines = 2, triangles = 3 };
	void begin(primitive p);
	void vertex(float x, float y);
	void set_color(float r, float g, float b, float a);
	void set_color(color c);
	void end();
	void line(float x0, float y0, float x1, float y1);
	void text(const std::string& text, float x, float y, float size);

	// Advanced rendering
	struct model_data
	{
		struct vertex
		{
			vertex() {}
			vertex(const glm::vec3& p)
				: position(p, 1)
			{}
			vertex(const glm::vec3& p, const glm::vec3& n)
				: position(p, 1)
				, normal(n, 1)
			{}
			vertex(const glm::vec3& p, const glm::vec4& c)
				: position(p, c.r)
				, normal(glm::vec3(0), c.g)
				, tangent(glm::vec3(0), c.b)
				, bitangent(glm::vec3(0), c.a)
			{}
			vertex(const glm::vec3& p, const glm::vec3& n, const glm::vec3& t, const glm::vec3& bt)
				: position(p, 1)
				, normal(n, 1)
				, tangent(t, 1)
				, bitangent(bt, 1)
			{}
			vertex(const glm::vec3& p, const glm::vec4& c, const glm::vec3& n, const glm::vec3& t, const glm::vec3& bt)
				: position(p, c.r)
				, normal(n, c.g)
				, tangent(t, c.b)
				, bitangent(bt, c.a)
			{}

			glm::vec4 position = glm::vec4(0, 0, 0, 1);
			glm::vec4 normal = glm::vec4(0, 0, 0, 1);
			glm::vec4 tangent = glm::vec4(0, 0, 0, 1);
			glm::vec4 bitangent = glm::vec4(0, 0, 0, 1);

			glm::vec2 texcoord0 = glm::vec2(0);
			glm::vec2 texcoord1 = glm::vec2(0);
			glm::vec2 texcoord2 = glm::vec2(0);
			glm::vec2 texcoord3 = glm::vec2(0);

			glm::vec4 bones = glm::vec4(-1);
			glm::vec4 weights = glm::vec4(0);
		};

		struct triangle
		{
			int a = 0;
			int b = 0;
			int c = 0;
		};

		std::vector<vertex> vertices;
		std::vector<triangle> triangles;
	};

	void render_sprite_ex(
		int shader_id, int sprite_id,
		float x, float y, float z,
		float sx, float sy,
		float rotation,
		color mutiply, color add, color extra,
		unsigned int flags);

	void adv_init();

	int load_shader(const std::string& shader_file);
	int load_model(const std::string& model_file);

	void batch_begin();
	void batch_instance(float m[16], float e[16]);
	void batch_draw(int model_id, int count);
	void batch_end();

	void draw_begin(int shader_id);
	void draw_set_f(int i, float f);
	void draw_set_f2(int i, float f2[2]);
	void draw_set_f3(int i, float f3[3]);
	void draw_set_f4(int i, float f4[4]);
	void draw_set_f16(int i, float f16[16]);
	void draw_end(primitive p);
}

#pragma once

#include "render.h"
#include <glm/glm.hpp>
#include <stb/stb_truetype.h>
#include <vector>

#if defined(PLATFORM_PS5)
#include <agc.h>	
using textureType = sce::Agc::Core::Texture;
//TODO: using shaderType = sce::Agc::Core::Shader;
#elif defined(PLATFORM_PC) || defined(PLATFORM_SWITCH)
using textureType = unsigned int;
using shaderType = unsigned int;
#endif

namespace xs::render::internal
{
	struct image
	{
		textureType	texture = {};
		int			width = -1;
		int			height = -1;
		int			channels = -1;
		std::size_t	string_id = 0;
		std::string file;
	};

	struct sprite
	{
		int image_id = -1;
		glm::vec2 from = {};
		glm::vec2 to = {};
	};

	struct sprite_queue_entry
	{
		int shader_id = -1; // Optional, will use shared sprite shader if not used

		int sprite_id = -1;
		float			x = 0.0;
		float			y = 0.0;
		float			z = 0.0;
		float			sx = 1.0;
		float			sy = 1.0;
		float			rotation = 0.0;
		color			mul_color = {};
		color			add_color = {};
		color			extra_color = {};
		unsigned int	flags = 0;
	};

	struct font_atlas
	{
		int								image_id = -1;
		std::size_t						string_id = 0;
		std::vector<stbtt_packedchar>	packed_chars = {};
		stbtt_fontinfo					info = {};
		unsigned char* buffer = nullptr;
		float							scale = 0;
	};

	struct shader
	{
		shaderType	program = {};
		std::size_t	string_id = 0;
		std::string file;
	};

	struct model
	{
		std::size_t	file_id = 0;
		std::string file_str;

		unsigned prim_count = 0;
		unsigned first_index = 0;
		unsigned base_vertex = 0;
	};

	extern std::vector<sprite_queue_entry>	sprite_queue;
	extern std::vector<sprite>				sprites;
	extern std::vector<font_atlas>			fonts;
	extern std::vector<image>				images;
	extern std::vector<shader>				shaders;
	extern std::vector<model>				models;
	extern glm::vec2						offset;

	inline glm::vec4 to_vec4(color c) { return glm::vec4(c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, c.a / 255.0f); }
	inline void rotate_vector3d(glm::vec3& vec, float radians);
	void create_texture_with_data(xs::render::internal::image& img, uchar* data);

	void create_shader_with_data(xs::render::internal::shader& sdr, const char* data);
	void create_model_with_data(xs::render::internal::model& mdl, const model_data& data);
}

inline void xs::render::internal::rotate_vector3d(glm::vec3& vec, float radians)
{
	const float x = cos(radians) * vec.x - sin(radians) * vec.y;
	const float y = sin(radians) * vec.x + cos(radians) * vec.y;
	vec.x = x;
	vec.y = y;
}

