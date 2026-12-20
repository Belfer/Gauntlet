#pragma once

// The Wren script debugger: breakpoints, stepping, break-on-error and inspecting a paused call.
// Ported from the Kaleido studio. The VM side needs the debugger hooks in extern/wren.
//
// A call the debugger stops in stays suspended on its fiber until it is resumed; in between,
// every script call from the engine is skipped (see Script::Call), so the game holds still and
// the editor keeps running. Values below are only valid while paused.

#include "gauntlet/engine/core/byte_types.hpp"
#include "gauntlet/engine/containers/string.hpp"
#include "gauntlet/engine/containers/list.hpp"

#include <utility>

typedef struct WrenVM WrenVM;
typedef struct WrenHandle WrenHandle;

enum class ScriptDebugStep : u8 { CONTINUE, STEP_OVER, STEP_INTO, STEP_OUT, PAUSE };

struct ScriptDebugFrame
{
	String function{}; // e.g. "Player.update()"
	String module{};
	String path{};     // the module's file, absolute with '/' separators
	i32 line = 0;
};

struct ScriptDebugVar
{
	String name{};
	String value{};    // a one-line summary
	String type{};     // the value's class
	u64 id = 0;        // pass to Children()
	bool expandable = false;
};

// A compile or runtime error, with the file and line it happened at when known.
struct ScriptError
{
	String path{};
	i32 line = 0;
	String message{};
};

class ScriptDebug
{
public:
	// Breakpoints, by absolute file path and 1-based line. They outlive reloads.
	static void SetBreakpoints(const List<std::pair<String, i32>>& fileLines);
	static void SetBreakOnError(bool enabled);
	static bool BreakOnError();

	static bool IsPaused();
	static bool IsPauseRequested();   // waiting for the next line of game code
	static u32 PauseCount();          // goes up every time it pauses
	static String Reason();           // "Breakpoint", "Step", "Paused" or the error message
	static bool AtError();
	static void Step(ScriptDebugStep step);

	static List<ScriptDebugFrame> Frames();               // innermost first
	static List<ScriptDebugVar> Locals(i32 frame);
	static List<ScriptDebugVar> Captured(i32 frame);      // upvalues and static fields
	static List<ScriptDebugVar> ModuleVars(i32 frame);
	static List<ScriptDebugVar> Children(u64 id);
	static bool Lookup(i32 frame, const char* name, ScriptDebugVar& out);

	static const List<ScriptError>& Errors();
	static String ModulePath(const char* module);
	static String NormalizePath(const String& path);

	// Engine side, used by Script.
	static void ConfigureVm(void* wrenConfiguration);
	static void OnVmCreated(WrenVM* vm);
	static void OnVmDestroyed();
	// Remembers a module's file. Stepping only stops in game modules, not the engine's own.
	static void NoteModule(const char* name, const String& path, bool gameModule);
	static void OnError(int errorType, const char* module, i32 line, const char* message);

	// Calls a method handle. With debuggable set, breakpoints and stepping can stop inside it.
	// Returns false when the call failed or was suspended, and skips the call while paused.
	static bool Call(WrenVM* vm, WrenHandle* method, bool debuggable);

	// Continues a paused call once Step() asked for it. Call once per frame.
	static void Tick();
};
