#include "gauntlet/framework/components/audio_source.hpp"
#include "gauntlet/framework/components/audio_source.serial.hpp"

#include <gauntlet/engine/modules/audio.hpp>

AudioSource::AudioSource()
{
}

void AudioSource::Play()
{
	m_started = true;
	m_playRequested = true;
	m_stopRequested = false;
}

void AudioSource::Stop()
{
	m_started = true;
	m_playRequested = false;
	m_stopRequested = true;
}

bool AudioSource::IsPlaying() const
{
	return m_playRequested || (m_voice != 0 && Audio::IsSourcePlaying(m_voice));
}
