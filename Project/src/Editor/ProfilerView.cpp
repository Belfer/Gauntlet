#include "Editor/ProfilerView.hpp"

#include "Engine/Core/Math.hpp"
#include "Engine/Core/Profiler.hpp"
#include "Engine/Core/Time.hpp"
#include "Engine/Containers/List.hpp"

#include <imgui.h>
#include <implot.h>
#include <IconsFontAwesome5.h>

#include <algorithm>

static int s_frames = 0;
static float s_time = 0;
static int s_fps = 0;

static int s_frame = 0;

void ProfilerView::Inspect(bool& show)
{
    ImGui::Begin(ICON_FA_CHART_PIE"  Profiler", &show, ImGuiWindowFlags_NoCollapse);

    // TODO: Fix moving frame number
    //s_frame++;
    s_frames++;
    s_time += Time::GetDeltaTime();
    if (s_time >= 1.f)
    {
        s_fps = (int)(ceil(s_frames / s_time));
        s_time -= 1.f;
        s_frames = 0;
    }
    ImGui::Text("FPS: %i", s_fps);

    auto& entries = Profiler::GetEntries();

    for (auto& itr : entries)
    {
        auto& e = itr.value;
        float duration = (float)((double)e.accum.count() / 1000000.0);
        if (e.history.size() > 100)
            e.history.pop_front();
        e.history.push_back(duration);
    
        e.avg = 0.0f;
        for (float f : e.history)
            e.avg += f;
    
        e.avg /= (float)e.history.size();
    }
    
    float height = (float)Math::Max(200, (int)(20 * entries.Count()));
    if (ImPlot::BeginPlot("Profiler", ImVec2(-1, height)))
    {
        ImPlot::SetupAxes("Frame", "Milliseconds");
        ImPlot::SetupAxesLimits(s_frame, s_frame + 100, 0, 50, ImPlotCond_Always);
        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Outside);
        for (auto& itr : entries)
        {
            auto& e = itr.value;
    
            List<float> vals(e.history.size());
            for (const auto& it : e.history)
                vals.Add(it);
    
            ImPlot::PushStyleVar(ImPlotStyleVar_FillAlpha, 0.25f);
            ImPlot::PlotShaded(itr.key.c_str(), vals.Data(), (int)vals.Count());
            ImPlot::PopStyleVar();
            ImPlot::PlotLine(itr.key.c_str(), vals.Data(), (int)vals.Count());
        }
        ImPlot::EndPlot();
    }
    
    for (auto& itr : entries)
        ImGui::LabelText(itr.key.c_str(), "%f ms", itr.value.avg);

    ImGui::End();

    for (auto& itr : entries)
        itr.value.accum = {};
}