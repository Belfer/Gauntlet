#pragma once

#include <gauntlet/engine/core/ecs.hpp>
#include <gauntlet/engine/core/math.hpp>

class AudioListener : public Component<AudioListener>
{
public:
	AudioListener();

private:
	template <typename T>
	friend class Serial;

	template <typename T>
	friend class Inspector;
};