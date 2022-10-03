#pragma once

#include "Engine/Utils.hpp"

#include <string>
#include <vector>

namespace Gaun
{
	using Resource = std::size_t;
	constexpr Resource INVALID_RESOURCE = -1;

	struct TextData
	{
		std::string text;
	};

	struct AudioData
	{
		uint frequency = 0;
		std::vector<ushort> waveform;
	};

	struct ImageData
	{
		uint width = 0;
		uint height = 0;
		uint channels = 0;
		std::vector<char> pixels;
	};

	struct MeshData
	{
		std::vector<float> vertices;
		std::vector<ushort> indices;
	};
}