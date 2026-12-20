#pragma once

#include <gauntlet/engine/core/math.hpp>

// CPU particles drawn as soft camera-facing quads. Scripts fire bursts with Emit
// (sparks, dust, embers, spell trails); the renderer simulates and draws them after
// the opaque scene. Additive particles glow; the others are alpha blended, which
// lets them be dark (smoke, shadow wisps).
class Particles
{
public:
	static constexpr u32 MAX_PARTICLES = 4096;

	// Spawns count particles at position. Each gets velocity plus a random offset of
	// up to spread in every direction. Colour and alpha fade from color to colorEnd;
	// size shrinks to half over the lifetime. gravity is in m/s^2 (negative pulls down).
	static void Emit(const Vec3& position, const Vec3& velocity, f32 spread, i32 count,
		const Vec4& color, const Vec4& colorEnd, f32 size, f32 life, f32 gravity, bool additive);

	static void Clear();

private:
	friend class Renderer;
	friend class RenderContext;

	static void Initialize();
	static void Shutdown();

	static void Update(f32 deltaTime);
	static void Render(const Mat4& viewMtx, const Mat4& viewProjMtx);
};
