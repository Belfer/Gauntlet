#include "gauntlet/engine/core/benchmark.hpp"

#include "gauntlet/engine/core/file.hpp"
#include "gauntlet/engine/core/log.hpp"
#include "gauntlet/engine/core/profiler.hpp"
#include "gauntlet/engine/modules/graphics.hpp"
#include "gauntlet/engine/modules/window.hpp"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <unordered_map>
#include <vector>

namespace
{
	struct ScopeTotals
	{
		const char* name = "";
		double selfMs = 0;
		double totalMs = 0;
		u64 calls = 0;
	};

	struct Segment
	{
		String name;
		std::vector<f32> frameMs;
		double categoryMs[(int)ProfileCategory::COUNT] = {};
		std::unordered_map<const ProfileSite*, ScopeTotals> scopes;
		GraphicsStats gpu; // summed over the frames
		i32 width = 0;
		i32 height = 0;
	};

	bool s_requested = false;
	f32 s_seconds = 10.0f;
	bool s_recording = false;
	bool s_skipFrame = false; // the frame Begin was called in started before it
	Segment s_current;
	std::vector<Segment> s_done;
	GraphicsStats s_lastStats;
	std::vector<String> s_notes;

	f32 Percentile(std::vector<f32> sorted, f32 p)
	{
		if (sorted.empty())
			return 0;
		const SizeType i = std::min(sorted.size() - 1, (SizeType)(p * (sorted.size() - 1) + 0.5f));
		return sorted[i];
	}

	void Line(String& out, const char* fmt, ...)
	{
		char buffer[512];
		va_list args;
		va_start(args, fmt);
		vsnprintf(buffer, sizeof(buffer), fmt, args);
		va_end(args);
		out += buffer;
		out += "\n";
	}

	String Report()
	{
		String out;
		Line(out, "Gauntlet benchmark");
		Line(out, "GPU: %s", Graphics::GetDeviceName());
		for (const String& note : s_notes)
			Line(out, "%s", note.c_str());
		for (const Segment& s : s_done)
		{
			const SizeType n = s.frameMs.size();
			if (n == 0)
				continue;
			std::vector<f32> sorted = s.frameMs;
			std::sort(sorted.begin(), sorted.end());
			double sum = 0;
			for (f32 ms : sorted)
				sum += ms;
			const double avg = sum / n;

			Line(out, "");
			Line(out, "== %s: %u frames at %dx%d ==", s.name.c_str(), (u32)n, s.width, s.height);
			Line(out, "frame ms   avg %.2f (%.0f fps)   p50 %.2f   p95 %.2f   p99 %.2f   max %.2f",
				avg, avg > 0 ? 1000.0 / avg : 0.0, Percentile(sorted, 0.5f), Percentile(sorted, 0.95f), Percentile(sorted, 0.99f), sorted.back());
			Line(out, "per frame  %.0f draw calls, %.0f k triangles, %.0f buffer uploads, %.0f pipeline binds, %.0f resource binds, %.0f objects in instanced draws",
				(double)s.gpu.drawCalls / n, (double)s.gpu.triangles / n / 1000.0, (double)s.gpu.bufferUploads / n,
				(double)s.gpu.pipelineBinds / n, (double)s.gpu.resourceBinds / n, (double)s.gpu.instances / n);

			String cats = "category ms";
			for (int c = 1; c < (int)ProfileCategory::COUNT; ++c)
			{
				const double ms = s.categoryMs[c] / n;
				if (ms < 0.005)
					continue;
				char buffer[64];
				snprintf(buffer, sizeof(buffer), "   %s %.2f", Profiler::GetCategoryName((ProfileCategory)c), ms);
				cats += buffer;
			}
			Line(out, "%s", cats.c_str());

			std::vector<ScopeTotals> scopes;
			for (const auto& entry : s.scopes)
				scopes.push_back(entry.second);
			std::sort(scopes.begin(), scopes.end(), [](const ScopeTotals& a, const ScopeTotals& b) { return a.selfMs > b.selfMs; });
			Line(out, "top scopes (ms per frame: self / total, calls)");
			for (SizeType i = 0; i < std::min<SizeType>(scopes.size(), 16); ++i)
				Line(out, "  %-28s %6.3f / %6.3f  %6.1f", scopes[i].name, scopes[i].selfMs / n, scopes[i].totalMs / n, (double)scopes[i].calls / n);
		}
		return out;
	}
}

void Benchmark::Configure(int argc, char** argv)
{
	for (int i = 1; i < argc; ++i)
	{
		if (String(argv[i]) != "--bench")
			continue;
		s_requested = true;
		if (i + 1 < argc)
		{
			const f32 seconds = (f32)std::atof(argv[i + 1]);
			if (seconds > 0)
				s_seconds = seconds;
		}
	}
}

bool Benchmark::IsRequested()
{
	return s_requested;
}

f32 Benchmark::GetSeconds()
{
	return s_seconds;
}

void Benchmark::Note(const String& text)
{
	s_notes.push_back(text);
}

void Benchmark::Begin(const String& name)
{
	if (s_recording)
		End();
	s_current = Segment();
	s_current.name = name;
	s_recording = true;
	s_skipFrame = true;
}

void Benchmark::End()
{
	if (!s_recording)
		return;
	s_recording = false;
	s_done.push_back(std::move(s_current));
	s_current = Segment();
}

void Benchmark::Finish()
{
	End();
	const String report = Report();
	GAUNTLET_LOGI("Benchmark results:\n{}", report);
	std::ofstream file(File::GetPath("[save]/bench.txt"));
	file << report;
	s_done.clear();
	if (s_requested)
		Screen::RequestQuit();
}

void Benchmark::OnFrame()
{
	const GraphicsStats stats = Graphics::GetStats();
	GraphicsStats delta;
	delta.drawCalls = stats.drawCalls - s_lastStats.drawCalls;
	delta.triangles = stats.triangles - s_lastStats.triangles;
	delta.bufferUploads = stats.bufferUploads - s_lastStats.bufferUploads;
	delta.pipelineBinds = stats.pipelineBinds - s_lastStats.pipelineBinds;
	delta.resourceBinds = stats.resourceBinds - s_lastStats.resourceBinds;
	delta.instances = stats.instances - s_lastStats.instances;
	s_lastStats = stats;

	if (!s_recording)
		return;
	if (s_skipFrame)
	{
		s_skipFrame = false;
		return;
	}

	const u32 count = Profiler::GetFrameCount();
	if (count == 0)
		return;
	const ProfileFrame& frame = Profiler::GetFrame(count - 1);
	s_current.frameMs.push_back(frame.frameMs);
	for (int c = 0; c < (int)ProfileCategory::COUNT; ++c)
		s_current.categoryMs[c] += frame.categoryMs[c];

	u32 nodeCount = 0;
	const ProfileNode* nodes = Profiler::GetTree(count - 1, nodeCount);
	for (u32 i = 1; nodes && i < nodeCount; ++i)
	{
		ScopeTotals& totals = s_current.scopes[nodes[i].site];
		totals.name = nodes[i].site->name;
		totals.selfMs += nodes[i].selfMs;
		// Recursion would count a scope twice in its total; scopes here don't recurse.
		totals.totalMs += nodes[i].totalMs;
		totals.calls += nodes[i].calls;
	}

	s_current.gpu.drawCalls += delta.drawCalls;
	s_current.gpu.triangles += delta.triangles;
	s_current.gpu.bufferUploads += delta.bufferUploads;
	s_current.gpu.pipelineBinds += delta.pipelineBinds;
	s_current.gpu.resourceBinds += delta.resourceBinds;
	s_current.gpu.instances += delta.instances;
	Window::GetSize(&s_current.width, &s_current.height);
}
