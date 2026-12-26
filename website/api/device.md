---
title: device module
sidebar_label: device
---

```wren
import "device" for Input, InputMap, Players, Player, Key, MouseButton, GamepadButton, GamepadAxis, Screen
```

Keyboard, mouse, gamepad and touch input, and the window size.

In the editor, the game only gets keyboard and mouse input while the Game panel is focused: click it to play.

## Input

All members are static.

### Keyboard

<!-- api Input: Keyboard -->

```wren
if (Input.getKey(Key.w)) move.z = move.z + 1
if (Input.getKeyOnce(Key.e)) useNearest()
```

### Mouse

<!-- api Input: Mouse -->

The mouse position is in the game's pixels, measured like `Screen.width` and `Screen.height`. To use it with `UI`, which works on a 720-unit-high canvas, scale it the way Gilded Sin's hero picker does:

```wren
var s = Screen.height > 0 ? UI.height / Screen.height : 1
var mx = Input.getMouseX() * s
var my = Input.getMouseY() * s
```

### Gamepads

Up to `Input.maxGamepads` (8) pads at once. Each has a number from 0 that it keeps while it is connected; a pad unplugged and plugged back in gets its old number again if no other pad took it. Pads SDL doesn't know by itself are covered by the community controller database, which is built into the engine. For a pad it still doesn't know, put a `gamecontrollerdb.txt` with its mapping next to the game's executable.

<!-- api Input: Gamepads -->

```wren
for (pad in 0...Input.maxGamepads) {
  if (Input.gamepadConnected(pad)) System.print("Pad %(pad): %(Input.gamepadName(pad))")
  if (Input.getButtonOnce(GamepadButton.south, pad)) Input.rumble(pad, 0.3, 0.6, 0.2)
}
```

### Actions

Named actions from the project's input map; see [Input and local players](../../guides/input.md). Each method takes an optional last argument, the device: `Input.keyboardMouse`, a pad number, or `Input.anyDevice` (the default). `Input.noDevice` reads nothing.

<!-- api Input: Actions -->

### Touch

<!-- api Input: Touch -->

## InputMap

The project's input map, loaded from the asset the **Input Map** project setting names. Events are text: `"key:W"`, `"mouse:LEFT"`, `"button:SOUTH"`, `"axis:LEFT_X-"` (see the [guide](../../guides/input.md#the-input-map-asset) for every name). All members are static.

<!-- api InputMap -->

## Players

The players, one per device (the keyboard and mouse, or a pad). Players are numbered from 0 and keep their number for the session. All members are static.

<!-- api Players -->

### Network games

In a network game every machine has the same player slots: a player on another machine is in `Players.list` too, with `isLocal` false. On the host, a remote player's `device` is a device of its own (`Input.isRemote` is true for it), fed with the actions their machine sends, so the per-player queries work the same for every player. See [Network games](../../guides/networking.md#players).

<!-- api Players: Network games -->

Actions carry buttons and sticks. Anything else the host needs from a player's machine, such as where their mouse points in the world, goes in a named vector:

```wren
// On the player's own machine, each frame
if (player.isLocal && player.usesKeyboardMouse) player.setVector("aim", mouseWorldPoint)

// On the host
var aim = player.vector("aim")
if (aim != null) faceTowards(aim)
```

## Player

One player: `Player.new(index)`, or from `Players.list`.

<!-- api Player -->

## Key, MouseButton, GamepadAxis

Keyboard keys for `Input.getKey` and `Input.getKeyOnce`, mouse buttons for `Input.getMouseButton`, and pad sticks and triggers for `Input.getAxis`.

<!-- api-values Key, MouseButton, GamepadAxis -->

## GamepadButton

<!-- api GamepadButton -->

## Screen

The window: the size the game is drawn at (in the editor, the Game panel), VSync, fullscreen, the mouse cursor, and quitting. All members are static.

<!-- api Screen -->
