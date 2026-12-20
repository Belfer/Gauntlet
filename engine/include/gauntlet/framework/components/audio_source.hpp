#pragma once

#include <gauntlet/engine/core/ecs.hpp>
#include <gauntlet/engine/core/math.hpp>

class AudioSource : public Component<AudioSource>
{
public:
	AudioSource();

private:
	template <typename T>
	friend class Serial;

	template <typename T>
	friend class Inspector;
};