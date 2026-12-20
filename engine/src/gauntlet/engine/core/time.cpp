#include "gauntlet/engine/core/time.hpp"

#include <algorithm>

static Timer s_timer;
static float s_time = 0;
static float s_deltaTime = 0;
static float s_unscaledDeltaTime = 0;
static float s_scale = 1.0f;

void Time::Initialize()
{
	s_timer.Start();
}

void Time::Update()
{
	// Clamp long frames (loading, window drags) so physics and scripts don't jump.
	s_unscaledDeltaTime = std::min(s_timer.Elapsed(), 0.1f);
	s_deltaTime = s_unscaledDeltaTime * s_scale;
	s_timer.Start();

	s_time += s_deltaTime;
}

float Time::GetDeltaTime()
{
	return s_deltaTime;
}

float Time::GetUnscaledDeltaTime()
{
	return s_unscaledDeltaTime;
}

float Time::GetTime()
{
	return s_time;
}

float Time::GetScale()
{
	return s_scale;
}

void Time::SetScale(float scale)
{
	s_scale = scale < 0.0f ? 0.0f : scale;
}