#pragma once

// The engine's side of the Wren script debugger, on ImWren (engine/extern/ImWren): the VM comes
// with ImWren's debugger hooks, and ImWren::Debugger keeps breakpoints, steps and inspects a
// paused call. The editor draws it with ImWren's editor and debug panel (see ScriptView).
//
// A call the debugger stops in stays suspended on its fiber until it is resumed; in between,
// every script call from the engine is skipped (see Call), so the game holds still and the
// editor keeps running.

#include "gauntlet/engine/core/byte_types.hpp"
#include "gauntlet/engine/containers/string.hpp"
#include "gauntlet/engine/containers/list.hpp"

typedef struct WrenVM WrenVM;
typedef struct WrenHandle WrenHandle;

namespace ImWren { class Debugger; }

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
	// The debugger, for the editor's ImWren session. It outlives VM reloads.
	static ImWren::Debugger& Get();

	static bool IsPaused();

	// The errors of the current VM, for the editor to mark.
	static const List<ScriptError>& Errors();
	static String ModulePath(const char* module);
	// Absolute with '/' separators, the way ImWren compares files; "[assets]/..." paths resolve.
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

	// Continues a paused call once the debugger was told to. Call once per frame.
	static void Tick();
};
