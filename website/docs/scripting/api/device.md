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

### Gamepad

| Method | Description |
|---|---|
| `Input.getButton(button)` | Whether the gamepad button is held down. `button` is a `GamepadButton` value. |
| `Input.getButtonOnce(button)` | Whether the button went down this frame. |
| `Input.getAxis(axis)` | The current value of a stick or trigger. `axis` is a `GamepadAxis` value. |
| `Input.setPadVibration(leftRumble, rightRumble)` | Sets the rumble motors. |
| `Input.setPadLightbarColor(r, g, b)` | Sets the pad's light bar colour, on pads that have one. |
| `Input.resetPadLightbarColor()` | Puts the light bar colour back. |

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
