---
title: Debugging scripts
sidebar_label: Debugging scripts
---

The editor has its own script editor and a debugger for Wren. You can write and fix a script, set breakpoints, step through it line by line, and look at its variables while the game waits. Both are built on ImWren, a Wren editor and debugger library for Dear ImGui.

![The script debugger paused at a breakpoint, with the call stack and the local variables](../img/debugger.jpg)

## The Script Editor

Open it with **Ctrl + 6** or View > Script Editor.

### Opening files

- Double-click a `.wren` file in the asset browser. Shader, text, JSON and Markdown files (`.shader`, `.txt`, `.json`, `.md`) open the same way.
- Click a frame in the debugger's call stack, or a breakpoint in its list, to open that file at that line.

Each file gets a tab; hover a tab to see the file's full path. Drag tabs to reorder them, and middle-click one to close it. Right-click a tab to save it, close it, close the others, close the tabs to its right, close every saved file or close them all, copy its path or show it in the asset browser. Closing files with unsaved changes asks once for all of them. The files you have open (in their order), and your breakpoints, are remembered for next time.

The script editor opens files that exist. To make a new script, create the `.wren` file in the project's `assets` folder with your file manager or text editor, then double-click it in the asset browser.

### Saving

Press **Ctrl + S** to save the file you're in. Saving a `.wren` file while the game isn't playing reloads the scripts, so the change runs straight away. While the game is playing, the console tells you to stop and play again to run it.

A tab with unsaved changes is marked, and the status line under the code says "unsaved". Closing it (**Ctrl + W**, or the tab's close button) asks whether to save.

Files are saved with the line endings they had, so saving changes only what you edited.

### Editing

The editor works like most code editors. Right-click in the code for a menu with these commands.

| Shortcut | What it does |
|---|---|
| Ctrl + / | Comment or uncomment the lines |
| Tab / Shift + Tab, Ctrl + ] / Ctrl + [ | Indent / outdent the selected lines |
| Alt + Up / Alt + Down | Move the lines up / down |
| Shift + Alt + Up / Shift + Alt + Down | Duplicate the lines above / below |
| Ctrl + Shift + K | Delete the lines |
| Ctrl + Enter / Shift + Enter | Start a new line below / above |
| Ctrl + G | Go to a line (type `120`, or `120:8` for a column too). Clicking "Ln, Col" under the code does the same |
| Ctrl + Z / Ctrl + Y | Undo / redo |

**Several cursors.** Ctrl + click adds a cursor; Shift + Alt + drag selects a column. **Ctrl + D** selects the word at the cursor, then each press adds a cursor on its next match; **Ctrl + Shift + L** (or Ctrl + Shift + D) puts a cursor on every match. Whatever you type, delete or paste then happens at every cursor. **Escape** goes back to one cursor. The status line shows how many there are.

### Find and replace

**Ctrl + F** opens the find bar above the code, with the selected text or the word at the cursor. Matches are highlighted as you type, and the bar shows "3 of 12".

- **Enter** / **Shift + Enter** (or **F3** / **Shift + F3**, also once the bar is closed) go to the next / previous match, round to the other end of the file.
- **Aa** matches case (Alt + C); **Word** matches whole words only (Alt + W).
- **Ctrl + H** opens it with the replace field. **Replace** (Enter in the replace field) replaces the selected match and selects the next; **Replace All** (Ctrl + Alt + Enter) replaces every match in the file as one change, so one Ctrl + Z undoes it. The replacement can be empty, to delete the matches.
- **Escape** closes it.

### Find in Files

**Ctrl + Shift + F** opens the **Find in Files** panel (with the selected text, if any). It searches the text files in the project's `assets` folder (`.wren`, `.shader`, `.glsl`, `.md`, `.txt` and `.json`); press **Enter** to search. Files open in the editor are searched as they are in the editor, unsaved changes included.

- **Aa** and **Word** work as in the find bar.
- **Files to search** narrows it: `*.wren` picks files by extension, anything else (`Scripts/`, `player`) by a part of their path. Separate several with commas.
- Results are listed by file with their line numbers. Click one to open the file at the match. Right-click a file to open it, copy its path or show it in the asset browser.
- **Replace All** replaces every listed match, after asking. Files open in the editor change there, unsaved (undo with Ctrl + Z); the others are saved straight away and can't be undone. Saving `.wren` files this way reloads the scripts, as saving in the editor does.

The panel is part of the Script Editor: it shows while the Script Editor is open.

### The engine's modules

The engine's own Wren modules (`core`, `math`, `framework` and the others) can be opened to read, but they're read-only. Their tabs show a lock, and a banner says "The engine's script API, opened read-only."

### Files that change on disk

The editor checks open files for changes about once a second. If a file changes on disk and you haven't edited it in the editor, the editor follows the change. If you have, a banner says "This file changed on disk." with two buttons:

- **Reload it** throws away your edits and loads the file from disk.
- **Keep mine** keeps your edits. Saving then writes them over the file.

### Errors

When a script fails to compile, or fails at run time, the file with the problem gets a marker on the line, and a red banner at the top of the editor gives the line and the message. Click **Go to** to jump to it. The toolbar shows "Script error"; click it to open the console, where the full message and stack trace are, and carry on.

A run-time error while playing also pauses the game. With **Break on errors** on, the debugger stops at the error first, so you can see what went wrong (see below).

### Text size

| Shortcut | What it does |
|---|---|
| Ctrl + mouse wheel | Bigger or smaller text |
| Ctrl + = / Ctrl + - | Bigger / smaller text |
| Ctrl + 0 | The default size |

The size shows at the bottom right, with buttons to change it; click the size to reset it.

## The Debugger

Open it with **Ctrl + 7** or View > Debugger. When the debugger stops, it brings up both the Debugger and the Script Editor, with the line it stopped on.

### Breakpoints

Click in the gutter just left of a line number to add a breakpoint, and again to remove it. In the Script Editor, **F9** does the same for the line the cursor is on. Breakpoints show as dots in the gutter.

When the game reaches a line with a breakpoint, everything stops before that line runs. An arrow in the gutter shows where.

The debugger's **Breakpoints** list shows them all as `file:line`. Click one to open it, click its cross to remove it, or click **Remove all**.

You can set breakpoints before you play. They're kept with the project's editor settings, so they're still there the next time you open it.

### Breaking on errors

With **Break on errors** ticked (it is by default), a run-time error stops the debugger at the line that failed, before the error ends the call. A banner shows the error. You can look at the variables to see why it failed, then continue to let the error finish.

### Pausing at any time

While the game is playing, the **Break** button (or the **Pause** key) stops at the next line of your code that runs.

### Stepping

While the debugger is stopped:

| Key | Button | What it does |
|---|---|---|
| F5 | Continue | Runs on until the next breakpoint. |
| F10 | Step over | Runs the current line, then stops at the next one. Calls on the line run without stopping. |
| F11 | Step into | Steps into the method called on this line. |
| Shift + F11 | Step out | Runs to the end of the current method and stops in the one that called it. |
| Shift + F5 | Stop | Drops the call the debugger is stopped in and stops the game. |

While the debugger is stopped, F5 and F11 work the debugger, not the editor: F5 continues instead of stopping play, and F11 steps into instead of maximising the game.

### The call stack

The **Call stack** lists the methods that led to where the debugger stopped, innermost first, each with its `file:line`. Click a frame to open its file at that line and to see that frame's variables.

### Variables

The variables table shows, for the selected frame:

- **Locals:** `this`, the method's parameters and the variables in scope.
- **Captured:** static fields (`__name`) and variables the function closes over.
- **Module:** the module's top-level variables, such as its classes. Collapsed to begin with.

Expand a value that has contents, such as an object or a list, to see inside it. `Vec2`, `Vec3`, `Vec4` and `Quat` values show their components, such as `(0, 1.5, 0)`, so you don't need to expand them. Right-click a row to copy its value or its name.

### Values on hover

While the debugger is stopped, hover over a name in the code to see its value. For an object, the tooltip lists its first fields too.

### The game while paused

While the debugger is stopped, the game waits: no scripts run, and the engine doesn't update or draw the game until you continue. Continuing picks up exactly where it stopped. Stopping play (Shift + F5, or the Stop button) drops the call and leaves play mode, as usual.

## Tips

- Use `System.print("...")` to write to the console. String interpolation helps: `System.print("hp %(health) at %(transform.position)")`.
- A breakpoint in `update()` stops every frame. Put it inside an `if`, or add it once the game is in the state you want.
- `Time.deltaTime` is clamped to 0.1 s, so resuming after a long pause doesn't make objects jump.

See also: the [scripting overview](../scripting/overview.md) for hot reload, and the [shortcuts reference](../reference/shortcuts.md).
