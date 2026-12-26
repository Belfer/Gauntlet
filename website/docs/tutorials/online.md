---
title: Making a game online
sidebar_label: Making a game online
---

In this tutorial you make a small game that two or more machines play together: each player rolls a coloured ball around the level, and everyone sees everyone's ball. Along the way you use the pieces every network game in Gauntlet is made of: hosting and joining, players on other machines, network ids and RPCs. [Network games](../guides/networking.md) explains them in more depth.

Start from the project of [your first project](first-project.md): a floor, a lamp and the `Viewpoint` camera. Use the Gilded Sin sample's `Models/Environment` and `Shaders` folders as that tutorial does.

## How it will work

One copy of the game **hosts**. It runs the game: it gives each player a ball and moves the balls with each player's input. The others **join** it: they send their player's input to the host, and show the balls where the host says they are. You'll try it with two copies of the game on one computer, which the editor can start for you.

## Add the controls

The balls move with actions, so that the host can read every player's input the same way, wherever they play.

1. Make an `Input` folder, open it, right-click in it and choose **New Asset > Input Map**. Rename `NewInputMap.inputmap` to `game.inputmap` (F2).
2. Select `game.inputmap`, and click **Use it** to make it the project's input map.
3. Add four actions, `move_left`, `move_right`, `move_up` and `move_down`. For each, click **Add event** and press its key: **A**, **D**, **W** and **S**. Push a pad's left stick too, if you have one.

The asset now reads, in part:

```json
"move_left":  { "deadzone": 0.2, "events": ["key:A", "axis:LEFT_X-"] },
"move_right": { "deadzone": 0.2, "events": ["key:D", "axis:LEFT_X+"] },
"move_up":    { "deadzone": 0.2, "events": ["key:W", "axis:LEFT_Y+"] },
"move_down":  { "deadzone": 0.2, "events": ["key:S", "axis:LEFT_Y-"] }
```

## The ball

Make `Scripts/ball.wren` (right-click > **New File...** in the Assets panel):

```wren
import "core" for Time
import "math" for Vec3
import "framework" for GameObject, Transform, MeshFilter, MeshRenderer

// One player's ball. The host moves it; everyone else sees it move.
#!components(Transform, MeshFilter, MeshRenderer)
class Ball is GameObject {
    construct new(data) {
        super(data)
        _trx = component(Transform)
        _mf = component(MeshFilter)
        _mr = component(MeshRenderer)
    }

    transform { _trx }
    meshRenderer { _mr }

    player { _player }
    player=(p) { _player = p }

    start() {}

    update() {
        // Only the machine that owns the ball moves it: the host
        if (!isAuthority || _player == null) return

        var move = _player.getVector("move_left", "move_right", "move_down", "move_up")
        var step = Vec3.new(move.x, 0, -move.y) * 4 * Time.deltaTime
        transform.position = transform.position + step
    }
}
```

`isAuthority` is true on the machine that owns the object, which is the host unless a script says otherwise. A client never moves a ball itself.

`_player.getVector` reads that player's own device. On the host, a player on another machine has a device of their own too, fed with what their machine sends, so this line works for every player.

Save the script, then make the asset the game will spawn:

1. Right-click in a `GameObjects` folder and choose **New GameObject > Ball**.
2. Select `Ball.gameobject`. Under **Mesh Filter**, click **+** and drop `Models/Environment/coin_coin_0.mesh` on the new slot; under **Mesh Renderer**, click **+** and drop `floor_tile_large_0.material` on it.
3. Set the **Transform**'s scale to 0.05 on every axis.

## Host, join and spawn

Make `Scripts/game.wren`. A class called `Game` in a file called `game.wren` runs for the whole game (see the [scripting overview](../scripting/overview.md#the-game-class)):

```wren
import "math" for Vec3, Vec4
import "device" for Input, Key, Players, Player
import "graphics" for UI
import "framework" for GameObject
import "network" for Network
import "ball" for Ball

class Game {
    static config() {}

    static init() {
        __balls = {}
        __colours = [Vec4.new(1, 0.3, 0.2, 0.6), Vec4.new(0.2, 0.6, 1, 0.6), Vec4.new(0.3, 1, 0.3, 0.6), Vec4.new(1, 0.9, 0.2, 0.6)]

        // A machine that joins late gets the balls made before it came
        Network.onPeerJoined {|peer| Network.replay(peer) }

        // When the game ends for this machine, its balls go
        Network.onDisconnected {|peer, reason|
            for (ball in __balls.values) ball.destroy()
            __balls.clear()
        }
    }

    static update() {
        // This machine's player: the keyboard and mouse (a machine that joins brings its own)
        if (Players.count == 0 && (Network.isServer || !Network.isActive)) Players.join(Input.keyboardMouse)

        if (!Network.isActive && !Network.isJoining) {
            if (Input.getKeyOnce(Key.h)) Network.host()
            if (Input.getKeyOnce(Key.j)) Network.join("127.0.0.1")
        } else if (Input.getKeyOnce(Key.l)) {
            Network.leave()
        }

        // The host gives every player a ball, and takes away the balls of players who left
        if (Network.isServer) {
            for (player in Players.list) {
                if (!__balls.containsKey(player.index)) {
                    Network.rpc(Game, "spawn", [Network.reserveId(), player.index])
                }
            }
            for (index in __balls.keys.toList) {
                if (!Players.isActive(index)) Network.rpc(Game, "remove", [index])
            }
        }

        UI.text(status, 640, 40, 28, Vec4.new(1, 1, 1, 1), 1)
        if (Network.lastError != "") UI.text(Network.lastError, 640, 80, 22, Vec4.new(1, 0.5, 0.4, 1), 1)
    }

    static render() {}

    static status {
        if (Network.isServer) return "Hosting: %(Network.peers.count) machines, %(Players.count) players. L: leave"
        if (Network.isActive) return "Peer %(Network.localPeer), ping %(Network.ping(1).round) ms. L: leave"
        if (Network.isJoining) return "Joining..."
        return "H: host   J: join 127.0.0.1"
    }

    // Run by the host, here and on every other machine
    #!rpc(callLocal = true, replay = true)
    static spawn(id, index) {
        var ball = GameObject.load("[assets]/GameObjects/Ball.gameobject")
        ball.netId = id
        ball.syncTransform = true
        ball.player = Player.new(index)
        ball.transform.position = Vec3.new(index * 2 - 3, 0.5, 0)
        ball.meshRenderer.highlight = __colours[index % 4]
        __balls[index] = ball
    }

    #!rpc(callLocal = true, replay = true)
    static remove(index) {
        var ball = __balls.remove(index)
        if (ball != null) ball.destroy()
    }
}
```

What each part does:

- **Players.** Each machine adds a player for its keyboard and mouse. When a machine joins, its players join the game too: every machine then has the same list of players, numbered the same way, and `Players.list` has them all.
- **Hosting and joining.** **H** hosts on port 7777 (the **Network Port** setting). **J** joins a game on this computer, `127.0.0.1`; on another computer, use the host's address on your network, such as `192.168.1.20`. While it waits, `Network.isJoining` is true; if it fails, `Network.lastError` says why.
- **Spawning.** Only the host decides who gets a ball. For each player without one, it calls `spawn` with `Network.rpc`: an RPC, which runs the method on every machine. `#!rpc` marks the method as one that can be called that way; `callLocal = true` runs it on the host too. Only the host may call it, which is the default for an RPC.
- **Network ids.** `Network.reserveId()` gives the next free network id. Every machine gives its new ball that id, so the ball is the same object everywhere: the host's position updates reach the right ball. Objects in the scene file get theirs when the scene loads; objects made during play need one like this.
- **Syncing.** With `syncTransform` on, the ball's owner (the host) sends its position and rotation about 30 times a second, and the other machines ease their ball towards it.
- **Late joiners.** `replay = true` makes the host keep each call to `spawn` and `remove`. When a machine joins, `Network.replay(peer)` sends it every kept call, in order, so it makes the balls that already exist.

## Try it with two windows

1. Click the screen button beside **Play** (it shows **1**), set **Windows** to 2, and leave **Start online** off.
2. Press **F5**. The game runs in the Game panel, and a second copy opens in a window of its own on the right, with the network overlay in its corner.
3. Click the Game panel and press **H**: it hosts, and a ball appears for your player.
4. Click the other window and press **J**: it joins. Two balls now show in both windows.
5. Move each ball with **WASD** in its own window. Each machine's input goes to the host, the host moves the balls, and both windows show them moving.

Press **L** in the second window to leave: its ball goes from the host's game. Press **J** again to come back.

Press **F5** again to stop; the extra window closes with it.

To see how the game copes with a slow connection, set the play windows' **Arguments** to `--net-overlay --net-sim latency=150,jitter=30` and play again: the second window's ball follows its keys a moment late, and still moves smoothly. The overlay shows each machine's ping.

## Playing on two computers

[Package the game](packaging.md), copy it to the other computer, and change the address the game joins to the host's address on your network (the host's network settings show it, such as `192.168.1.20`). Both computers need the same package: a joiner with a different build is turned away, and `Network.lastError` says why.

Over the internet, the host's router needs UDP port 7777 forwarded to it. Builds with Steam don't: see [Steam](../guides/networking.md#steam).

## Next

- Let players find games instead of typing an address: `Network.searching` and `Network.games`, in [finding games](../guides/networking.md#finding-games).
- Make something happen to a ball on every machine with an RPC on the ball itself: a `#!rpc` method on `Ball`, called with `ball.rpc("name", [args])`. See the [framework reference](../scripting/api/framework.md#networking).
- Send the mouse's aim from a player's machine with a [player vector](../guides/networking.md#players).
- Look up every call in the [network module](../scripting/api/network.md).
