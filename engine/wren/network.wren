import "framework" for Rpc

// The game's network session: host or join, the peers, RPCs on classes, and events.
// GameObjects have netId, authority, syncTransform and rpc (framework module); Players have
// peer and isLocal (device module).
class Network {
    //! Session
    foreign static host_(port)
    /// Hosts a game on the **Network Port** setting, or on `port`. False if it can't (the port is taken, say: `lastError` says why).
    static host() { host_(0) }
    static host(port) { host_(port) }
    /// Joins the game at `address`: `"ip"` or `"ip:port"` on the local network, or an address from `games`. True when joining is under way: `isJoining` until the host answers, then `isActive`, or offline again with `lastError` saying why (and `onJoinFailed`).
    foreign static join(address)
    /// Leaves the game, or stops hosting it (the clients are told).
    foreign static leave()

    /// Whether this machine is hosting or has joined a game.
    foreign static isActive
    /// Whether this machine is hosting.
    foreign static isServer
    /// Whether a `join` is waiting for the host's answer.
    foreign static isJoining
    /// Why the last host or join failed, or why the game ended, as a sentence for the player. Empty when nothing went wrong.
    foreign static lastError

    //! Peers
    /// This machine's peer id: 1 when hosting or offline, 2, 3... for clients in the order they joined.
    foreign static localPeer
    /// Every peer in the game, this machine included, as a list of ids.
    foreign static peers
    /// The round trip to `peer` in milliseconds. The host knows every client's; a client knows the host's.
    foreign static ping(peer)
    /// The address `peer` is reached at, for showing: an IP and port, or `steam:<SteamID64>`.
    foreign static address(peer)

    //! Objects
    /// A network id for an object made during play. Only the host hands them out (0 on a client): give the object the id, then tell the others to make theirs with it, by an RPC.
    foreign static reserveId()
    /// The GameObject with this network id on this machine, or `null`.
    foreign static find(netId)
    /// Host: sends a client that loaded the scene late every `#!rpc(replay = true)` call made to everyone since the scene loaded, in order.
    foreign static replay(peer)
    /// Host: drops the kept replay calls of the object with this network id, once it's gone.
    foreign static forget(netId)

    //! Debugging
    /// Whether the network overlay shows: peers, pings, players and traffic (the `--net-overlay` command line turns it on).
    foreign static overlay
    foreign static overlay=(v)
    /// Makes this machine's connection worse on purpose, to try the game on a bad network: `lossPercent` of the packets dropped (0 to 100), and `latencyMs` plus up to `jitterMs` more of delay each way. `simulate(0, 0, 0)` turns it off. The `--net-sim` command line does the same.
    foreign static simulate(lossPercent, latencyMs, jitterMs)

    //! Transports
    /// The transports this build has, as names: `"lan"` (UDP, on the local network or to an address with an open port), and `"steam"` in a Steam build (Steam's relays: no ports to open).
    foreign static transports
    /// The transport the next host, join or search uses: the **Network Transport** setting until a script sets it.
    foreign static transport
    foreign static transport=(name)

    //! Finding games
    /// Whether this machine is looking for games: on the local network it asks once a second, and with Steam it lists the game's public lobbies. Turn it off once the player has picked one.
    foreign static searching
    foreign static searching=(on)
    /// Host: what the game's advert says it's doing, such as `"Level 2"`. The rest of the advert (name, players) follows the game by itself.
    foreign static advertise(detail)
    /// The games found while `searching`, as maps: `address` (what `join` takes), `name` (who hosts), `players`, `maxPlayers`, `version` (the **Game Version** setting) and `detail` (what the host advertises).
    static games {
        var out = []
        for (g in games_) {
            out.add({"address": g[0], "name": g[1], "players": g[2], "maxPlayers": g[3], "version": g[4], "detail": g[5]})
        }
        return out
    }
    foreign static games_

    //! RPCs
    /// The peer whose RPC is running, 0 outside one: who sent it.
    static remoteSender { Rpc.sender }

    foreign static rpc_(peer, cls, name, args)
    /// Calls the static `#!rpc` method `name` of class `cls` on every machine, with `args` (a list, as for `GameObject.rpc`). In the default mode, `"authority"`, only the host may call it; `#!rpc(mode = "any")` lets anyone.
    static rpc(cls, name) { rpcId(0, cls, name, []) }
    static rpc(cls, name, args) { rpcId(0, cls, name, args) }
    /// Calls it on one peer only (0: every machine).
    static rpcId(peer, cls, name, args) {
        var here = rpc_(peer, cls, name, args)
        if (here != 0) Rpc.invoke_(cls, name, args, here)
    }

    //! Events
    // Every handler is called with (peer, reason); take the arguments you need.
    /// On a client: it's in the game (`localPeer` is known now).
    static onJoined(fn) { on_(0, fn) }
    /// On a client: the host refused it, or never answered; `reason` says why.
    static onJoinFailed(fn) { on_(1, fn) }
    /// The game ended for this machine: the host left, the connection was lost, or this machine left. `reason` says which.
    static onDisconnected(fn) { on_(2, fn) }
    /// Another machine joined the game (`peer`) or left it.
    static onPeerJoined(fn) { on_(3, fn) }
    static onPeerLeft(fn) { on_(4, fn) }
    /// Removes a handler. An object that registered one should remove it when it goes.
    static off(fn) {
        if (__handlers == null) return
        for (list in __handlers.values) {
            var i = list.indexOf(fn)
            if (i >= 0) list.removeAt(i)
        }
    }

    static on_(type, fn) {
        if (__handlers == null) __handlers = {}
        if (!__handlers.containsKey(type)) __handlers[type] = []
        __handlers[type].add(fn)
    }

    static dispatch_(type, peer, reason) {
        if (__handlers == null || !__handlers.containsKey(type)) return
        for (fn in __handlers[type].toList) fn.call(peer, reason)
    }
}
