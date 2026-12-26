#pragma once

#include <gauntlet/framework/resources/particle_effect.hpp>

#include <imgui.h>

// The editor's controls for particle effects (.particles): every emitter's settings, with a curve
// editor for values over a particle's life and a gradient editor for its colour. Used by the
// Inspector (a selected .particles file, a built-in effect in a ParticleSystem's slot) and the
// Asset Editor's particle tab.
class ParticleInspector
{
public:
	// The effect's emitters; true when something changed.
	static bool InspectEffect(ParticleEffect& effect);

	// A value over life (0 to 1) between lo and hi: one key is a constant, more a line graph.
	// Drag keys; double-click the graph to add one; right-click a key to remove it.
	static bool CurveField(const char* label, ParticleCurve& curve, f32 lo, f32 hi);
	// A colour over life: a bar with colour keys under it. Click a key to edit its colour, drag
	// it along; double-click the bar to add one; right-click a key to remove it.
	static bool GradientField(const char* label, ParticleGradient& gradient);
	// Random between two values (equal: a constant).
	static bool RangeField(const char* label, ParticleRange& range, f32 speed, f32 lo, f32 hi, const char* format = "%.2f");

	// The shape's outline in world space, as line segments (pairs of points), for gizmos.
	static void ShapeOutline(const ParticleEmitter& emitter, const Mat4& world, List<Vec3>& lines);

	// A new effect: one emitter of soft glowing dots, ready to change.
	static ParticleEffect MakeStarter();
};
