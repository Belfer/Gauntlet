#pragma once

#include "gauntlet/framework/components/spline.hpp"

#include <gauntlet/engine/core/serial.serial.hpp>
#include <gauntlet/engine/core/math.serial.hpp>

template <>
struct Serial<Spline>
{
	template <class Archive>
	static void Save(Archive& ar, Spline const& data)
	{
	}

	template <class Archive>
	static void Load(Archive& ar, Spline& data)
	{
	}
};

REGISTER_POLYMORPHIC_SERIAL(ComponentBase, Spline)