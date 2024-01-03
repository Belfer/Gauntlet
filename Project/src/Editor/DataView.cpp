#include "Editor/DataView.hpp"
#include "Editor/Widgets.hpp"
#include "Engine/Core/Data.hpp"
#include "Engine/Core/File.hpp"
#include "Engine/Containers/List.hpp"
#include "Engine/Containers/HashMap.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <misc/cpp/imgui_stdlib.h>
#include <IconsFontAwesome5.h>
#include <algorithm>

//std::vector<DataMap> history;
//int historyStackPointer;

HashMap<DataTarget, bool> edited;

static bool HasChages()
{
	return edited[DataTarget::DEBUG] || edited[DataTarget::GAME] || edited[DataTarget::SYSTEM];
}

static void Undo()
{
	//if (historyStackPointer < history.size() - 1)
	//	historyStackPointer++;
	//
	//size_t idx = history.size() - 1 - historyStackPointer;
	//if (idx < history.size() && idx >= 0) {
	//	const DataMap& state = history[idx];
	//	Data::SetDataState(state);
	//}
}

static void Redo()
{
	//if (historyStackPointer > 0)
	//	historyStackPointer--;
	//
	//std::size_t idx = history.size() - 1 - historyStackPointer;
	//if (idx < history.size() && idx >= 0) {
	//	const DataMap& state = history[idx];
	//	Data::SetDataState(state);
	//}
}

static void Tooltip(const char* tooltip)
{
	if (ImGui::IsItemHovered() && GImGui->HoveredIdTimer > 0.6f)
	{
		ImGui::BeginTooltip();
		ImGui::SetTooltip("%s", tooltip);
		ImGui::EndTooltip();
	}
}

template <typename T>
static bool InspectStorage(HashMap<String, T>& storage)
{
	bool changed = false;
	for (auto& data : storage)
	{
		if (Widget::Edit(data.key.c_str(), data.value))
		{
			// TODO: Notify change
			changed = true;
		}
	}
	return changed;
}

static bool InspectDatabase(DataTarget target)
{
	bool changed = false;

	auto& database = Data::GetDatabase(target);
	changed |= InspectStorage(database.GetStorage<bool>());
	changed |= InspectStorage(database.GetStorage<int>());
	changed |= InspectStorage(database.GetStorage<unsigned>());
	changed |= InspectStorage(database.GetStorage<float>());
	changed |= InspectStorage(database.GetStorage<double>());
	changed |= InspectStorage(database.GetStorage<String>());
	
	return changed;
}

static void Save(DataTarget target)
{
	Data::Save(target);
	edited[target] = false;
}

static void InspectTarget(const String& type_name, ImGuiTextFilter& filter, DataTarget target)
{
	if (edited[target])
		ImGui::PushStyleColor(ImGuiCol_Text, 0xFFFF5FB9);

	if (ImGui::CollapsingHeader(type_name.c_str()))
	{
		if (edited[target])
			ImGui::PopStyleColor();

		bool& ed = edited[target];
		{
			bool ted = ed;
			if (ted) ImGui::PushStyleColor(ImGuiCol_Button, 0xFF773049);
			if (ImGui::Button("Save")) Save(target);
			if (ted) ImGui::PopStyleColor();
			Tooltip("Save to a file");
			ImGui::SameLine();

			ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.5f, 0.5f, 0.5f, 1.0f));
			ImGui::Text("%s", File::GetPath(Data::GetFilepath(target)).c_str());
			ImGui::PopStyleColor();
		}

		// ImGui::BeginChild("Child", ImVec2(0, -100)); // TODO:Find out how to get the size
		ImGui::BeginChild("Child");

		//std::vector<DataRecord> sorted;
		//const auto& records = Data::GetRecords();
		//for (auto& record : records)
		//{
		//	if (filter.PassFilter(record.name.c_str()) && record.target == target)
		//		sorted.push_back(record);
		//}
		//std::sort(sorted.begin(), sorted.end());

		//for (const auto& record : sorted)
		//	ed |= InspectEntry(record);

		ed |= InspectDatabase(target);

		ImGui::EndChild();
	}
	else
	{
		if (edited[target])
			ImGui::PopStyleColor();
	}
}

void DataView::Inspect(bool& show)
{
	//if (history.empty())
	//{
	//	DataMap state = Data::GetDataState();
	//	history.push_back(state);
	//}

	ImGui::Begin(u8"\U0000f1c0  Data", &show, ImGuiWindowFlags_NoCollapse);

	ImGui::BeginDisabled();// !(historyStackPointer < history.size() - 1));
	if (ImGui::Button(ICON_FA_UNDO))
	{
		Undo();
	}
	Tooltip("Undo");
	ImGui::EndDisabled();
	ImGui::SameLine();
	
	ImGui::BeginDisabled();// historyStackPointer == 0);
	if (ImGui::Button(ICON_FA_REDO))
	{
		Redo();
	}
	Tooltip("Redo");
	ImGui::EndDisabled();
	ImGui::SameLine();

	static ImGuiTextFilter filter;
	filter.Draw(ICON_FA_SEARCH);
	ImGui::SameLine();
	if (ImGui::Button(ICON_FA_TIMES))
	{
		filter.Clear();
	}

	//ImGui::BeginChild("Child");
	ImGui::PushItemWidth(80);
	InspectTarget(String(ICON_FA_COG) + "  System", filter, DataTarget::SYSTEM);
	InspectTarget(String(ICON_FA_GAMEPAD) + "  Game", filter, DataTarget::GAME);
	InspectTarget(String(ICON_FA_CODE) + "  Editor", filter, DataTarget::EDITOR);
	InspectTarget(String(ICON_FA_USER) + "  Player", filter, DataTarget::PLAYER);
	InspectTarget(String(ICON_FA_BUG) + "  Debug", filter, DataTarget::DEBUG);
	ImGui::PopItemWidth();
	//ImGui::EndChild();

	ImGui::End();
}