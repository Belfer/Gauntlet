#include "gauntlet/editor/views/profiler_view.hpp"

#include <gauntlet/engine/core/profiler.hpp>

#include <imgui.h>
#include <implot.h>
#include <IconsFontAwesome5.h>

#include <algorithm>
#include <cstdio>

// The graph stacks each frame's time by category; the tree below it is one frame's call tree.
// Live, the tree follows the latest frame a few times a second so it can be read; click a frame
// in the graph (or Worst) to hold the history still and inspect that frame.

namespace
{
	constexpr int CATEGORIES = (int)ProfileCategory::COUNT;
	constexpr int FIRST_CATEGORY = (int)ProfileCategory::ENGINE;
	constexpr int HISTORY = (int)Profiler::HISTORY;
	constexpr double LIVE_REFRESH = 0.25; // seconds between tree updates while live

	bool s_live = true;
	u64 s_shown = 0;          // frame number the tree shows
	double s_lastRefresh = -1.0;

	// Graph buffers, refilled each draw (no allocation)
	float s_xs[HISTORY];
	float s_zero[HISTORY];
	float s_stack[CATEGORIES][HISTORY];

	ImVec4 CategoryColor(ProfileCategory category)
	{
		return ImGui::ColorConvertU32ToFloat4(Profiler::GetCategoryColor(category));
	}

	// The history index of a frame number, or -1 when it has scrolled out.
	int IndexOf(u64 number)
	{
		const u32 count = Profiler::GetFrameCount();
		if (count == 0)
			return -1;
		const u64 oldest = Profiler::GetFrame(0).number;
		if (number < oldest || number - oldest >= count)
			return -1;
		return (int)(number - oldest);
	}

	void Inspect(int index)
	{
		s_live = false;
		s_shown = Profiler::GetFrame((u32)index).number;
		Profiler::SetPaused(true);
	}

	void GoLive()
	{
		s_live = true;
		s_lastRefresh = -1.0;
		Profiler::SetPaused(false);
	}

	void Swatch(ProfileCategory category)
	{
		const float size = ImGui::GetTextLineHeight() * 0.7f;
		const ImVec2 p = ImGui::GetCursorScreenPos();
		const float pad = (ImGui::GetTextLineHeight() - size) * 0.5f;
		ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(p.x, p.y + pad), ImVec2(p.x + size, p.y + pad + size), Profiler::GetCategoryColor(category), 2.0f);
		ImGui::Dummy(ImVec2(size, ImGui::GetTextLineHeight()));
		ImGui::SameLine(0, ImGui::GetStyle().ItemInnerSpacing.x);
	}

	void DrawGraph(u32 count, int shownIndex)
	{
		for (int i = 0; i < HISTORY; i++)
			s_xs[i] = (float)i;

		float maxMs = 0.0f;
		for (u32 i = 0; i < count; i++)
		{
			const ProfileFrame& frame = Profiler::GetFrame(i);
			float sum = 0.0f;
			for (int c = FIRST_CATEGORY; c < CATEGORIES; c++)
			{
				sum += frame.categoryMs[c];
				s_stack[c][i] = sum;
			}
			maxMs = std::max(maxMs, frame.frameMs);
		}

		const float height = std::max(140.0f, ImGui::GetContentRegionAvail().y * 0.35f);
		if (!ImPlot::BeginPlot("##frames", ImVec2(-1, height), ImPlotFlags_NoLegend | ImPlotFlags_NoMenus | ImPlotFlags_NoBoxSelect | ImPlotFlags_NoMouseText))
			return;

		ImPlot::SetupAxes(nullptr, "ms", ImPlotAxisFlags_NoTickLabels, 0);
		ImPlot::SetupAxisLimits(ImAxis_X1, 0, HISTORY - 1, ImPlotCond_Always);
		ImPlot::SetupAxisLimits(ImAxis_Y1, 0, std::max(20.0, maxMs * 1.1), ImPlotCond_Always);

		for (int c = FIRST_CATEGORY; c < CATEGORIES; c++)
		{
			const ProfileCategory category = (ProfileCategory)c;
			const float* lower = c == FIRST_CATEGORY ? s_zero : s_stack[c - 1];
			ImPlot::PlotShaded(Profiler::GetCategoryName(category), s_xs, lower, s_stack[c], (int)count,
				ImPlotSpec(ImPlotProp_FillColor, Profiler::GetCategoryColor(category), ImPlotProp_FillAlpha, 0.85f));
		}

		// 60 and 30 fps
		static const double budgets[] = { 1000.0 / 60.0, 1000.0 / 30.0 };
		ImPlot::PlotInfLines("##budget", budgets, 2,
			ImPlotSpec(ImPlotProp_LineColor, IM_COL32(255, 255, 255, 70), ImPlotProp_Flags, ImPlotInfLinesFlags_Horizontal));

		if (shownIndex >= 0)
		{
			const double x = shownIndex;
			ImPlot::PlotInfLines("##shown", &x, 1, ImPlotSpec(ImPlotProp_LineColor, IM_COL32(255, 255, 255, 220), ImPlotProp_LineWeight, 1.5f));
		}

		if (ImPlot::IsPlotHovered() && count > 0)
		{
			const int i = std::clamp((int)(ImPlot::GetPlotMousePos().x + 0.5), 0, (int)count - 1);
			const ProfileFrame& frame = Profiler::GetFrame((u32)i);

			ImGui::BeginTooltip();
			ImGui::Text("Frame %llu: %.2f ms", (unsigned long long)frame.number, frame.frameMs);
			for (int c = CATEGORIES - 1; c >= FIRST_CATEGORY; c--)
			{
				if (frame.categoryMs[c] < 0.005f)
					continue;
				Swatch((ProfileCategory)c);
				ImGui::Text("%-10s %6.2f ms", Profiler::GetCategoryName((ProfileCategory)c), frame.categoryMs[c]);
			}
			ImGui::TextDisabled("Click to inspect this frame");
			ImGui::EndTooltip();

			if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
				Inspect(i);
		}

		ImPlot::EndPlot();
	}

	void DrawCategories(u32 count, const ProfileFrame* pShown)
	{
		float avg[CATEGORIES] = {};
		for (u32 i = 0; i < count; i++)
			for (int c = FIRST_CATEGORY; c < CATEGORIES; c++)
				avg[c] += Profiler::GetFrame(i).categoryMs[c];
		if (count > 0)
			for (int c = FIRST_CATEGORY; c < CATEGORIES; c++)
				avg[c] /= (float)count;

		// Wrap the categories over as many lines as the panel needs.
		const float right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
		bool first = true;
		for (int c = FIRST_CATEGORY; c < CATEGORIES; c++)
		{
			const float ms = pShown ? pShown->categoryMs[c] : 0.0f;
			if (avg[c] < 0.005f && ms < 0.005f)
				continue;

			char text[64];
			std::snprintf(text, sizeof(text), "%s %.2f", Profiler::GetCategoryName((ProfileCategory)c), ms);
			const float width = ImGui::GetTextLineHeight() + ImGui::CalcTextSize(text).x + ImGui::GetStyle().ItemSpacing.x * 2.0f;
			if (!first && ImGui::GetItemRectMax().x + width < right)
				ImGui::SameLine(0, ImGui::GetStyle().ItemSpacing.x * 2.0f);
			first = false;

			ImGui::BeginGroup();
			Swatch((ProfileCategory)c);
			ImGui::TextUnformatted(text);
			ImGui::EndGroup();
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("%s: %.2f ms this frame, %.2f ms on average", Profiler::GetCategoryName((ProfileCategory)c), ms, avg[c]);
		}
	}

	void DrawNode(const ProfileNode* nodes, u32 index, f32 frameMs)
	{
		const ProfileNode& node = nodes[index];

		ImGui::TableNextRow();
		ImGui::TableNextColumn();

		ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanAllColumns | ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick;
		if (node.firstChild == 0)
			flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
		if (node.depth < 2)
			ImGui::SetNextItemOpen(true, ImGuiCond_Once);

		ImGui::PushID(node.site);
		Swatch(node.category);
		const bool open = ImGui::TreeNodeEx("##node", flags, "%s", node.site->name);
		ImGui::PopID();
		if (ImGui::IsItemHovered())
			ImGui::SetTooltip("%s\n%s", node.site->name, Profiler::GetCategoryName(node.category));

		ImGui::TableNextColumn();
		ImGui::Text("%.3f", node.totalMs);
		ImGui::TableNextColumn();
		ImGui::Text("%.3f", node.selfMs);
		ImGui::TableNextColumn();
		ImGui::Text("%u", node.calls);
		ImGui::TableNextColumn();
		const float fraction = frameMs > 0.0f ? node.totalMs / frameMs : 0.0f;
		char percent[16];
		std::snprintf(percent, sizeof(percent), "%.1f%%", fraction * 100.0f);
		ImVec4 bar = CategoryColor(node.category);
		bar.w = 0.6f;
		ImGui::PushStyleColor(ImGuiCol_PlotHistogram, bar);
		ImGui::ProgressBar(fraction, ImVec2(-1, ImGui::GetTextLineHeight()), percent);
		ImGui::PopStyleColor();

		if (open && node.firstChild != 0)
		{
			for (u32 child = node.firstChild; child != 0; child = nodes[child].nextSibling)
				DrawNode(nodes, child, frameMs);
			ImGui::TreePop();
		}
	}
}

void ProfilerView::Present(bool& show)
{
	ImGui::Begin(ICON_FA_CHART_PIE "  Profiler###Profiler", &show, ImGuiWindowFlags_NoCollapse);

	const u32 count = Profiler::GetFrameCount();

	// Live: show the latest frame, a few times a second.
	if (s_live && count > 0 && (s_lastRefresh < 0.0 || ImGui::GetTime() - s_lastRefresh >= LIVE_REFRESH))
	{
		s_shown = Profiler::GetFrame(count - 1).number;
		s_lastRefresh = ImGui::GetTime();
	}
	int shownIndex = IndexOf(s_shown);
	if (shownIndex < 0 && count > 0)
	{
		shownIndex = (int)count - 1;
		s_shown = Profiler::GetFrame(count - 1).number;
	}
	const ProfileFrame* pShown = shownIndex >= 0 ? &Profiler::GetFrame((u32)shownIndex) : nullptr;

	// Toolbar
	if (s_live)
	{
		if (ImGui::Button(ICON_FA_PAUSE "  Pause"))
			Inspect((int)count - 1);
	}
	else if (ImGui::Button(ICON_FA_PLAY "  Live"))
	{
		GoLive();
	}
	ImGui::SameLine();
	ImGui::BeginDisabled(count == 0);
	if (ImGui::Button(ICON_FA_EXCLAMATION_TRIANGLE "  Worst frame"))
	{
		int worst = 0;
		for (u32 i = 1; i < count; i++)
			if (Profiler::GetFrame(i).frameMs > Profiler::GetFrame((u32)worst).frameMs)
				worst = (int)i;
		Inspect(worst);
	}
	ImGui::EndDisabled();
	if (ImGui::IsItemHovered())
		ImGui::SetTooltip("Hold the history and inspect its slowest frame");

	ImGui::SameLine();
	float avgMs = 0.0f;
	const u32 recent = std::min<u32>(count, 60);
	for (u32 i = count - recent; i < count; i++)
		avgMs += Profiler::GetFrame(i).frameMs;
	avgMs = recent > 0 ? avgMs / (float)recent : 0.0f;
	ImGui::AlignTextToFramePadding();
	ImGui::Text("%.0f fps  %.2f ms", avgMs > 0.0f ? 1000.0f / avgMs : 0.0f, avgMs);
	if (pShown)
	{
		ImGui::SameLine();
		ImGui::TextDisabled("|  %s frame %llu: %.2f ms%s", s_live ? "Latest" : "Inspecting", (unsigned long long)pShown->number,
			pShown->frameMs, pShown->overflow ? "  (too many scopes, cut short)" : "");
	}

	DrawGraph(count, s_live ? -1 : shownIndex);
	DrawCategories(count, pShown);
	ImGui::Spacing();

	// The shown frame's call tree
	u32 nodeCount = 0;
	const ProfileNode* nodes = shownIndex >= 0 ? Profiler::GetTree((u32)shownIndex, nodeCount) : nullptr;
	if (!nodes)
	{
		ImGui::TextDisabled(count == 0 ? "No frames yet." : "This frame's call tree is no longer kept.");
	}
	else if (ImGui::BeginTable("##tree", 5, ImGuiTableFlags_Resizable | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY))
	{
		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableSetupColumn("Scope", ImGuiTableColumnFlags_WidthStretch | ImGuiTableColumnFlags_NoHide);
		ImGui::TableSetupColumn("Total ms", ImGuiTableColumnFlags_WidthFixed, 70.0f);
		ImGui::TableSetupColumn("Self ms", ImGuiTableColumnFlags_WidthFixed, 70.0f);
		ImGui::TableSetupColumn("Calls", ImGuiTableColumnFlags_WidthFixed, 50.0f);
		ImGui::TableSetupColumn("Of frame", ImGuiTableColumnFlags_WidthFixed, 110.0f);
		ImGui::TableHeadersRow();
		DrawNode(nodes, 0, nodes[0].totalMs);
		ImGui::EndTable();
	}

	ImGui::End();
}
