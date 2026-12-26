#pragma once

#include "gauntlet/framework/resources/particle_effect.hpp"

#include <gauntlet/engine/core/ecs.hpp>
#include <gauntlet/engine/core/resource.hpp>

#include <memory>

class ParticleSimulation;

// Plays a particle effect (.particles) where its object is. The Particles system runs it while the
// game runs; in the editor, the Scene view plays the selected one.
class ParticleSystem : public Component<ParticleSystem>
{
public:
	ParticleSystem();
	ParticleSystem(const ParticleSystem& other);
	ParticleSystem& operator=(const ParticleSystem& other);
	~ParticleSystem();

	inline const Resource<ParticleEffect>& GetEffect() const { return m_effect; }
	void SetEffect(const Resource<ParticleEffect>& effect);
	// By path ("[assets]/Effects/Embers.particles"); empty for none.
	String GetEffectPath() const;
	void SetEffectPath(const String& path);

	inline bool GetPlayOnStart() const { return m_playOnStart; }
	inline void SetPlayOnStart(bool play) { m_playOnStart = play; }

	inline f32 GetSimulationSpeed() const { return m_simulationSpeed; }
	inline void SetSimulationSpeed(f32 speed) { m_simulationSpeed = speed; }

	// Destroys the object once the effect has finished and its last particle is gone (one-shot
	// effects on objects of their own).
	inline bool GetDestroyWhenDone() const { return m_destroyWhenDone; }
	inline void SetDestroyWhenDone(bool destroy) { m_destroyWhenDone = destroy; }

	// From the start (again, if it's playing).
	void Play();
	// Stops emitting; the particles out already live out their lives unless clear.
	void Stop(bool clear = false);
	void SetPaused(bool paused);
	bool IsPaused() const;
	// Removes every particle (it keeps emitting if playing).
	void Clear();
	// count particles at once from every emitter (or only emitter, by index), playing or not.
	void Emit(i32 count, i32 emitter = -1);

	bool IsPlaying() const;   // emitting
	bool IsAlive() const;     // emitting, or particles still out
	u32 GetParticleCount() const;

	// The running effect (created on first use). Engine and editor only.
	ParticleSimulation& GetSimulation();
	const ParticleSimulation* FindSimulation() const { return m_simulation.get(); }

private:
	template <typename T>
	friend class Serial;

	template <typename T>
	friend class Inspector;

	friend class Particles;

	Resource<ParticleEffect> m_effect;
	bool m_playOnStart = true;
	f32 m_simulationSpeed = 1.0f;
	bool m_destroyWhenDone = false;

	// While the game runs (never copied: a copy starts afresh)
	std::unique_ptr<ParticleSimulation> m_simulation;
	bool m_started = false;
};
