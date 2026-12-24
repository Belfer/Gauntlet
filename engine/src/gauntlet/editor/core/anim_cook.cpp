#include "gauntlet/editor/core/anim_cook.hpp"

#include <gauntlet/engine/core/asset_header.hpp>
#include <gauntlet/framework/resources/animation.hpp>

#include <cmath>
#include <sstream>

namespace
{
	f32 Distance(const Vec3& a, const Vec3& b)
	{
		const f32 x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
		return std::sqrt(x * x + y * y + z * z);
	}

	// The angle between two rotations, accurate for tiny angles (acos of the dot product isn't:
	// in floats it can't tell apart rotations closer than about 0.05 degrees).
	f32 Angle(const Quat& a, const Quat& b)
	{
		double la = 0, lb = 0, dot = 0;
		for (int i = 0; i < 4; i++)
		{
			la += double(a.data[i]) * a.data[i];
			lb += double(b.data[i]) * b.data[i];
			dot += double(a.data[i]) * b.data[i];
		}
		la = std::sqrt(la);
		lb = std::sqrt(lb);
		if (la <= 0 || lb <= 0)
			return 0.0f;
		const double sign = dot < 0 ? -1.0 : 1.0;
		double d2 = 0;
		for (int i = 0; i < 4; i++)
		{
			const double d = a.data[i] / la - sign * b.data[i] / lb;
			d2 += d * d;
		}
		return static_cast<f32>(4.0 * std::asin(std::min(1.0, std::sqrt(d2) * 0.5)));
	}

	// Greedy: each segment is stretched over as many keys as it reproduces within the tolerance.
	template <typename TKey, typename TLerp, typename TError>
	void ReduceTrack(List<TKey>& keys, f32 tolerance, TLerp lerp, TError error)
	{
		const SizeType n = keys.size();
		if (n < 2)
			return;
		bool constant = true;
		for (SizeType i = 1; i < n && constant; i++)
			constant = error(keys[i], keys[0]) <= tolerance;
		if (constant)
		{
			keys.resize(1);
			return;
		}
		if (n <= 4)
			return;

		List<TKey> kept = { keys[0], keys[1] };
		SizeType last = 1;
		for (SizeType j = 2; j + 2 < n; j++)
		{
			// Can the segment from the last kept key to j + 1 stand in for every key between?
			const TKey& a = keys[last];
			const TKey& b = keys[j + 1];
			bool fits = b.timeStamp > a.timeStamp;
			for (SizeType m = last + 1; m <= j && fits; m++)
			{
				const f32 t = (keys[m].timeStamp - a.timeStamp) / (b.timeStamp - a.timeStamp);
				fits = error(lerp(a, b, t), keys[m]) <= tolerance;
			}
			if (!fits)
			{
				kept.push_back(keys[j]);
				last = j;
			}
		}
		kept.push_back(keys[n - 2]);
		kept.push_back(keys[n - 1]);
		keys = std::move(kept);
	}
}

void AnimCook::Reduce(Animation& clip, Stats* stats)
{
	// The clip's scale, for a position tolerance that suits centimetres and metres alike.
	f32 extent = 0.0f;
	for (const auto& [bone, keys] : clip.GetChannels())
		for (const auto& k : keys.positionKeys)
			extent = Math::Max(extent, Math::Max(std::fabs(k.position.x), Math::Max(std::fabs(k.position.y), std::fabs(k.position.z))));
	const f32 positionTolerance = Math::Max(extent, 1e-3f) * POSITION_TOLERANCE;
	const f32 rotationTolerance = ROTATION_TOLERANCE_DEGREES * 3.14159265f / 180.0f;

	for (auto& [bone, keys] : clip.EditChannels())
	{
		if (stats)
			stats->keysBefore += keys.positionKeys.size() + keys.rotationKeys.size() + keys.scaleKeys.size();
		ReduceTrack(keys.positionKeys, positionTolerance,
			[](const Animation::PositionKey& a, const Animation::PositionKey& b, f32 t) { return Animation::PositionKey{ Vec3::Lerp(a.position, b.position, t), 0.0f }; },
			[](const Animation::PositionKey& a, const Animation::PositionKey& b) { return Distance(a.position, b.position); });
		ReduceTrack(keys.rotationKeys, rotationTolerance,
			[](const Animation::RotationKey& a, const Animation::RotationKey& b, f32 t) { return Animation::RotationKey{ Quat::Slerp(a.rotation, b.rotation, t), 0.0f }; },
			[](const Animation::RotationKey& a, const Animation::RotationKey& b) { return Angle(a.rotation, b.rotation); });
		ReduceTrack(keys.scaleKeys, POSITION_TOLERANCE,
			[](const Animation::ScaleKey& a, const Animation::ScaleKey& b, f32 t) { return Animation::ScaleKey{ Vec3::Lerp(a.scale, b.scale, t), 0.0f }; },
			[](const Animation::ScaleKey& a, const Animation::ScaleKey& b) { return Distance(a.scale, b.scale); });
		if (stats)
			stats->keysAfter += keys.positionKeys.size() + keys.rotationKeys.size() + keys.scaleKeys.size();
	}
}

f32 AnimCook::AngleDegrees(const Quat& a, const Quat& b)
{
	return Angle(a, b) * 180.0f / 3.14159265f;
}

bool AnimCook::CookFile(List<char>& bytes, bool enabled, String& error, Stats* stats)
{
	Animation clip;
	AssetHeader header;
	if (!Animation::Read(bytes, clip, &header))
		return error = "not an animation, or it's damaged", false;

	String optimize = header.GetCook("optimize");
	for (auto& c : optimize)
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	if (optimize == "on" || optimize == "true")
		enabled = true;
	else if (optimize == "off" || optimize == "false")
		enabled = false;
	if (!enabled || !header.IsValid() || (clip.IsBinaryFile() && header.version >= Animation::COOKED_VERSION))
		return true;

	Reduce(clip, stats);
	std::ostringstream out(std::ios::binary);
	if (!Animation::WriteCooked(out, clip, header))
		return error = "can't write the cooked clip", false;
	const std::string text = out.str();
	bytes.assign(text.begin(), text.end());
	return true;
}
