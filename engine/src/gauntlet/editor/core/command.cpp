#include "gauntlet/editor/core/command.hpp"
#include "gauntlet/editor/core/selection.hpp"

#include <gauntlet/engine/core/byte_types.hpp>
#include <gauntlet/engine/core/ecs.hpp>
#include <gauntlet/engine/core/profiler.hpp>
#include <gauntlet/engine/containers/list.hpp>
#include <gauntlet/framework/gameobject.hpp>

#include <imgui.h>
#include <imgui_internal.h>
#include <ImGuizmo.h>

#include <cstring>

static List<ICommand*> g_commands;
static SizeType g_current = 0;
static const SizeType MAX_COMMANDS = 100;
static u64 g_nextId = 1;

ICommand& CommandHistory::Add(ICommand* pCmd)
{
	// A new edit drops whatever could have been redone
	for (SizeType i = g_current; i < g_commands.size(); i++)
		delete g_commands[i];
	g_commands.erase(g_commands.begin() + g_current, g_commands.end());

	pCmd->id = g_nextId++;
	g_commands.emplace_back(pCmd);
	if (g_commands.size() > MAX_COMMANDS)
	{
		delete g_commands.front();
		g_commands.erase(g_commands.begin());
	}
	g_current = g_commands.size();

	return *pCmd;
}

void CommandHistory::Clear()
{
	for (auto* pCmd : g_commands)
		delete pCmd;
	g_commands.clear();
	g_current = 0;
}

bool CommandHistory::CanRedo()
{
	return g_current < g_commands.size();
}

bool CommandHistory::CanUndo()
{
	return g_current > 0;
}

void CommandHistory::Redo()
{
	if (!CanRedo()) return;

	auto pCmd = g_commands[g_current];
	pCmd->Do();
	g_current++;
}

void CommandHistory::Undo()
{
	if (!CanUndo()) return;

	auto pCmd = g_commands[g_current - 1];
	pCmd->Undo();
	g_current--;
}

SizeType CommandHistory::GetPosition()
{
	return g_current;
}

u64 CommandHistory::GetSceneState()
{
	for (SizeType i = g_current; i > 0; i--)
		if (g_commands[i - 1]->ChangesScene())
			return g_commands[i - 1]->id;
	return 0;
}

const String& CommandHistory::GetUndoLabel()
{
	static const String none;
	return CanUndo() ? g_commands[g_current - 1]->GetLabel() : none;
}

const String& CommandHistory::GetRedoLabel()
{
	static const String none;
	return CanRedo() ? g_commands[g_current]->GetLabel() : none;
}

// ---------------------------------------------------------------------------------------------
// SceneUndo

static String g_baseline;
static bool g_needsBaseline = true;
static bool g_check = false;
static bool g_wasEditing = false;
static bool g_gizmoUsed = false;
static String g_markLabel;

static SizeType CountObjects(const String& text)
{
	SizeType count = 0;
	for (SizeType at = text.find("\"className\""); at != String::npos; at = text.find("\"className\"", at + 1))
		count++;
	return count;
}

static GameObjectBase* SelectedObject(SizeType* pIndex = nullptr)
{
	ObjectRef selected = Selection::GetSelected();
	if (!selected.Is<Entity>())
		return nullptr;

	const EntityId id = selected.As<Entity>()->GetId();
	const auto& objects = Scene::GetCurrent().GetGameObjects();
	for (SizeType i = 0; i < objects.size(); i++)
	{
		if (objects[i]->GetEntity().GetId() == id)
		{
			if (pIndex) *pIndex = i;
			return objects[i];
		}
	}
	return nullptr;
}

// Loads a snapshot, keeping the same object selected (by its place in the scene).
static void Restore(const String& text)
{
	SizeType index = 0;
	const bool hadSelection = SelectedObject(&index) != nullptr;

	Selection::ClearSelection();
	Scene::LoadFromString(text);
	g_baseline = text;

	const auto& objects = Scene::GetCurrent().GetGameObjects();
	if (hadSelection && index < objects.size())
		Selection::SetSelected(Object<Entity>(objects[index]->GetEntity()));
}

struct SceneSnapshot : public ICommand
{
	SceneSnapshot(const String& label, String before, String after)
		: label(label), before(std::move(before)), after(std::move(after))
	{}

	void Do() override { Restore(after); }
	void Undo() override { Restore(before); }
	const String& GetLabel() const override { return label; }

	String label;
	String before;
	String after;
};

static String MakeLabel(const String& before, const String& after)
{
	if (!g_markLabel.empty())
		return g_markLabel;

	const SizeType was = CountObjects(before);
	const SizeType now = CountObjects(after);
	if (now > was) return now - was == 1 ? "Add object" : "Add objects";
	if (now < was) return was - now == 1 ? "Delete object" : "Delete objects";

	const GameObjectBase* obj = SelectedObject();
	const String name = obj ? obj->GetName() : String("scene");
	return (g_gizmoUsed ? "Move " : "Edit ") + name;
}

// Typing in the script editor or console, or editing settings, doesn't change the scene; don't
// compare for it.
static bool IsSceneEditWindow(ImGuiWindow* window)
{
	if (!window || !window->RootWindowDockTree)
		return true;
	const char* name = window->RootWindow->Name;
	return std::strstr(name, "ScriptEditor") == nullptr
		&& std::strstr(name, "AssetEditor") == nullptr
		&& std::strstr(name, "Debugger") == nullptr
		&& std::strstr(name, "Console") == nullptr
		&& std::strstr(name, "SettingsPanel") == nullptr;
}

void SceneUndo::Update(bool playing)
{
	PROFILE_FUNCTION();

	if (playing)
	{
		g_check = false;
		g_wasEditing = false;
		return;
	}

	if (g_needsBaseline)
	{
		g_needsBaseline = false;
		g_baseline = Scene::SaveToString();
		g_check = false;
		return;
	}

	ImGuiContext& g = *GImGui;
	const bool gizmo = ImGuizmo::IsUsing();
	const bool widget = g.ActiveId != 0 && IsSceneEditWindow(g.ActiveIdWindow);
	const bool editing = gizmo || widget;
	if (gizmo)
		g_gizmoUsed = true;

	// An interaction just ended: a widget released, a drag dropped, a gizmo let go
	if (g_wasEditing && !editing)
		g_check = true;
	g_wasEditing = editing;

	if (!g_check || editing || ImGui::IsMouseDown(ImGuiMouseButton_Left))
		return;
	// Wait while a second click could still make this a double-click: the snapshot below can take
	// a long frame in a big scene, and a frame that long between the clicks loses the double-click
	// (opening an asset from Assets, a folder, a script).
	if ((f32)(g.Time - g.IO.MouseClickedTime[ImGuiMouseButton_Left]) < g.IO.MouseDoubleClickTime)
		return;
	g_check = false;

	String now = Scene::SaveToString();
	if (now != g_baseline)
	{
		const String label = MakeLabel(g_baseline, now);
		CommandHistory::Add(new SceneSnapshot(label, std::move(g_baseline), now));
		g_baseline = std::move(now);
	}
	g_gizmoUsed = false;
	g_markLabel.clear();
}

void SceneUndo::MarkChanged(const char* label)
{
	g_check = true;
	if (label)
		g_markLabel = label;
}

void SceneUndo::Rebase(bool clearHistory)
{
	if (clearHistory)
		CommandHistory::Clear();
	g_needsBaseline = true;
	g_check = false;
	g_markLabel.clear();
}
