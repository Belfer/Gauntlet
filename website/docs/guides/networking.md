---
title: Network games
sidebar_label: Network games
---

Gauntlet games can be played over a network: on the local network, over the internet to an address with an open port, or through Steam. Players on other machines are players like any other, so the same game code runs local co-op and online play. [Making a game online](../tutorials/online.md) builds one step by step; the [network module](../scripting/api/network.md) lists every call.

## How it works

One machine **hosts** the game and runs it: its scripts decide what happens. The others **join** it and show what the host tells them. Each running copy of the game is a **peer**, numbered by the host: the host is peer 1, clients are 2, 3 and so on.

| | What it is |
|---|---|
| **Device** | A keyboard and mouse, or a pad |
| **Player** | One person in the game, playing with one device. A machine can have several |
| **Peer** | One running copy of the game, with its local players |

Every frame, each client sends its players' input to the host. The host runs the game with it and sends back what the clients need: RPCs (method calls) for things that happen, and the positions of moving objects.

## Hosting and joining

```wren
import "network" for Network

Network.host()                     // on the Network Port setting, 7777 by default
Network.join("192.168.1.20")       // or "192.168.1.20:7777"
Network.leave()
```

`join` returns at once. `Network.isJoining` is true until the host answers; then `Network.isActive` is true and `onJoined` runs, or the join failed, `onJoinFailed` runs and `Network.lastError` says why. The host refuses a joiner whose game doesn't match its own:

- a different engine version, or a different **Game Version** setting;
- different `#!rpc` methods in the scripts;
- different input actions in the input map;
- not enough free player slots for the joiner's players (**Max Players** counts players on every machine).

Hosting over the internet needs the host's **Network Port** (UDP) open to the internet; Steam needs no ports at all (see [Steam](#steam)).

The command line can host or join as the game starts, before any menu: `--host`, `--join <address>` and `--port <port>`. The game's scripts load first.

## Players

Every machine has the same player slots. A player on another machine is in `Players.list` like the local ones: `player.isLocal` is false for them, and `player.peer` is their machine.

On the host, a remote player's input is read with the same calls as a local player's: `player.isActionPressed("attack")`, `player.getVector("left", "right", "down", "up")`. Their device is a remote device of their own (`Input.isRemote(player.device)`), fed with what their machine sends. Only actions travel, each as its strength; reading keys or the mouse directly only sees this machine's own devices.

Anything else the host needs from a player's machine goes in a **player vector**: a named `Vec3` that the player's own machine sets and that travels with their input. Gilded Sin sends where the mouse points:

```wren
// On the player's machine
if (player.isLocal && player.usesKeyboardMouse) player.setVector("aim", mouseWorldPoint)

// On the host
var aim = player.vector("aim")   // null until one arrives
```

`player.ownerDevice` is the device the player uses on their own machine, so the host can show the right button prompts.

## Objects

A GameObject that should be the same on every machine needs a **network id** (`netId`).

- **Objects in the scene file** get one when the scene loads, numbered in the file's order. Every machine must load the same scene file: RPCs for another scene are refused.
- **Objects made during play** get one from the host: `Network.reserveId()` gives the next free id (0 on a client). Give it to the new object and tell the clients to make theirs with the same id, in an RPC.

Each networked object has an **authority**, the peer that owns it: the host unless set otherwise. With `syncTransform` on, the authority sends the object's position and rotation about 30 times a second, and the other machines ease it towards them.

```wren
var id = Network.reserveId()
spawnBolt(id, position, direction)        // on the host
rpc("spawnBolt", [id, position, direction])   // and on the clients
```

`Network.find(netId)` gives this machine's object with that id.

## RPCs

An RPC runs a method on other machines. Mark it with `#!rpc`, then call it with `rpc` on a GameObject or `Network.rpc` for a static method of any class:

```wren
#!rpc(mode = "any", callLocal = true)
hit(damage) { _health = _health - damage }

// Anywhere
rpc("hit", [10])
```

By default only the object's authority (or the host, for static methods) may call an RPC, it's sent reliably and in order, and it doesn't run on the machine that calls it. The [network module](../scripting/api/network.md#rpcs) lists the options and the kinds of arguments it can send. Inside an RPC, `Network.remoteSender` is the peer that called it.

Calls go through the host, which checks each client's call against the RPC's mode before running or passing it on. A refused call is logged on the host.

## Joining a game under way

A client can join while the host's game is running. It loads the host's scene, then the host has to catch it up on what changed since the scene loaded:

- An RPC marked `#!rpc(replay = true)` is kept by the host when it's sent reliably to everyone. `Network.replay(peer)` sends every kept call again, in order, to a client that has just loaded the scene: doors that opened, chests that were taken. `Network.forget(netId)` drops an object's kept calls once the object is gone.
- Objects made during play, and objects of the scene file that are gone, are up to the game: Gilded Sin's host sends a list of them.

`Scene.serial` changes with every scene load, even of the same scene again, so a script can tell a fresh load from the one it already caught up with.

## Finding games

While `Network.searching` is on, `Network.games` lists the games of this project that answer: on the local network, the search asks on the **Network Port** and the three ports after it, once a second; with Steam, it lists the game's public lobbies anywhere. Each game is a map with its `address` (for `join`), the host's `name`, `players`, `maxPlayers`, `version` and `detail`. The host sets `detail` with `Network.advertise("Level 2")`.

## Steam

A build with the Steam transport plays through Valve's relays: no ports to open, and games are found worldwide as Steam lobbies. Build the engine with `-DGAUNTLET_STEAM=ON` and `STEAMWORKS_SDK_DIR` set to an unpacked Steamworks SDK (it isn't in the repository: Valve's terms). `steam_api` is then copied next to the executables.

- `Network.transports` includes `"steam"` in such a build, and `Network.transport = "steam"` uses it for the next host, join or search. The **Network Transport** setting is the default.
- Addresses are `steam:<SteamID64>`.
- When Steam didn't start the game, the **Steam App ID** setting tells Steam which game it is: 480 (Valve's Spacewar) for testing, your own once you have one.

## Trying it in the editor

The button beside **Play**, a screen with a number, sets how many copies of the game Play runs, 1 to 4: the editor's Game view, and the rest in their own windows down the right of the screen. Stop, or closing the editor, closes them.

| Option | What it does |
|---|---|
| Windows | How many copies run |
| Start online | The editor's game hosts (`--host`) and the windows join it (`--join 127.0.0.1`). Off, every copy starts as the game does, and you host and join from the game's own menus |
| Arguments | Added to each window's command line: `--net-overlay` by default |

These are kept in the editor settings: **Play Windows**, **Play Online** and **Play Window Arguments**.

To try a bad connection, add `--net-sim loss=5,latency=80,jitter=20` to the arguments (packets lost in percent, delay and its variation in milliseconds), or call `Network.simulate(5, 80, 20)` from a script. `--net-overlay`, or `Network.overlay = true`, shows the peers, their ping, the players and the traffic over the game.

To place a game window yourself, set `GAUNTLET_WINDOW=x,y,width,height` in its environment.

## Settings

| Setting | Default | What it does |
|---|---|---|
| Network Transport | `lan` | How machines talk: `lan` (UDP), or `steam` in a Steam build |
| Network Port | 7777 | The UDP port a host listens on, and joiners connect to when the address has none |
| Game Version | empty | Players play together only with the same game version (and engine version, scripts and input actions) |
| Steam App ID | 480 | The game's Steam app id, when Steam didn't start the game (Steam builds only) |
| Max Players | 4 | Player slots, counting every machine's players |

## Command line

| Argument | What it does |
|---|---|
| `--host` | Hosts a game once the scripts have loaded |
| `--join <address>` | Joins the game at `address` |
| `--port <port>` | The port to host on, instead of the **Network Port** setting |
| `--net-sim loss=5,latency=80,jitter=20` | Makes the connection worse on purpose |
| `--net-overlay` | Shows the network overlay |

They're arguments of the game (`Gauntlet`, or a packaged game), not of the editor: give them to the editor's extra Play windows through **Arguments**.
