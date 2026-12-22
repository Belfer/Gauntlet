---
title: device module
sidebar_label: device
---

```wren
import "device" for Input, Key, MouseButton, GamepadButton, GamepadAxis, Screen
```

Keyboard, mouse, gamepad and touch input, and the window size.

In the editor, the game only gets keyboard and mouse input while the Game panel is focused: click it to play.

## Input

All members are static.

### Keyboard

| Method | Description |
|---|---|
| `Input.getKey(key)` | Whether the key is held down. `key` is a `Key` value. |
| `Input.getKeyOnce(key)` | Whether the key went down this frame (held this frame, not the last). |

```wren
if (Input.getKey(Key.w)) move.z = move.z + 1
if (Input.getKeyOnce(Key.e)) useNearest()
```

### Mouse

| Method | Description |
|---|---|
| `Input.getMouse()` | Whether mouse input is available. |
| `Input.getMouseButton(button)` | Whether the button is held down. `button` is a `MouseButton` value. |
| `Input.getMouseButtonOnce(button)` | Whether the button went down this frame. |
| `Input.getMouseX()` | The mouse's x position. |
| `Input.getMouseY()` | The mouse's y position. |

The mouse position is in the game's pixels, measured like `Screen.width` and `Screen.height`. To use it with `UI`, which works on a 720-unit-high canvas, scale it the way Dungeon's hero picker does:

```wren
var s = Screen.height > 0 ? UI.height / Screen.height : 1
var mx = Input.getMouseX() * s
var my = Input.getMouseY() * s
```

### Gamepads

Up to `Input.maxGamepads` (8) pads at once. Each has a number from 0 that it keeps while it is connected; a pad unplugged and plugged back in gets its old number again if no other pad took it. Pads SDL doesn't know by itself are covered by the community controller database, which is built into the engine. For a pad it still doesn't know, put a `gamecontrollerdb.txt` with its mapping next to the game's executable.

| Method | Description |
|---|---|
| `Input.gamepadCount` | How many pads are connected. |
| `Input.isGamepadConnected(pad)` | Whether pad number `pad` is connected. |
| `Input.gamepadName(pad)` | The pad's name, or `""`. |
| `Input.gamepadType(pad)` | `"xbox"`, `"playstation"`, `"nintendo"`, `"other"` or `"unknown"`, for button prompts. |
| `Input.gamepadConnected(pad)` | True for the one frame in which the pad was plugged in (pads already plugged in count on the first frame). |
| `Input.gamepadDisconnected(pad)` | True for the one frame in which the pad was unplugged. |
| `Input.getButton(button, pad)` | Whether the button is held on that pad. `button` is a `GamepadButton` value. |
| `Input.getButtonOnce(button, pad)` | Whether the button went down this frame on that pad. |
| `Input.getAxis(axis, pad)` | A stick (-1 to 1, up and right positive) or trigger (0 to 1) on that pad. `axis` is a `GamepadAxis` value. No deadzone is applied. |
| `Input.getButton(button)`, `getButtonOnce(button)`, `getAxis(axis)` | The same on any pad: held or pressed on any of them; the axis furthest from zero. |
| `Input.rumble(pad, low, high, seconds)` | Runs the rumble motors (each 0 to 1) for `seconds`; a new call replaces the last. |
| `Input.setPadLight(pad, r, g, b)` | Sets the light bar colour (0 to 1 each) on pads that have one (DualShock 4, DualSense). |

```wren
for (pad in 0...Input.maxGamepads) {
  if (Input.gamepadConnected(pad)) System.print("Pad %(pad): %(Input.gamepadName(pad))")
  if (Input.getButtonOnce(GamepadButton.south, pad)) Input.rumble(pad, 0.3, 0.6, 0.2)
}
```

### Touch

| Method | Description |
|---|---|
| `Input.getNumTouches()` | How many points are touching the screen. |
| `Input.getTouchId(index)` | The ID of the touch at `index`, or -1 if there isn't one. The index can change from frame to frame; the ID stays with the finger. |
| `Input.getTouchX(index)` | The touch's x position, or 0 if there isn't one. |
| `Input.getTouchY(index)` | The touch's y position, or 0 if there isn't one. |

## Key

Keyboard keys, for `Input.getKey` and `Input.getKeyOnce`.

| Values |
|---|
| `Key.a` to `Key.z` (every letter) |
| `Key.left`, `Key.right`, `Key.up`, `Key.down` (arrow keys) |
| `Key.space`, `Key.enter`, `Key.escape` |

No other keys are bound yet.

## MouseButton

| Value |
|---|
| `MouseButton.left` |
| `MouseButton.right` |
| `MouseButton.middle` |

## GamepadButton

| Value | Button |
|---|---|
| `GamepadButton.south` | Bottom face button |
| `GamepadButton.east` | Right face button |
| `GamepadButton.west` | Left face button |
| `GamepadButton.north` | Top face button |
| `GamepadButton.shoulderLeft` | Left shoulder |
| `GamepadButton.shoulderRight` | Right shoulder |
| `GamepadButton.select` | Select |
| `GamepadButton.start` | Start |
| `GamepadButton.leftStickPress` | Left stick click |
| `GamepadButton.rightStickPress` | Right stick click |
| `GamepadButton.dPadUp` | D-pad up |
| `GamepadButton.dPadRight` | D-pad right |
| `GamepadButton.dPadDown` | D-pad down |
| `GamepadButton.dPadLeft` | D-pad left |

## GamepadAxis

| Value |
|---|
| `GamepadAxis.leftStickX` |
| `GamepadAxis.leftStickY` |
| `GamepadAxis.rightStickX` |
| `GamepadAxis.rightStickY` |
| `GamepadAxis.leftTrigger` |
| `GamepadAxis.rightTrigger` |

## Screen

The size the game is drawn at: the window, or in the editor the Game panel. Both members are static.

| Member | Description |
|---|---|
| `Screen.width` | Width in pixels. |
| `Screen.height` | Height in pixels. |
