#pragma once

#include "gauntlet/framework/resources/particle_effect.hpp"

#include "gauntlet/framework/resources/material.serial.hpp"
#include "gauntlet/framework/resources/mesh.serial.hpp"

#include <gauntlet/engine/core/serial.serial.hpp>
#include <gauntlet/engine/core/math.serial.hpp>
#include <gauntlet/engine/core/resource.serial.hpp>
#include <gauntlet/engine/containers/list.serial.hpp>
#include <gauntlet/engine/containers/string.serial.hpp>

// Every field is optional when reading, so effects saved before a field existed keep its default.
namespace particle_serial
{
	template <class Archive, typename T>
	void Opt(Archive& ar, const char* name, T& value)
	{
		if constexpr (cereal::traits::is_text_archive<Archive>::value)
		{
			try { ar(cereal::make_nvp(name, value)); }
			catch (const cereal::Exception&) {}
		}
		else
			ar(cereal::make_nvp(name, value));
	}

	template <class Archive, typename E>
	void OptEnum(Archive& ar, const char* name, E& value)
	{
		int v = (int)value;
		Opt(ar, name, v);
		value = E(v);
	}
}

template <>
struct Serial<ParticleCurve>
{
	template <class Archive>
	static void Save(Archive& ar, ParticleCurve const& data) { ar(cereal::make_nvp("keys", data.keys)); }
	template <class Archive>
	static void Load(Archive& ar, ParticleCurve& data) { particle_serial::Opt(ar, "keys", data.keys); }
};
REGISTER_SERIAL(ParticleCurve);

template <>
struct Serial<ParticleGradient>
{
	template <class Archive>
	static void Save(Archive& ar, ParticleGradient const& data)
	{
		ar(cereal::make_nvp("times", data.times));
		ar(cereal::make_nvp("colors", data.colors));
	}
	template <class Archive>
	static void Load(Archive& ar, ParticleGradient& data)
	{
		particle_serial::Opt(ar, "times", data.times);
		particle_serial::Opt(ar, "colors", data.colors);
		data.times.resize(Math::Min(data.times.size(), data.colors.size()));
		data.colors.resize(data.times.size());
	}
};
REGISTER_SERIAL(ParticleGradient);

template <>
struct Serial<ParticleRange>
{
	template <class Archive>
	static void Save(Archive& ar, ParticleRange const& data)
	{
		ar(cereal::make_nvp("min", data.min));
		ar(cereal::make_nvp("max", data.max));
	}
	template <class Archive>
	static void Load(Archive& ar, ParticleRange& data)
	{
		particle_serial::Opt(ar, "min", data.min);
		particle_serial::Opt(ar, "max", data.max);
	}
};
REGISTER_SERIAL(ParticleRange);

template <>
struct Serial<ParticleBurst>
{
	template <class Archive>
	static void Save(Archive& ar, ParticleBurst const& data)
	{
		ar(cereal::make_nvp("time", data.time));
		ar(cereal::make_nvp("count", data.count));
		ar(cereal::make_nvp("cycles", data.cycles));
		ar(cereal::make_nvp("interval", data.interval));
	}
	template <class Archive>
	static void Load(Archive& ar, ParticleBurst& data)
	{
		particle_serial::Opt(ar, "time", data.time);
		particle_serial::Opt(ar, "count", data.count);
		particle_serial::Opt(ar, "cycles", data.cycles);
		particle_serial::Opt(ar, "interval", data.interval);
	}
};
REGISTER_SERIAL(ParticleBurst);

#define PARTICLE_EMITTER_FIELDS(F, E) \
	F(name) F(enabled) F(duration) F(loop) F(prewarm) F(startDelay) F(maxParticles) E(space) \
	F(rate) F(ratePerMeter) F(bursts) \
	E(shape) F(radius) F(angle) F(boxSize) F(fromSurface) F(randomDirection) F(shapeOffset) F(shapeRotation) \
	F(lifetime) F(speed) F(size) F(rotation) F(angularVelocity) F(startColor) F(startColorAlt) F(randomRotation3D) F(inheritVelocity) \
	F(colorOverLife) F(sizeOverLife) F(speedOverLife) F(gravity) F(force) F(drag) F(noiseStrength) F(noiseFrequency) \
	E(renderMode) F(material) F(mesh) F(stretch) F(flipbookColumns) F(flipbookRows) F(flipbookFps) F(flipbookRandomFrame) \
	F(castShadows) F(meshTint) F(additive) F(seed)

template <>
struct Serial<ParticleEmitter>
{
	template <class Archive>
	static void Save(Archive& ar, ParticleEmitter const& data)
	{
#define PE_SAVE(f) ar(cereal::make_nvp(#f, data.f));
#define PE_SAVE_ENUM(f) ar(cereal::make_nvp(#f, (int)data.f));
		PARTICLE_EMITTER_FIELDS(PE_SAVE, PE_SAVE_ENUM)
#undef PE_SAVE
#undef PE_SAVE_ENUM
	}

	template <class Archive>
	static void Load(Archive& ar, ParticleEmitter& data)
	{
#define PE_LOAD(f) particle_serial::Opt(ar, #f, data.f);
#define PE_LOAD_ENUM(f) particle_serial::OptEnum(ar, #f, data.f);
		PARTICLE_EMITTER_FIELDS(PE_LOAD, PE_LOAD_ENUM)
#undef PE_LOAD
#undef PE_LOAD_ENUM
	}
};
REGISTER_SERIAL(ParticleEmitter);

template <>
struct Serial<ParticleEffect>
{
	template <class Archive>
	static void Save(Archive& ar, ParticleEffect const& data) { ar(cereal::make_nvp("emitters", data.emitters)); }
	template <class Archive>
	static void Load(Archive& ar, ParticleEffect& data) { particle_serial::Opt(ar, "emitters", data.emitters); }
};
REGISTER_SERIAL(ParticleEffect);
