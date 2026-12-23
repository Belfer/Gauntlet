import "core" for Time
import "math" for Math, Vec3, Vec4, Quat
import "framework" for GameObject, Transform, MeshFilter, MeshRenderer, Animator, Collider, Light
import "gamestate" for GameState
import "director" for Director
import "fx" for Fx, Sfx
import "render" for Layers
import "dares" for Dares

// The Deep, below the aerie: dark levels lit by a lantern the hero carries, with spike traps,
// and a merchant (also in the crypt, the sanctum and the aerie) who takes your gold.

// The heroes' light in the dark. One is placed in each Deep level and the first player carries
// it; in co-op it lights a copy for every other player (and for one who joins later). A downed
// hero's lantern lies where they fell and gutters low until they are back up.
class Lantern is GameObject {
    construct new(data) {
        super(data)

        _trx = addComponent(Transform)
        _light = addComponent(Light)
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
class SpikeTrap is GameObject {
    construct new(data) {
        super(data)

        _trx = addComponent(Transform)
        _mf = addComponent(MeshFilter)
        _mr = addComponent(MeshRenderer)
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
            Sfx.at("hit", obj.transform.position, 0.8, 1.2)
            Fx.sparks(obj.transform.position + Vec3.up * 0.4, Vec3.up)
        }
    }
}

// Vesper, the hooded trader who turns up wherever there's gold to be spent. E opens the shop.
class Merchant is GameObject {
    construct new(data) {
        super(data)

        _trx = addComponent(Transform)
        _mf = addComponent(MeshFilter)
        _mr = addComponent(MeshRenderer)
        _anim = addComponent(Animator)
        _coll = addComponent(Collider)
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
