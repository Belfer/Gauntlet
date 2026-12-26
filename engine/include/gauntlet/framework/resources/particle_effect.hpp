#pragma once

#include "gauntlet/framework/resources/material.hpp"
#include "gauntlet/framework/resources/mesh.hpp"

#include <gauntlet/engine/core/math.hpp>
#include <gauntlet/engine/core/resource.hpp>
#include <gauntlet/engine/core/type.hpp>
#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/containers/string.hpp>

namespace cereal { class JSONOutputArchive; }

// A particle effect (.particles): one or more emitters, each spawning particles from a shape and
// changing them over their lifetime. A ParticleSystem component plays one where its object is;
// Particles::Play fires one where a script says. Effects can also be built in to a .scene or
// .gameobject, like materials (RESOURCE_SYSTEM.md, section 5).
//
// How particles look is up to their material, as for meshes: its shader decides whether they're
// lit, how they blend (#pragma blend) and what texture they use. Billboards reach the shader as a
// quad of mesh vertices: the particle's colour in the vertex colour, its flipbook frame in the
// UVs, and a normal facing the camera. Mesh particles are the material on the emitter's mesh,
// tinted towards their colour through the model highlight. Without a material they're the
// built-in soft round dots.

// Where an emitter spawns particles, in its object's space, and which way they head.
ENUM(ParticleShape, POINT, SPHERE, HEMISPHERE, CONE, BOX, CIRCLE);
// What each particle is drawn as.
//   BILLBOARD   a quad facing the camera
//   STRETCHED   a quad along its velocity (sparks, rain)
//   HORIZONTAL  a quad lying flat (ground rings, ripples)
//   VERTICAL    a quad standing up, turned to the camera about the up axis
//   MESH        the emitter's mesh, with its material
ENUM(ParticleRenderMode, BILLBOARD, STRETCHED, HORIZONTAL, VERTICAL, MESH);
// WORLD: particles stay where they were born when the object moves (trails, smoke). LOCAL: they
// move with it (an aura, a torch flame).
ENUM(ParticleSpace, WORLD, LOCAL);

// A value over a particle's life (0 to 1): keys (time, value) joined by straight lines. No keys
// is 1 all the way.
struct ParticleCurve
{
	List<Vec2> keys;

	f32 Evaluate(f32 t) const;
	bool IsConstant() const { return keys.size() <= 1; }
	static ParticleCurve Constant(f32 value) { ParticleCurve c; c.keys = { Vec2(0, value) }; return c; }
	static ParticleCurve Line(f32 from, f32 to) { ParticleCurve c; c.keys = { Vec2(0, from), Vec2(1, to) }; return c; }
};

// A colour over a particle's life: colour keys (rgba) at times from 0 to 1. No keys is white.
struct ParticleGradient
{
	List<f32> times;
	List<Vec4> colors;

	Vec4 Evaluate(f32 t) const;
	static ParticleGradient Solid(const Vec4& color) { ParticleGradient g; g.times = { 0.0f }; g.colors = { color }; return g; }
};

// A value picked at random between min and max for each particle (equal for a constant).
struct ParticleRange
{
	f32 min = 1.0f;
	f32 max = 1.0f;

	ParticleRange() = default;
	ParticleRange(f32 value) : min(value), max(value) {}
	ParticleRange(f32 lo, f32 hi) : min(lo), max(hi) {}
};

// count particles at once, time seconds into each cycle of the emitter; repeated cycles more times
// every interval seconds (cycles 1: once).
struct ParticleBurst
{
	f32 time = 0.0f;
	i32 count = 10;
	i32 cycles = 1;
	f32 interval = 0.1f;
};

struct ParticleEmitter
{
	String name = "Emitter";
	bool enabled = true;

	// Timing. A cycle lasts duration seconds; a looping emitter starts the next one at once.
	// Prewarm: a looping emitter starts as if it had already run a whole cycle (fires already lit).
	f32 duration = 2.0f;
	bool loop = true;
	bool prewarm = false;
	f32 startDelay = 0.0f;
	u32 maxParticles = 500;
	ParticleSpace space = ParticleSpace::WORLD;

	// Emission: per second, per metre the object moves (trails), and bursts.
	f32 rate = 20.0f;
	f32 ratePerMeter = 0.0f;
	List<ParticleBurst> bursts;

	// Shape. Particles start inside it (or on its surface) and head away from its centre; a cone
	// sends them along local +Y, spreading by angle degrees. randomDirection blends towards a
	// random direction (0 to 1).
	ParticleShape shape = ParticleShape::CONE;
	f32 radius = 0.1f;
	f32 angle = 25.0f;
	Vec3 boxSize = Vec3(1, 1, 1);
	bool fromSurface = false;
	f32 randomDirection = 0.0f;
	Vec3 shapeOffset = Vec3(0, 0, 0);
	Vec3 shapeRotation = Vec3(0, 0, 0); // degrees

	// What each particle starts with (random between min and max). Rotation is in degrees, about
	// the view axis for quads; mesh particles start at a random 3D rotation when randomRotation3D.
	ParticleRange lifetime = ParticleRange(1.0f, 1.5f);
	ParticleRange speed = ParticleRange(1.0f, 2.0f);
	ParticleRange size = ParticleRange(0.1f, 0.2f);
	ParticleRange rotation = ParticleRange(0.0f, 0.0f);
	ParticleRange angularVelocity = ParticleRange(0.0f, 0.0f); // degrees per second
	Vec4 startColor = Vec4(1, 1, 1, 1);
	Vec4 startColorAlt = Vec4(1, 1, 1, 1); // a random mix of the two
	bool randomRotation3D = false;
	f32 inheritVelocity = 0.0f; // how much of the object's own velocity particles take with them

	// Over their life. The colour gradient multiplies the start colour; the curves multiply size
	// and speed. Gravity is in m/s^2 along world Y (negative falls), the force in m/s^2 in the
	// emitter's space; drag slows them (per second). Noise pushes them about smoothly.
	ParticleGradient colorOverLife = ParticleGradient::Solid(Vec4(1, 1, 1, 1));
	ParticleCurve sizeOverLife = ParticleCurve::Constant(1.0f);
	ParticleCurve speedOverLife = ParticleCurve::Constant(1.0f);
	f32 gravity = 0.0f;
	Vec3 force = Vec3(0, 0, 0);
	f32 drag = 0.0f;
	f32 noiseStrength = 0.0f;
	f32 noiseFrequency = 1.0f;

	// Drawing.
	ParticleRenderMode renderMode = ParticleRenderMode::BILLBOARD;
	Resource<Material> material;
	Resource<Mesh> mesh;           // MESH
	f32 stretch = 0.1f;            // STRETCHED: extra length per m/s of speed
	// Flipbook: the material's texture as columns x rows frames, played over each particle's
	// life (fps 0), or at fps frames per second; from a random frame with randomFrame.
	i32 flipbookColumns = 1;
	i32 flipbookRows = 1;
	f32 flipbookFps = 0.0f;
	bool flipbookRandomFrame = false;
	// Mesh particles: cast shadows (opaque materials only), and how strongly the colour tints them.
	bool castShadows = true;
	f32 meshTint = 0.0f;
	// No material: the built-in dots, glowing (additive) or not.
	bool additive = true;

	u32 seed = 0; // 0: different every time it plays
};

class ParticleEffect
{
public:
	List<ParticleEmitter> emitters;

	// The longest one cycle of it lasts with its particles' lives (looping emitters: one cycle).
	f32 GetDuration() const;
	bool IsLooping() const;
};

void SaveParticleEffectInline(cereal::JSONOutputArchive& ar, const void* data);
bool LoadParticleEffectInline(const String& dataJson, void* data);
