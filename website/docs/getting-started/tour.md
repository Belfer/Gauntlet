---
title: A tour of the editor
sidebar_label: Editor tour
---

This page walks through what you see when you open the editor. Open the Gilded Sin sample to follow along: it has something in every panel.

## The start screen

Run `GauntletEditor` without a project and it opens on the start screen.

- **New project** starts an empty project. Give it a name and a location (letters, digits, spaces, `-` and `_` only), then press **Create**. See [your first project](../tutorials/first-project.md).
- **Open project...** asks for a `.project` file.
- **Recent projects** lists the last 12 projects you opened, newest first. Click one to open it. Hover a row to see its path, and click the cross on the right to take it off the list. A project that was moved or deleted shows as "Missing".

The first time you run the editor, the list holds the Gilded Sin sample.

Opening a project starts a new editor window on it and closes the start screen. You can also skip the start screen by passing a project on the [command line](../reference/command-line.md):

```sh
GauntletEditor path/to/Name.project
```

:::note
On Linux, **Open project...** doesn't show a file dialog yet. Open a project from the recent list or from the command line instead.
:::

## The main window

![The editor with the Gilded Sin sample open](../img/editor.jpg)

The default layout puts the hierarchy on the left, the inspector on the right, the assets and console along the bottom, and the Scene, Game and Script Editor panels sharing the middle. Every panel can be dragged by its tab and docked somewhere else. **View > Reset layout** puts them back and reopens the Scene, Game, Inspector, Assets and Console panels.

The editor remembers which panels are open, the layout and the scene camera for each project, in the project's `user/` folder.

### The menu bar

| Menu | Item | Shortcut | What it does |
|---|---|---|---|
| File | New project... | | Creates a project and switches to it |
| | Open project... | | Opens another project |
| | Open recent | | Switches to a recent project |
| | Open scene | | Opens any `.scene` file in the project's `assets/` |
| | Save scene | Ctrl + S | Saves the open scene |
| | Reload scripts | Ctrl + R | Recompiles every script and reloads the scene from its file |
| | Package game... | | Opens the Package Game panel (see [packaging](../tutorials/packaging.md)) |
| | Convert to asset ids... | | Gives an older project's files ids (see [asset ids](../guides/assets-and-materials.md#asset-ids)) |
| | Exit | | Closes the editor |
| Edit | Undo | Ctrl + Z | Undoes the last edit; the item names it, such as "Undo Move Torch" |
| | Redo | Ctrl + Y | Redoes it (Ctrl + Shift + Z works too) |
| View | Scene ... Debugger | Ctrl + 1 to 7 | Shows or hides a panel |
| | Settings, Profiler, Resources, Asset Editor, Types | | Shows or hides a panel |
| | Maximize game | F11 | Gives the game the whole window while it plays |
| | Reset layout | | Puts the panels back where they started |
| | UI scale | | The size of the editor's text and widgets, 0.75x to 2x |
| | Light theme | | Switches between the dark and light themes |

Switching to another project saves the open scene first, then starts a new editor on that project.

Ctrl + R reads the scene back from its file. Save first (Ctrl + S) if you want to keep your changes.

### The play bar

In the middle of the menu bar are the play controls and the scene picker:

- **Play** (F5) starts the game in the Game panel. Press it again (it turns into **Stop**) to end the run.
- **Pause** (F6) holds the game; press it again to resume.
- **Next frame** (F7) runs one frame while paused.
- The screen button with a number beside **Play** sets how many copies of the game Play runs, for trying a network game: the Game panel and up to three windows of their own. See [trying it in the editor](../guides/networking.md#trying-it-in-the-editor).
- The scene name opens a list of every scene in the project. Pick one to open it. An asterisk after the name means the scene has unsaved changes.

Playing saves the scene first. Stopping reloads it from that file, so anything that happened during the run is thrown away. Undo, redo, save and reload are off while the game plays.

On the right of the bar is the engine version and, after scripts reload, a status:

- **Scripts reloaded** in green. Click it to dismiss it.
- **Script error** in red. A script error pauses the game. Click it to open the console and carry on.

## The panels

### Scene

The Scene panel shows the open scene through the editor's own camera, drawn by the project's render pipeline.

| Do this | To |
|---|---|
| Hold the right mouse button and use W A S D, or the arrow keys | Fly around |
| Q / E while flying | Go down / up |
| Mouse wheel while flying | Change the flying speed |
| Shift | Go three times faster |
| Mouse wheel (not flying) | Step forwards and backwards |
| Middle mouse button | Pan |
| F | Frame the selected object |
| Left click | Select the object under the mouse |

The bar in the top-left corner shows the scene's name and a button that draws every physics collider (see [physics](../guides/physics.md)). Next to it are the gizmo controls for the selected object:

- **Move** (W), **Rotate** (E), **Scale** (R) and **All**.
- **Local** / **World** switches the gizmo between the object's own axes and the world's. It's hidden while scaling.
- **Snap** (the magnet) snaps to steps. A box next to it sets the step: 1 unit for moving, 10 degrees for rotating and 0.1 for scaling, to start with.

Objects without a mesh, such as lights, cameras and empty colliders, would be invisible, so the scene view draws an icon for each and outlines its collider in green. Click the icon or inside the outline to select it. The selected object's collider is outlined in yellow, mesh or not.

With the Scene panel focused, Ctrl + D duplicates the selected object, Delete deletes it, and Ctrl + C / Ctrl + V copy and paste it.

Drag a `.gameobject` asset from the asset browser into the Scene panel to place one, 5 metres in front of the camera.

### Hierarchy

The Hierarchy lists every object in the open scene. Click one to select it. Right-click it for **Duplicate** and **Delete**. Drag one into the asset browser to save it as a `.gameobject` asset, or drag a `.gameobject` asset into the hierarchy to add one to the scene.

The Hierarchy opens and closes with the Scene panel.

### Game

The Game panel runs the game while you play. It shows the size the game renders at in the top-right corner, with a button to maximise it (F11). Press F11 again to bring the editor back.

The game only gets keyboard and mouse input while the Game panel is focused. Click it to give the game input. If the panel is hidden behind another tab, the game keeps running without input.

### Inspector

The Inspector shows whatever is selected.

- **An object in the scene:** its name, its script class and the `.gameobject` asset it came from, the properties its script declares, then each of its components. See [scenes and GameObjects](../guides/scenes-and-gameobjects.md) and [components](../guides/components.md).
- **A `.gameobject` asset:** its class, the values it sets for that class's properties, and its components.
- **A material:** its shader and a widget for each property the shader declares. See [assets and materials](../guides/assets-and-materials.md).
- **Any other file:** what the editor can tell about it (a mesh's vertex count, a texture's preview, a script's classes, a shader's properties).

For a file, a row of icon buttons sits beside its name; hover one to see what it does. They open a scene, open the file in the Asset Editor or the Script Editor, play and stop a sound, switch an animation or skeleton between JSON and binary, show the **details** (path, size, date, id and the files that use it), find the file in the Assets panel, and show it in Explorer.

### Assets

The asset browser shows the project's `assets/` folder: a folder tree on the left, the open folder's files on the right.

- Double-click a folder to open it, a scene to open it, a `.gameobject`, `.skeleton` or `.animation` to open it in the Asset Editor, or a `.wren`, `.shader`, `.txt`, `.json` or `.md` file to edit it in the Script Editor.
- Back, forward and up buttons sit at the top; the mouse's back and forward buttons and Backspace work too. Click a part of the path to go there.
- The search box filters the open folder by name.
- Double-click a file's name, or press F2, to rename it. Scripts, shaders and includes are found by their names, so a name another one already has turns red and isn't taken.
- Drag a file onto a part of the path to move it into that folder. References to it keep working.
- Right-click a file for **Import** (models and PNG images) and **Delete...**. Right-click a folder for **Import**, which imports every model and PNG directly inside it.
- Right-click an empty space to make something in the open folder:
  - **New Folder**.
  - **New File...**: an empty file of any kind. Type its name with the extension, such as `player.wren`; text files open in the Script Editor.
  - **New Asset**: **Scene** (an empty scene; double-click it to open it), **Material** (pick its shader in the Inspector), **Shader...** (a starter unlit shader with a `Tint` colour), **Input Map**, **Animation** and **Skeleton** (empty, in JSON, for the Asset Editor).
  - **New GameObject**: a `.gameobject` asset of any GameObject class in your scripts.
  - **New Data Asset**: a `.data` file of any `DataAsset` class.

**Delete...** asks first. If other files still use the file (or anything in the folder), it lists them: their references to it go missing if you delete it anyway. Deleting removes the file from disk; there's no recycle bin.

:::note
Renaming, moving and deleting files in the asset browser only work on Windows for now.
:::

### Console

The console shows the engine's log: debug messages in grey, information in green, warnings in yellow and errors in red. **Clear** empties it and **Copy** copies it to the clipboard. It scrolls to the newest line unless you've scrolled up.

The same log is written to `user/log.txt` in the project folder. See [files](../reference/files.md).

### Script Editor and Debugger

The Script Editor edits Wren scripts with syntax highlighting. Saving a script (Ctrl + S) reloads the scripts and the scene when the game isn't playing. The Debugger shows breakpoints, the call stack and variables while a script is paused. See [debugging scripts](../guides/debugging.md).

### Settings

The Settings panel edits the project's settings, your own, and the editor's. See [projects and settings](../guides/projects-and-settings.md).

### Profiler

The Profiler graphs where each frame's time goes. See [the profiler](../guides/profiler.md).

### Resources and Asset Editor

The Resources panel lists every asset the engine knows, what's loaded and what's wrong; see [asset ids](../guides/assets-and-materials.md#asset-ids). The Asset Editor previews a `.gameobject`, skeleton or animation in its own tab, for adding sockets and animation events; see [the Asset Editor](../guides/scenes-and-gameobjects.md#the-asset-editor).

### Types

The Types panel lists what the engine has picked up from your scripts: the classes that extend the engine's base classes (such as `GameObject` and `RenderPipeline`), the properties each GameObject class declares, and the component types. Use it to check that a new class was found.

## Next

- [Your first project](../tutorials/first-project.md)
- [Keyboard shortcuts](../reference/shortcuts.md)
