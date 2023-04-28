#include "Engine/Profiler.hpp"

#include "Engine/Time.hpp"

#include <imgui.h>
#include <fmt/core.h>

#include <map>

namespace Engine
{
	struct Timestamp
	{
		Timer timer;
		float average = 0.0f;
	};

	static std::map<std::string, Timestamp> s_timestamps;

	void Profiler::Start(const std::string& name)
	{
		auto& ts = s_timestamps[name];
		ts.timer.Start();
	}

	void Profiler::End(const std::string& name)
	{
		auto& ts = s_timestamps[name];
		ts.average += ts.timer.Elapsed();
		ts.average *= 0.5f;
	}

	void Profiler::DrawUI()
	{
#ifdef ENABLE_PROFILER
		ImGui::SetNextWindowPos(ImVec2(0, 0));
		ImGui::Begin("Profiler", 0, ImGuiWindowFlags_AlwaysAutoResize);
		if (ImGui::BeginTable("Profiler Stats", 2, ImGuiTableFlags_None))
		{
			ImGui::TableSetupColumn("Function");
			ImGui::TableSetupColumn("Frame Time");
			for (auto it : s_timestamps)
			{
				ImGui::TableNextColumn();
				ImGui::Text(it.first.c_str());
				ImGui::TableNextColumn();
				ImGui::Text(fmt::format("{:.2f}ms", it.second.average * 1000).c_str());
			}
			ImGui::EndTable();
		}
		ImGui::End();
#endif
	}
}