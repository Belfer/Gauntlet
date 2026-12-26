#pragma once

#include <gauntlet/engine/core/ecs.hpp>
#include <gauntlet/engine/core/math.hpp>
#include <gauntlet/engine/core/resource.hpp>
#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/containers/string.hpp>

class ParticleEffect;
class Renderer;

// One running particle effect: its emitters' timing and particles. A ParticleSystem component owns
// one; Particles::Play makes one-shot ones; the editor's previews make their own. Simulate moves it
// on and says where its object is; the renderer draws it (Particles::AppendDraws for mesh
// particles, RenderContext::DrawParticles for the rest).
class ParticleSimulation
{
public:
	ParticleSimulation();
	~ParticleSimulation();

	void SetEffect(const Resource<ParticleEffect>& effect);
	inline const Resource<ParticleEffect>& GetEffect() const { return m_effect; }

	// From the start; emits until each emitter's cycle ends (forever when looping).
	void Play();
	void Stop(bool clear = false);
	inline void SetPaused(bool paused) { m_paused = paused; }
	inline bool IsPaused() const { return m_paused; }
	void Clear();
	void Emit(i32 count, i32 emitter = -1);

	// Moves it on by dt seconds with its object at worldMtx (dt 0: only moves the object).
	void Simulate(f32 dt, const Mat4& worldMtx);

	inline bool IsPlaying() const { return m_playing; }
	bool IsAlive() const;
	u32 GetParticleCount() const;
	inline f32 GetTime() const { return m_time; }
	inline const Mat4& GetWorldMatrix() const { return m_world; }
	// Its particles' world bounds; false when it has none.
	bool GetBounds(Vec3& center, f32& radius) const;

	// An emitter's running state (engine only).
	struct Emitter;

private:
	friend class Particles;

	void Step(f32 dt);
	void Sync();

	Resource<ParticleEffect> m_effect;
	List<Emitter*> m_emitters;
	Mat4 m_world = Mat4::Identity();
	Vec3 m_lastPosition = Vec3(0, 0, 0);
	Vec3 m_velocity = Vec3(0, 0, 0);
	bool m_hasPosition = false;
	bool m_playing = false;
	bool m_paused = false;
	bool m_prewarm = false;
	f32 m_time = 0.0f;
	u32 m_seed = 0;
};

// Particles: the effects of ParticleSystem components and one-shot effects, and the older burst
// particles scripts fire with Emit. The renderer simulates them while the game runs and draws
// them after the opaque scene.
class Particles
{
public:
	static constexpr u32 MAX_PARTICLES = 4096;

	// Spawns count built-in dots at position. Each gets velocity plus a random offset of up to
	// spread in every direction. Colour and alpha fade from color to colorEnd; size shrinks to half
	// over the lifetime. gravity is in m/s^2 (negative pulls down). Additive dots glow; the others
	// are alpha blended, which lets them be dark (smoke, shadow wisps).
	static void Emit(const Vec3& position, const Vec3& velocity, f32 spread, i32 count,
		const Vec4& color, const Vec4& colorEnd, f32 size, f32 life, f32 gravity, bool additive);

	// Plays an effect once at position, turned by rotation; it goes when it's done (a looping one
	// plays one cycle).
	static void Play(const Resource<ParticleEffect>& effect, const Vec3& position, const Quat& rotation = Quat(0, 0, 0, 1));
	static void Play(const String& path, const Vec3& position, const Quat& rotation = Quat(0, 0, 0, 1));
	// The same, turned so the effect's up axis (a cone's direction) points along direction.
	static void PlayAlong(const String& path, const Vec3& position, const Vec3& direction);

	// Removes every particle: the dots, the one-shot effects, and every system's particles.
	static void Clear();

	// Particles alive now, everywhere.
	static u32 GetLiveCount();

	// The editor, while the game isn't running: plays the ParticleSystem of selected (if any) on by
	// dt seconds, and resets every other one so only the selection moves.
	static void SimulateInEditor(EntityId selected, f32 dt);

	// Asset previews: the simulation the next preview view draws (null: none), and its mesh
	// particles, added between Renderer::BeginPreview and EndPreview.
	static void SetPreview(const ParticleSimulation* simulation);
	static void AppendDraws(Renderer& renderer, const ParticleSimulation& simulation);

private:
	friend class Renderer;
	friend class RenderContext;

	static void Initialize();
	static void Shutdown();

	static void Update(f32 deltaTime);
	// The scene's mesh particles, as draws (CollectDrawCommands).
	static void CollectDraws(Renderer& renderer);
	static void Render(Renderer& renderer, const Mat4& viewMtx, const Mat4& viewProjMtx, bool preview);
};
