#include "gauntlet/framework/components/particle_system.hpp"
#include "gauntlet/framework/components/particle_system.serial.hpp"

#include "gauntlet/framework/systems/particles.hpp"

ParticleSystem::ParticleSystem()
{
}

ParticleSystem::ParticleSystem(const ParticleSystem& other)
	: m_effect(other.m_effect)
	, m_playOnStart(other.m_playOnStart)
	, m_simulationSpeed(other.m_simulationSpeed)
	, m_destroyWhenDone(other.m_destroyWhenDone)
{
}

ParticleSystem& ParticleSystem::operator=(const ParticleSystem& other)
{
	if (this == &other)
		return *this;
	SetEffect(other.m_effect);
	m_playOnStart = other.m_playOnStart;
	m_simulationSpeed = other.m_simulationSpeed;
	m_destroyWhenDone = other.m_destroyWhenDone;
	return *this;
}

ParticleSystem::~ParticleSystem()
{
}

void ParticleSystem::SetEffect(const Resource<ParticleEffect>& effect)
{
	m_effect = effect;
	if (m_simulation)
	{
		const bool playing = m_simulation->IsPlaying();
		m_simulation->SetEffect(effect);
		if (playing)
			m_simulation->Play();
	}
}

String ParticleSystem::GetEffectPath() const
{
	return m_effect.HasReference() ? m_effect.GetPath() : String();
}

void ParticleSystem::SetEffectPath(const String& path)
{
	SetEffect(path.empty() ? Resource<ParticleEffect>() : Resource<ParticleEffect>(path));
}

ParticleSimulation& ParticleSystem::GetSimulation()
{
	if (!m_simulation)
		m_simulation = std::make_unique<ParticleSimulation>();
	if (m_simulation->GetEffect().GetHandle() != m_effect.GetHandle())
		m_simulation->SetEffect(m_effect);
	return *m_simulation;
}

void ParticleSystem::Play()
{
	m_started = true;
	GetSimulation().Play();
}

void ParticleSystem::Stop(bool clear)
{
	m_started = true;
	GetSimulation().Stop(clear);
}

void ParticleSystem::SetPaused(bool paused)
{
	GetSimulation().SetPaused(paused);
}

bool ParticleSystem::IsPaused() const
{
	return m_simulation && m_simulation->IsPaused();
}

void ParticleSystem::Clear()
{
	if (m_simulation)
		m_simulation->Clear();
}

void ParticleSystem::Emit(i32 count, i32 emitter)
{
	GetSimulation().Emit(count, emitter);
}

bool ParticleSystem::IsPlaying() const
{
	return m_simulation ? m_simulation->IsPlaying() : (m_playOnStart && !m_started && m_effect.HasReference());
}

bool ParticleSystem::IsAlive() const
{
	return m_simulation ? m_simulation->IsAlive() : IsPlaying();
}

u32 ParticleSystem::GetParticleCount() const
{
	return m_simulation ? m_simulation->GetParticleCount() : 0;
}
