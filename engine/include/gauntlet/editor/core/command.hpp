#pragma once

#include <gauntlet/engine/core/type.hpp>
#include <gauntlet/engine/core/byte_types.hpp>

struct ICommand
{
	virtual ~ICommand() {}
	virtual void Do() = 0;
	virtual void Undo() = 0;
	// Shown in the Edit menu: "Undo <label>"
	virtual const String& GetLabel() const = 0;
	// Whether it edits the scene, so undoing it changes whether the scene matches its file.
	// Settings edits don't.
	virtual bool ChangesScene() const { return true; }

	u64 id = 0; // set by CommandHistory::Add, unique for the session
};

// The edits that can be undone. Add takes a command that was already done.
class CommandHistory
{
public:
	static ICommand& Add(ICommand* pCmd);
	static void Clear();

	static bool CanRedo();
	static bool CanUndo();

	static void Redo();
	static void Undo();

	// How many edits are applied.
	static SizeType GetPosition();
	// The id of the last applied edit to the scene (0 for none): compare it with the one taken
	// when the scene was saved to know whether the scene matches its file.
	static u64 GetSceneState();

	static const String& GetUndoLabel();
	static const String& GetRedoLabel();
};

// Scene undo. Rather than every edit recording itself, the editor compares the scene with how it
// was after each interaction (a widget released, a gizmo drag ended, a key or menu action) and
// keeps both versions when it changed. So any edit undoes: moves, inspector fields, properties,
// added, deleted, duplicated and dropped objects.
class SceneUndo
{
public:
	// Once a frame while editing (not while playing).
	static void Update(bool playing);

	// Something changed the scene outside a widget (a shortcut, a drop): check it this frame.
	static void MarkChanged(const char* label = nullptr);

	// The scene was loaded: take it as it is now, keeping the history (play stopped, scripts
	// reloaded) or dropping it (another scene was opened).
	static void Rebase(bool clearHistory);
};
