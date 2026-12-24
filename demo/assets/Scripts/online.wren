import "core" for Time
import "meta" for Meta
import "math" for Vec2, Vec3, Quat
import "framework" for GameObject, Rpc, Scene
import "network" for Network
import "gamestate" for GameState

// Online play (MULTIPLAYER_PLAN.md, phase 1 step 5). The host runs the game: every hero, monster,
// shot and prop, with the input its clients send for their players. A client shows what the host
// sends: its characters are puppets that follow the host's positions, animations and health, and
// the host's effects and sounds play again on it. The host's world changes reach clients as
// RPCs; what a client's players do reaches the host as their input.
//
// - Objects made during play on the host: Online.spawned(obj, file, props) right after
//   GameObject.load; Online.despawned(obj) right before they go.
// - Characters' animation and health, and the party's purses: Online.update, a few times a second.
// - Effects and sounds: Online.echo, from Fx and Sfx.
// - A client that loads the level late (joining mid-run): Online.catchUp(peer) sends it what
//   changed since the level loaded: the objects made and removed, the breakables smashed, and
//   every #!rpc(replay = true) call (Network.replay).
class Online {
    static init() {
        __spawns = []
        __echoes = []
        __stateClock = 0
        __memberClock = 0
        __setters = {}
    }

    static active { Network.isActive }
    static isHost { Network.isActive && Network.isServer }
    static isClient { Network.isActive && !Network.isServer }
    // Whether this machine only shows the game: its world objects follow the host and run no
    // game logic of their own.
    static puppet { Network.isActive && !Network.isServer }

    // Heroes' network ids: the party slot's, the same on every machine (Network.reserveId hands
    // out ids from 0x10000000; these sit above them).
    static heroId(slot) { 536870912 + slot }

    // Whether a party member plays on this machine.
    static isLocal(member) { member.pad == null || member.pad.isLocal }

    // --- Objects made during play ---

    // Host: obj was just loaded from file; clients load it too, where it is at the end of the
    // frame, then set props (a map of property name to value: "speed": 30 sets obj.speed = 30).
    static spawned(obj, file) { spawned(obj, file, null) }
    static spawned(obj, file, props) {
        if (!isHost) return
        obj.netId = Network.reserveId()
        obj.syncTransform = true
        __spawns.add([obj, file, props])
        changes_
        __live[obj.netId] = [obj, file, props]
    }

    // Host: a shot (Projectile) was just fired; clients fire one the same way, which flies
    // straight on its own (no transform stream) until the host removes it.
    static shot(shot, file) {
        if (!isHost) return
        var props = {"kind": shot.kind, "direction": shot.direction, "speed": shot.speed, "lifetime": shot.lifetime + 1}
        if (shot.coreColor != null) props["coreColor"] = shot.coreColor
        if (shot.rimColor != null) props["rimColor"] = shot.rimColor
        // A hero's: the client that plays them judges its hits (Projectile.netClaim_).
        if (shot.owner != null && shot.owner.isValid && shot.owner.netId != 0 && GameState.memberOf(shot.owner) != null) props["ownerId"] = shot.owner.netId
        spawned(shot, file, props)
        shot.syncTransform = false
    }

    // Host: obj is about to go; clients remove theirs (obj.netRemove()).
    static despawned(obj) {
        if (!isHost || obj.netId == 0) return
        sendSpawns_()
        Network.rpc(Online, "despawn_", [obj])
        var id = obj.netId
        changes_
        // One of the level's own objects (ids from 1; Network.reserveId's start far above).
        if (__live.remove(id) == null && id < 268435456) __gone.add(id)
        Network.forget(id)
    }

    // Host: sends the objects spawned so far now, so an RPC to one of them that follows finds it.
    static flush() {
        if (isHost) sendSpawns_()
    }

    // Host: a breakable at pos was smashed from dir. Clients smash theirs there (set dressing is
    // spawned to each machine's Detail setting, so it has no network id).
    static smashed(pos, dir) {
        if (!isHost) return
        Network.rpc(Online, "smash_", [pos, dir])
        changes_
        __smashes.add(pos)
    }

    // --- A client loading the level late ---

    // What the host has changed in the scene loaded now (each load starts afresh, Scene.serial).
    static changes_ {
        if (__serial != Scene.serial) {
            __serial = Scene.serial
            __live = {}
            __gone = []
            __smashes = []
        }
    }

    // Host: peer has just loaded the level the run is in. Sends it the level as it is now: the
    // objects made during play where they stand, the level's objects that are gone, the
    // breakables smashed, then every call kept for it (Network.replay).
    static catchUp(peer) {
        if (!isHost) return
        sendSpawns_()
        changes_
        for (s in __live.values.toList) {
            var obj = s[0]
            if (obj.isValid) {
                var t = obj.transform
                Network.rpcId(peer, Online, "spawn_", [s[1], obj.netId, t.position, t.rotation, t.scale, s[2]])
            } else {
                __live.remove(obj.netId)
            }
        }
        // One message each: the network sends big ones in pieces.
        if (__gone.count > 0) Network.rpcId(peer, Online, "gone_", [__gone])
        if (__smashes.count > 0) Network.rpcId(peer, Online, "cleared_", [__smashes])
        Network.replay(peer)
        for (m in GameState.party) {
            if (m.obj != null && m.obj.isValid) m.obj.catchUp(peer)
        }
        System.print("Caught peer %(peer) up: %(__live.count) objects made, %(__gone.count) gone, %(__smashes.count) smashed")
    }

    // The level's objects that the host removed before this machine loaded it.
    #!rpc
    static gone_(ids) {
        for (id in ids) {
            var obj = Network.find(id)
            if (obj != null && obj.isValid) obj.netRemove()
        }
    }

    // Breakables the host smashed before this machine loaded the level: they go quietly.
    #!rpc
    static cleared_(list) {
        for (pos in list) {
            var best = null
            var near = 0.35
            for (b in GameState.breakables.toList) {
                if (b.isValid) {
                    var d = (b.transform.position - pos).magnitude
                    if (d < near) {
                        near = d
                        best = b
                    }
                }
            }
            if (best != null) {
                GameState.removeBreakable(best)
                best.destroy()
            }
        }
    }

    #!rpc
    static smash_(pos, dir) {
        var best = null
        var near = 0.35
        for (b in GameState.breakables.toList) {
            if (b.isValid) {
                var d = (b.transform.position - pos).magnitude
                if (d < near) {
                    near = d
                    best = b
                }
            }
        }
        if (best != null) best.smash(dir)
    }

    #!rpc
    static spawn_(file, id, position, rotation, scale, props) {
        var obj = GameObject.load(file)
        obj.netId = id
        obj.transform.position = position
        obj.transform.rotation = rotation
        obj.transform.scale = scale
        if (props != null) {
            for (p in props) setter_(p.key).call(obj, p.value)
        }
    }

    #!rpc
    static despawn_(obj) {
        if (obj != null && obj.isValid) obj.netRemove()
    }

    static setter_(name) {
        if (!__setters.containsKey(name)) __setters[name] = Meta.compileExpression("Fn.new {|o, v| o.%(name) = v }").call()
        return __setters[name]
    }

    static sendSpawns_() {
        for (s in __spawns) {
            var obj = s[0]
            if (obj.isValid) {
                var t = obj.transform
                Network.rpc(Online, "spawn_", [s[1], obj.netId, t.position, t.rotation, t.scale, s[2]])
            }
        }
        __spawns.clear()
    }

    // --- Effects and sounds ---

    // Host: Fx or Sfx called name with args; clients play it too (unreliable, gathered per frame).
    static echo(target, name, args) {
        if (!isHost) return
        __echoes.add([target == "sfx" ? 1 : 0, name, args])
    }

    #!rpc(reliability = "unreliable")
    static echoes_(list) {
        for (e in list) Rpc.invoke_(e[0] == 1 ? __sfx : __fx, e[1], e[2], 1)
    }

    // The Fx and Sfx classes (fx.wren imports this module, so they register themselves).
    static effects(fx, sfx) {
        __fx = fx
        __sfx = sfx
    }

    // --- Each frame ---

    static update() {
        if (!isHost) {
            __spawns.clear()
            __echoes.clear()
            return
        }
        sendSpawns_()
        var n = 0
        var batch = []
        for (e in __echoes) {
            batch.add(e)
            if (batch.count >= 10) {
                Network.rpc(Online, "echoes_", [batch])
                batch = []
            }
        }
        if (batch.count > 0) Network.rpc(Online, "echoes_", [batch])
        __echoes.clear()

        var dt = Time.unscaledDeltaTime
        __stateClock = __stateClock + dt
        if (__stateClock >= 1 / 15) {
            __stateClock = 0
            sendCharacters_()
        }
        __memberClock = __memberClock + dt
        if (__memberClock >= 0.2) {
            __memberClock = 0
            sendMembers_()
        }
    }

    // Every character's state, animation and health: [obj, state, clip, speed x100, looping,
    // health] each, in messages of up to 30.
    static sendCharacters_() {
        var list = []
        var add = Fn.new {|c|
            if (c != null && c.isValid && c.netId != 0) {
                var a = c.animator
                list.add(c)
                list.add(c.state == null ? 0 : c.state)
                list.add(a.current)
                list.add((a.speed * 100).round)
                list.add(a.looping)
                list.add(c.health.round)
            }
        }
        for (h in GameState.heroObjects) add.call(h)
        for (e in GameState.enemies) add.call(e)
        var i = 0
        while (i < list.count) {
            var end = (i + 180).min(list.count)
            Network.rpc(Online, "characters_", [list[i...end]])
            i = end
        }
    }

    #!rpc(reliability = "unreliable")
    static characters_(list) {
        var i = 0
        while (i + 5 < list.count) {
            var c = list[i]
            if (c != null && c.isValid) c.netApply(list[i + 1], list[i + 2], list[i + 3] / 100, list[i + 4], list[i + 5])
            i = i + 6
        }
    }

    // The party's purses and belts, and the run's kills, keys, time and greed (Vesper's Hoard).
    static sendMembers_() {
        var list = [GameState.kills, GameState.keys, GameState.time, GameState.greed]
        for (m in GameState.party) {
            list.add([m.health, m.maxHealth, m.gold, m.potions, m.fury, m.flask, m.furyTime, m.secondWinds, m.vigor, m.whetstone, m.ironRind, m.boneCharm])
        }
        Network.rpc(Online, "members_", [list])
    }

    #!rpc(reliability = "unreliable")
    static members_(list) {
        GameState.kills = list[0]
        GameState.keys = list[1]
        GameState.time = list[2]
        GameState.greed = list[3]
        var party = GameState.party
        for (i in 4...list.count) {
            var k = i - 4
            if (k < party.count) {
                var m = party[k]
                var s = list[i]
                m.health = s[0]
                m.maxHealth = s[1]
                m.gold = s[2]
                m.potions = s[3]
                m.fury = s[4]
                m.flask = s[5]
                m.furyTime = s[6]
                m.secondWinds = s[7]
                m.vigor = s[8]
                m.whetstone = s[9]
                m.ironRind = s[10]
                m.boneCharm = s[11]
            }
        }
    }
}
