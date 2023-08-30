#pragma once

#include "Engine/Math.hpp"
#include <cereal/cereal.hpp>

namespace cereal
{
	template<class Archive>
	void serialize(Archive& archive, Engine::Vec2& data)
	{
		archive(make_nvp("x", data.x), make_nvp("y", data.y));
	}

	template<class Archive>
	void serialize(Archive& archive, Engine::Vec3& data)
	{
		archive(make_nvp("x", data.x), make_nvp("y", data.y), make_nvp("z", data.z));
	}

	template<class Archive>
	void serialize(Archive& archive, Engine::Vec4& data)
	{
		archive(make_nvp("x", data.x), make_nvp("y", data.y), make_nvp("z", data.z), make_nvp("w", data.w));
	}

	template<class Archive>
	void serialize(Archive& archive, Engine::Vec4i& data)
	{
		archive(make_nvp("x", data.x), make_nvp("y", data.y), make_nvp("z", data.z), make_nvp("w", data.w));
	}

	template<class Archive>
	void serialize(Archive& archive, Engine::Color& data)
	{
		archive(make_nvp("r", data.r), make_nvp("g", data.g), make_nvp("b", data.b), make_nvp("a", data.a));
	}

	template<class Archive>
	void serialize(Archive& archive, Engine::Quat& data)
	{
		archive(make_nvp("x", data.x), make_nvp("y", data.y), make_nvp("z", data.z), make_nvp("w", data.w));
	}

	template<class Archive>
	void serialize(Archive& archive, Engine::Mat4& data)
	{
		archive(make_nvp("x", data.basis[0]), make_nvp("y", data.basis[0]), make_nvp("z", data.basis[0]), make_nvp("w", data.basis[0]));
	}
}