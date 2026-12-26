---
title: Gauntlet
sidebar_label: Introduction
slug: /
---

Gauntlet is a small 3D game engine with an integrated editor, scripted in [Wren](https://wren.io). It runs on Windows and Linux, and its source is available: free to read, and free to make and sell games with (see the licence).

![The Gauntlet editor](./img/editor.jpg)

## What's in it

- **Engine:** an entity component system, a resource system, an OpenGL ES 3 renderer with Slang shaders, Bullet physics, navigation meshes, a software audio mixer, online play over the network or Steam, and Wren scripting.
- **Editor:** a scene view with picking and transform gizmos, the hierarchy, inspector, asset browser, console and profiler. Undo and redo cover every scene edit. Press F5 to play in the Game panel, or F11 to give the game the whole window.
- **Script editor and debugger:** edit Wren scripts in the editor and save to reload them. Set breakpoints, step through code, and look at the call stack and variables while the game waits.
- **Projects:** a game is a folder with a `.project` file and its assets. The editor opens any project from its start screen.
- **Packaging:** File > Package Game puts the player, your assets and settings in a folder, ready to zip and share. You don't need a compiler.

## The Gilded Sin sample

Every download comes with **Gilded Sin**, a top-down dungeon crawler inspired by the arcade classic the engine is named after. It has four heroes, two campaigns, local co-op for up to four players, chests, levers, gates, torch-lit rooms with soft shadows, and lava. Its own page, [Gilded Sin](/gilded-sin), says how to play. Its gameplay, camera, HUD and render pipeline are all Wren scripts, so it's also the best place to see how things are done.

![The Great Hall, the Crypt, the Bone Sanctum and the Breach, four levels of Gilded Sin](./img/levels.jpg)

## Where to start

1. [Install Gauntlet](getting-started/install.md), or [build it from source](getting-started/build-from-source.md).
2. Take [a tour of the editor](getting-started/tour.md) with the Gilded Sin sample open.
3. Follow the tutorials: [your first project](tutorials/first-project.md), [your first script](tutorials/first-script.md), [building a level](tutorials/level.md), [a render pipeline](tutorials/render-pipeline.md), [packaging your game](tutorials/packaging.md) and [making a game online](tutorials/online.md).
4. Keep the [scripting overview](scripting/overview.md) and the [API reference](scripting/api/framework.md) at hand while you work.
