---
title: ecs module
sidebar_label: ecs
---

```wren
import "ecs" for Entity
```

The entity at the bottom of every GameObject. Most scripts never need this module: `GameObject` has `component`, `addComponent`, `getComponent`, `hasComponent`, `removeComponent` and `isValid` itself, and those call through to its entity. See [GameObjects](../gameobjects.md).

## Entity

An ID that components attach to.

<!-- api Entity -->

The component classes are listed in the [framework reference](framework.md#components).
