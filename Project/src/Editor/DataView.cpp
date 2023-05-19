#include "Editor/DataView.hpp"
#include "Engine/Data.hpp"
#include "Engine/File.hpp"
#include <imgui.h>
#include <imgui_internal.h>
#include <misc/cpp/imgui_stdlib.h>
#include <IconsFontAwesome5.h>
#include <vector>
#include <unordered_map>
#include <algorithm>

using namespace Engine;
using namespace Editor;

//std::vector<DataMap> history;
//int historyStackPointer;

std::unordered_map<DataTarget, bool, DataTarget::Hash> edited;

static bool HasChages()
{
	return edited[DataTarget::DEBUG] || edited[DataTarget::GAME] || edited[DataTarget::SYSTEM];
}

static inline float saturate(float f) { return (f < 0.0f) ? 0.0f : (f > 1.0f) ? 1.0f : f; }
static inline uint32_t f32_to_uint8(float val) { return (uint32_t)(saturate(val) * 255.0f + 0.5f); }

static uint32_t EncodeColor(ImVec4 color)
{
	ImU32 out;
	out = (f32_to_uint8(color.x)) << 24;
	out |= (f32_to_uint8(color.y)) << 16;
	out |= (f32_to_uint8(color.z)) << 8;
	out |= (f32_to_uint8(color.w)) << 0;
	return out;
}

static ImVec4 DecodeColor(uint32_t color)
{
	float s = 1.0f / 255.0f;
	return ImVec4(
		((color >> 24) & 0xFF) * s,
		((color >> 16) & 0xFF) * s,
		((color >> 8) & 0xFF) * s,
		((color >> 0) & 0xFF) * s);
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
	if (ImGui::IsItemHovered())// && GImGui->HoveredIdTimer > 0.6f)
	{
		ImGui::BeginTooltip();
		ImGui::SetTooltip("%s", tooltip);
		ImGui::EndTooltip();
	}
}

//template <typename T>
//static void InspectEntryVal(const std::string& name, T& val, bool& edited);
//
//template <>
//static void InspectEntryVal<double>(const std::string& name, double& val, bool& edited)
//{
//	float flt = (float)val;
//	edited = ImGui::DragFloat(name.c_str(), &flt, 0.01f);
//	val = flt;
//}

static bool InspectEntry(const DataRecord& record)
{
	bool edited = false;

	//switch (record.type)
	//{
	//case DataType::DOUBLE:
	//	InspectEntryVal(itr.first.c_str(), itr.second.val_double, edited);
	//	break;
	//}

	{
		//auto val = std::get_if<bool>(&itr.second.value);
		//if (val)
		//{
		//	edited = ImGui::Checkbox(itr.first.c_str(), val);
		//	set(itr.first, *val, itr.second.type, itr.second.active);
		//}
	}

	{
		//auto val = std::get_if<uint32_t>(&itr.second.value);
		//if (val)
		//{
		//	ImVec4 vec = color_convert(*val);
		//	edited = ImGui::ColorEdit4(itr.first.c_str(), &vec.x);
		//	*val = color_convert(vec);
		//	set(itr.first, *val, itr.second.type, itr.second.active);
		//}
	}

	{
		//auto val = std::get_if<string>(&itr.second.value);
		//if (val)
		//{
		//	ImGui::PushItemWidth(0);
		//	edited = ImGui::InputText(itr.first.c_str(), val);
		//	ImGui::PopItemWidth();
		//	set(itr.first, *val, itr.second.type);
		//}
	}

	//if (ImGui::IsItemDeactivatedAfterEdit())
	//{
	//	if (historyStackPointer > 0)
	//	{
	//		history.resize(history.size() - historyStackPointer);
	//		historyStackPointer = 0;
	//	}
	//
	//	DataMap state = Data::GetDataState();
	//	history.push_back(state);
	//}
	//
	//if (!itr.second.active)
	//{
	//	ImGui::SameLine(ImGui::GetWindowWidth() - 40);
	//	ImGui::PushID(itr.first.c_str());
	//	if (ImGui::Button(u8"\xf1f8"))
	//	{
	//		Data::GetDataState().erase(itr.first);
	//	}
	//	ImGui::PopID();
	//}
	
	return edited;
}

static void InspectTarget(const std::string& type_name, ImGuiTextFilter& filter, DataTarget target)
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
			if (ImGui::Button("Save"))
				Data::Save(target);
			if (ted) ImGui::PopStyleColor();
			Tooltip("Save to a file");
			ImGui::SameLine();

			ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.5f, 0.5f, 0.5f, 1.0f));
			ImGui::Text("%s", File::GetPath(Data::GetFilepath(target)).c_str());
			ImGui::PopStyleColor();
		}

		// ImGui::BeginChild("Child", ImVec2(0, -100)); // TODO:Find out how to get the size
		ImGui::BeginChild("Child");

		std::vector<DataRecord> sorted;
		const auto& records = Data::GetRecords();
		for (auto& record : records)
		{
			if (filter.PassFilter(record.name.c_str()) && record.target == target)
				sorted.push_back(record);
		}
		std::sort(sorted.begin(), sorted.end());

		for (const auto& record : sorted)
			ed |= InspectEntry(record);

		ImGui::EndChild();
	}
	else {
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

	//ImGui::BeginDisabled(!(historyStackPointer < history.size() - 1));
	//if (ImGui::Button(ICON_FA_UNDO))
	//{
	//	Undo();
	//}
	//Tooltip("Undo");
	//ImGui::EndDisabled();
	//ImGui::SameLine();
	//
	//ImGui::BeginDisabled(historyStackPointer == 0);
	//if (ImGui::Button(ICON_FA_REDO))
	//{
	//	Redo();
	//}
	//Tooltip("Redo");
	//ImGui::EndDisabled();
	//ImGui::SameLine();

	static ImGuiTextFilter filter;
	filter.Draw(ICON_FA_SEARCH);
	ImGui::SameLine();
	if (ImGui::Button(ICON_FA_TIMES)) {
		filter.Clear();
	}

	//ImGui::BeginChild("Child");
	ImGui::PushItemWidth(80);
	InspectTarget(std::string(ICON_FA_GAMEPAD) + "  Game", filter, DataTarget::GAME);
	InspectTarget(std::string(ICON_FA_USER) + "  Player", filter, DataTarget::PLAYER);
	InspectTarget(std::string(ICON_FA_BUG) + "  Debug", filter, DataTarget::DEBUG);
	InspectTarget(std::string(ICON_FA_COG) + "  System", filter, DataTarget::SYSTEM);
	ImGui::PopItemWidth();
	//ImGui::EndChild();

	ImGui::End();
}