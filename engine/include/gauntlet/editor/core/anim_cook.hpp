#pragma once

#include <gauntlet/engine/core/type.hpp>
#include <gauntlet/engine/core/math.hpp>
#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/engine/containers/string.hpp>

class Animation;

// How the packager cooks an animation clip: keys that the animator would rebuild from their
// neighbours anyway (within a tolerance) are dropped, and the clip is stored in the compact binary
// form (Animation::COOKED_VERSION: 16-bit rotations), whatever form it was in (JSON or binary).
//
// The project's "Cook Animations" setting turns it off; a clip's header can too ("cook":
// {"optimize": "off"}).
namespace AnimCook
{
	// Rotations within this angle and positions within this fraction of the clip's largest
	// position are close enough. Scales use the same fraction.
	constexpr f32 ROTATION_TOLERANCE_DEGREES = 0.05f;
	constexpr f32 POSITION_TOLERANCE = 1e-4f;

	struct Stats
	{
		u64 keysBefore = 0, keysAfter = 0;
	};

	// Drops the keys interpolation gives back within the tolerances. The first two and last two
	// keys of a track always stay (the animator extrapolates the end segments); a track whose keys
	// are all the same becomes one key.
	void Reduce(Animation& clip, Stats* stats = nullptr);

	// The angle between two rotations in degrees, accurate for tiny angles.
	f32 AngleDegrees(const Quat& a, const Quat& b);

	// Cooks an .animation file's bytes in place. A cooked file or one switched off is left as it is.
	// False only if it can't be read.
	bool CookFile(List<char>& bytes, bool enabled, String& error, Stats* stats = nullptr);
}
