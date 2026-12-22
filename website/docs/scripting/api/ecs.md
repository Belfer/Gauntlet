---
title: ecs module
sidebar_label: ecs
---

```wren
import "ecs" for Entity
```

The entity at the bottom of every GameObject. Most scripts never need this module: `GameObject` has `addComponent`, `getComponent`, `hasComponent`, `removeComponent` and `isValid` itself, and those call through to its entity. See [GameObjects](../gameobjects.md).

## Entity

An ID that components attach to.

| Member | Description |
|---|---|
| `Entity.new(id)` | An `Entity` value for an existing entity ID. |
| `Entity.create()` | Creates a new, empty entity and returns it. It isn't a GameObject and isn't saved with the scene. |
| `Entity.invalid` | An entity that refers to nothing. |
| `isValid` | Whether the entity exists. |
| `addComponent(Class)` | Adds a component of a `framework` component class and returns it. Add each component once. |
| `getComponent(Class)` | Returns the entity's component of that class. |
| `hasComponent(Class)` | Whether the entity has one. |
| `removeComponent(Class)` | Removes it. |
| `destroy()` | Destroys the entity and its components. |

The component classes are listed in the [framework reference](framework.md#components).
