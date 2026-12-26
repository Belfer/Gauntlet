#include "gauntlet/editor/views/particle_inspector.hpp"
#include "gauntlet/editor/views/inspector_view.hpp"

#include <imgui_internal.h>
#include <misc/cpp/imgui_stdlib.h>
#include <IconsFontAwesome5.h>

#include <algorithm>
#include <climits>
#include <cmath>

namespace
{
	constexpr f32 PI = 3.14159265358979f;

	ImU32 ToU32(const Vec4& c)
	{
		return ImGui::ColorConvertFloat4ToU32(ImVec4(Math::Clamp(c.x, 0.0f, 1.0f), Math::Clamp(c.y, 0.0f, 1.0f), Math::Clamp(c.z, 0.0f, 1.0f), Math::Clamp(c.w, 0.0f, 1.0f)));
	}

	void Tooltip(const char* text)
	{
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
			ImGui::SetTooltip("%s", text);
	}

	template <typename E>
	bool EnumCombo(const char* label, E& value)
	{
		int index = value.GetIndex();
		const auto& names = E::GetNames();
		if (!ImGui::Combo(label, &index, names.data(), (int)names.size()))
			return false;
		value = E::GetValues()[index];
		return true;
	}

	// Label left, control filling the rest: the Inspector's two-column look.
	void Row(const char* label)
	{
		// The column scales with the font, and a label longer than it pushes
		// its own control right instead of being drawn over.
		ImGui::AlignTextToFramePadding();
		const float start = ImGui::GetCursorPosX();
		ImGui::TextUnformatted(label);
		const float column = ImGui::GetFontSize() * 9.0f;
		const float needed = start + ImGui::CalcTextSize(label).x + ImGui::GetStyle().ItemSpacing.x;
		ImGui::SameLine(column > needed ? column : needed);
		ImGui::SetNextItemWidth(-FLT_MIN);
	}
}

bool ParticleInspector::RangeField(const char* label, ParticleRange& range, f32 speed, f32 lo, f32 hi, const char* format)
{
	ImGui::PushID(label);
	Row(label);
	bool changed = false;
	const bool random = range.min != range.max;
	const float buttonWidth = ImGui::GetFrameHeight();
	ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - buttonWidth - ImGui::GetStyle().ItemSpacing.x);
	if (random)
	{
		const String minFormat = String("Min ") + format;
		const String maxFormat = String("Max ") + format;
		changed |= ImGui::DragFloatRange2("##range", &range.min, &range.max, speed, lo, hi, minFormat.c_str(), maxFormat.c_str(), ImGuiSliderFlags_AlwaysClamp);
	}
	else if (ImGui::DragFloat("##value", &range.min, speed, lo, hi, format, ImGuiSliderFlags_AlwaysClamp))
	{
		range.max = range.min;
		changed = true;
	}
	ImGui::SameLine();
	if (ImGui::Button(random ? ICON_FA_RANDOM : ICON_FA_EQUALS, ImVec2(buttonWidth, 0)))
	{
		if (random)
			range.max = range.min;
		else
			range.max = Math::Min(hi, range.min + Math::Max(speed * 50.0f, std::fabs(range.min) * 0.5f));
		changed = true;
	}
	Tooltip(random ? "Random between two values: click for a constant" : "A constant: click for a random range");
	ImGui::PopID();
	return changed;
}

bool ParticleInspector::CurveField(const char* label, ParticleCurve& curve, f32 lo, f32 hi)
{
	ImGui::PushID(label);
	bool changed = false;

	if (curve.keys.size() <= 1)
	{
		Row(label);
		f32 value = curve.keys.empty() ? 1.0f : curve.keys[0].y;
		const float buttonWidth = ImGui::GetFrameHeight();
		ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - buttonWidth - ImGui::GetStyle().ItemSpacing.x);
		if (ImGui::DragFloat("##value", &value, (hi - lo) * 0.005f, lo, hi, "%.2f"))
		{
			curve.keys = { Vec2(0, value) };
			changed = true;
		}
		ImGui::SameLine();
		if (ImGui::Button(ICON_FA_CHART_LINE, ImVec2(buttonWidth, 0)))
		{
			curve.keys = { Vec2(0, value), Vec2(1, value) };
			changed = true;
		}
		Tooltip("A constant: click to change it over the particle's life");
		ImGui::PopID();
		return changed;
	}

	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(label);
	ImGui::SameLine();
	ImGui::TextDisabled("(%.2f to %.2f)", lo, hi);
	ImGui::SameLine(ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX() - ImGui::GetFrameHeight());
	if (ImGui::Button(ICON_FA_EQUALS, ImVec2(ImGui::GetFrameHeight(), 0)))
	{
		curve.keys = { Vec2(0, curve.Evaluate(0.0f)) };
		ImGui::PopID();
		return true;
	}
	Tooltip("Make it a constant");

	const ImVec2 size(ImGui::GetContentRegionAvail().x, 70.0f);
	const ImVec2 p0 = ImGui::GetCursorScreenPos();
	const ImVec2 p1(p0.x + size.x, p0.y + size.y);
	ImGui::InvisibleButton("##curve", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
	const bool hovered = ImGui::IsItemHovered();
	ImDrawList* draw = ImGui::GetWindowDrawList();
	draw->AddRectFilled(p0, p1, ImGui::GetColorU32(ImGuiCol_FrameBg), 3.0f);
	for (int i = 1; i < 4; ++i)
	{
		const float x = p0.x + size.x * i / 4.0f;
		draw->AddLine(ImVec2(x, p0.y), ImVec2(x, p1.y), IM_COL32(255, 255, 255, 18));
		const float y = p0.y + size.y * i / 4.0f;
		draw->AddLine(ImVec2(p0.x, y), ImVec2(p1.x, y), IM_COL32(255, 255, 255, 18));
	}

	const f32 span = hi - lo > 1e-6f ? hi - lo : 1.0f;
	auto toScreen = [&](const Vec2& k) { return ImVec2(p0.x + k.x * size.x, p1.y - (k.y - lo) / span * size.y); };
	auto fromScreen = [&](const ImVec2& s)
		{
			return Vec2(Math::Clamp((s.x - p0.x) / size.x, 0.0f, 1.0f), Math::Clamp(lo + (p1.y - s.y) / size.y * span, lo, hi));
		};

	// The curve, sampled.
	ImVec2 prev = toScreen(Vec2(0, curve.Evaluate(0)));
	for (int i = 1; i <= 48; ++i)
	{
		const f32 t = i / 48.0f;
		const ImVec2 cur = toScreen(Vec2(t, curve.Evaluate(t)));
		draw->AddLine(prev, cur, IM_COL32(120, 190, 255, 255), 2.0f);
		prev = cur;
	}

	ImGuiStorage* storage = ImGui::GetStateStorage();
	const ImGuiID dragKey = ImGui::GetID("##dragging");
	int dragging = storage->GetInt(dragKey, -1);
	const ImVec2 mouse = ImGui::GetIO().MousePos;
	int hoveredKey = -1;
	for (SizeType i = 0; i < curve.keys.size(); ++i)
	{
		const ImVec2 s = toScreen(curve.keys[i]);
		if (std::fabs(mouse.x - s.x) < 6 && std::fabs(mouse.y - s.y) < 6)
			hoveredKey = (int)i;
	}
	if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && hoveredKey >= 0)
		dragging = hoveredKey;
	if (dragging >= 0 && dragging < (int)curve.keys.size())
	{
		if (ImGui::IsMouseDown(ImGuiMouseButton_Left))
		{
			Vec2 k = fromScreen(mouse);
			// Ends stay at the ends; the others between their neighbours.
			if (dragging == 0) k.x = 0.0f;
			else if (dragging == (int)curve.keys.size() - 1) k.x = 1.0f;
			else k.x = Math::Clamp(k.x, curve.keys[dragging - 1].x, curve.keys[dragging + 1].x);
			if (k.x != curve.keys[dragging].x || k.y != curve.keys[dragging].y)
			{
				curve.keys[dragging] = k;
				changed = true;
			}
			ImGui::SetTooltip("%.2f: %.2f", curve.keys[dragging].x, curve.keys[dragging].y);
		}
		else
			dragging = -1;
	}
	if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && hoveredKey < 0)
	{
		const Vec2 k = fromScreen(mouse);
		const auto at = std::upper_bound(curve.keys.begin(), curve.keys.end(), k.x, [](f32 x, const Vec2& key) { return x < key.x; });
		curve.keys.insert(at, Vec2(k.x, curve.Evaluate(k.x)));
		changed = true;
	}
	if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right) && hoveredKey > 0 && hoveredKey < (int)curve.keys.size() - 1)
	{
		curve.keys.erase(curve.keys.begin() + hoveredKey);
		changed = true;
		hoveredKey = -1;
	}
	storage->SetInt(dragKey, dragging);

	for (SizeType i = 0; i < curve.keys.size(); ++i)
	{
		const ImVec2 s = toScreen(curve.keys[i]);
		const bool hot = (int)i == hoveredKey || (int)i == dragging;
		draw->AddCircleFilled(s, hot ? 5.5f : 4.0f, hot ? IM_COL32(255, 220, 120, 255) : IM_COL32(230, 230, 230, 255));
	}
	if (hovered && dragging < 0)
		ImGui::SetTooltip("Drag keys; double-click to add one; right-click one to remove it");
	ImGui::PopID();
	return changed;
}

bool ParticleInspector::GradientField(const char* label, ParticleGradient& gradient)
{
	ImGui::PushID(label);
	bool changed = false;
	if (gradient.times.empty())
	{
		gradient.times = { 0.0f };
		gradient.colors = { Vec4(1, 1, 1, 1) };
	}

	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(label);

	const ImVec2 size(ImGui::GetContentRegionAvail().x, 22.0f);
	const ImVec2 p0 = ImGui::GetCursorScreenPos();
	const ImVec2 p1(p0.x + size.x, p0.y + size.y);
	ImGui::InvisibleButton("##bar", ImVec2(size.x, size.y + 12.0f), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
	const bool hovered = ImGui::IsItemHovered();
	ImDrawList* draw = ImGui::GetWindowDrawList();

	// A checkerboard under the bar, so alpha shows.
	const float cell = size.y * 0.5f;
	for (int cx = 0; cx * cell < size.x; ++cx)
		for (int cy = 0; cy < 2; ++cy)
			draw->AddRectFilled(ImVec2(p0.x + cx * cell, p0.y + cy * cell), ImVec2(Math::Min(p1.x, p0.x + (cx + 1) * cell), p0.y + (cy + 1) * cell),
				((cx + cy) & 1) ? IM_COL32(90, 90, 90, 255) : IM_COL32(150, 150, 150, 255));
	const int steps = 32;
	for (int i = 0; i < steps; ++i)
	{
		const f32 a = i / (f32)steps, b = (i + 1) / (f32)steps;
		draw->AddRectFilledMultiColor(ImVec2(p0.x + a * size.x, p0.y), ImVec2(p0.x + b * size.x, p1.y),
			ToU32(gradient.Evaluate(a)), ToU32(gradient.Evaluate(b)), ToU32(gradient.Evaluate(b)), ToU32(gradient.Evaluate(a)));
	}
	draw->AddRect(p0, p1, ImGui::GetColorU32(ImGuiCol_Border));

	ImGuiStorage* storage = ImGui::GetStateStorage();
	const ImGuiID selKey = ImGui::GetID("##selected");
	const ImGuiID dragKey = ImGui::GetID("##dragging");
	int selected = Math::Min(storage->GetInt(selKey, 0), (int)gradient.times.size() - 1);
	bool dragging = storage->GetBool(dragKey, false);
	const ImVec2 mouse = ImGui::GetIO().MousePos;

	int hoveredKey = -1;
	for (SizeType i = 0; i < gradient.times.size(); ++i)
	{
		const float x = p0.x + gradient.times[i] * size.x;
		if (std::fabs(mouse.x - x) < 6 && mouse.y >= p1.y - 2 && mouse.y <= p1.y + 12)
			hoveredKey = (int)i;
	}
	if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && hoveredKey >= 0)
	{
		selected = hoveredKey;
		dragging = true;
	}
	if (dragging)
	{
		if (ImGui::IsMouseDown(ImGuiMouseButton_Left) && selected >= 0)
		{
			const f32 t = Math::Clamp((mouse.x - p0.x) / size.x, 0.0f, 1.0f);
			if (t != gradient.times[selected])
			{
				gradient.times[selected] = t;
				changed = true;
				// Keep the keys in time order, the selection following its key.
				while (selected > 0 && gradient.times[selected] < gradient.times[selected - 1])
				{
					std::swap(gradient.times[selected], gradient.times[selected - 1]);
					std::swap(gradient.colors[selected], gradient.colors[selected - 1]);
					--selected;
				}
				while (selected + 1 < (int)gradient.times.size() && gradient.times[selected] > gradient.times[selected + 1])
				{
					std::swap(gradient.times[selected], gradient.times[selected + 1]);
					std::swap(gradient.colors[selected], gradient.colors[selected + 1]);
					++selected;
				}
			}
		}
		else
			dragging = false;
	}
	if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && hoveredKey < 0)
	{
		const f32 t = Math::Clamp((mouse.x - p0.x) / size.x, 0.0f, 1.0f);
		const Vec4 color = gradient.Evaluate(t);
		SizeType at = 0;
		while (at < gradient.times.size() && gradient.times[at] < t)
			++at;
		gradient.times.insert(gradient.times.begin() + at, t);
		gradient.colors.insert(gradient.colors.begin() + at, color);
		selected = (int)at;
		changed = true;
	}
	if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right) && hoveredKey >= 0 && gradient.times.size() > 1)
	{
		gradient.times.erase(gradient.times.begin() + hoveredKey);
		gradient.colors.erase(gradient.colors.begin() + hoveredKey);
		selected = Math::Min(selected, (int)gradient.times.size() - 1);
		changed = true;
		hoveredKey = -1;
	}

	for (SizeType i = 0; i < gradient.times.size(); ++i)
	{
		const float x = p0.x + gradient.times[i] * size.x;
		const bool sel = (int)i == selected;
		const ImVec2 a(x, p1.y + 1), b(x - 5, p1.y + 10), c(x + 5, p1.y + 10);
		draw->AddTriangleFilled(a, b, c, ToU32(Vec4(gradient.colors[i].x, gradient.colors[i].y, gradient.colors[i].z, 1)));
		draw->AddTriangle(a, b, c, sel ? IM_COL32(255, 220, 120, 255) : ((int)i == hoveredKey ? IM_COL32(255, 255, 255, 255) : IM_COL32(20, 20, 20, 255)), sel ? 2.0f : 1.0f);
	}
	if (hovered && !dragging)
		ImGui::SetTooltip("Click a key to edit it, drag it along; double-click to add one; right-click one to remove it");

	storage->SetInt(selKey, selected);
	storage->SetBool(dragKey, dragging);

	if (selected >= 0 && selected < (int)gradient.colors.size())
	{
		ImGui::SetNextItemWidth(-FLT_MIN);
		changed |= ImGui::ColorEdit4("##key", &gradient.colors[selected].x, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf);
	}
	ImGui::PopID();
	return changed;
}

ParticleEffect ParticleInspector::MakeStarter()
{
	ParticleEffect effect;
	ParticleEmitter e;
	e.name = "Sparks";
	e.rate = 25.0f;
	e.lifetime = ParticleRange(0.8f, 1.4f);
	e.speed = ParticleRange(0.6f, 1.4f);
	e.size = ParticleRange(0.08f, 0.16f);
	e.startColor = Vec4(1.0f, 0.75f, 0.35f, 1.0f);
	e.startColorAlt = Vec4(1.0f, 0.45f, 0.15f, 1.0f);
	e.colorOverLife.times = { 0.0f, 0.7f, 1.0f };
	e.colorOverLife.colors = { Vec4(1, 1, 1, 1), Vec4(1, 0.8f, 0.6f, 0.8f), Vec4(1, 0.5f, 0.3f, 0) };
	e.sizeOverLife = ParticleCurve::Line(1.0f, 0.3f);
	e.gravity = 0.5f;
	e.drag = 0.5f;
	e.noiseStrength = 0.6f;
	effect.emitters.push_back(e);
	return effect;
}

static bool InspectEmitter(ParticleEmitter& e)
{
	bool changed = false;

	if (ImGui::TreeNodeEx("Timing", ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth))
	{
		Row("Duration"); changed |= ImGui::DragFloat("##duration", &e.duration, 0.05f, 0.01f, 600.0f, "%.2f s");
		Row("Start delay"); changed |= ImGui::DragFloat("##delay", &e.startDelay, 0.01f, 0.0f, 60.0f, "%.2f s");
		changed |= ImGui::Checkbox("Loop", &e.loop);
		ImGui::SameLine();
		ImGui::BeginDisabled(!e.loop);
		changed |= ImGui::Checkbox("Prewarm", &e.prewarm);
		Tooltip("Starts as if a whole cycle had already run (a fire already burning)");
		ImGui::EndDisabled();
		Row("Max particles");
		int max = (int)e.maxParticles;
		if (ImGui::DragInt("##max", &max, 1.0f, 1, 20000))
		{
			e.maxParticles = (u32)Math::Max(1, max);
			changed = true;
		}
		Row("Space"); changed |= EnumCombo("##space", e.space);
		Tooltip("WORLD: particles stay where they were born when the object moves (trails, smoke).\nLOCAL: they move with it (an aura, a flame).");
		Row("Seed");
		int seed = (int)e.seed;
		if (ImGui::DragInt("##seed", &seed, 1.0f, 0, INT_MAX))
		{
			e.seed = (u32)Math::Max(0, seed);
			changed = true;
		}
		Tooltip("0: different every time it plays. Any other number: the same every time.");
		ImGui::TreePop();
	}

	if (ImGui::TreeNodeEx("Emission", ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth))
	{
		Row("Rate"); changed |= ImGui::DragFloat("##rate", &e.rate, 0.5f, 0.0f, 10000.0f, "%.1f / s");
		Row("Rate per metre"); changed |= ImGui::DragFloat("##ratePerMeter", &e.ratePerMeter, 0.1f, 0.0f, 1000.0f, "%.1f / m");
		Tooltip("Particles for each metre the object moves: trails");
		ImGui::TextDisabled("Bursts");
		i32 remove = -1;
		for (SizeType i = 0; i < e.bursts.size(); ++i)
		{
			ParticleBurst& b = e.bursts[i];
			ImGui::PushID((int)i);
			const float w = (ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.x * 4) / 4.0f;
			ImGui::SetNextItemWidth(w); changed |= ImGui::DragFloat("##time", &b.time, 0.01f, 0.0f, 600.0f, "at %.2f s");
			ImGui::SameLine(); ImGui::SetNextItemWidth(w); changed |= ImGui::DragInt("##count", &b.count, 0.5f, 0, 10000, "%d");
			Tooltip("Particles");
			ImGui::SameLine(); ImGui::SetNextItemWidth(w); changed |= ImGui::DragInt("##cycles", &b.cycles, 0.1f, 1, 1000, "x%d");
			Tooltip("Times it fires");
			ImGui::SameLine(); ImGui::SetNextItemWidth(w);
			ImGui::BeginDisabled(b.cycles <= 1);
			changed |= ImGui::DragFloat("##interval", &b.interval, 0.01f, 0.0f, 60.0f, "every %.2f s");
			ImGui::EndDisabled();
			ImGui::SameLine();
			if (ImGui::Button(ICON_FA_MINUS, ImVec2(ImGui::GetFrameHeight(), 0)))
				remove = (i32)i;
			ImGui::PopID();
		}
		if (remove >= 0)
		{
			e.bursts.erase(e.bursts.begin() + remove);
			changed = true;
		}
		if (ImGui::SmallButton(ICON_FA_PLUS " Burst"))
		{
			e.bursts.push_back(ParticleBurst());
			changed = true;
		}
		ImGui::TreePop();
	}

	if (ImGui::TreeNodeEx("Shape", ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth))
	{
		Row("Shape"); changed |= EnumCombo("##shape", e.shape);
		if (e.shape == ParticleShape::BOX)
		{
			Row("Size"); changed |= ImGui::DragFloat3("##box", &e.boxSize.x, 0.01f, 0.0f, 1000.0f, "%.2f");
		}
		else if (e.shape != ParticleShape::POINT)
		{
			Row("Radius"); changed |= ImGui::DragFloat("##radius", &e.radius, 0.01f, 0.0f, 1000.0f, "%.2f m");
		}
		if (e.shape == ParticleShape::CONE)
		{
			Row("Angle"); changed |= ImGui::DragFloat("##angle", &e.angle, 0.25f, 0.0f, 89.0f, "%.1f deg");
		}
		if (e.shape != ParticleShape::POINT)
		{
			changed |= ImGui::Checkbox("From the surface", &e.fromSurface);
			Tooltip("Start on the shape's edge instead of anywhere inside it");
		}
		Row("Random direction"); changed |= ImGui::SliderFloat("##randomDir", &e.randomDirection, 0.0f, 1.0f, "%.2f");
		Row("Offset"); changed |= ImGui::DragFloat3("##offset", &e.shapeOffset.x, 0.01f, -1000.0f, 1000.0f, "%.2f");
		Row("Rotation"); changed |= ImGui::DragFloat3("##rotation", &e.shapeRotation.x, 0.5f, -360.0f, 360.0f, "%.0f");
		ImGui::TreePop();
	}

	if (ImGui::TreeNodeEx("Start", ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth))
	{
		changed |= ParticleInspector::RangeField("Lifetime", e.lifetime, 0.01f, 0.01f, 600.0f, "%.2f s");
		changed |= ParticleInspector::RangeField("Speed", e.speed, 0.02f, -1000.0f, 1000.0f, "%.2f m/s");
		changed |= ParticleInspector::RangeField("Size", e.size, 0.005f, 0.0f, 100.0f, "%.3f m");
		changed |= ParticleInspector::RangeField("Rotation", e.rotation, 0.5f, -360.0f, 360.0f, "%.0f deg");
		changed |= ParticleInspector::RangeField("Spin", e.angularVelocity, 1.0f, -3600.0f, 3600.0f, "%.0f deg/s");
		Row("Colour");
		const float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
		ImGui::SetNextItemWidth(half);
		changed |= ImGui::ColorEdit4("##color", &e.startColor.x, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf);
		ImGui::SameLine();
		ImGui::SetNextItemWidth(half);
		changed |= ImGui::ColorEdit4("##colorAlt", &e.startColorAlt.x, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf);
		Tooltip("Each particle gets a random mix of the two colours (the same twice: one colour)");
		Row("Inherit velocity"); changed |= ImGui::SliderFloat("##inherit", &e.inheritVelocity, 0.0f, 1.0f, "%.2f");
		Tooltip("How much of the object's own velocity particles take with them (WORLD space)");
		ImGui::TreePop();
	}

	if (ImGui::TreeNodeEx("Over its life", ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth))
	{
		changed |= ParticleInspector::GradientField("Colour", e.colorOverLife);
		changed |= ParticleInspector::CurveField("Size", e.sizeOverLife, 0.0f, 2.0f);
		changed |= ParticleInspector::CurveField("Speed", e.speedOverLife, 0.0f, 2.0f);
		Row("Gravity"); changed |= ImGui::DragFloat("##gravity", &e.gravity, 0.05f, -100.0f, 100.0f, "%.2f m/s2");
		Tooltip("Along world Y: negative falls, positive rises (heat, smoke)");
		Row("Force"); changed |= ImGui::DragFloat3("##force", &e.force.x, 0.05f, -100.0f, 100.0f, "%.2f");
		Tooltip("A constant push, m/s2 (wind)");
		Row("Drag"); changed |= ImGui::DragFloat("##drag", &e.drag, 0.01f, 0.0f, 20.0f, "%.2f");
		Row("Noise"); changed |= ImGui::DragFloat("##noise", &e.noiseStrength, 0.01f, 0.0f, 100.0f, "%.2f");
		Tooltip("Turbulence: a smooth random push");
		ImGui::BeginDisabled(e.noiseStrength == 0.0f);
		Row("Noise frequency"); changed |= ImGui::DragFloat("##noiseFreq", &e.noiseFrequency, 0.01f, 0.01f, 50.0f, "%.2f");
		ImGui::EndDisabled();
		ImGui::TreePop();
	}

	if (ImGui::TreeNodeEx("Rendering", ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth))
	{
		Row("Draw as"); changed |= EnumCombo("##renderMode", e.renderMode);
		Row("Material"); changed |= InspectorView::MaterialSlot("##material", e.material);
		ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
		if (e.material)
			ImGui::TextWrapped("The material's shader decides whether they're lit and how they blend.");
		else if (e.renderMode == ParticleRenderMode::MESH)
			ImGui::TextWrapped("Mesh particles need a material.");
		else
			ImGui::TextWrapped("No material: the built-in soft dots.");
		ImGui::PopStyleColor();
		if (!e.material && e.renderMode != ParticleRenderMode::MESH)
		{
			changed |= ImGui::Checkbox("Glow (additive)", &e.additive);
		}
		if (e.renderMode == ParticleRenderMode::MESH)
		{
			Row("Mesh"); changed |= InspectorView::MeshSlot("##mesh", e.mesh);
			changed |= ImGui::Checkbox("Random 3D rotation", &e.randomRotation3D);
			ImGui::SameLine();
			changed |= ImGui::Checkbox("Cast shadows", &e.castShadows);
			Row("Colour tint"); changed |= ImGui::SliderFloat("##tint", &e.meshTint, 0.0f, 1.0f, "%.2f");
			Tooltip("How far the particle's colour replaces the material's (the model highlight)");
		}
		else
		{
			if (e.renderMode == ParticleRenderMode::STRETCHED)
			{
				Row("Stretch"); changed |= ImGui::DragFloat("##stretch", &e.stretch, 0.005f, 0.0f, 10.0f, "%.3f s");
				Tooltip("Extra length per m/s of speed");
			}
			Row("Flipbook");
			int grid[2] = { e.flipbookColumns, e.flipbookRows };
			if (ImGui::DragInt2("##flipbook", grid, 0.1f, 1, 64, "%d"))
			{
				e.flipbookColumns = Math::Max(1, grid[0]);
				e.flipbookRows = Math::Max(1, grid[1]);
				changed = true;
			}
			Tooltip("The texture as columns x rows frames, row by row from the top left");
			if (e.flipbookColumns * e.flipbookRows > 1)
			{
				Row("Frames per second"); changed |= ImGui::DragFloat("##fps", &e.flipbookFps, 0.1f, 0.0f, 120.0f, "%.1f");
				Tooltip("0: the frames play once over each particle's life");
				changed |= ImGui::Checkbox("Start on a random frame", &e.flipbookRandomFrame);
			}
		}
		ImGui::TreePop();
	}
	return changed;
}

bool ParticleInspector::InspectEffect(ParticleEffect& effect)
{
	bool changed = false;
	i32 remove = -1, moveUp = -1, duplicate = -1;
	for (SizeType i = 0; i < effect.emitters.size(); ++i)
	{
		ParticleEmitter& e = effect.emitters[i];
		ImGui::PushID((int)i);
		changed |= ImGui::Checkbox("##enabled", &e.enabled);
		Tooltip("Enabled");
		ImGui::SameLine();
		const String header = e.name + "###emitter";
		const bool open = ImGui::CollapsingHeader(header.c_str(), ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_AllowOverlap);
		if (ImGui::BeginPopupContextItem())
		{
			if (ImGui::MenuItem(ICON_FA_CLONE "  Duplicate")) duplicate = (i32)i;
			if (ImGui::MenuItem(ICON_FA_ARROW_UP "  Move up", nullptr, false, i > 0)) moveUp = (i32)i;
			if (ImGui::MenuItem(ICON_FA_TRASH "  Remove")) remove = (i32)i;
			ImGui::EndPopup();
		}
		if (open)
		{
			ImGui::Indent(8);
			Row("Name");
			changed |= ImGui::InputText("##name", &e.name);
			ImGui::BeginDisabled(!e.enabled);
			changed |= InspectEmitter(e);
			ImGui::EndDisabled();
			ImGui::Unindent(8);
			ImGui::Spacing();
		}
		ImGui::PopID();
	}
	if (duplicate >= 0)
	{
		ParticleEmitter copy = effect.emitters[duplicate];
		copy.name += " copy";
		effect.emitters.insert(effect.emitters.begin() + duplicate + 1, copy);
		changed = true;
	}
	else if (moveUp > 0)
	{
		std::swap(effect.emitters[moveUp], effect.emitters[moveUp - 1]);
		changed = true;
	}
	else if (remove >= 0)
	{
		effect.emitters.erase(effect.emitters.begin() + remove);
		changed = true;
	}

	ImGui::Spacing();
	if (ImGui::Button(ICON_FA_PLUS "  Add Emitter", ImVec2(ImGui::GetContentRegionAvail().x, 0)))
	{
		ParticleEmitter e = effect.emitters.empty() ? MakeStarter().emitters[0] : ParticleEmitter();
		e.name = "Emitter " + std::to_string(effect.emitters.size() + 1);
		effect.emitters.push_back(e);
		changed = true;
	}
	ImGui::TextDisabled("Right-click an emitter's header to duplicate, move or remove it.");
	return changed;
}

void ParticleInspector::ShapeOutline(const ParticleEmitter& e, const Mat4& world, List<Vec3>& lines)
{
	const Quat rot = Quat::Euler(e.shapeRotation.x, e.shapeRotation.y, e.shapeRotation.z);
	auto put = [&](const Vec3& p)
		{
			const Vec3 q = rot * p + e.shapeOffset;
			const f32* d = world.data;
			lines.push_back(Vec3(d[0] * q.x + d[4] * q.y + d[8] * q.z + d[12], d[1] * q.x + d[5] * q.y + d[9] * q.z + d[13], d[2] * q.x + d[6] * q.y + d[10] * q.z + d[14]));
		};
	auto circle = [&](f32 r, f32 y, int axis)
		{
			const int n = 32;
			for (int i = 0; i < n; ++i)
			{
				const f32 a = 2.0f * PI * i / n, b = 2.0f * PI * (i + 1) / n;
				Vec3 pa, pb;
				if (axis == 1) { pa = Vec3(std::cos(a) * r, y, std::sin(a) * r); pb = Vec3(std::cos(b) * r, y, std::sin(b) * r); }
				else if (axis == 0) { pa = Vec3(y, std::cos(a) * r, std::sin(a) * r); pb = Vec3(y, std::cos(b) * r, std::sin(b) * r); }
				else { pa = Vec3(std::cos(a) * r, std::sin(a) * r, y); pb = Vec3(std::cos(b) * r, std::sin(b) * r, y); }
				put(pa); put(pb);
			}
		};
	const f32 r = Math::Max(0.0f, e.radius);
	switch ((ParticleShape::Value)e.shape)
	{
	case ParticleShape::POINT:
	{
		const f32 s = 0.1f;
		put(Vec3(-s, 0, 0)); put(Vec3(s, 0, 0));
		put(Vec3(0, -s, 0)); put(Vec3(0, s, 0));
		put(Vec3(0, 0, -s)); put(Vec3(0, 0, s));
		break;
	}
	case ParticleShape::SPHERE:
		circle(r, 0, 0); circle(r, 0, 1); circle(r, 0, 2);
		break;
	case ParticleShape::HEMISPHERE:
	{
		circle(r, 0, 1);
		const int n = 16;
		for (int k = 0; k < 2; ++k)
			for (int i = 0; i < n; ++i)
			{
				const f32 a = PI * i / n, b = PI * (i + 1) / n;
				if (k == 0) { put(Vec3(std::cos(a) * r, std::sin(a) * r, 0)); put(Vec3(std::cos(b) * r, std::sin(b) * r, 0)); }
				else { put(Vec3(0, std::sin(a) * r, std::cos(a) * r)); put(Vec3(0, std::sin(b) * r, std::cos(b) * r)); }
			}
		break;
	}
	case ParticleShape::CONE:
	{
		// The base, and a ring a metre along at the spread.
		const f32 h = 1.0f;
		const f32 top = r + std::tan(Math::Clamp(e.angle, 0.0f, 89.0f) * PI / 180.0f) * h;
		circle(Math::Max(r, 0.001f), 0, 1);
		circle(top, h, 1);
		for (int i = 0; i < 4; ++i)
		{
			const f32 a = PI * 0.5f * i;
			put(Vec3(std::cos(a) * r, 0, std::sin(a) * r));
			put(Vec3(std::cos(a) * top, h, std::sin(a) * top));
		}
		break;
	}
	case ParticleShape::BOX:
	{
		const Vec3 h = e.boxSize * 0.5f;
		const Vec3 c[8] = { Vec3(-h.x, -h.y, -h.z), Vec3(h.x, -h.y, -h.z), Vec3(h.x, -h.y, h.z), Vec3(-h.x, -h.y, h.z),
							Vec3(-h.x, h.y, -h.z), Vec3(h.x, h.y, -h.z), Vec3(h.x, h.y, h.z), Vec3(-h.x, h.y, h.z) };
		const int edges[12][2] = { {0,1},{1,2},{2,3},{3,0},{4,5},{5,6},{6,7},{7,4},{0,4},{1,5},{2,6},{3,7} };
		for (auto& edge : edges) { put(c[edge[0]]); put(c[edge[1]]); }
		break;
	}
	case ParticleShape::CIRCLE:
		circle(Math::Max(r, 0.001f), 0, 1);
		break;
	}
}
