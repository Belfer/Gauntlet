#include "gauntlet/framework/systems/particles.hpp"
#include <gauntlet/engine/core/profiler.hpp>
#include "gauntlet/framework/systems/render_context.hpp"
#include "gauntlet/framework/systems/renderer.hpp"

#include "gauntlet/framework/components/particle_system.hpp"
#include "gauntlet/framework/components/transform.hpp"
#include "gauntlet/framework/resources/particle_effect.hpp"
#include "gauntlet/framework/gameobject.hpp"

#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/modules/graphics.hpp>

#include <algorithm>
#include <functional>
#include <cmath>
#include <memory>
#include <random>

static const char* PARTICLE_VERTEX_SRC = R"(
layout (location = 0) in vec3 Position;
layout (location = 1) in vec2 UV;
layout (location = 2) in vec4 Color;

layout (std140) uniform ParticleBuffer
{
    mat4 ViewProj;
};

out vec2 Frag_UV;
out vec4 Frag_Color;

void main()
{
    gl_Position = ViewProj * vec4(Position, 1.0);
    Frag_UV = UV;
    Frag_Color = Color;
}
)";

static const char* PARTICLE_PIXEL_SRC = R"(
in vec2 Frag_UV;
in vec4 Frag_Color;

layout (location = 0) out vec4 Out_Color;

void main()
{
    // Soft round falloff, no texture needed.
    float d = length(Frag_UV * 2.0 - 1.0);
    float a = smoothstep(1.0, 0.0, d);
    Out_Color = vec4(DisplayToHdr(Frag_Color.rgb), Frag_Color.a * a * a);
}
)";

static constexpr f32 PI = 3.14159265358979f;
static constexpr f32 DEG = PI / 180.0f;

// ---------------------------------------------------------------------------------------------
// Small vector helpers (Vec3's own are non-const)

static inline f32 Dot3(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline f32 Len3(const Vec3& a) { return std::sqrt(Dot3(a, a)); }
static inline Vec3 Norm3(const Vec3& a, const Vec3& fallback = Vec3(0, 1, 0))
{
	const f32 l = Len3(a);
	return l > 1e-6f ? a * (1.0f / l) : fallback;
}
static inline Vec3 Cross3(const Vec3& a, const Vec3& b) { return Vec3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static inline Vec3 MulPoint(const Mat4& m, const Vec3& p)
{
	const f32* d = m.data;
	return Vec3(d[0] * p.x + d[4] * p.y + d[8] * p.z + d[12], d[1] * p.x + d[5] * p.y + d[9] * p.z + d[13], d[2] * p.x + d[6] * p.y + d[10] * p.z + d[14]);
}
static inline Vec3 MulDir(const Mat4& m, const Vec3& v)
{
	const f32* d = m.data;
	return Vec3(d[0] * v.x + d[4] * v.y + d[8] * v.z, d[1] * v.x + d[5] * v.y + d[9] * v.z, d[2] * v.x + d[6] * v.y + d[10] * v.z);
}
static inline Vec4 Mul4(const Vec4& a, const Vec4& b) { return Vec4(a.x * b.x, a.y * b.y, a.z * b.z, a.w * b.w); }
static inline Vec4 Lerp4(const Vec4& a, const Vec4& b, f32 t) { return Vec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t); }

// A fast random number generator per emitter, so effects with a seed repeat exactly.
struct ParticleRng
{
	u32 state = 0x9E3779B9u;

	void Seed(u32 seed) { state = seed != 0 ? seed : 0x9E3779B9u; }
	u32 Next()
	{
		u32 x = state;
		x ^= x << 13;
		x ^= x >> 17;
		x ^= x << 5;
		return state = x;
	}
	f32 Unit() { return (Next() >> 8) * (1.0f / 16777216.0f); } // [0, 1)
	f32 Range(f32 lo, f32 hi) { return lo + (hi - lo) * Unit(); }
	f32 Range(const ParticleRange& r) { return Range(r.min, r.max); }
	Vec3 OnSphere()
	{
		const f32 z = Range(-1.0f, 1.0f);
		const f32 a = Range(0.0f, 2.0f * PI);
		const f32 r = std::sqrt(Math::Max(0.0f, 1.0f - z * z));
		return Vec3(r * std::cos(a), z, r * std::sin(a));
	}
};

static u32 NewSeed()
{
	static std::mt19937 s_seeds{ std::random_device{}() };
	return s_seeds() | 1u;
}

// ---------------------------------------------------------------------------------------------
// ParticleSimulation

struct Particle
{
	Vec3 position;       // world, or the object's space for LOCAL emitters
	Vec3 velocity;
	Vec4 color = Vec4(1, 1, 1, 1);
	Quat orientation = Quat(0, 0, 0, 1); // mesh particles
	Vec3 spinAxis = Vec3(0, 1, 0);
	f32 age = 0.0f;
	f32 life = 1.0f;
	f32 size = 0.1f;
	f32 rotation = 0.0f;        // degrees
	f32 angularVelocity = 0.0f; // degrees per second
	f32 frame = 0.0f;           // flipbook start
	f32 noise = 0.0f;           // noise phase
};

struct ParticleSimulation::Emitter
{
	List<Particle> particles;
	ParticleRng rng;
	f32 time = 0.0f;        // since it started, with the delay
	f32 emitDebt = 0.0f;    // particles owed to the rate
	f32 distanceDebt = 0.0f;
	i32 cycle = -1;
	List<i32> burstsFired;  // this cycle
	bool emitting = false;
};

ParticleSimulation::ParticleSimulation()
{
}

ParticleSimulation::~ParticleSimulation()
{
	for (Emitter* e : m_emitters)
		delete e;
}

void ParticleSimulation::SetEffect(const Resource<ParticleEffect>& effect)
{
	if (m_effect == effect)
		return;
	m_effect = effect;
	Clear();
	for (Emitter* e : m_emitters)
		delete e;
	m_emitters.clear();
	m_playing = false;
}

// One state per emitter of the effect, which may have been edited since.
void ParticleSimulation::Sync()
{
	const SizeType count = m_effect ? m_effect.GetData().emitters.size() : 0;
	while (m_emitters.size() > count)
	{
		delete m_emitters.back();
		m_emitters.pop_back();
	}
	while (m_emitters.size() < count)
	{
		Emitter* e = new Emitter();
		const ParticleEmitter& def = m_effect.GetData().emitters[m_emitters.size()];
		e->rng.Seed(def.seed != 0 ? def.seed : NewSeed());
		e->emitting = m_playing;
		m_emitters.push_back(e);
	}
}

void ParticleSimulation::Play()
{
	Sync();
	m_playing = true;
	m_paused = false;
	m_time = 0.0f;
	m_hasPosition = false;
	const ParticleEffect* effect = m_effect ? &m_effect.GetData() : nullptr;
	for (SizeType i = 0; i < m_emitters.size(); ++i)
	{
		Emitter& e = *m_emitters[i];
		const ParticleEmitter& def = effect->emitters[i];
		e.time = 0.0f;
		e.emitDebt = 0.0f;
		e.distanceDebt = 0.0f;
		e.cycle = -1;
		e.burstsFired.clear();
		e.emitting = true;
		if (def.seed != 0)
		{
			e.rng.Seed(def.seed);
			e.particles.clear();
		}
	}
	m_prewarm = effect && std::any_of(effect->emitters.begin(), effect->emitters.end(),
		[](const ParticleEmitter& def) { return def.enabled && def.loop && def.prewarm; });
}

void ParticleSimulation::Stop(bool clear)
{
	m_playing = false;
	for (Emitter* e : m_emitters)
		e->emitting = false;
	if (clear)
		Clear();
}

void ParticleSimulation::Clear()
{
	for (Emitter* e : m_emitters)
		e->particles.clear();
}

bool ParticleSimulation::IsAlive() const
{
	for (const Emitter* e : m_emitters)
		if (e->emitting || !e->particles.empty())
			return true;
	return false;
}

u32 ParticleSimulation::GetParticleCount() const
{
	u32 count = 0;
	for (const Emitter* e : m_emitters)
		count += (u32)e->particles.size();
	return count;
}

bool ParticleSimulation::GetBounds(Vec3& center, f32& radius) const
{
	Vec3 lo(1e30f, 1e30f, 1e30f), hi(-1e30f, -1e30f, -1e30f);
	f32 largest = 0.0f;
	bool any = false;
	const ParticleEffect* effect = m_effect ? &m_effect.GetData() : nullptr;
	for (SizeType i = 0; effect && i < m_emitters.size() && i < effect->emitters.size(); ++i)
	{
		const bool local = effect->emitters[i].space == ParticleSpace::LOCAL;
		for (const Particle& p : m_emitters[i]->particles)
		{
			const Vec3 w = local ? MulPoint(m_world, p.position) : p.position;
			lo = Vec3(Math::Min(lo.x, w.x), Math::Min(lo.y, w.y), Math::Min(lo.z, w.z));
			hi = Vec3(Math::Max(hi.x, w.x), Math::Max(hi.y, w.y), Math::Max(hi.z, w.z));
			largest = Math::Max(largest, p.size);
			any = true;
		}
	}
	if (!any)
		return false;
	center = (lo + hi) * 0.5f;
	radius = Len3(hi - lo) * 0.5f + largest;
	return true;
}

// Where a new particle starts and which way it heads, in the shape's space.
static void SampleShape(const ParticleEmitter& def, ParticleRng& rng, Vec3& position, Vec3& direction)
{
	const f32 r = Math::Max(0.0f, def.radius);
	switch ((ParticleShape::Value)def.shape)
	{
	case ParticleShape::POINT:
		position = Vec3(0, 0, 0);
		direction = rng.OnSphere();
		break;
	case ParticleShape::SPHERE:
	case ParticleShape::HEMISPHERE:
	{
		direction = rng.OnSphere();
		if (def.shape == ParticleShape::HEMISPHERE)
			direction.y = std::fabs(direction.y);
		const f32 d = def.fromSurface ? r : r * std::cbrt(rng.Unit());
		position = direction * d;
		break;
	}
	case ParticleShape::CONE:
	{
		// Out of a disc of the radius, within angle degrees of +Y; further out leans further out.
		const f32 a = rng.Range(0.0f, 2.0f * PI);
		const f32 k = def.fromSurface ? 1.0f : std::sqrt(rng.Unit());
		position = Vec3(std::cos(a) * r * k, 0.0f, std::sin(a) * r * k);
		const f32 spread = Math::Clamp(def.angle, 0.0f, 89.0f) * DEG;
		const f32 lean = r > 0.0f ? spread * k : spread * std::sqrt(rng.Unit());
		const f32 b = r > 0.0f ? a : rng.Range(0.0f, 2.0f * PI);
		direction = Vec3(std::cos(b) * std::sin(lean), std::cos(lean), std::sin(b) * std::sin(lean));
		break;
	}
	case ParticleShape::BOX:
	{
		const Vec3 h = def.boxSize * 0.5f;
		position = Vec3(rng.Range(-h.x, h.x), rng.Range(-h.y, h.y), rng.Range(-h.z, h.z));
		if (def.fromSurface)
		{
			const i32 face = (i32)(rng.Unit() * 6.0f) % 6;
			const f32 sign = (face & 1) ? -1.0f : 1.0f;
			position[face / 2] = h[face / 2] * sign;
		}
		direction = Vec3(0, 1, 0);
		break;
	}
	case ParticleShape::CIRCLE:
	{
		const f32 a = rng.Range(0.0f, 2.0f * PI);
		const f32 k = def.fromSurface ? 1.0f : std::sqrt(rng.Unit());
		position = Vec3(std::cos(a) * r * k, 0.0f, std::sin(a) * r * k);
		direction = Vec3(std::cos(a), 0.0f, std::sin(a));
		break;
	}
	}
}

static Vec3 RandomBlend(ParticleRng& rng, const Vec3& direction, f32 amount)
{
	if (amount <= 0.0f)
		return direction;
	const Vec3 random = rng.OnSphere();
	return Norm3(direction * (1.0f - amount) + random * amount, random);
}

static void Spawn(const ParticleEmitter& def, ParticleSimulation::Emitter* state, const Mat4& world, const Vec3& objectVelocity, i32 count, f32 dt)
{
	auto& particles = state->particles;
	ParticleRng& rng = state->rng;
	const bool local = def.space == ParticleSpace::LOCAL;
	const Quat shapeRot = Quat::Euler(def.shapeRotation.x, def.shapeRotation.y, def.shapeRotation.z);
	const i32 frames = Math::Max(1, def.flipbookColumns) * Math::Max(1, def.flipbookRows);
	for (i32 i = 0; i < count && particles.size() < Math::Max<u32>(def.maxParticles, 1u); ++i)
	{
		Vec3 position, direction;
		SampleShape(def, rng, position, direction);
		direction = RandomBlend(rng, direction, Math::Clamp(def.randomDirection, 0.0f, 1.0f));
		position = shapeRot * position + def.shapeOffset;
		direction = shapeRot * direction;
		if (!local)
		{
			position = MulPoint(world, position);
			direction = Norm3(MulDir(world, direction), direction);
		}

		Particle p;
		p.position = position;
		p.velocity = direction * rng.Range(def.speed);
		if (!local && def.inheritVelocity != 0.0f)
			p.velocity += objectVelocity * def.inheritVelocity;
		p.life = Math::Max(0.01f, rng.Range(def.lifetime));
		p.size = Math::Max(0.0f, rng.Range(def.size));
		p.rotation = rng.Range(def.rotation);
		p.angularVelocity = rng.Range(def.angularVelocity);
		p.color = Lerp4(def.startColor, def.startColorAlt, rng.Unit());
		p.frame = def.flipbookRandomFrame ? std::floor(rng.Unit() * frames) : 0.0f;
		p.noise = rng.Range(0.0f, 100.0f);
		if (def.renderMode == ParticleRenderMode::MESH)
		{
			p.spinAxis = rng.OnSphere();
			p.orientation = def.randomRotation3D ? Quat::AngleAxis(rng.Range(0.0f, 360.0f), rng.OnSphere()) : Quat(0, 0, 0, 1);
		}
		// Born somewhere within the frame, so a steady rate doesn't come out in clumps.
		p.age = dt > 0.0f ? rng.Range(0.0f, dt) : 0.0f;
		p.position += p.velocity * p.age;
		particles.push_back(p);
	}
}

static void UpdateParticles(const ParticleEmitter& def, List<Particle>& particles, f32 dt, f32 time)
{
	const f32 drag = Math::Max(0.0f, 1.0f - def.drag * dt);
	const Vec3 accel = def.force + Vec3(0, def.gravity, 0);
	const bool noise = def.noiseStrength != 0.0f;
	const f32 freq = def.noiseFrequency;
	for (SizeType i = 0; i < particles.size();)
	{
		Particle& p = particles[i];
		p.age += dt;
		if (p.age >= p.life)
		{
			p = particles.back();
			particles.pop_back();
			continue;
		}
		p.velocity += accel * dt;
		p.velocity = p.velocity * drag;
		if (noise)
		{
			// Smooth, cheap turbulence: crossed sine waves through space and time.
			const Vec3& q = p.position;
			const f32 s = p.noise;
			const Vec3 n(std::sin(q.y * freq + time * 1.3f + s) + std::sin(q.z * freq * 1.7f - time * 0.9f),
			             std::sin(q.z * freq + time * 1.1f + s * 2.0f) + std::sin(q.x * freq * 1.3f + time * 0.7f),
			             std::sin(q.x * freq + time * 1.7f + s * 3.0f) + std::sin(q.y * freq * 1.5f - time * 1.2f));
			p.velocity += n * (def.noiseStrength * 0.5f * dt);
		}
		const f32 t = p.age / p.life;
		p.position += p.velocity * (def.speedOverLife.Evaluate(t) * dt);
		p.rotation += p.angularVelocity * dt;
		if (def.renderMode == ParticleRenderMode::MESH && p.angularVelocity != 0.0f)
			p.orientation = Quat::AngleAxis(p.angularVelocity * dt, p.spinAxis) * p.orientation;
		++i;
	}
}

void ParticleSimulation::Emit(i32 count, i32 emitter)
{
	Sync();
	if (!m_effect)
		return;
	const ParticleEffect& effect = m_effect.GetData();
	for (SizeType i = 0; i < m_emitters.size(); ++i)
		if (emitter < 0 || (SizeType)emitter == i)
			Spawn(effect.emitters[i], m_emitters[i], m_world, m_velocity, count, 0.0f);
}

void ParticleSimulation::Simulate(f32 dt, const Mat4& worldMtx)
{
	m_world = worldMtx;
	const Vec3 position(worldMtx.data[12], worldMtx.data[13], worldMtx.data[14]);
	if (!m_hasPosition)
	{
		m_lastPosition = position;
		m_hasPosition = true;
	}
	Sync();
	if (!m_effect)
		return;

	if (m_prewarm)
	{
		// Run a whole cycle first, so a looping effect starts as if it had always been going.
		m_prewarm = false;
		f32 longest = 0.0f;
		for (const auto& def : m_effect.GetData().emitters)
			if (def.enabled && def.loop && def.prewarm)
				longest = Math::Max(longest, def.duration + def.lifetime.max);
		const f32 step = 1.0f / 30.0f;
		for (f32 t = 0.0f; t < longest; t += step)
			Step(step);
	}

	if (m_paused || dt <= 0.0f)
	{
		m_lastPosition = position;
		return;
	}
	m_velocity = (position - m_lastPosition) * (1.0f / dt);
	Step(dt);
	m_lastPosition = position;
}

void ParticleSimulation::Step(f32 dt)
{
	const ParticleEffect& effect = m_effect.GetData();
	m_time += dt;
	const Vec3 position(m_world.data[12], m_world.data[13], m_world.data[14]);
	const f32 moved = Len3(position - m_lastPosition);

	for (SizeType i = 0; i < m_emitters.size(); ++i)
	{
		Emitter* e = m_emitters[i];
		const ParticleEmitter& def = effect.emitters[i];
		UpdateParticles(def, e->particles, dt, m_time);

		if (!e->emitting || !def.enabled)
			continue;

		e->time += dt;
		const f32 t = e->time - def.startDelay;
		if (t < 0.0f)
			continue;
		const f32 duration = Math::Max(0.01f, def.duration);
		if (!def.loop && t >= duration)
		{
			e->emitting = false;
			continue;
		}

		// Rate over time and over distance.
		e->emitDebt += def.rate * Math::Min(dt, t + dt);
		e->distanceDebt += def.ratePerMeter * moved;
		const i32 owed = (i32)e->emitDebt + (i32)e->distanceDebt;
		e->emitDebt -= std::floor(e->emitDebt);
		e->distanceDebt -= std::floor(e->distanceDebt);
		if (owed > 0)
			Spawn(def, e, m_world, m_velocity, owed, dt);

		// Bursts, each cycle.
		const i32 cycle = (i32)std::floor(t / duration);
		if (cycle != e->cycle)
		{
			e->cycle = cycle;
			e->burstsFired.assign(def.bursts.size(), 0);
		}
		e->burstsFired.resize(def.bursts.size(), 0);
		const f32 inCycle = t - cycle * duration;
		for (SizeType b = 0; b < def.bursts.size(); ++b)
		{
			const ParticleBurst& burst = def.bursts[b];
			i32& fired = e->burstsFired[b];
			while (fired < Math::Max(1, burst.cycles) && inCycle >= burst.time + fired * Math::Max(0.0f, burst.interval))
			{
				Spawn(def, e, m_world, m_velocity, burst.count, 0.0f);
				fired++;
			}
		}
	}

	bool emitting = false;
	for (const Emitter* e : m_emitters)
		emitting |= e->emitting;
	if (!emitting)
		m_playing = false;
}

// ---------------------------------------------------------------------------------------------
// The particles system

namespace
{
	struct Dot
	{
		Vec3 position;
		Vec3 velocity;
		Vec4 color;
		Vec4 colorEnd;
		f32 size = 0.1f;
		f32 age = 0.0f;
		f32 life = 1.0f;
		f32 gravity = 0.0f;
		bool additive = true;
	};

	struct DotVertex
	{
		Vec3 position;
		f32 u, v;
		Vec4 color;
	};

	struct OneShot
	{
		std::unique_ptr<ParticleSimulation> simulation;
		Mat4 world;
	};

	struct State
	{
		List<Dot> dots;
		List<DotVertex> dotVertices[2]; // 0: alpha blended, 1: additive

		GraphicsHandle shaders[2] = { INVALID_GRAPHICS_HANDLE, INVALID_GRAPHICS_HANDLE };
		GraphicsHandle pipelines[2] = { INVALID_GRAPHICS_HANDLE, INVALID_GRAPHICS_HANDLE };
		GraphicsHandle uniforms = INVALID_GRAPHICS_HANDLE;
		GraphicsHandle dotBuffers[2] = { INVALID_GRAPHICS_HANDLE, INVALID_GRAPHICS_HANDLE };
		GraphicsHandle resources = INVALID_GRAPHICS_HANDLE;

		// Material particles: a vertex buffer per emitter drawn in a view (reused each view), and
		// one index buffer of quads they all share.
		List<GraphicsHandle> vertexBuffers;
		GraphicsHandle quadIndices = INVALID_GRAPHICS_HANDLE;
		u32 quadCapacity = 0;
		List<Mesh::Vertex> vertices;
		List<u32> order;
		List<f32> depth;

		List<OneShot> oneShots;
		const ParticleSimulation* preview = nullptr;

		std::mt19937 rng{ 1337 };
	};

	State* g_state = nullptr;

	f32 RandomRange(f32 lo, f32 hi)
	{
		std::uniform_real_distribution<f32> dist(lo, hi);
		return dist(g_state->rng);
	}

	GraphicsHandle CreateDotPipeline(GraphicsHandle vs, GraphicsHandle ps, PipelineBlend blend)
	{
		LayoutElement layout[] =
		{
			LayoutElement { 0, 0, 3, GraphicsValueType::FLOAT32, false, 0, 0 },
			LayoutElement { 1, 0, 2, GraphicsValueType::FLOAT32, false, 0, 0 },
			LayoutElement { 2, 0, 4, GraphicsValueType::FLOAT32, false, 0, 0 },
		};

		PipelineInfo info;
		info.numRenderTargets = 1;
		info.renderTargetFormats[0] = Graphics::GetColorBufferFormat();
		info.depthStencilFormat = Graphics::GetDepthBufferFormat();
		info.topology = PipelineTopology::TRIANGLES;
		info.faceCull = PipelineFaceCull::NONE;
		info.depthEnable = true;   // hidden behind walls...
		info.depthWrite = false;   // ...but never hide each other
		info.blendEnable = true;
		info.blend = blend;
		info.layoutElements = layout;
		info.numElements = 3;
		info.vertShader = vs;
		info.pixelShader = ps;
		return Graphics::CreatePipeline(info);
	}

	void PushDot(const Vec3& center, const Vec3& right, const Vec3& up, const Vec4& color, bool additive)
	{
		const DotVertex a{ center - right - up, 0, 0, color };
		const DotVertex b{ center + right - up, 1, 0, color };
		const DotVertex c{ center + right + up, 1, 1, color };
		const DotVertex d{ center - right + up, 0, 1, color };
		auto& out = g_state->dotVertices[additive ? 1 : 0];
		out.push_back(a); out.push_back(b); out.push_back(c);
		out.push_back(a); out.push_back(c); out.push_back(d);
	}

	void ForEachSimulation(const std::function<void(const ParticleSimulation&)>& fn)
	{
		EntityManager::ForEach<ParticleSystem>([&](const Entity&, ParticleSystem& ps)
			{
				if (const ParticleSimulation* sim = ps.FindSimulation())
					fn(*sim);
			});
		for (const OneShot& shot : g_state->oneShots)
			fn(*shot.simulation);
	}

	i8 Snorm8(f32 v) { return (i8)Math::Clamp((i32)std::lround(v * 127.0f), -127, 127); }
	u8 Unorm8(f32 v) { return (u8)Math::Clamp((i32)std::lround(v * 255.0f), 0, 255); }

	void EnsureQuadIndices(u32 quads)
	{
		if (quads <= g_state->quadCapacity)
			return;
		u32 capacity = Math::Max(256u, g_state->quadCapacity);
		while (capacity < quads)
			capacity *= 2;
		List<u32> indices(capacity * 6);
		for (u32 q = 0; q < capacity; ++q)
		{
			const u32 v = q * 4;
			u32* i = &indices[q * 6];
			i[0] = v; i[1] = v + 1; i[2] = v + 2; i[3] = v; i[4] = v + 2; i[5] = v + 3;
		}
		Graphics::UpdateBuffer(g_state->quadIndices, BufferData(indices.data(), (u32)(indices.size() * sizeof(u32))));
		g_state->quadCapacity = capacity;
	}

	// The emitter's quads facing the camera (eye, right, up), back to front when sorted.
	void BuildQuads(const ParticleEmitter& def, const List<Particle>& particles, const Mat4& world, const Vec3& eye,
		const Vec3& camRight, const Vec3& camUp, bool sort, List<Mesh::Vertex>& out)
	{
		const bool local = def.space == ParticleSpace::LOCAL;
		auto& order = g_state->order;
		auto& depth = g_state->depth;
		const SizeType n = particles.size();
		order.resize(n);
		for (u32 i = 0; i < n; ++i)
			order[i] = i;
		if (sort)
		{
			depth.resize(n);
			for (SizeType i = 0; i < n; ++i)
			{
				const Vec3 w = local ? MulPoint(world, particles[i].position) : particles[i].position;
				const Vec3 d = w - eye;
				depth[i] = Dot3(d, d);
			}
			std::sort(order.begin(), order.end(), [&depth](u32 a, u32 b) { return depth[a] > depth[b]; });
		}

		const i32 cols = Math::Max(1, def.flipbookColumns);
		const i32 rows = Math::Max(1, def.flipbookRows);
		const i32 frames = cols * rows;
		const Vec3 camForward = Norm3(Cross3(camUp, camRight)); // towards the camera

		out.resize(n * 4);
		for (SizeType k = 0; k < n; ++k)
		{
			const Particle& p = particles[order[k]];
			const f32 t = p.age / p.life;
			const Vec3 center = local ? MulPoint(world, p.position) : p.position;
			const Vec4 color = Mul4(p.color, def.colorOverLife.Evaluate(t));
			const f32 half = p.size * def.sizeOverLife.Evaluate(t) * 0.5f;
			const f32 c = std::cos(p.rotation * DEG), s = std::sin(p.rotation * DEG);

			Vec3 right, up, normal;
			switch ((ParticleRenderMode::Value)def.renderMode)
			{
			case ParticleRenderMode::STRETCHED:
			{
				const Vec3 v = local ? MulDir(world, p.velocity) : p.velocity;
				const f32 speed = Len3(v);
				const Vec3 axis = Norm3(v, camUp);
				const Vec3 toEye = Norm3(eye - center, camForward);
				const Vec3 side = Norm3(Cross3(axis, toEye), camRight);
				right = side * half;
				up = axis * (half + def.stretch * speed * 0.5f);
				normal = toEye;
				break;
			}
			case ParticleRenderMode::HORIZONTAL:
				right = Vec3(c, 0, -s) * half;
				up = Vec3(s, 0, c) * half;
				normal = Vec3(0, 1, 0);
				break;
			case ParticleRenderMode::VERTICAL:
			{
				const Vec3 toEye = Norm3(Vec3(eye.x - center.x, 0, eye.z - center.z), Vec3(camForward.x, 0, camForward.z));
				const Vec3 side = Norm3(Cross3(Vec3(0, 1, 0), toEye), camRight);
				right = side * half;
				up = Vec3(0, half, 0);
				normal = toEye;
				break;
			}
			default:
				right = (camRight * c + camUp * s) * half;
				up = (camUp * c - camRight * s) * half;
				normal = camForward;
				break;
			}

			// The flipbook frame's corner of the texture (row 0 at the top).
			i32 frame = 0;
			if (frames > 1)
			{
				const f32 f = def.flipbookFps > 0.0f ? p.frame + p.age * def.flipbookFps : p.frame + t * frames;
				frame = ((i32)std::floor(f)) % frames;
				if (frame < 0)
					frame += frames;
			}
			const f32 u0 = (f32)(frame % cols) / cols, u1 = u0 + 1.0f / cols;
			const f32 v0 = (f32)(frame / cols) / rows, v1 = v0 + 1.0f / rows;

			const Vec3 tangent = Norm3(right, camRight);
			const u8 col[4] = { Unorm8(color.x), Unorm8(color.y), Unorm8(color.z), Unorm8(color.w) };
			const Vec3 corners[4] = { center - right - up, center + right - up, center + right + up, center - right + up };
			const Vec2 uvs[4] = { Vec2(u0, v1), Vec2(u1, v1), Vec2(u1, v0), Vec2(u0, v0) };
			for (int j = 0; j < 4; ++j)
			{
				Mesh::Vertex& vtx = out[k * 4 + j];
				vtx = Mesh::Vertex{};
				vtx.position = corners[j];
				memcpy(vtx.color, col, 4);
				vtx.normal[0] = Snorm8(normal.x); vtx.normal[1] = Snorm8(normal.y); vtx.normal[2] = Snorm8(normal.z);
				vtx.tangent[0] = Snorm8(tangent.x); vtx.tangent[1] = Snorm8(tangent.y); vtx.tangent[2] = Snorm8(tangent.z);
				vtx.uv = uvs[j];
			}
		}
	}

	struct EmitterDraw
	{
		const ParticleSimulation* simulation;
		const ParticleEmitter* def;
		const List<Particle>* particles;
		const Material* material;
		Vec3 center;
		f32 radius;
		f32 distance;
	};
}

void Particles::Initialize()
{
	g_state = new State();
	g_state->dots.reserve(MAX_PARTICLES);

	ShaderInfo shaderInfo;
	shaderInfo.shaderType = ShaderType::VERTEX;
	shaderInfo.source = PARTICLE_VERTEX_SRC;
	g_state->shaders[0] = Graphics::CreateShader(shaderInfo);
	shaderInfo.shaderType = ShaderType::PIXEL;
	const String pixelSrc = String(DISPLAY_TO_HDR_GLSL) + PARTICLE_PIXEL_SRC;
	shaderInfo.source = pixelSrc.c_str();
	g_state->shaders[1] = Graphics::CreateShader(shaderInfo);

	g_state->pipelines[0] = CreateDotPipeline(g_state->shaders[0], g_state->shaders[1], PipelineBlend::ALPHA);
	g_state->pipelines[1] = CreateDotPipeline(g_state->shaders[0], g_state->shaders[1], PipelineBlend::ADDITIVE);

	BufferInfo uniformInfo;
	uniformInfo.type = BufferType::UNIFORM_BUFFER;
	g_state->uniforms = Graphics::CreateBuffer(uniformInfo);

	BufferInfo vertexInfo;
	vertexInfo.type = BufferType::VERTEX_BUFFER;
	vertexInfo.strideBytes = sizeof(DotVertex);
	g_state->dotBuffers[0] = Graphics::CreateBuffer(vertexInfo);
	g_state->dotBuffers[1] = Graphics::CreateBuffer(vertexInfo);

	BufferInfo indexInfo;
	indexInfo.type = BufferType::INDEX_BUFFER;
	indexInfo.strideBytes = sizeof(u32);
	g_state->quadIndices = Graphics::CreateBuffer(indexInfo);

	ResourceBindingElement elems[] =
	{
		ResourceBindingElement { ShaderType::VERTEX, "ParticleBuffer", 1, ResourceBindingType::UNIFORM_BUFFER, ResourceBindingAccess::STATIC },
	};
	ResourceBindingInfo bindingInfo;
	bindingInfo.resources = elems;
	bindingInfo.numResources = 1;
	g_state->resources = Graphics::CreateResourceBinding(bindingInfo);
	Graphics::BindResource(g_state->resources, "ParticleBuffer", g_state->uniforms);
}

void Particles::Shutdown()
{
	if (g_state == nullptr)
		return;

	EntityManager::ForEach<ParticleSystem>([](const Entity&, ParticleSystem& ps) { ps.m_simulation.reset(); ps.m_started = false; });

	Graphics::DestroyResourceBinding(g_state->resources);
	Graphics::DestroyBuffer(g_state->dotBuffers[0]);
	Graphics::DestroyBuffer(g_state->dotBuffers[1]);
	for (GraphicsHandle vb : g_state->vertexBuffers)
		Graphics::DestroyBuffer(vb);
	Graphics::DestroyBuffer(g_state->quadIndices);
	Graphics::DestroyBuffer(g_state->uniforms);
	Graphics::DestroyPipeline(g_state->pipelines[0]);
	Graphics::DestroyPipeline(g_state->pipelines[1]);
	Graphics::DestroyShader(g_state->shaders[0]);
	Graphics::DestroyShader(g_state->shaders[1]);

	delete g_state;
	g_state = nullptr;
}

void Particles::Emit(const Vec3& position, const Vec3& velocity, f32 spread, i32 count,
	const Vec4& color, const Vec4& colorEnd, f32 size, f32 life, f32 gravity, bool additive)
{
	if (g_state == nullptr)
		return;

	for (i32 i = 0; i < count && g_state->dots.size() < MAX_PARTICLES; ++i)
	{
		Dot p;
		p.position = position;
		p.velocity = velocity + Vec3(RandomRange(-spread, spread), RandomRange(-spread, spread), RandomRange(-spread, spread));
		p.color = color;
		p.colorEnd = colorEnd;
		p.size = size * RandomRange(0.7f, 1.3f);
		p.life = std::max(0.01f, life * RandomRange(0.75f, 1.25f));
		p.gravity = gravity;
		p.additive = additive;
		g_state->dots.push_back(p);
	}
}

void Particles::Play(const Resource<ParticleEffect>& effect, const Vec3& position, const Quat& rotation)
{
	if (g_state == nullptr || !effect)
		return;
	OneShot shot;
	shot.simulation = std::make_unique<ParticleSimulation>();
	shot.simulation->SetEffect(effect);
	shot.world = Mat4::TRS(position, rotation, Vec3(1, 1, 1));
	shot.simulation->Play();
	shot.simulation->Simulate(0.0f, shot.world);
	g_state->oneShots.push_back(std::move(shot));
}

void Particles::Play(const String& path, const Vec3& position, const Quat& rotation)
{
	if (path.empty())
		return;
	Resource<ParticleEffect> effect(path);
	if (!effect)
	{
		GAUNTLET_LOGW("Particles.play: can't load {}", path);
		return;
	}
	Play(effect, position, rotation);
}

void Particles::PlayAlong(const String& path, const Vec3& position, const Vec3& direction)
{
	// The shortest turn from +Y to the direction.
	const Vec3 up(0, 1, 0);
	const Vec3 d = Norm3(direction, up);
	const f32 c = Math::Clamp(Dot3(up, d), -1.0f, 1.0f);
	Quat rotation(0, 0, 0, 1);
	if (c < -0.9999f)
		rotation = Quat(1, 0, 0, 0); // straight down: half a turn about X
	else if (c < 0.9999f)
		rotation = Quat::AngleAxis(std::acos(c) / DEG, Norm3(Cross3(up, d)));
	Play(path, position, rotation);
}

void Particles::Clear()
{
	if (g_state == nullptr)
		return;
	g_state->dots.clear();
	g_state->oneShots.clear();
	EntityManager::ForEach<ParticleSystem>([](const Entity&, ParticleSystem& ps)
		{
			if (ps.m_simulation)
				ps.m_simulation->Clear();
		});
}

u32 Particles::GetLiveCount()
{
	if (g_state == nullptr)
		return 0;
	u32 count = (u32)g_state->dots.size();
	ForEachSimulation([&count](const ParticleSimulation& sim) { count += sim.GetParticleCount(); });
	return count;
}

void Particles::SetPreview(const ParticleSimulation* simulation)
{
	if (g_state)
		g_state->preview = simulation;
}

void Particles::Update(f32 deltaTime)
{
	PROFILE_SCOPE("Particles", ProfileCategory::PARTICLES);
	if (g_state == nullptr)
		return;

	// The burst dots.
	{
		auto& dots = g_state->dots;
		const f32 drag = std::max(0.0f, 1.0f - 1.5f * deltaTime);
		for (auto& p : dots)
		{
			p.age += deltaTime;
			p.velocity = p.velocity * drag;
			p.velocity.y += p.gravity * deltaTime;
			p.position = p.position + p.velocity * deltaTime;
		}
		dots.erase(std::remove_if(dots.begin(), dots.end(), [](const Dot& p) { return p.age >= p.life; }), dots.end());
	}

	// Components.
	List<EntityId> finished;
	EntityManager::ForEach<ParticleSystem, Transform>([&](const Entity& entity, ParticleSystem& ps, const Transform& trx)
		{
			ParticleSimulation& sim = ps.GetSimulation();
			if (!ps.m_started)
			{
				ps.m_started = true;
				if (ps.m_playOnStart)
					sim.Play();
			}
			sim.Simulate(deltaTime * ps.m_simulationSpeed, trx.GetMatrix());
			if (ps.m_destroyWhenDone && !sim.IsAlive())
				finished.push_back(entity.GetId());
		});
	for (EntityId id : finished)
		if (GameObjectBase* go = GameObject::TryFind(Scene::GetCurrent(), id))
			go->Destroy();

	// One-shots: a looping effect plays one cycle.
	auto& shots = g_state->oneShots;
	for (auto& shot : shots)
	{
		ParticleSimulation& sim = *shot.simulation;
		sim.Simulate(deltaTime, shot.world);
		if (sim.IsPlaying() && sim.GetEffect() && sim.GetEffect().GetData().IsLooping())
		{
			f32 longestCycle = 0.0f;
			for (const auto& def : sim.GetEffect().GetData().emitters)
				longestCycle = Math::Max(longestCycle, def.startDelay + def.duration);
			if (sim.GetTime() >= longestCycle)
				sim.Stop();
		}
	}
	shots.erase(std::remove_if(shots.begin(), shots.end(), [](const OneShot& s) { return !s.simulation->IsAlive(); }), shots.end());
}

void Particles::SimulateInEditor(EntityId selected, f32 dt)
{
	if (g_state == nullptr)
		return;
	EntityManager::ForEach<ParticleSystem, Transform>([&](const Entity& entity, ParticleSystem& ps, const Transform& trx)
		{
			if (entity.GetId() != selected)
			{
				ps.m_simulation.reset();
				ps.m_started = false;
				return;
			}
			ParticleSimulation& sim = ps.GetSimulation();
			if (!ps.m_started)
			{
				ps.m_started = true;
				sim.Play();
			}
			// The selection plays on a loop, so a one-shot effect can be watched.
			if (!sim.IsAlive())
				sim.Play();
			sim.Simulate(dt * ps.m_simulationSpeed, trx.GetMatrix());
		});
}

void Particles::AppendDraws(Renderer& renderer, const ParticleSimulation& sim)
{
	if (!sim.m_effect)
		return;
	const ParticleEffect& effect = sim.m_effect.GetData();
	for (SizeType i = 0; i < sim.m_emitters.size() && i < effect.emitters.size(); ++i)
	{
		const ParticleEmitter& def = effect.emitters[i];
		const auto& particles = sim.m_emitters[i]->particles;
		if (def.renderMode != ParticleRenderMode::MESH || particles.empty() || !def.mesh || !def.material)
			continue;
		const Mesh& mesh = def.mesh.GetData();
		const Material& material = def.material.GetData();
		const bool local = def.space == ParticleSpace::LOCAL;
		for (const Particle& p : particles)
		{
			const f32 t = p.age / p.life;
			const f32 size = p.size * def.sizeOverLife.Evaluate(t);
			if (size <= 0.0f)
				continue;
			Mat4 m = Mat4::TRS(p.position, p.orientation, Vec3(size, size, size));
			if (local)
				m = sim.m_world * m;
			const Vec4 color = Mul4(p.color, def.colorOverLife.Evaluate(t));
			const Vec4 highlight(color.x, color.y, color.z, Math::Clamp(def.meshTint, 0.0f, 1.0f));
			renderer.AppendMesh(m, mesh, material, highlight, def.castShadows);
		}
	}
}

void Particles::CollectDraws(Renderer& renderer)
{
	if (g_state == nullptr)
		return;
	ForEachSimulation([&renderer](const ParticleSimulation& sim) { AppendDraws(renderer, sim); });
}

void Particles::Render(Renderer& renderer, const Mat4& viewMtx, const Mat4& viewProjMtx, bool preview)
{
	PROFILE_SCOPE("Draw Particles", ProfileCategory::PARTICLES);
	if (g_state == nullptr)
		return;

	// Camera right and up are the first two rows of the view rotation; the eye is -R^T t.
	const f32* v = viewMtx.data;
	const Vec3 right(v[0], v[4], v[8]);
	const Vec3 up(v[1], v[5], v[9]);
	const Vec3 back(v[2], v[6], v[10]);
	const Vec3 t(v[12], v[13], v[14]);
	const Vec3 eye = -(right * t.x + up * t.y + back * t.z);

	for (auto& list : g_state->dotVertices)
		list.clear();

	// What to draw: each emitter of quads in a visible simulation.
	List<EmitterDraw> draws;
	auto gather = [&](const ParticleSimulation& sim)
		{
			if (!sim.m_effect)
				return;
			const ParticleEffect& effect = sim.m_effect.GetData();
			for (SizeType i = 0; i < sim.m_emitters.size() && i < effect.emitters.size(); ++i)
			{
				const ParticleEmitter& def = effect.emitters[i];
				const auto& particles = sim.m_emitters[i]->particles;
				if (def.renderMode == ParticleRenderMode::MESH || particles.empty())
					continue;
				const Material* material = def.material ? &def.material.GetData() : nullptr;
				if (material && material->GetPipeline() == INVALID_GRAPHICS_HANDLE)
					material = nullptr;
				if (!material)
				{
					// The built-in dots.
					const bool local = def.space == ParticleSpace::LOCAL;
					for (const Particle& p : particles)
					{
						const f32 k = p.age / p.life;
						const Vec3 c = local ? MulPoint(sim.m_world, p.position) : p.position;
						const f32 half = p.size * def.sizeOverLife.Evaluate(k) * 0.5f;
						PushDot(c, right * half, up * half, Mul4(p.color, def.colorOverLife.Evaluate(k)), def.additive);
					}
					continue;
				}
				EmitterDraw d;
				d.simulation = &sim;
				d.def = &def;
				d.particles = &particles;
				d.material = material;
				if (!sim.GetBounds(d.center, d.radius))
					continue;
				const Vec3 delta = d.center - eye;
				d.distance = Dot3(delta, delta);
				draws.push_back(d);
			}
		};
	if (preview)
	{
		if (g_state->preview)
			gather(*g_state->preview);
	}
	else
	{
		ForEachSimulation(gather);
		// The burst dots.
		for (const auto& p : g_state->dots)
		{
			const f32 k = p.age / p.life;
			const f32 half = p.size * (1.0f - 0.5f * k) * 0.5f;
			PushDot(p.position, right * half, up * half, Lerp4(p.color, p.colorEnd, k), p.additive);
		}
	}

	// Opaque materials first, then blended ones back to front.
	std::sort(draws.begin(), draws.end(), [](const EmitterDraw& a, const EmitterDraw& b)
		{
			const bool ab = a.material->IsBlended(), bb = b.material->IsBlended();
			if (ab != bb)
				return !ab;
			return ab ? a.distance > b.distance : a.distance < b.distance;
		});

	u32 slot = 0;
	for (const EmitterDraw& d : draws)
	{
		const bool blended = d.material->IsBlended();
		BuildQuads(*d.def, *d.particles, d.simulation->m_world, eye, right, up, blended, g_state->vertices);
		const u32 quads = (u32)d.particles->size();
		EnsureQuadIndices(quads);
		if (slot >= g_state->vertexBuffers.size())
		{
			BufferInfo info;
			info.type = BufferType::VERTEX_BUFFER;
			info.strideBytes = sizeof(Mesh::Vertex);
			g_state->vertexBuffers.push_back(Graphics::CreateBuffer(info));
		}
		const GraphicsHandle vb = g_state->vertexBuffers[slot++];
		Graphics::UpdateBuffer(vb, BufferData(g_state->vertices.data(), (u32)(g_state->vertices.size() * sizeof(Mesh::Vertex))));
		renderer.DrawDynamic(*d.material, vb, g_state->quadIndices, quads * 6, d.center, d.radius);
	}

	// The built-in dots: dark (alpha) ones first so glowing ones sit on top of them.
	Graphics::UpdateBuffer(g_state->uniforms, BufferData(&viewProjMtx, sizeof(Mat4)));
	for (i32 i = 0; i < 2; ++i)
	{
		const auto& verts = g_state->dotVertices[i];
		if (verts.empty())
			continue;

		Graphics::UpdateBuffer(g_state->dotBuffers[i], BufferData(verts.data(), static_cast<u32>(verts.size() * sizeof(DotVertex))));
		Graphics::SetPipeline(g_state->pipelines[i]);
		Graphics::CommitResources(g_state->pipelines[i], g_state->resources);

		const u64 offset = 0;
		Graphics::SetVertexBuffers(0, 1, &g_state->dotBuffers[i], &offset);
		Graphics::Draw(DrawAttribs(static_cast<u32>(verts.size())));
	}
}
