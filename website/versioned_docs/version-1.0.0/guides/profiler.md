---
title: The profiler
sidebar_label: Profiler
---

The Profiler panel shows where each frame's time goes. Open it from the View menu (it's docked at the bottom).

## The graph

The graph covers the last 300 frames. Each frame's time is stacked by category, so you can see at a glance what grew:

| Category | What's in it |
|---|---|
| Engine | Everything not in another category |
| Input | Reading the keyboard, mouse and gamepads |
| Scripts | Wren: `Game.update`, GameObject updates, script calls |
| Physics | The Bullet step and syncing transforms |
| Animation | Animators and skinning |
| Particles | Updating and drawing particle systems |
| Render | The render pipeline, shadows, draw calls |
| UI | Dear ImGui (the editor's panels, and a game's UI) |
| Audio | Mixing |
| Editor | The editor's own work, such as the scene view |
| Present | Waiting for the frame to be shown (vsync) |

Two lines mark the time a frame can take at 60 fps (16.7 ms) and at 30 fps (33.3 ms). Above the graph are the average frame rate and frame time over the last 60 frames.

Hover a frame to see its time per category. Click it to inspect that frame: the history stops so it doesn't scroll away.

## Buttons

- **Pause** stops recording; **Live** follows the latest frame again.
- **Worst frame** inspects the slowest frame in the history.

## The call tree

Below the graph is the frame you're inspecting (or the latest one, while live) as a call tree. Each row is a profiled scope, with the scopes it called nested under it:

| Column | |
|---|---|
| Total ms | Time in the scope, including the scopes under it |
| Self ms | Time in the scope itself |
| Calls | How many times it ran in that frame (calls from the same place are merged) |
| Of frame | Its share of the frame |

Older frames keep their graph but may lose their call tree; the panel says so when it's gone.

## In engine code

Engine and editor code marks scopes with macros from `gauntlet/engine/core/profiler.hpp`:

```cpp
void Renderer::Render()
{
    PROFILE_SCOPE("Render", ProfileCategory::RENDER);   // a named scope in a category
    ...
}

void Thing::Update()
{
    PROFILE_FUNCTION();   // named after the function, in its parent's category
}
```

A scope without a category takes its parent's. Recording doesn't allocate memory, so it's cheap enough to leave on; only the main thread is recorded.
