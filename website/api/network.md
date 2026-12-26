---
title: network module
sidebar_label: network
---

```wren
import "network" for Network
```

Network games: hosting and joining, the machines in the game, calling methods on other machines (RPCs), finding games and the session's events. All members are static. For how a network game is put together (who runs what, how players and objects are shared), read [Network games](../../guides/networking.md) first; [Making a game online](../../tutorials/online.md) builds one step by step.

GameObjects have their own network members (`netId`, `authority`, `syncTransform`, `rpc`): see the [framework reference](framework.md#networking). Players have theirs (`peer`, `isLocal`, `vector`): see the [device reference](device.md#players).

## Session

<!-- api Network: Session -->

```wren
if (Input.getKeyOnce(Key.h)) Network.host()
if (Input.getKeyOnce(Key.j)) Network.join("192.168.1.20")
if (Network.lastError != "") System.print(Network.lastError)
```

## Peers

Each machine in the game is a peer, numbered by the host: the host is 1, clients 2, 3 and so on. Offline, this machine is peer 1.

<!-- api Network: Peers -->

## Objects

<!-- api Network: Objects -->

## RPCs

An RPC (remote procedure call) runs a method on other machines. Mark the method with `#!rpc`; a GameObject's methods are called with `rpc` on the object, a class's static methods with `Network.rpc`.

```wren
class Lobby {
    #!rpc(mode = "any")
    static chat(text) {
        System.print("Peer %(Network.remoteSender): %(text)")
    }
}

Network.rpc(Lobby, "chat", ["Hello"])
```

`#!rpc` takes these options, all optional:

| Option | Values | Default | What it does |
|---|---|---|---|
| `mode` | `"authority"`, `"any"` | `"authority"` | Who may call it: the object's authority (the host, for a static method), or any machine. A call from anyone else is refused. |
| `reliability` | `"reliable"`, `"reliable_unordered"`, `"unreliable"` | `"reliable"` | Whether the call is resent until it arrives, and kept in order with the channel's other reliable calls. Use `"unreliable"` for things sent often, where only the latest matters. |
| `callLocal` | `true`, `false` | `false` | Whether the call runs on the calling machine too. |
| `channel` | 0 to 5 | 0 | Ordered calls on different channels don't wait for each other. |
| `replay` | `true`, `false` | `false` | The host keeps its reliable calls to everyone for the scene, and `Network.replay(peer)` sends them again to a client that loads it late. For changes that last, such as a door opening. |

Arguments are nulls, bools, numbers, strings, lists, maps, `Vec2`, `Vec3`, `Vec4`, `Quat` and GameObjects with a network id (they arrive as that machine's object, or `null` if it has none). A call goes through the host: a client's call is checked there, run there if it is for the host or for everyone, and passed on. Calls of up to 256 KB are sent in pieces.

<!-- api Network: RPCs -->

## Events

Every handler is called with `(peer, reason)`: the peer it's about, and a sentence saying why for failures and disconnects. Take the arguments you need.

<!-- api Network: Events -->

```wren
Network.onPeerJoined {|peer| System.print("Peer %(peer) joined") }
Network.onDisconnected {|peer, reason| _message = reason }
```

## Transports

<!-- api Network: Transports -->

## Finding games

<!-- api Network: Finding games -->

```wren
Network.searching = true
for (game in Network.games) {
    System.print("%(game["name"]): %(game["players"])/%(game["maxPlayers"]) %(game["detail"])")
}
```

## Debugging

<!-- api Network: Debugging -->
