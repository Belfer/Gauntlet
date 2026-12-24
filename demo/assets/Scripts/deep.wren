import "core" for Time
import "math" for Math, Vec3, Vec4, Quat
import "framework" for GameObject, Transform, MeshFilter, MeshRenderer, Animator, Collider, Light
import "graphics" for Particles
import "gamestate" for GameState
import "online" for Online
import "director" for Director
import "fx" for Fx, Sfx
import "render" for Layers
import "dares" for Dares
import "bounty" for Bounty

// The Deep, below the aerie: dark levels lit by a lantern the hero carries, with spike traps,
// and a merchant (also in the crypt, the sanctum and the aerie) who takes your gold.

// The heroes' light in the dark. One is placed in each Deep level and the first player carries
// it; in co-op it lights a copy for every other player (and for one who joins later). A downed
// hero's lantern lies where they fell and gutters low until they are back up.
#!components(Transform, Light)
class Lantern is GameObject {
    construct new(data) {
        super(data)

        _trx = component(Transform)
        _light = component(Light)
        _t = 0
        _down = 0
    }

    transform { _trx }
    light { _light }

    // The member carrying it (the placed one: the first player).
    member { _member != null ? _member : GameState.lead }
    member=(v) { _member = v }

    start() {
        if (_base == null) _base = light.intensity
        _t = Fx.rng.float(0, 10)
        if (_member == null) __lanterns = {}
    }

    // Copies the placed lantern's light onto a new one for a member.
    static lightFor(placed, m) {
        var l = GameObject.create(Lantern)
        l.member = m
        var a = placed.light
        var b = l.light
        b.constant = a.constant
        b.linear = a.linear
        b.quadratic = a.quadratic
        b.color = a.color
        b.shadowIgnoreLayers = a.shadowIgnoreLayers
        b.intensity = a.intensity
        l.base = placed.base
        l.transform.position = placed.transform.position
        return l
    }
    // How many copies the placed lantern has lit for the other players.
    static lit { __lanterns == null ? 0 : __lanterns.count }
    base { _base }
    base=(v) { _base = v }

    update() {
        var dt = Time.deltaTime
        _t = _t + dt
        if (_base == null) _base = light.intensity
        if (_member == null) keepLanterns()
        var m = member
        // A player who left takes their lantern with them.
        if (_member != null && !GameState.party.contains(m)) {
            __lanterns.remove(m.slot)
            destroy()
            return
        }
        var p = m.obj
        if (p == null || !p.isValid) return
        var down = p.health <= 0 || p.isDown
        _down = Math.damp(_down, down ? 1 : 0, 3, dt)
        // Held a little ahead of the hero, swaying as it is carried; dropped beside them when down.
        var want = down ? p.transform.position + Vec3.up * 0.4 + p.forward * 0.6 : p.transform.position + Vec3.up * 2.3 + p.forward * 0.5
        var now = transform.position
        var k = down ? 4 : 10
        transform.position = Vec3.new(Math.damp(now.x, want.x, k, dt), Math.damp(now.y, want.y, k, dt), Math.damp(now.z, want.z, k, dt))
        var flicker = 0.93 + (_t * 7.3).sin * 0.04 + (_t * 13.1).sin * 0.03
        var gutter = 1 - _down * (0.6 + (_t * 17.0).sin * 0.08)
        light.intensity = _base * flicker * gutter
    }

    // The placed lantern makes sure every other member has one.
    keepLanterns() {
        if (__lanterns == null) __lanterns = {}
        for (m in GameState.party) {
            if (m != GameState.lead && m.obj != null && !__lanterns.containsKey(m.slot)) {
                __lanterns[m.slot] = Lantern.lightFor(this, m)
            }
        }
    }
}

// Spikes in a trap tile: they wait under the floor, peek out as a warning, then shoot up and
// hurt whatever stands on the tile, hero or skeleton.
#!components(Transform, MeshFilter, MeshRenderer)
class SpikeTrap is GameObject {
    construct new(data) {
        super(data)

        _trx = component(Transform)
        _mf = component(MeshFilter)
        _mr = component(MeshRenderer)
    }

    transform { _trx }
    meshRenderer { _mr }

    #!property(type = "float", default = 0, min = 0, max = 10, tip = "Seconds into the cycle it starts at, so rows of traps rise in waves")
    phase { property("phase") }
    #!property(type = "float", default = 14, min = 0, max = 60, tip = "Damage to what stands on it when the spikes rise")
    damage { property("damage") }
    #!property(type = "float", default = 3.4, min = 1, max = 10, tip = "Seconds for one whole cycle")
    period { property("period") }

    start() {
        _base = transform.position.copy
        _t = phase
        _struck = []
    }

    // How far up the spikes are (0 hidden, 1 out) at a time in the cycle.
    height(t) {
        var p = period
        var warn = p - 1.5
        var up = p - 1.0
        var hold = p - 0.4
        if (t < warn) return 0
        if (t < up) return 0.25 + (t * 40).sin * 0.03
        if (t < up + 0.08) return 0.25 + (t - up) / 0.08 * 0.75
        if (t < hold) return 1
        return 1 - (t - hold) / 0.4
    }

    update() {
        var dt = Time.deltaTime
        var was = _t % period
        _t = _t + dt
        var t = _t % period
        var up = period - 1.0
        if (t < was) _struck.clear()

        transform.position = _base + Vec3.up * ((height(t) - 1) * 1.1)

        if (was < period - 1.5 && t >= period - 1.5) Sfx.at("swing", _base, 0.25, 0.6)
        if (was < up && t >= up) {
            Sfx.at("block", _base, 0.5, 1.4)
            Fx.dust(_base)
        }
        // While the spikes are out, everything on the tile is hurt once.
        if (t >= up && t < period - 0.4) {
            for (p in GameState.heroObjects) {
                if (p.health > 0) stab(p)
            }
            for (e in GameState.enemies.toList) {
                if (e.isValid && e.health > 0 && !e.isBoss) stab(e)
            }
        }
    }

    stab(obj) {
        if (_struck.contains(obj)) return
        var d = obj.transform.position - _base
        d.y = 0
        if (d.x.abs > 1.8 || d.z.abs > 1.8) return
        _struck.add(obj)
        var dir = d.sqrMagnitude > 0.0001 ? d.normalized : Vec3.new(0, 0, 1)
        if (obj.getHit(dir, damage)) {
            Bounty.trapHit(obj)
            Sfx.at("hit", obj.transform.position, 0.8, 1.2)
            Fx.sparks(obj.transform.position + Vec3.up * 0.4, Vec3.up)
        }
    }
}

// A grate by the lava that breathes fire: it smokes and spits embers as a warning, then a column
// of flame roars up through it. Whatever stands on it (heroes and skeletons alike) is hurt and
// set burning for a moment. levelgen.py places one on each F of a map, its floor a grate tile.
// No light of its own: the flame is particles, so it costs what the spikes do.
#!components(Transform)
class FireVent is GameObject {
    construct new(data) {
        super(data)
        _trx = component(Transform)
    }

    transform { _trx }

    #!property(type = "float", default = 0, min = 0, max = 10, tip = "Seconds into the cycle it starts at, so neighbouring vents take turns")
    phase { property("phase") }
    #!property(type = "float", default = 10, min = 0, max = 60, tip = "Damage when the flame catches you")
    damage { property("damage") }
    #!property(type = "float", default = 3, min = 0, max = 30, tip = "Burning damage after, spread over two seconds")
    burn { property("burn") }
    #!property(type = "float", default = 4.6, min = 2, max = 15, tip = "Seconds for one whole cycle")
    period { property("period") }
    #!property(type = "float", default = 1.6, min = 0.5, max = 2, tip = "Half the size of the flame's square (m)")
    reach { property("reach") }

    // Seconds of smoke before it fires, and of flame.
    static warnTime { 1.3 }
    static fireTime { 1.1 }

    // 0 quiet, 1 smoking, 2 aflame.
    stageNow { stage(_t % period) }

    // Whether it fires on its own cycle; one that doesn't waits quiet until burst() (Vesper's
    // molten vents, hoard.wren).
    cycling { true }

    // One warning and one flame now, from a vent that doesn't cycle (a cycling one ignores it).
    burst() {
        if (cycling || _shot == true) return
        _shot = true
        _t = period - FireVent.fireTime - FireVent.warnTime
    }

    // The flame's colours: its rising tongues (from, to) and the hot core over the bars.
    flameFrom { Vec4.new(1, Fx.rng.float(0.55, 0.8), 0.2, 1) }
    flameTo { Vec4.new(1, 0.12, 0, 0) }
    coreFrom { Vec4.new(1, 0.9, 0.5, 0.9) }
    coreTo { Vec4.new(1, 0.4, 0.05, 0) }

    start() {
        GameState.register(name, this)
        _base = transform.position.copy
        _t = cycling ? phase : 0
        _struck = []
        _burning = [] // [obj, seconds left, until next tick]
        _puff = 0
    }

    // In the cycle: 0 quiet, 1 warning, 2 flame.
    stage(t) {
        var fire = period - FireVent.fireTime
        if (t >= fire) return 2
        if (t >= fire - FireVent.warnTime) return 1
        return 0
    }

    update() {
        var dt = Time.deltaTime
        var was = _t % period
        // A vent that doesn't cycle stands still at the start of its cycle (quiet) between bursts.
        _t = _t + (cycling || _shot == true ? dt : 0)
        var t = _t % period
        if (t < was) {
            _struck.clear()
            if (!cycling) {
                _shot = false
                _t = 0
                t = 0
            }
        }
        var s = stage(t)
        var before = stage(was)
        var rng = Fx.rng

        _puff = _puff - dt
        if (s == 1) {
            if (before != 1) Sfx.at("swing", _base, 0.3, 0.45)
            // Smoke and the odd ember through the bars.
            if (_puff <= 0) {
                _puff = 0.07 / Fx.particleScale
                var p = _base + Vec3.new(rng.float(-reach, reach) * 0.7, 0.1, rng.float(-reach, reach) * 0.7)
                Particles.emit(p, Vec3.up * 0.8, 0.3, 1, Vec4.new(0.25, 0.22, 0.2, 0.35), Vec4.new(0.2, 0.18, 0.16, 0), 0.5, 1.0, 0.1, false)
                Fx.ember(p)
            }
        } else if (s == 2) {
            if (before != 2) {
                Sfx.at("whoosh", _base, 1, 0.45)
                Sfx.at("spell_hit", _base, 0.6, 0.55)
                Fx.shake(0.04)
            }
            // The column: a roar of flame across the grate.
            if (_puff <= 0) {
                _puff = 0.016 / Fx.particleScale
                for (i in 0...4) {
                    var p = _base + Vec3.new(rng.float(-reach, reach) * 0.75, 0.15, rng.float(-reach, reach) * 0.75)
                    Particles.emit(p, Vec3.up * rng.float(5, 8), 0.5, 1, flameFrom, flameTo, rng.float(0.7, 1.1), rng.float(0.45, 0.7), 2, true)
                }
                // A hot core low over the bars.
                Particles.emit(_base + Vec3.new(rng.float(-0.6, 0.6), 0.3, rng.float(-0.6, 0.6)), Vec3.up * 2, 0.6, 1, coreFrom, coreTo, 1.4, 0.3, 0, true)
            }
            for (p in GameState.heroObjects) {
                if (p.health > 0) scorch(p)
            }
            for (e in GameState.enemies.toList) {
                if (e.isValid && e.health > 0 && !e.isBoss) scorch(e)
            }
        } else if (_puff <= 0) {
            // Quiet: a lazy ember now and then.
            _puff = rng.float(0.4, 0.9) / Fx.particleScale
            Fx.ember(_base + Vec3.new(rng.float(-reach, reach) * 0.6, 0.1, rng.float(-reach, reach) * 0.6))
        }

        // The burning: a little damage every half second, with flames licking off them.
        if (_burning.count > 0) {
            for (b in _burning.toList) {
                var obj = b[0]
                b[1] = b[1] - dt
                b[2] = b[2] - dt
                if (!obj.isValid || obj.health <= 0 || b[1] <= 0) {
                    _burning.removeAt(_burning.indexOf(b))
                } else {
                    if (rng.float() < dt * 20 * Fx.particleScale) Fx.flame(obj.transform.position + Vec3.new(rng.float(-0.3, 0.3), rng.float(0.3, 1.5), rng.float(-0.3, 0.3)))
                    if (b[2] <= 0) {
                        b[2] = 0.5
                        if (obj.getHit(Vec3.up, Math.max(1, (burn / 4).round))) Bounty.trapHit(obj)
                    }
                }
            }
        }
    }

    scorch(obj) {
        if (_struck.contains(obj)) return
        var d = obj.transform.position - _base
        if (d.x.abs > reach || d.z.abs > reach || d.y.abs > 1.5) return
        _struck.add(obj)
        d.y = 0
        var dir = d.sqrMagnitude > 0.0001 ? d.normalized : Vec3.new(0, 0, 1)
        if (obj.getHit(dir, damage)) {
            Bounty.trapHit(obj)
            Fx.flame(obj.transform.position + Vec3.up)
            if (burn > 0) {
                _burning = _burning.where {|b| b[0] != obj }.toList
                _burning.add([obj, 2, 0.5])
            }
        }
    }
}

// A grate over a deep shaft. Shut, it is floor like any other; open, it is a hole, and what
// steps on it falls. A skeleton is gone for good (its coins and any key land at the edge); a
// hero catches the rim and climbs out where they stepped in, 25 health the poorer. A lever opens
// it ("Lever:PitA" opens the grates named PitA, as it would a gate); with a period it opens and
// shuts on a cycle, rattling first as a warning. levelgen.py places one on each O (always open),
// Q (a lever opens it) and T (on a timer) of a map, over an invisible floor.
#!components(Transform)
class Grate is GameObject {
    construct new(data) {
        super(data)
        _trx = component(Transform)
    }

    transform { _trx }

    #!property(type = "bool", default = false, tip = "Starts open: a hole")
    startOpen { property("startOpen") }
    #!property(type = "float", default = 0, min = 0, max = 30, tip = "Seconds for one shut-and-open cycle; 0 never cycles")
    period { property("period") }
    #!property(type = "float", default = 2.6, min = 0.5, max = 15, tip = "Seconds it stays open in each cycle")
    openTime { property("openTime") }
    #!property(type = "float", default = 0, min = 0, max = 30, tip = "Seconds into the cycle it starts at, so neighbouring grates take turns")
    phase { property("phase") }
    #!property(type = "float", default = 1.6, min = 0.3, max = 2, tip = "Half the size of the hole's square (m)")
    hole { property("hole") }

    // Seconds of rattling before a timed grate drops open.
    static warnTime { 0.9 }
    // Damage to a hero who falls in.
    static fallDamage { 25 }

    isOpen { _open }
    base { _base }

    start() {
        GameState.register(name, this)
        // One list for the level: grates from the last one are gone.
        __all = (__all == null ? [] : __all).where {|g| g.isValid }.toList
        __all.add(this)
        if (__falling == null) __falling = []
        if (__safe == null) __safe = []
        _base = transform.position.copy
        _shut = GameObject.load("[assets]/GameObjects/Props/GrateShut.gameobject")
        _gape = GameObject.load("[assets]/GameObjects/Props/GrateOpen.gameobject")
        _shut.transform.rotation = transform.rotation
        _gape.transform.rotation = transform.rotation
        _t = phase
        _open = startOpen
        _rattle = 0
        place()
    }

    // A lever pulled: drops open (Gate.openAll calls this). False, so the gate toast stays quiet.
    open() {
        if (_open) return false
        setOpen(true)
        if (GameState.find(name)[0] == this) Director.toast("The floor gives way")
        return false
    }

    close() {
        if (!_open) return false
        setOpen(false)
        return true
    }

    setOpen(v) {
        _open = v
        Sfx.at(v ? "gate_open" : "gate_close", _base, 0.8, v ? 1.3 : 1.5)
        Fx.bigDust(_base, v ? 12 : 6)
        Fx.shake(v ? 0.08 : 0.04)
        place()
        if (Online.isHost) rpc("netOpen_", [v])
    }

    // Online, on a client: the host's grate dropped open or shut (its sound and dust come too).
    #!rpc(replay = true)
    netOpen_(v) {
        _open = v
        place()
    }

    // Shut, the grate lies in the floor. Open, it has dropped far down the shaft: the cell is a
    // black hole with the grate's bars glinting at the bottom.
    place() {
        var jig = _rattle > 0 ? Vec3.new(Fx.rng.float(-0.03, 0.03), Fx.rng.float(0, 0.04), Fx.rng.float(-0.03, 0.03)) : Vec3.new(0, 0, 0)
        _shut.transform.position = _open ? _base - Vec3.up * 30 : _base + jig
        _gape.transform.position = _open ? _base - Vec3.up * 2.6 : _base - Vec3.up * 30
    }

    // Whether a point is over this grate's hole.
    over(p) {
        var d = p - _base
        return d.x.abs < hole && d.z.abs < hole && d.y.abs < 1.5
    }

    update() {
        var dt = Time.deltaTime
        if (period > 0) {
            var was = _t % period
            _t = _t + dt
            var t = _t % period
            var opensAt = period - openTime
            var shake = t >= opensAt - Grate.warnTime && t < opensAt
            // Online, a client only rattles it: the host opens and shuts it, and sends the noise.
            if (shake && !Online.puppet && Fx.rng.float() < dt * 10) {
                Sfx.at("block", _base, 0.25, Fx.rng.float(0.6, 0.8))
                Fx.dust(_base + Vec3.new(Fx.rng.float(-1, 1), 0.05, Fx.rng.float(-1, 1)))
            }
            _rattle = shake ? 1 : 0
            if (!Online.puppet && !_open && t >= opensAt && was < opensAt) setOpen(true)
            if (!Online.puppet && _open && t < was) setOpen(false)
            if (shake) place()
        }
        if (__all.count > 0 && __all[0] == this && !Online.puppet) Grate.tick(dt)
    }

    // Once a frame for every grate: who has stepped over a hole, and the bodies still falling.
    static tick(dt) {
        for (p in GameState.heroObjects) {
            if (p.health > 0 && !p.isDown) {
                var pos = p.transform.position
                var g = Grate.under(pos)
                if (g != null) {
                    g.catchHero(p)
                } else {
                    Grate.remember(p, pos)
                }
            }
        }
        for (e in GameState.enemies.toList) {
            if (e.isValid && e.health > 0 && !e.isBoss) {
                var g = Grate.under(e.transform.position)
                if (g != null) g.swallow(e)
            }
        }
        if (__falling.count > 0) {
            for (f in __falling.toList) {
                var obj = f[0]
                f[1] = f[1] + dt
                if (!obj.isValid || f[1] > 1.4) {
                    __falling.removeAt(__falling.indexOf(f))
                } else {
                    obj.transform.position = f[2] - Vec3.up * (f[1] * f[1] * 7)
                }
            }
        }
    }

    static under(pos) {
        for (g in __all) {
            if (g.isValid && g.isOpen && g.over(pos)) return g
        }
        return null
    }

    // The last place each hero stood on solid floor: where they climb back out.
    static remember(p, pos) {
        for (s in __safe) {
            if (s[0] == p) {
                s[1] = pos.copy
                return
            }
        }
        __safe = __safe.where {|s| s[0].isValid }.toList
        __safe.add([p, pos.copy])
    }

    static safeFor(p) {
        for (s in __safe) {
            if (s[0] == p) return s[1]
        }
        return null
    }

    // The rim nearest a point, a step out from the hole.
    edgeFrom(pos) {
        var d = pos - _base
        d.y = 0
        if (d.sqrMagnitude < 0.0001) d = Vec3.new(0, 0, 1)
        var out = d.x.abs > d.z.abs ? Vec3.new(d.x.sign, 0, 0) : Vec3.new(0, 0, d.z.sign)
        var p = _base + out * (hole + 0.35)
        if (out.x == 0) p.x = _base.x + d.x.clamp(-hole, hole)
        if (out.z == 0) p.z = _base.z + d.z.clamp(-hole, hole)
        p.y = pos.y
        return p
    }

    catchHero(p) {
        var pos = p.transform.position
        var safe = Grate.safeFor(p)
        if (safe == null || over(safe)) safe = edgeFrom(pos)
        // A step further from the hole than where they slipped.
        var away = safe - _base
        away.y = 0
        if (away.sqrMagnitude > 0.0001) safe = safe + away.normalized * 0.3
        Fx.bigDust(pos, 14)
        Sfx.at("whoosh", pos, 0.8, 0.7)
        p.transform.position = safe
        Fx.dust(safe)
        Fx.number(safe, "fell!", Vec3.new(1, 0.6, 0.4))
        p.fall(Grate.fallDamage)
    }

    swallow(e) {
        var pos = e.transform.position.copy
        // Whatever it carried spills at the rim, not down the shaft.
        e.fellAt = edgeFrom(pos)
        if (e.getHit(Vec3.new(0, 0, 0), 99999)) Bounty.trapHit(e)
        e.fellAt = null
        Sfx.at("bones", pos, 0.9, 0.8)
        Fx.bigDust(pos, 10)
        Fx.number(pos, "fell!", Vec3.new(0.85, 0.75, 0.6))
        __falling.add([e, 0, pos])
    }
}

// Vesper, the hooded trader who turns up wherever there's gold to be spent. E opens the shop.
#!components(Transform, MeshFilter, MeshRenderer, Animator, Collider)
class Merchant is GameObject {
    construct new(data) {
        super(data)

        _trx = component(Transform)
        _mf = component(MeshFilter)
        _mr = component(MeshRenderer)
        _anim = component(Animator)
        _coll = component(Collider)
    }

    transform { _trx }
    meshRenderer { _mr }
    animator { _anim }

    // Animation slots, in the order of MERCHANT_ANIMS in levelgen.py.
    static idle { 0 }
    static greet { 1 }
    static cheer { 2 }
    static hand { 3 }

    static name { "Vesper" }

    // Read by the player (as an interactable) and the Director.
    canInteract { true }
    interactRadius { 2.8 }
    interactPosition { transform.position }
    prompt { "Trade with %(Merchant.name)" }
    focused {
        for (h in GameState.heroObjects) {
            if (h.focus == this) return true
        }
        return false
    }

    interact(player) {
        // The Iron Will dare: no trading this run.
        if (Dares.on("iron")) {
            Sfx.play("denied")
            Director.toast("%(Merchant.name) shakes his head. \"You swore off my wares.\"")
            return
        }
        if (Director.openShop(this)) act(Merchant.greet)
    }

    // A sale: he counts the coins and looks pleased.
    sold() { act(Fx.rng.float() < 0.5 ? Merchant.cheer : Merchant.hand) }

    act(slot) {
        if (Online.isHost) rpc("netAct_", [slot])
        netAct_(slot)
    }

    // Online, on a client: he greets or counts coins as on the host.
    #!rpc
    netAct_(slot) {
        animator.looping = false
        animator.current = Merchant.idle == slot ? Merchant.cheer : Merchant.idle
        animator.current = slot
        _acting = true
    }

    start() {
        GameState.addInteractable(this)
        GameState.register(name, this)
        animator.blendTime = 0.25
        animator.looping = true
        animator.current = Merchant.idle
        _acting = false
        _yaw = null
    }

    update() {
        if (_acting && animator.hasEnded) {
            _acting = false
            animator.looping = true
            animator.current = Merchant.idle
        }

        // Turns to watch the hero when they come close.
        var p = GameState.nearestHero(transform.position)
        var fwd = transform.rotation * Vec3.new(0, 0, 1)
        if (_yaw == null) _yaw = Math.degrees(fwd.x.atan(fwd.z))
        if (p != null && p.isValid) {
            var d = p.transform.position - transform.position
            d.y = 0
            if (d.magnitude < 6 && d.magnitude > 0.1) {
                var want = Math.degrees(d.x.atan(d.z))
                _yaw = _yaw + (Math.mod(want - _yaw + 180, 360) - 180) * Math.min(Time.deltaTime * 4, 1)
                transform.rotation = Quat.euler(0, _yaw, 0)
            }
        }

        meshRenderer.highlight = focused ? Vec4.new(1, 0.8, 0.45, 0.12 + (Time.time * 5).sin * 0.05) : Vec4.new(0, 0, 0, 0)
        meshRenderer.layers = focused ? Layers.default | Layers.outline : Layers.default
    }
}
