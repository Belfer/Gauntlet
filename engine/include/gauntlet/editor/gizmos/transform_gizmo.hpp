#pragma once

#include <gauntlet/framework/components/transform.hpp>
#include <gauntlet/framework/components/camera.hpp>

class TransformGizmo
{
public:
	// The move / rotate / scale bar, shown whether or not anything is selected. allowHotkeys:
	// W, E and R switch the tool (not while the fly camera uses them).
	static void Controls(bool allowHotkeys);

	// The handles on the selected object. True while they're hovered or dragged.
	static bool Edit(f32 rect[4], const Camera& camera, Transform& trx);
};
