#pragma once

#include "gauntlet/engine/core/byte_types.hpp"
#include "gauntlet/engine/containers/string.hpp"

// Repeatable performance runs, built on the Profiler. Start the game with --bench and its
// scripts drive the run: Benchmark.begin("Great Hall") ... Benchmark.end() around each part they
// want measured, then Benchmark.finish(), which writes the report and quits:
//
//   [save]/bench.txt   frame times (average and percentiles), time per category, the scopes that
//                      cost the most, and draw calls and GL work per frame, for each part.
//
// The same report is written to the log. --bench <seconds> sets how long scripts should measure
// each part (Benchmark.seconds, default 10).
class Benchmark
{
public:
	// Reads --bench [seconds] from the command line.
	static void Configure(int argc, char** argv);
	static bool IsRequested();
	static f32 GetSeconds();

	// A line for the report's header, e.g. the quality settings used.
	static void Note(const String& text);
	static void Begin(const String& name);
	static void End();
	// Writes the report; quits the game when the run was requested on the command line.
	static void Finish();

	// Once a frame, right after Profiler::NewFrame: records the frame that just finished.
	static void OnFrame();
};
