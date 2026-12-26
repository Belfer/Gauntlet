---
title: Input and local players
sidebar_label: Input and players
---

Games read input as named **actions** (`move_left`, `attack`, `ui_accept`), not as keys and buttons. An **input map** asset says which keys, mouse buttons, gamepad buttons and stick directions trigger each action, so players can use a keyboard, a pad or both, and can rebind them. It works like [Godot's InputMap](https://docs.godotengine.org/en/stable/tutorials/inputs/inputevent.html#inputmap), except that the map is an asset and the project settings point at it.

Several people can play on one computer: each **player** has their own input device. The keyboard and mouse together are one device and each gamepad is another, so a second player needs a pad.

## The input map asset

An input map is a JSON file with the `.inputmap` extension anywhere under `assets/`. The **Input Map** project setting names the one the game uses, for example `[assets]/Input/game.inputmap`. Gilded Sin's is `demo/assets/Input/dungeon.inputmap`.

```json
{
    "actions": {
        "move_left":  { "deadzone": 0.2, "events": ["key:A", "axis:LEFT_X-", "button:DPAD_LEFT"] },
        "move_right": { "deadzone": 0.2, "events": ["key:D", "axis:LEFT_X+", "button:DPAD_RIGHT"] },
        "attack":     { "deadzone": 0.3, "events": ["mouse:LEFT", "axis:TRIGGER_RIGHT+"] },
        "ui_accept":  { "deadzone": 0.2, "events": ["key:ENTER", "key:SPACE", "button:SOUTH"] }
    }
}
```

Each action has a **deadzone** (0 to 0.99; 0.2 if left out) and a list of **events**:

| Event | Examples | Values |
|---|---|---|
| `key:<name>` | `key:W`, `key:SPACE`, `key:LEFT_SHIFT` | `A`–`Z`, `0`–`9`, `SPACE`, `ENTER`, `ESCAPE`, `TAB`, `BACKSPACE`, `UP`, `DOWN`, `LEFT`, `RIGHT`, `LEFT_SHIFT`, `RIGHT_SHIFT`, `LEFT_CONTROL`, `RIGHT_CONTROL`, `LEFT_ALT`, `RIGHT_ALT`, `F1`–`F12`, `KP_0`–`KP_9`, `KP_ENTER`, `INSERT`, `DELETE`, `HOME`, `END`, `PAGE_UP`, `PAGE_DOWN`, punctuation (`COMMA`, `PERIOD`, `MINUS`…) |
| `mouse:<button>` | `mouse:LEFT` | `LEFT`, `RIGHT`, `MIDDLE` |
| `button:<button>` | `button:SOUTH` | `SOUTH` (A / Cross), `EAST` (B / Circle), `WEST` (X / Square), `NORTH` (Y / Triangle), `SHOULDER_LEFT`, `SHOULDER_RIGHT`, `SELECT`, `START`, `STICK_LEFT`, `STICK_RIGHT`, `DPAD_UP`, `DPAD_DOWN`, `DPAD_LEFT`, `DPAD_RIGHT` |
| `axis:<axis><+ or ->` | `axis:LEFT_X-`, `axis:TRIGGER_RIGHT+` | `LEFT_X`, `LEFT_Y`, `RIGHT_X`, `RIGHT_Y`, `TRIGGER_LEFT`, `TRIGGER_RIGHT`; up and right are `+` |

An action's **strength** goes from 0 to 1. Keys and buttons are 0 or 1. A stick or trigger direction stays at 0 up to the deadzone and rises to 1 at full tilt. The action is **pressed** while its strength is above 0.

### Editing it in the editor

Right-click in the Assets panel and choose **New Asset > Input Map** to make one (`NewInputMap.inputmap`) with the `ui_*` actions filled in. Select an `.inputmap` asset to edit it in the Inspector; every change is saved straight away, and the running map reloads if it is the project's.

- **Use it** makes the asset the project's input map (the **Input Map** setting, which also has an asset field in the Project settings).
- Type a name and press **Add action** to add one. Double-click an action to rename it; its right-click menu also moves it up or down or deletes it.
- **Deadzone** sets the action's deadzone.
- **Add event** waits for you to press a key or a gamepad button, or push a stick or trigger, and adds it. The mouse buttons have their own buttons there, and you can also type an event such as `axis:LEFT_X-`. The cross next to an event removes it.

## Reading actions in scripts

```wren
import "device" for Input

// Any device: menus, and single-player games.
if (Input.isActionJustPressed("ui_accept")) confirm()

// Movement as a vector: x right, y up, at most length 1, with a round deadzone.
var move = Input.getVector("move_left", "move_right", "move_down", "move_up")
```

| Method | Description |
|---|---|
| `Input.isActionPressed(action)` | Held now. |
| `Input.isActionJustPressed(action)` | Went down this frame. |
| `Input.isActionJustReleased(action)` | Went up this frame. |
| `Input.getActionStrength(action)` | 0 to 1. |
| `Input.getActionAxis(negative, positive)` | `positive`'s strength minus `negative`'s: -1 to 1. |
| `Input.getVector(left, right, down, up)` | The four actions as a `Vec2`, like Godot's `Input.get_vector`: the round deadzone is the four actions' average. |

Each takes an optional last argument, the **device**: `Input.keyboardMouse`, a pad number (0 to 7), or `Input.anyDevice` (the default). A player reads only their own device (below).

## Local players

`Players` keeps the local players: up to the **Max Players** project setting (4 unless set; at most 8). Each player has a number, from 0, that they keep for the whole session, and one device.

Players join in one of two ways:

- **Pressing to join:** while `Players.joining` is on (a "press A to join" screen), pressing the join action (`ui_accept` unless `Players.joinAction` names another) on a device no player uses adds a player for it.
- **From a script:** `Players.join(device)` adds a player for a device, for example the keyboard and mouse for player 1.

```wren
import "device" for Input, Players

class Lobby {
    static start() {
        Players.joining = true
    }

    static update() {
        for (player in Players.list) {
            if (Players.joined(player.index)) System.print("%(player) joined")
        }
        if (Players.count > 0 && Input.isActionJustPressed("pause")) {
            Players.joining = false
            startGame()
        }
    }
}
```

Each `Player` reads only their own device:

```wren
var move = player.getVector("move_left", "move_right", "move_down", "move_up")
if (player.isActionJustPressed("attack")) attack()
if (player.usesKeyboardMouse) aimAtMouse() else aimWithStick(player.getVector("aim_left", "aim_right", "aim_down", "aim_up"))
player.rumble(0.4, 0.8, 0.2) // does nothing for the keyboard player
```

**Unplugged pads.** A player whose pad is unplugged keeps their number; their device is `Input.noDevice`, so their actions read as released, and `Players.deviceLost(player)` is true for a frame (a good moment to pause). When the same pad comes back, it's theirs again. Any free device pressing the join action also takes over a player without a device. Either way, `Players.deviceRestored(player)` is true for a frame.

## Players on other machines

In a [network game](networking.md), players on other machines are in `Players.list` too, with the same numbers on every machine. `player.isLocal` is false for them and `player.peer` is their machine (the host is 1).

On the host, read their input the same way as a local player's: their device is a remote device fed with the actions their machine sends, and `Input.isRemote(player.device)` is true for it. Only actions travel, so read input through actions, not keys. What actions can't carry, such as where the mouse points in the world, goes in a **player vector**:

```wren
if (player.isLocal) player.setVector("aim", mouseWorldPoint)   // on the player's machine
var aim = player.vector("aim")                                  // on the host: null until one arrives
```

`player.ownerDevice` is the device they use on their own machine, for button prompts. See [players in network games](networking.md#players).

## Rebinding

Scripts can change the map while the game runs, for a controls menu:

```wren
import "device" for Input, InputMap

// Wait for a key or button, then bind it.
var event = Input.pressedEvent(player.device)   // "key:F", "button:NORTH", "axis:RIGHT_X+" or ""
if (event != "") {
    InputMap.clearEvents("interact")
    InputMap.addEvent("interact", event)
    InputMap.saveOverrides()
}
```

`InputMap.saveOverrides()` keeps every action whose events differ from the asset with the player's settings, and they come back on the next run. `InputMap.resetOverrides()` puts the asset's events back. See the [device API](../scripting/api/device.md#inputmap) for everything `InputMap` can do.

## Keys, the mouse and typed text

Actions are the way to read controls, but scripts can read devices directly too:

- `Input.getKey(Key.f1)` and `Input.getKeyOnce(Key.f1)` for a key held or just pressed; `Input.getMouseButton`, `Input.getMouseX()` and `Input.getMouseY()` for the mouse. See the [device API](../scripting/api/device.md#input).
- `Input.text` is what was typed this frame, as the keyboard layout makes it: letters, digits, the numpad and symbols. Use it for a text field such as a player name or a chat line. Backspace and Enter aren't in it; read them with `getKeyOnce`:

```wren
_name = _name + Input.text
if (Input.getKeyOnce(Key.backspace) && _name.count > 0) _name = _name[0..-2]
if (Input.getKeyOnce(Key.enter)) submit(_name)
```

### The mouse cursor

`Screen.cursor` sets what the mouse cursor does while the game runs:

| Mode | |
|---|---|
| `"visible"` | The system's arrow. The default. |
| `"hidden"` | No cursor: the game draws its own. |
| `"locked"` | Hidden, and the mouse never runs out of room: for mouse look. |
| `"confined"` | Shown, and kept inside the window. |

In the editor's Game panel it applies while the game has the mouse, and `"locked"` acts like `"hidden"`.

## Gamepads

Up to 8 pads can be connected. Pads that SDL doesn't know by itself are covered by the community controller database, which is built into the engine. For a pad it still doesn't recognise, put a `gamecontrollerdb.txt` with its mapping (from [SDL_GameControllerDB](https://github.com/mdqinc/SDL_GameControllerDB)) next to the game's executable.
