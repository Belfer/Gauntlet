#include "gauntlet/framework/resources/particle_effect.hpp"
#include "gauntlet/framework/resources/particle_effect.serial.hpp"

#include <gauntlet/engine/core/asset_header.serial.hpp>
#include <gauntlet/engine/core/file.hpp>

#include <cereal/archives/json.hpp>
#include <fstream>
#include <sstream>

f32 ParticleCurve::Evaluate(f32 t) const
{
	if (keys.empty())
		return 1.0f;
	if (t <= keys.front().x)
		return keys.front().y;
	for (SizeType i = 1; i < keys.size(); ++i)
	{
		const Vec2& b = keys[i];
		if (t > b.x)
			continue;
		const Vec2& a = keys[i - 1];
		const f32 span = b.x - a.x;
		return span <= 0.0f ? b.y : a.y + (b.y - a.y) * ((t - a.x) / span);
	}
	return keys.back().y;
}

Vec4 ParticleGradient::Evaluate(f32 t) const
{
	const SizeType n = Math::Min(times.size(), colors.size());
	if (n == 0)
		return Vec4(1, 1, 1, 1);
	if (t <= times[0])
		return colors[0];
	for (SizeType i = 1; i < n; ++i)
	{
		if (t > times[i])
			continue;
		const f32 span = times[i] - times[i - 1];
		const f32 k = span <= 0.0f ? 1.0f : (t - times[i - 1]) / span;
		const Vec4& a = colors[i - 1];
		const Vec4& b = colors[i];
		return Vec4(a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k, a.z + (b.z - a.z) * k, a.w + (b.w - a.w) * k);
	}
	return colors[n - 1];
}

f32 ParticleEffect::GetDuration() const
{
	f32 longest = 0.0f;
	for (const auto& e : emitters)
		if (e.enabled)
			longest = Math::Max(longest, e.startDelay + e.duration + Math::Max(e.lifetime.min, e.lifetime.max));
	return longest;
}

bool ParticleEffect::IsLooping() const
{
	for (const auto& e : emitters)
		if (e.enabled && e.loop)
			return true;
	return false;
}

template<>
bool Resource<ParticleEffect>::Save(const String& filename, const ParticleEffect& data, const AssetHeader& header)
{
	std::ofstream stream(File::GetPath(filename));
	if (stream.fail())
		return false;

	cereal::JSONOutputArchive archive(stream);
	archive(cereal::make_nvp("meta", AssetHeaderNvp{ header }));
	archive(cereal::make_nvp("particles", data));
	return true;
}

template<>
bool Resource<ParticleEffect>::Load(const String& filename, ParticleEffect& data)
{
	InputFile streamFile = File::Open(filename, false);
	std::istream& stream = streamFile.Stream();
	if (stream.fail())
		return false;

	cereal::JSONInputArchive archive(stream);
	archive(cereal::make_nvp("particles", data));
	return true;
}

template<>
void Resource<ParticleEffect>::Unload(const ParticleEffect&)
{
}

void SaveParticleEffectInline(cereal::JSONOutputArchive& ar, const void* data)
{
	ar(cereal::make_nvp("data", *static_cast<const ParticleEffect*>(data)));
}

bool LoadParticleEffectInline(const String& dataJson, void* data)
{
	std::istringstream stream("{\"data\": " + dataJson + "}");
	cereal::JSONInputArchive archive(stream);
	archive(cereal::make_nvp("data", *static_cast<ParticleEffect*>(data)));
	return true;
}
