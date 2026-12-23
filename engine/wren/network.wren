import "framework" for Rpc

// The game's network session: host or join, the peers, RPCs on classes, and events.
// GameObjects have netId, authority, syncTransform and rpc (framework module); Players have
// peer and isLocal (device module).
class Network {
    foreign static host_(port)
    static host() { host_(0) }          // on the "Network Port" setting
    static host(port) { host_(port) }
    foreign static join(address)        // "ip" or "ip:port"; isJoining until the host answers
    foreign static leave()

    foreign static isActive             // hosting, or joined
    foreign static isServer             // hosting
    foreign static isJoining
    foreign static localPeer            // 1 when hosting or offline
    foreign static peers                // everyone in the game, this machine included
    foreign static ping(peer)
    foreign static address(peer)
    foreign static lastError
    foreign static reserveId()          // a netId for an object made during play (host only; 0 elsewhere)
    // Host: sends a client that loaded the scene late every #!rpc(replay = true) call made to
    // everyone since the scene loaded, in order; forget(netId) drops an object's once it is gone.
    foreign static replay(peer)
    foreign static find(netId)          // the GameObject with this netId here, or null
    foreign static forget(netId)
    foreign static overlay
    foreign static overlay=(v)
    foreign static simulate(lossPercent, latencyMs, jitterMs)

    // The peer whose RPC is running (0 outside one).
    static remoteSender { Rpc.sender }

    // Calls a static #!rpc method of a class on every machine, or on one peer with rpcId.
    //   #!rpc(mode = "any")
    //   static chat(text) { ... }
    //   ... Network.rpc(Lobby, "chat", ["hi"])
    // The default mode, "authority", lets only the host call it.
    foreign static rpc_(peer, cls, name, args)
    static rpc(cls, name) { rpcId(0, cls, name, []) }
    static rpc(cls, name, args) { rpcId(0, cls, name, args) }
    static rpcId(peer, cls, name, args) {
        var here = rpc_(peer, cls, name, args)
        if (here != 0) Rpc.invoke_(cls, name, args, here)
    }

    // Events. Every handler is called with (peer, reason); take the arguments you need.
    static onJoined(fn) { on_(0, fn) }        // a client is in (localPeer is known)
    static onJoinFailed(fn) { on_(1, fn) }    // refused, or no answer: reason says why
    static onDisconnected(fn) { on_(2, fn) }  // the session ended
    static onPeerJoined(fn) { on_(3, fn) }
    static onPeerLeft(fn) { on_(4, fn) }
    // Removes a handler (objects that go away should).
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
