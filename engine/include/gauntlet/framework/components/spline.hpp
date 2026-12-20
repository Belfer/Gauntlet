#pragma once

#include <gauntlet/engine/core/ecs.hpp>
#include <gauntlet/engine/core/math.hpp>

class Spline : public Component<Spline>
{
public:
	Spline();

private:
	template <typename T>
	friend class Serial;

	template <typename T>
	friend class Inspector;
};