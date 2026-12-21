#include "gauntlet/engine/modules/script_debug.hpp"
#include <gauntlet/engine/core/profiler.hpp>

#include "gauntlet/engine/core/file.hpp"
#include "gauntlet/engine/core/math.hpp"
#include "gauntlet/engine/modules/script.hpp"

#include <imwren/debugger.h>

#include <cstdio>
#include <cstring>
#include <filesystem>

namespace
{
	ImWren::Debugger& Dbg()
	{
		static ImWren::Debugger dbg;
		return dbg;
	}

	List<ScriptError> s_errors{};

	String Num(f32 v)
	{
		char buf[32];
		std::snprintf(buf, sizeof(buf), "%g", v);
		return buf;
	}

	// The math types show their values instead of just their class name.
	bool FormatMath(const char* className, const void* data, std::string& summary, std::vector<std::pair<std::string, double>>& parts)
	{
		static const char* names[] = { "x", "y", "z", "w" };
		i32 count = 0;
		if (std::strcmp(className, "Vec2") == 0) count = 2;
		else if (std::strcmp(className, "Vec3") == 0) count = 3;
		else if (std::strcmp(className, "Vec4") == 0 || std::strcmp(className, "Quat") == 0) count = 4;
		else return false;

		// Foreign math values are ScriptObj wrappers (a value, or a pointer to one)
		const f32* v = static_cast<const f32*>(const_cast<ScriptObj*>(static_cast<const ScriptObj*>(data))->Ptr());
		if (v == nullptr)
			return false;
		summary = "(";
		for (i32 i = 0; i < count; ++i)
		{
			summary += (i > 0 ? ", " : "") + Num(v[i]);
			parts.push_back({ names[i], v[i] });
		}
		summary += ")";
		return true;
	}
}

ImWren::Debugger& ScriptDebug::Get()
{
	return Dbg();
}

bool ScriptDebug::IsPaused()
{
	return Dbg().VM() != nullptr && Dbg().IsPaused();
}

const List<ScriptError>& ScriptDebug::Errors()
{
	return s_errors;
}

String ScriptDebug::ModulePath(const char* module)
{
	return module != nullptr ? Dbg().ModuleFile(module) : "";
}

String ScriptDebug::NormalizePath(const String& path)
{
	String resolved = path;
	if (!resolved.empty() && resolved[0] == '[')
		resolved = File::GetPath(resolved);
	std::error_code ec{};
	return std::filesystem::absolute(std::filesystem::path(resolved), ec).lexically_normal().generic_string();
}

void ScriptDebug::ConfigureVm(void* wrenConfiguration)
{
	static bool formatters = false;
	if (!formatters)
	{
		Dbg().AddFormatter(FormatMath);
		formatters = true;
	}
	Dbg().Configure(*static_cast<WrenConfiguration*>(wrenConfiguration));
}

void ScriptDebug::OnVmCreated(WrenVM* vm)
{
	s_errors.clear();
	Dbg().ClearModules();
	Dbg().Attach(vm);
}

void ScriptDebug::OnVmDestroyed()
{
	if (Dbg().IsPaused())
		Dbg().Stop();
	Dbg().Detach();
}

void ScriptDebug::NoteModule(const char* name, const String& path, bool gameModule)
{
	Dbg().SetModuleFile(name, NormalizePath(path), gameModule);
}

void ScriptDebug::OnError(int errorType, const char* module, i32 line, const char* message)
{
	switch ((WrenErrorType)errorType)
	{
	case WREN_ERROR_COMPILE:
		s_errors.push_back({ ModulePath(module), line, message });
		break;
	case WREN_ERROR_STACK_TRACE:
		// The first frame is where a runtime error happened
		if (!s_errors.empty() && s_errors.back().line == 0)
		{
			s_errors.back().path = ModulePath(module);
			s_errors.back().line = line;
		}
		break;
	case WREN_ERROR_RUNTIME:
		s_errors.push_back({ "", 0, message });
		break;
	}
}

bool ScriptDebug::Call(WrenVM* vm, WrenHandle* method, bool debuggable)
{
	if (vm == nullptr || method == nullptr || IsPaused())
		return false;
	if (debuggable && Dbg().VM() == vm)
		return Dbg().Call(method) == WREN_RESULT_SUCCESS;
	return wrenCall(vm, method) == WREN_RESULT_SUCCESS;
}

void ScriptDebug::Tick()
{
	PROFILE_FUNCTION_IN(ProfileCategory::SCRIPTS);
	if (Dbg().VM() != nullptr && Dbg().ResumePending())
		Dbg().Resume();
}
