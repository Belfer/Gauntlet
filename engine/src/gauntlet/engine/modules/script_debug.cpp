#include "gauntlet/engine/modules/script_debug.hpp"

#include "gauntlet/engine/core/macros.hpp"
#include "gauntlet/engine/core/file.hpp"

extern "C" {
#include <wren.h>
#include <wren_vm.h>
}

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <set>
#include <unordered_map>

// Ported from the Kaleido studio's debugger (GALectures, Source/Backend/Code.cpp).

namespace
{
	struct DebugState
	{
		WrenVM* vm = nullptr;

		std::set<std::pair<String, i32>> breakpoints{}; // absolute file, line
		std::vector<u8> breakLines{};                   // breakLines[line]: some file has one there
		std::unordered_map<String, String> moduleFiles{}; // module -> absolute file
		std::set<String> stepModules{};                 // modules stepping stops in (game code only)
		u32 pauses = 0;
		bool breakOnError = false;

		ScriptDebugStep mode = ScriptDebugStep::CONTINUE;
		i32 stepDepth = 0;

		bool suspended = false;
		bool resume = false;
		bool atError = false;
		String reason{};
		i32 depth = 0;

		String skipModule{}; // where the last pause was, ignored until execution leaves it
		i32 skipLine = 0;
		i32 skipDepth = 0;

		std::unordered_map<String, std::vector<std::pair<String, List<String>>>> fields{}; // class -> (module, field names)
		List<ScriptError> errors{};
	};

	DebugState g;

	// ---- Hooks --------------------------------------------------------------------------------

	bool OnLine(WrenVM* vm, const char* module, int line, int depth)
	{
		auto& d = g;
		bool stop = false;
		// After a resume, the paused line can come up again when a call made on it returns:
		// that is still the same line, so it neither re-hits its breakpoint nor ends a step.
		if (d.skipLine > 0)
		{
			if (depth == d.skipDepth && line == d.skipLine && d.skipModule == module)
				return false;
			if (depth <= d.skipDepth)
				d.skipLine = 0;
		}
		if (line < (int)d.breakLines.size() && d.breakLines[line])
		{
			auto it = d.moduleFiles.find(module);
			if (it != d.moduleFiles.end() && d.breakpoints.count({ it->second, line }))
			{
				stop = true;
				d.reason = "Breakpoint";
			}
		}
		if (!stop && d.mode != ScriptDebugStep::CONTINUE && d.stepModules.count(module))
		{
			switch (d.mode)
			{
			case ScriptDebugStep::STEP_INTO: case ScriptDebugStep::PAUSE: stop = true; break;
			case ScriptDebugStep::STEP_OVER: stop = depth <= d.stepDepth; break;
			case ScriptDebugStep::STEP_OUT: stop = depth < d.stepDepth; break;
			default: break;
			}
			if (stop)
				d.reason = d.mode == ScriptDebugStep::PAUSE ? "Paused" : "Step";
		}
		if (stop)
		{
			d.atError = false;
			d.depth = depth;
			d.skipModule = module;
			d.skipLine = line;
			d.skipDepth = depth;
		}
		return stop;
	}

	bool OnRuntimeError(WrenVM* vm, const char* message)
	{
		if (!g.breakOnError)
			return false;
		g.atError = true;
		g.reason = message;
		return true;
	}

	void OnClass(WrenVM* vm, const char* module, const char* className, int numFields, const char** names)
	{
		auto& entries = g.fields[className];
		List<String> fields(names, names + numFields);
		for (auto& e : entries)
		{
			if (e.first == module)
			{
				e.second = fields;
				return;
			}
		}
		entries.push_back({ module, fields });
	}

	bool LineHookWanted()
	{
		return !g.breakpoints.empty() || g.mode != ScriptDebugStep::CONTINUE;
	}

	void Hooks(bool on)
	{
		wrenDebugSetLineHook(g.vm, on && LineHookWanted());
		wrenDebugSetErrorHook(g.vm, on && g.breakOnError);
	}

	// ---- Inspecting a paused call -------------------------------------------------------------

	static_assert(sizeof(Value) == sizeof(u64), "Values are passed around as u64 ids");

	u64 ValueId(Value v) { u64 id; std::memcpy(&id, &v, sizeof id); return id; }
	Value IdValue(u64 id) { Value v; std::memcpy(&v, &id, sizeof v); return v; }

	String FormatNum(double n)
	{
		if (std::isnan(n)) return "nan";
		if (std::isinf(n)) return n > 0 ? "infinity" : "-infinity";
		char buf[64];
		if (n == std::floor(n) && std::fabs(n) < 1e15)
			std::snprintf(buf, sizeof buf, "%.0f", n == 0 ? 0.0 : n);
		else
			std::snprintf(buf, sizeof buf, "%.6g", n);
		return buf;
	}

	String ClassName(ObjClass* cls)
	{
		return cls != nullptr && cls->name != nullptr ? cls->name->value : "?";
	}

	// The module a class was declared in: the module of any of its own methods.
	String ClassModule(ObjClass* cls)
	{
		for (int i = 0; i < cls->methods.count; i++)
		{
			const Method& m = cls->methods.data[i];
			if (m.type == METHOD_BLOCK && m.as.closure->fn->module != nullptr && m.as.closure->fn->module->name != nullptr)
				return m.as.closure->fn->module->name->value;
		}
		return "";
	}

	// Names of an instance's fields: the superclass's first, then the class's own.
	List<String> FieldNames(ObjClass* cls)
	{
		if (cls == nullptr)
			return {};
		List<String> names = FieldNames(cls->superclass);
		const i32 own = cls->numFields - (cls->superclass ? cls->superclass->numFields : 0);
		const List<String>* found = nullptr;
		auto it = g.fields.find(ClassName(cls));
		if (it != g.fields.end() && !it->second.empty())
		{
			found = &it->second.front().second;
			if (it->second.size() > 1)
			{
				const String module = ClassModule(cls);
				for (const auto& e : it->second)
					if (e.first == module)
						found = &e.second;
			}
		}
		for (i32 i = 0; i < own; i++)
			names.push_back(found && i < (i32)found->size() ? (*found)[i] : "field " + std::to_string(names.size()));
		return names;
	}

	String ShortSummary(Value v);

	ScriptDebugVar Describe(const String& name, Value v)
	{
		ScriptDebugVar out{};
		out.name = name;
		out.id = ValueId(v);
		if (IS_NUM(v)) { out.value = FormatNum(AS_NUM(v)); out.type = "Num"; return out; }
		if (IS_NULL(v)) { out.value = "null"; out.type = "Null"; return out; }
		if (IS_BOOL(v)) { out.value = AS_BOOL(v) ? "true" : "false"; out.type = "Bool"; return out; }
		if (!IS_OBJ(v)) { out.value = "?"; return out; }

		Obj* o = AS_OBJ(v);
		out.type = ClassName(o->classObj);
		switch (o->type)
		{
		case OBJ_STRING:
		{
			String text = ((ObjString*)o)->value;
			String shown;
			for (char c : text)
			{
				if (shown.size() > 160) { shown += "..."; break; }
				if (c == '\n') shown += "\\n";
				else if (c == '"') shown += "\\\"";
				else shown += c;
			}
			out.value = "\"" + shown + "\"";
			break;
		}
		case OBJ_LIST:
		{
			ObjList* l = (ObjList*)o;
			String preview;
			for (int i = 0; i < l->elements.count && i < 4; i++)
				preview += (i ? ", " : "") + ShortSummary(l->elements.data[i]);
			if (l->elements.count > 4) preview += ", ...";
			out.value = "[" + preview + "]";
			if (l->elements.count > 4) out.value += "  (" + std::to_string(l->elements.count) + ")";
			out.expandable = l->elements.count > 0;
			break;
		}
		case OBJ_MAP:
		{
			ObjMap* m = (ObjMap*)o;
			out.value = "{" + std::to_string(m->count) + (m->count == 1 ? " entry}" : " entries}");
			out.expandable = m->count > 0;
			break;
		}
		case OBJ_RANGE:
		{
			ObjRange* r = (ObjRange*)o;
			out.value = FormatNum(r->from) + (r->isInclusive ? ".." : "...") + FormatNum(r->to);
			break;
		}
		case OBJ_INSTANCE:
			out.value = out.type;
			out.expandable = o->classObj->numFields > 0;
			break;
		case OBJ_CLASS:
			out.value = "class " + ClassName((ObjClass*)o);
			out.type = "Class";
			break;
		case OBJ_CLOSURE:
			out.value = String("Fn ") + (((ObjClosure*)o)->fn->debug->name ? ((ObjClosure*)o)->fn->debug->name : "");
			break;
		case OBJ_FIBER:
			out.value = "Fiber";
			break;
		default:
			out.value = out.type;
			break;
		}
		return out;
	}

	String ShortSummary(Value v)
	{
		if (IS_OBJ(v) && (AS_OBJ(v)->type == OBJ_LIST || AS_OBJ(v)->type == OBJ_MAP))
			return AS_OBJ(v)->type == OBJ_LIST ? "[...]" : "{...}";
		return Describe("", v).value;
	}

	struct FrameRef
	{
		ObjFiber* fiber = nullptr;
		CallFrame* frame = nullptr;
		Value* limit = nullptr; // the frame's stack ends here
		bool top = false;
	};

	// The paused call's frames, innermost first, across fibers. Stubs and core code are left out.
	std::vector<FrameRef> DebugFrames()
	{
		std::vector<FrameRef> out;
		if (g.vm == nullptr || !g.suspended || g.vm->debugFiber == nullptr)
			return out;
		for (ObjFiber* f = g.vm->debugFiber; f != nullptr; f = f->caller)
		{
			for (int i = f->numFrames - 1; i >= 0; i--)
			{
				CallFrame* fr = &f->frames[i];
				ObjFn* fn = fr->closure->fn;
				if (fn->module == nullptr || fn->module->name == nullptr)
					continue;
				Value* limit = i + 1 < f->numFrames ? f->frames[i + 1].stackStart : f->stackTop;
				out.push_back({ f, fr, limit, f == g.vm->debugFiber && i == f->numFrames - 1 });
			}
		}
		return out;
	}

	// The bytecode offset a frame is at: the next instruction in the paused frame, the call
	// instruction in its callers (and the failing instruction at an error).
	i32 FrameOffset(const FrameRef& r)
	{
		ObjFn* fn = r.frame->closure->fn;
		i32 offset = (i32)(r.frame->ip - fn->code.data);
		if (!r.top || g.atError)
			offset -= 1;
		return (std::max)(0, (std::min)(offset, fn->debug->sourceLines.count - 1));
	}

	i32 FrameLine(const FrameRef& r)
	{
		ObjFn* fn = r.frame->closure->fn;
		return fn->debug->sourceLines.count > 0 ? fn->debug->sourceLines.data[FrameOffset(r)] : 0;
	}

	bool FrameHasThis(const FrameRef& r)
	{
		const Value receiver = r.frame->stackStart[0];
		return !(IS_CLOSURE(receiver) && AS_CLOSURE(receiver) == r.frame->closure);
	}

	String FrameFunction(const FrameRef& r)
	{
		ObjFn* fn = r.frame->closure->fn;
		String name = fn->debug->name ? fn->debug->name : "?";
		if (name == "(script)")
			return "(module)";
		if (FrameHasThis(r))
		{
			const Value receiver = r.frame->stackStart[0];
			if (IS_CLASS(receiver))
				return ClassName(AS_CLASS(receiver)) + "." + name;
			if (IS_OBJ(receiver))
				return ClassName(AS_OBJ(receiver)->classObj) + "." + name;
		}
		return name;
	}

	void OnPaused()
	{
		g.pauses++;
		auto frames = DebugFrames();
		g.depth = g.vm->debugFiber ? g.vm->debugFiber->numFrames : 0;
		if (frames.empty())
			return;
		const auto& top = frames.front();
		const String module = top.frame->closure->fn->module->name->value;
		const i32 line = FrameLine(top);
		if (g.atError)
			GAUNTLET_LOGW("Paused at a runtime error in {} ({} line {}): {}", FrameFunction(top), module, line, g.reason);
		else if (g.reason != "Step") // every step would flood the console
			GAUNTLET_LOGI("{} in {} ({} line {})", g.reason, FrameFunction(top), module, line);
	}

	// What a call (or a resumed call) came to.
	bool OnResult(WrenInterpretResult result)
	{
		if (result == WREN_RESULT_SUSPENDED)
		{
			g.suspended = true;
			g.resume = false;
			OnPaused();
			return false;
		}
		return result == WREN_RESULT_SUCCESS;
	}
}

// ---- Engine side ------------------------------------------------------------------------------

void ScriptDebug::ConfigureVm(void* wrenConfiguration)
{
	WrenConfiguration& config = *static_cast<WrenConfiguration*>(wrenConfiguration);
	config.debugLineFn = OnLine;
	config.debugErrorFn = OnRuntimeError;
	config.debugClassFn = OnClass;
}

void ScriptDebug::OnVmCreated(WrenVM* vm)
{
	g.vm = vm;
	g.suspended = false;
	g.resume = false;
	g.atError = false;
	g.mode = ScriptDebugStep::CONTINUE;
	g.fields.clear();
	g.errors.clear();
	g.moduleFiles.clear();
	g.stepModules.clear();
}

void ScriptDebug::OnVmDestroyed()
{
	g.vm = nullptr;
	g.suspended = false;
	g.resume = false;
	g.mode = ScriptDebugStep::CONTINUE;
}

String ScriptDebug::NormalizePath(const String& path)
{
	String resolved = path;
	if (!resolved.empty() && resolved[0] == '[')
		resolved = File::GetPath(resolved);
	std::error_code ec{};
	return std::filesystem::absolute(std::filesystem::path(resolved), ec).lexically_normal().generic_string();
}

void ScriptDebug::NoteModule(const char* name, const String& path, bool gameModule)
{
	g.moduleFiles[name] = NormalizePath(path);
	if (gameModule)
		g.stepModules.insert(name);
	else
		g.stepModules.erase(name);
}

String ScriptDebug::ModulePath(const char* module)
{
	if (module == nullptr)
		return "";
	auto it = g.moduleFiles.find(module);
	return it != g.moduleFiles.end() ? it->second : "";
}

void ScriptDebug::OnError(int errorType, const char* module, i32 line, const char* message)
{
	switch ((WrenErrorType)errorType)
	{
	case WREN_ERROR_COMPILE:
		g.errors.push_back({ ModulePath(module), line, message });
		break;
	case WREN_ERROR_STACK_TRACE:
		// The first frame is where a runtime error happened
		if (!g.errors.empty() && g.errors.back().line == 0)
		{
			g.errors.back().path = ModulePath(module);
			g.errors.back().line = line;
		}
		break;
	case WREN_ERROR_RUNTIME:
		g.errors.push_back({ "", 0, message });
		break;
	}
}

bool ScriptDebug::Call(WrenVM* vm, WrenHandle* method, bool debuggable)
{
	if (g.suspended || vm == nullptr || method == nullptr)
		return false;

	g.skipLine = 0; // a new call: every line counts again
	Hooks(debuggable);
	const WrenInterpretResult result = wrenCall(vm, method);
	Hooks(false);
	return OnResult(result);
}

void ScriptDebug::Tick()
{
	if (!g.suspended || !g.resume || g.vm == nullptr)
		return;

	g.suspended = false;
	g.resume = false;
	Hooks(true);
	const WrenInterpretResult result = wrenDebugResume(g.vm);
	Hooks(false);
	OnResult(result);
}

// ---- Editor side ------------------------------------------------------------------------------

void ScriptDebug::SetBreakpoints(const List<std::pair<String, i32>>& fileLines)
{
	g.breakpoints.clear();
	g.breakLines.clear();
	for (const auto& b : fileLines)
	{
		if (b.second <= 0)
			continue;
		g.breakpoints.insert(b);
		if ((i32)g.breakLines.size() <= b.second)
			g.breakLines.resize(b.second + 1, 0);
		g.breakLines[b.second] = 1;
	}
}

void ScriptDebug::SetBreakOnError(bool enabled) { g.breakOnError = enabled; }
bool ScriptDebug::BreakOnError() { return g.breakOnError; }
bool ScriptDebug::IsPaused() { return g.vm != nullptr && g.suspended; }
bool ScriptDebug::IsPauseRequested() { return !g.suspended && g.mode == ScriptDebugStep::PAUSE; }
u32 ScriptDebug::PauseCount() { return g.pauses; }
String ScriptDebug::Reason() { return g.reason; }
bool ScriptDebug::AtError() { return g.suspended && g.atError; }
const List<ScriptError>& ScriptDebug::Errors() { return g.errors; }

void ScriptDebug::Step(ScriptDebugStep step)
{
	if (g.suspended)
	{
		if (step == ScriptDebugStep::PAUSE || g.resume)
			return;
		g.mode = step;
		g.stepDepth = g.depth;
		g.resume = true;
	}
	else
	{
		g.mode = step == ScriptDebugStep::PAUSE ? ScriptDebugStep::PAUSE : ScriptDebugStep::CONTINUE;
	}
}

List<ScriptDebugFrame> ScriptDebug::Frames()
{
	List<ScriptDebugFrame> out;
	for (const auto& r : DebugFrames())
	{
		ScriptDebugFrame f{};
		f.function = FrameFunction(r);
		f.module = r.frame->closure->fn->module->name->value;
		f.path = ModulePath(f.module.c_str());
		f.line = FrameLine(r);
		out.push_back(f);
	}
	return out;
}

List<ScriptDebugVar> ScriptDebug::Locals(i32 frame)
{
	List<ScriptDebugVar> out;
	const auto frames = DebugFrames();
	if (frame < 0 || frame >= (i32)frames.size())
		return out;
	const auto& r = frames[frame];
	ObjFn* fn = r.frame->closure->fn;
	const i32 offset = FrameOffset(r);
	Value* start = r.frame->stackStart;

	if (FrameHasThis(r))
		out.push_back(Describe("this", start[0]));

	// In declaration order; an inner variable with the same name shadows an outer one
	for (int i = 0; i < fn->debug->numLocals; i++)
	{
		const auto& l = fn->debug->locals[i];
		if (offset < l.start || (l.end >= 0 && offset >= l.end) || std::strchr(l.name, ' ') != nullptr)
			continue;
		if (start + l.slot >= r.limit)
			continue;
		ScriptDebugVar v = Describe(l.name, start[l.slot]);
		bool replaced = false;
		for (auto& e : out)
		{
			if (e.name == v.name)
			{
				e = v;
				replaced = true;
			}
		}
		if (!replaced)
			out.push_back(v);
	}
	return out;
}

List<ScriptDebugVar> ScriptDebug::Captured(i32 frame)
{
	List<ScriptDebugVar> out;
	const auto frames = DebugFrames();
	if (frame < 0 || frame >= (i32)frames.size())
		return out;
	ObjClosure* closure = frames[frame].frame->closure;
	FnDebug* debug = closure->fn->debug;
	for (int i = 0; i < closure->fn->numUpvalues && i < debug->numUpvalueNames; i++)
		if (closure->upvalues[i] != nullptr)
			out.push_back(Describe(debug->upvalueNames[i], *closure->upvalues[i]->value));
	return out;
}

List<ScriptDebugVar> ScriptDebug::ModuleVars(i32 frame)
{
	List<ScriptDebugVar> out;
	const auto frames = DebugFrames();
	if (frame < 0 || frame >= (i32)frames.size())
		return out;
	ObjModule* m = frames[frame].frame->closure->fn->module;
	for (int i = 0; i < m->variables.count && i < m->variableNames.count; i++)
	{
		const Value v = m->variables.data[i];
		if (IS_CLASS(v) || IS_UNDEFINED(v))
			continue;
		out.push_back(Describe(m->variableNames.data[i]->value, v));
	}
	return out;
}

List<ScriptDebugVar> ScriptDebug::Children(u64 id)
{
	List<ScriptDebugVar> out;
	if (!g.suspended)
		return out;
	const Value v = IdValue(id);
	if (!IS_OBJ(v))
		return out;
	Obj* o = AS_OBJ(v);
	switch (o->type)
	{
	case OBJ_LIST:
	{
		ObjList* l = (ObjList*)o;
		for (int i = 0; i < l->elements.count && i < 1000; i++)
			out.push_back(Describe("[" + std::to_string(i) + "]", l->elements.data[i]));
		break;
	}
	case OBJ_MAP:
	{
		ObjMap* m = (ObjMap*)o;
		for (u32 i = 0; i < m->capacity && out.size() < 1000; i++)
			if (!IS_UNDEFINED(m->entries[i].key))
				out.push_back(Describe("[" + ShortSummary(m->entries[i].key) + "]", m->entries[i].value));
		break;
	}
	case OBJ_INSTANCE:
	{
		ObjInstance* inst = (ObjInstance*)o;
		const List<String> names = FieldNames(o->classObj);
		for (int i = 0; i < o->classObj->numFields; i++)
			out.push_back(Describe(i < (i32)names.size() ? names[i] : "field " + std::to_string(i), inst->fields[i]));
		break;
	}
	default:
		break;
	}
	return out;
}

bool ScriptDebug::Lookup(i32 frame, const char* name, ScriptDebugVar& out)
{
	const String n = name;
	if (n.empty())
		return false;
	for (const auto& v : Locals(frame))
		if (v.name == n) { out = v; return true; }
	if (n.rfind("__", 0) == 0)
	{
		for (const auto& v : Captured(frame))
			if (v.name == n) { out = v; return true; }
		return false;
	}
	if (n[0] == '_')
	{
		// A field of `this`
		const auto frames = DebugFrames();
		if (frame < 0 || frame >= (i32)frames.size() || !FrameHasThis(frames[frame]))
			return false;
		const Value receiver = frames[frame].frame->stackStart[0];
		if (!IS_INSTANCE(receiver))
			return false;
		for (const auto& v : Children(ValueId(receiver)))
			if (v.name == n) { out = v; return true; }
		return false;
	}
	for (const auto& v : Captured(frame))
		if (v.name == n) { out = v; return true; }
	for (const auto& v : ModuleVars(frame))
		if (v.name == n) { out = v; return true; }
	return false;
}
