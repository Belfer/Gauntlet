#include "gauntlet/editor/views/console_view.hpp"

#include <gauntlet/engine/core/macros.hpp>
#include <gauntlet/engine/core/data.hpp>

#include <imgui.h>
#include <imgui_internal.h>
#include <IconsFontAwesome5.h>

#include <algorithm>
#include <cctype>

// Which levels are shown, kept per user. Debug is off: it is the engine's chatter.
static bool g_show[4] = { false, true, true, true };
static char g_filter[128] = {};
static bool g_initialized = false;

static const char* const LEVEL_KEYS[4] = { "Console Show Debug", "Console Show Info", "Console Show Warnings", "Console Show Errors" };

static ImVec4 LevelColor(LogLevel level)
{
	switch (level)
	{
	case LogLevel::LOG_DEBUG: return ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
	case LogLevel::LOG_WARNING: return ImVec4(0.95f, 0.75f, 0.25f, 1.0f);
	case LogLevel::LOG_ERROR: return ImVec4(0.95f, 0.38f, 0.35f, 1.0f);
	default: return ImGui::GetStyleColorVec4(ImGuiCol_Text);
	}
}

static const char* LevelIcon(LogLevel level)
{
	switch (level)
	{
	case LogLevel::LOG_DEBUG: return ICON_FA_BUG;
	case LogLevel::LOG_WARNING: return ICON_FA_EXCLAMATION_TRIANGLE;
	case LogLevel::LOG_ERROR: return ICON_FA_TIMES_CIRCLE;
	default: return ICON_FA_INFO_CIRCLE;
	}
}

static bool ContainsNoCase(const String& text, const String& lowerNeedle)
{
	if (lowerNeedle.empty())
		return true;
	String lower = text;
	std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return (char)std::tolower(c); });
	return lower.find(lowerNeedle) != String::npos;
}

// A level toggle: its icon and how many entries it has; dim when hidden.
static void LevelToggle(int level, SizeType count, const char* tip)
{
	const LogLevel l = (LogLevel)level;
	ImGui::PushStyleColor(ImGuiCol_Text, g_show[level] ? LevelColor(l) : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
	ImGui::PushStyleColor(ImGuiCol_Button, g_show[level] ? ImGui::GetStyleColorVec4(ImGuiCol_FrameBg) : ImVec4(0, 0, 0, 0));
	char label[48];
	snprintf(label, sizeof(label), "%s %u##level%d", LevelIcon(l), (unsigned)count, level);
	if (ImGui::SmallButton(label))
	{
		g_show[level] = !g_show[level];
		Data::SetBool(LEVEL_KEYS[level], g_show[level], DataTarget::EDITOR);
	}
	ImGui::PopStyleColor(2);
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
		ImGui::SetTooltip("%s (click to %s)", tip, g_show[level] ? "hide" : "show");
	ImGui::SameLine();
}

void ConsoleView::Present(bool& show)
{
	if (!g_initialized)
	{
		g_initialized = true;
		static const char* const tips[4] = { "Debug messages", "Info messages", "Warnings", "Errors" };
		for (int i = 0; i < 4; ++i)
		{
			Data::Declare<bool>(LEVEL_KEYS[i], g_show[i], DataTarget::EDITOR, String("Whether the console shows ") + tips[i] + ".");
			g_show[i] = Data::GetBool(LEVEL_KEYS[i], g_show[i], DataTarget::EDITOR);
		}
	}

	ImGui::SetNextWindowSize(ImVec2(520, 600), ImGuiCond_FirstUseEver);
	ImGui::Begin(ICON_FA_TERMINAL "  Console###Console", &show, ImGuiWindowFlags_NoCollapse);

	SizeType entryCount = 0;
	LogEntry* entries = Log::GetLogs(entryCount);
	SizeType counts[4] = {};
	for (SizeType i = 0; i < entryCount; ++i)
		counts[(int)entries[i].level] += entries[i].count;

	// Toolbar: clear, copy, the level toggles and a filter.
	if (ImGui::SmallButton(ICON_FA_TRASH "  Clear"))
		Log::Clear();
	ImGui::SameLine();
	const bool copy = ImGui::SmallButton(ICON_FA_COPY "  Copy");
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
		ImGui::SetTooltip("Copies the messages shown");
	ImGui::SameLine(0, ImGui::GetStyle().ItemSpacing.x * 3);
	LevelToggle(3, counts[3], "Errors");
	LevelToggle(2, counts[2], "Warnings");
	LevelToggle(1, counts[1], "Info messages");
	LevelToggle(0, counts[0], "Debug messages");
	ImGui::SetNextItemWidth(std::max(ImGui::GetFontSize() * 6, ImGui::GetContentRegionAvail().x));
	ImGui::InputTextWithHint("##filter", ICON_FA_FILTER "  Filter", g_filter, sizeof(g_filter));
	ImGui::Separator();

	String needle = g_filter;
	std::transform(needle.begin(), needle.end(), needle.begin(), [](unsigned char c) { return (char)std::tolower(c); });

	List<SizeType> shown;
	shown.reserve(entryCount);
	for (SizeType i = 0; i < entryCount; ++i)
	{
		const auto& entry = entries[i];
		if (g_show[(int)entry.level] && (ContainsNoCase(entry.message, needle) || ContainsNoCase(entry.source, needle)))
			shown.push_back(i);
	}

	if (copy)
	{
		String text;
		for (SizeType i : shown)
		{
			text += entries[i].message;
			if (entries[i].count > 1)
				text += " (x" + std::to_string(entries[i].count) + ")";
			text += "\n";
		}
		ImGui::SetClipboardText(text.c_str());
	}

	if (ImGui::BeginChild("##log", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar))
	{
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6, 2));
		const float timeW = ImGui::CalcTextSize("0000.00").x;
		ImGuiListClipper clipper;
		clipper.Begin((int)shown.size());
		while (clipper.Step())
		{
			for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row)
			{
				const auto& entry = entries[shown[row]];
				ImGui::PushID(row);
				ImGui::TextDisabled("%7.2f", entry.time);
				ImGui::SameLine(timeW + ImGui::GetStyle().ItemSpacing.x * 2);
				ImGui::PushStyleColor(ImGuiCol_Text, LevelColor(entry.level));
				ImGui::TextUnformatted(LevelIcon(entry.level));
				ImGui::SameLine();
				ImGui::TextUnformatted(entry.message.c_str());
				ImGui::PopStyleColor();
				if (ImGui::IsItemHovered() && !entry.source.empty())
					ImGui::SetTooltip("%s", entry.source.c_str());
				if (ImGui::BeginPopupContextItem("##line"))
				{
					if (ImGui::MenuItem(ICON_FA_COPY "  Copy line"))
						ImGui::SetClipboardText(entry.message.c_str());
					ImGui::EndPopup();
				}
				if (entry.count > 1)
				{
					ImGui::SameLine();
					ImGui::TextDisabled("x%u", entry.count);
				}
				ImGui::PopID();
			}
		}
		ImGui::PopStyleVar();

		// Follow new messages while scrolled to the bottom.
		if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY())
			ImGui::SetScrollHereY(1.0f);
	}
	ImGui::EndChild();

	ImGui::End();
}
