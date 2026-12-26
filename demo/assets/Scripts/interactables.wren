import "core" for Time
import "math" for Math, Vec3, Vec4, Quat, Mat4
import "framework" for GameObject, Transform, MeshFilter, MeshRenderer, Collider, Light
import "gamestate" for GameState
import "online" for Online
import "network" for Network
import "fx" for Fx, Sfx
import "director" for Director
import "render" for Layers
import "enemy" for EnemyState
import "waves" for Waves
import "dares" for Dares
import "achievements" for Achievements
import "dressing" for Dresser
import "bounty" for Bounty

// Something the player can use with E. Registers itself so the player can find it
// and so other objects can find it by name (see GameState.register).
#!components(Transform, MeshFilter, MeshRenderer, Collider)
class Interactable is GameObject {
    // A base for other game objects: not listed in the editor's Add menu.
    static isAbstract { true }

    construct new(data) {
        super(data)

        _trx = component(Transform)
        _mf = component(MeshFilter)
        _mr = component(MeshRenderer)
        _coll = component(Collider)
    }

    transform { _trx }
    meshFilter { _mf }
    meshRenderer { _mr }
    collider { _coll }

    canInteract { true }
    interactRadius { 2.2 }
    interactPosition { transform.position }
    prompt { "Use" }
    interact(player) {}

    focused {
        for (h in GameState.heroObjects) {
            if (h.focus == this) return true
        }
        return false
    }

    // Warm pulse while the player can use it.
    focusHighlight {
        if (!focused) return Vec4.new(0, 0, 0, 0)
        return Vec4.new(1, 0.8, 0.45, 0.14 + (Time.time * 5).sin * 0.06)
    }

    start() {
        GameState.addInteractable(this)
        GameState.register(name, this)
    }

    update() {
        meshRenderer.highlight = focusHighlight
        meshRenderer.layers = focused ? Layers.default | Layers.outline : Layers.default
    }
}

// Loot that pops out of chests and enemies, bounces, then flies to the player.
#!components(Transform, MeshFilter, MeshRenderer)
class Pickup is GameObject {
    construct new(data) {
        super(data)

        _trx = component(Transform)
        _mf = component(MeshFilter)
        _mr = component(MeshRenderer)

        _velocity = Vec3.new(0, 0, 0)
        _ground = 0
        _age = 0
        _spin = Fx.rng.float(0, 360)
    }

    transform { _trx }
    meshRenderer { _mr }

    // Something loose coins slide to when no hero is near enough to take them (Vesper drawing
    // her hoard back, vesper.wren): an object with swallow(coin), or null.
    static magnet { __magnet != null && __magnet.isValid ? __magnet : null }
    static magnet=(v) { __magnet = v }

    static spawn(kind, position, velocity, ground) {
        var file = kind == "potion" ? "Potion" : (kind == "key" ? "Key" : "Coin")
        var path = "[assets]/GameObjects/Props/%(file).gameobject"
        var p = GameObject.load(path)
        p.setup(kind, position, velocity, ground)
        // Online clients throw the same one, which flies on its own until the host's hero takes it.
        Online.spawned(p, path, {"netSetup": [kind, velocity, ground]})
        p.syncTransform = false
        return p
    }

    // A fountain of loot from a point, e.g. an opened chest.
    static burst(position, ground, coins, potions) {
        // On the No Potions dare there is no belt: each potion is two coins instead.
        if (Dares.on("dry")) {
            coins = coins + potions * 2
            potions = 0
        }
        var n = coins + potions
        for (i in 0...n) {
            var a = (i / n) * Num.pi * 2 + Fx.rng.float(-0.3, 0.3)
            var s = Fx.rng.float(1.2, 2.4)
            var v = Vec3.new(a.cos * s, Fx.rng.float(5, 7), a.sin * s)
            spawn(i < potions ? "potion" : "coin", position, v, ground)
        }
    }

    setup(kind, position, velocity, ground) {
        _kind = kind
        _velocity = velocity
        _ground = ground
        _baseScale = transform.scale.copy
        transform.position = position
    }

    // Online, on a client: thrown where the host's lands (its position is already set).
    netSetup=(v) { setup(v[0], transform.position, v[1], v[2]) }
    netRemove() { destroy() }

    // Online: the host says which hero its copy flies to (hero 0: none, it falls from pos with
    // velocity), so a client's copy goes the same way rather than to whoever stands nearest on
    // its own screen. One that reaches its hero hides until the host says it was taken.
    #!rpc
    netChase_(hero, pos, velocity) {
        _chase = hero == 0 ? null : Network.find(hero)
        if (_chase == null) {
            transform.position = pos
            _velocity = velocity
            if (_hidden == true) transform.scale = _baseScale
            _hidden = false
        }
    }

    // Online, on a client: the host's copy slides to that object (Pickup.magnet).
    #!rpc
    netSlide_(id) { _slideTo = Network.find(id) }

    // Slides along the floor towards an object; at it, it is swallowed (on the host) or hides
    // until the host says so. True while it slides.
    slide_(to, dt) {
        if (_hidden == true) return true
        var pos = transform.position
        var d = to.transform.position - pos
        d.y = 0
        var dist = d.magnitude
        if (dist < 0.9) {
            if (Online.puppet) {
                _hidden = true
                transform.scale = _baseScale * 0.001
                return true
            }
            to.swallow(this)
            Online.despawned(this)
            destroy()
            return true
        }
        transform.position = pos + d / dist * Math.min(3.4 * dt, dist)
        transform.rotation = Quat.euler(0, _spin * 3, 0) * Quat.euler(90, 0, 0)
        if (Fx.rng.float() < dt * 6) Fx.glow(pos + Vec3.up * 0.15, Vec4.new(1, 0.85, 0.3, 1), 1)
        return true
    }

    // On the host: who it flies to now (or null); clients hear when that changes.
    chasing_=(hero) {
        if (hero == _chasing) return
        _chasing = hero
        if (Online.isHost && netId != 0) rpc("netChase_", [hero == null ? 0 : hero.netId, transform.position, _velocity])
    }

    // On a client: flies to the hero the host chose, if any. True when that's all for this frame.
    netFly_(dt) {
        if (_chase == null) return false
        if (!_chase.isValid) {
            _chase = null
            return false
        }
        if (_hidden == true) return true
        var pos = transform.position
        var to = _chase.transform.position + Vec3.up * 1 - pos
        var dist = to.magnitude
        if (dist < 0.6) {
            _hidden = true
            transform.scale = _baseScale * 0.001
            return true
        }
        var speed = Math.lerp(14, 4, Math.min(dist / 3.5, 1))
        transform.position = pos + to / dist * Math.min(speed * dt, dist)
        transform.rotation = Quat.euler(0, _spin * 2, 0) * Quat.euler(_kind == "coin" ? 90 : 0, 0, 0)
        return true
    }

    start() {}

    update() {
        var dt = Time.deltaTime
        _age = _age + dt
        _spin = _spin + dt * 180

        var pos = transform.position
        if (Online.puppet) {
            // A client's copy goes where the host's does (netChase_, netSlide_).
            if (netFly_(dt)) return
            if (_slideTo != null && _slideTo.isValid && slide_(_slideTo, dt)) return
        } else {
            // It flies to the nearest hero standing, and is theirs.
            var player = GameState.nearestHero(pos)
            var chase = null
            if (_age > 0.9 && player != null) {
                var to = player.transform.position + Vec3.up * 1 - pos
                var dist = to.magnitude
                if (dist < 0.6) {
                    GameState.acting = player.member
                    collect()
                    GameState.acting = null
                    return
                }
                if (dist < 3.5) chase = player
            }
            chasing_ = chase
            if (chase != null) {
                // Magnet: accelerates as it gets closer.
                var to = chase.transform.position + Vec3.up * 1 - pos
                var dist = to.magnitude
                var speed = Math.lerp(14, 4, dist / 3.5)
                transform.position = pos + to / dist * Math.min(speed * dt, dist)
                transform.rotation = Quat.euler(0, _spin * 2, 0) * Quat.euler(_kind == "coin" ? 90 : 0, 0, 0)
                return
            }
            // A coin nobody is taking slides away to whatever draws it in.
            var magnet = _kind == "coin" && _age > 0.9 ? Pickup.magnet : null
            if (magnet != null) {
                if (_slideTo != magnet) {
                    _slideTo = magnet
                    if (Online.isHost && netId != 0 && magnet.netId != 0) rpc("netSlide_", [magnet.netId])
                }
                if (slide_(magnet, dt)) return
            }
        }

        _velocity.y = _velocity.y - 16 * dt
        pos = pos + _velocity * dt
        var rest = _ground + (_kind == "coin" ? 0.2 : (_kind == "key" ? 0.15 : 0.02))
        if (pos.y < rest) {
            pos.y = rest
            if (_velocity.y < -1.5) {
                _velocity.y = -_velocity.y * 0.4
                if (_kind == "coin") Sfx.at("coins", pos, 0.15)
            } else {
                _velocity.y = 0
            }
            _velocity.x = _velocity.x * 0.6
            _velocity.z = _velocity.z * 0.6
        }
        transform.position = pos

        // Bob and spin once settled, with an occasional glint.
        var bob = _velocity.y == 0 ? (_age * 3).sin * 0.06 : 0
        transform.position = Vec3.new(pos.x, pos.y + bob, pos.z)
        transform.rotation = Quat.euler(0, _spin, 0) * Quat.euler(_kind == "coin" ? 90 : 0, 0, 0)
        meshRenderer.highlight = Vec4.new(1, 0.9, 0.5, 0.12 + (_age * 4).sin * 0.08)
        if (Fx.rng.float() < dt * 3) Fx.glow(pos + Vec3.up * 0.15, _kind == "coin" ? Vec4.new(1, 0.85, 0.3, 1) : Vec4.new(0.4, 1, 0.5, 1), 1)
    }

    collect() {
        if (_kind == "coin") {
            GameState.gold = GameState.gold + 5
            // In Vesper's Hoard every coin taken goes on her ledger (until she closes it).
            if (GameState.inHoard && !GameState.greedFrozen) GameState.greed = GameState.greed + 5
            Sfx.play("coins", 0.45)
            Fx.gold(transform.position)
            Fx.number(transform.position + Vec3.up * -1.2, "+5", Vec3.new(1, 0.85, 0.3))
        } else if (_kind == "key") {
            GameState.keys = GameState.keys + 1
            Sfx.play("pickup", 0.9)
            Fx.gold(transform.position)
            Director.toast(GameState.inHoard ? "A key! A strongbox can be opened" : "A key! The gold chest can be opened")
        } else {
            GameState.potions = GameState.potions + 1
            Sfx.play("pickup", 0.8)
            Fx.heal(transform.position)
            Director.toast(GameState.coop ? "%(GameState.acting) found a potion" : "Potion found  -  press Q to drink")
        }
        Online.despawned(this)
        destroy()
    }
}

// A chest whose lid swings open and throws out its loot.
// Tick hasPotion (or name it "Chest:potion") to guarantee a potion inside.
class Chest is Interactable {
    construct new(data) {
        super(data)
    }

    canInteract { !_opened }
    prompt { "Open chest" }

    #!property(type = "int", default = 3, min = 0, max = 60, tip = "Fewest coins inside")
    minCoins { property("minCoins") }
    #!property(type = "int", default = 5, min = 0, max = 60, tip = "Most coins inside")
    maxCoins { property("maxCoins") }
    #!property(type = "bool", default = false, tip = "Always holds a potion (otherwise a 1 in 3 chance)")
    hasPotion { property("hasPotion") }
    interactRadius { 2.4 }

    lidFile { "[assets]/GameObjects/Props/ChestLid.gameobject" }

    // Cursed (Waves.curseChest): a faint violet shimmer gives it away. It pays double, but the dead
    // rise around it when it opens.
    cursed { _cursed == true }
    curse() {
        _cursed = true
        if (Online.isHost) rpc("netCurse_", [])
    }

    #!rpc(replay = true)
    netCurse_() { _cursed = true }

    start() {
        super.start()
        _opened = false
        _open = 0
        _lootTimer = -1
        _lid = GameObject.load(lidFile)

        // The lid mesh is a child of the chest node: it sits in the chest's Z-up, 100x space,
        // with its hinge at the lid mesh origin.
        _toChest = Mat4.trs(Vec3.zero, Quat.euler(-90, 0, 0), Vec3.new(100, 100, 100))
        _hinge = Vec3.new(0, 0.565, 0.5)
        placeLid()
    }

    interact(player) {
        System.print("%(name) opened")
        Bounty.bump("chest")
        _opened = true
        _lootTimer = 0.3
        Sfx.at("chest", transform.position)
        Fx.shake(0.04)
        if (Online.isHost) rpc("netOpen_", [])
    }

    // Online, on a client: the host opened it (its loot comes from the host).
    #!rpc(replay = true)
    netOpen_() { _opened = true }

    placeLid() {
        // Ease out with a little overshoot.
        var t = _open
        var e = 1 + 2.2 * (t - 1) * (t - 1) * (t - 1) + 1.2 * (t - 1) * (t - 1)
        var angle = -110 * e
        var hinge = Mat4.trs(_hinge, Quat.euler(angle, 0, 0), Vec3.one)
        var unHinge = Mat4.trs(-_hinge, Quat.euler(0, 0, 0), Vec3.one)
        _lid.transform.matrix = transform.matrix * _toChest * hinge * unHinge
        _lid.meshRenderer.highlight = meshRenderer.highlight
        _lid.meshRenderer.layers = meshRenderer.layers
    }

    update() {
        super.update()

        if (_opened && _open < 1) {
            _open = Math.min(1, _open + Time.deltaTime * 2.2)
        }

        if (_lootTimer > 0 && !Online.puppet) {
            _lootTimer = _lootTimer - Time.deltaTime
            if (_lootTimer <= 0) {
                var top = transform.position + Vec3.up * 0.8
                var potion = hasPotion || GameState.targetOf(name) == "potion"
                var potions = potion ? 1 : (Fx.rng.float() < 0.35 ? 1 : 0)
                var coins = Fx.rng.int(minCoins, Math.max(minCoins, maxCoins) + 1) // end is exclusive
                if (cursed) coins = coins * 2
                Pickup.burst(top, transform.position.y, coins, potions)
                Fx.gold(top)
                Sfx.at("coins", top, 0.7)
                if (cursed) spring()
            }
        }

        if (cursed) {
            if (!_opened) {
                // The tell: a slow violet shimmer, and now and then a mote rising off the lid.
                var a = (focused ? 0.26 : 0.15) + (Time.time * 2.2).sin * 0.06
                meshRenderer.highlight = Vec4.new(0.7, 0.45, 1, a)
                _mote = (_mote == null ? 0 : _mote) - Time.deltaTime
                if (_mote <= 0) {
                    _mote = Fx.rng.float(0.5, 1.1)
                    Fx.glow(transform.position + Vec3.new(Fx.rng.float(-0.4, 0.4), 0.9, Fx.rng.float(-0.3, 0.3)), Vec4.new(0.7, 0.45, 1, 0.8), 1)
                }
            } else if (_risen != null && _riseT != null && !Online.puppet) {
                // Once every one that rose has fallen, the curse is broken.
                _riseT = _riseT + Time.deltaTime
                if (_riseT > 1.5 && _risen.all {|m| !m.isValid || m.health <= 0 || m.ally }) {
                    _risen = null
                    Director.toast("The curse is broken")
                    Achievements.unlock("ACH_CURSED")
                }
            }
        }

        placeLid()
    }

    // A cursed chest's ring of rising dead.
    spring() {
        var base = transform.position
        var n = GameState.loop >= 2 || GameState.campaign.id != "main" ? 4 : 3
        _risen = []
        _riseT = 0
        for (i in 0...n) {
            var pos = Waves.spotNear(base)
            var kind = i == 3 ? "SkeletonRogue" : "SkeletonMinion"
            var obj = GameObject.load("[assets]/GameObjects/Skeletons/%(kind).gameobject")
            Online.spawned(obj, "[assets]/GameObjects/Skeletons/%(kind).gameobject")
            obj.transform.position = pos
            obj.target = GameState.nearestHero(base)
            Fx.death(pos)
            _risen.add(obj)
        }
        Sfx.at("bones", base, 1, 0.7)
        Fx.shake(0.12)
        Director.toast("The chest was cursed!")
    }
}

// A gold chest that only opens with a key, and one skeleton in the level carries it, a key
// floating over its head (Waves.placeLockedChest). Placed at runtime, not in the levels.
class LockedChest is Chest {
    construct new(data) {
        super(data)
    }

    lidFile { "[assets]/GameObjects/Props/ChestGoldLid.gameobject" }
    minCoins { 8 }
    maxCoins { 12 }
    hasPotion { true }

    prompt { GameState.keys > 0 ? "Unlock the gold chest" : "Locked" }

    interact(player) {
        if (GameState.keys <= 0) {
            Sfx.play("denied")
            Director.toast("Locked. One of the dead carries the key")
            return
        }
        GameState.keys = GameState.keys - 1
        Sfx.at("lever", transform.position, 0.8, 1.3)
        super.interact(player)
    }

    update() {
        super.update()
        // A warm glint while it waits.
        if (canInteract && !focused) meshRenderer.highlight = Vec4.new(1, 0.85, 0.4, 0.06 + (Time.time * 1.7).sin * 0.04)
    }
}

// A sword in a stone plinth. Pulling it opens the gate named after the colon: "Lever:GateA".
class Lever is Interactable {
    construct new(data) {
        super(data)
    }

    canInteract { !_pulled }
    prompt { "Pull the lever" }

    start() {
        super.start()
        _pulled = false
        _angle = -25
        _handle = GameObject.load("[assets]/GameObjects/Props/LeverHandle.gameobject")
        placeHandle()
    }

    interact(player) {
        System.print("%(name) pulled: opens %(GameState.targetOf(name))")
        _pulled = true
        Sfx.at("lever", transform.position)
        Fx.sparks(transform.position + Vec3.up * 0.9, Vec3.up)
        Gate.openAll(GameState.find(GameState.targetOf(name)))
        if (Online.isHost) rpc("netPull_", [])
    }

    #!rpc(replay = true)
    netPull_() { _pulled = true }

    placeHandle() {
        _handle.transform.position = transform.position + Vec3.up * 0.8
        _handle.transform.rotation = transform.rotation * Quat.euler(_angle, 0, 0)
        _handle.meshRenderer.highlight = meshRenderer.highlight
        _handle.meshRenderer.layers = meshRenderer.layers
    }

    update() {
        super.update()
        if (_pulled) _angle = Math.damp(_angle, 40, 10, Time.deltaTime)
        placeHandle()
    }
}

// A door leaf that sinks into the floor when opened, and rises again when closed (an ambush).
// Its collider follows the transform. A wide gate is several leaves with the same name; they
// open together.
#!components(Transform, MeshFilter, MeshRenderer, Collider)
class Gate is GameObject {
    // Opens every leaf of a gate, with one rumble and one message for all of them.
    static openAll(gates) {
        var opened = false
        for (gate in gates) {
            if (gate.open()) opened = true
        }
        if (opened) {
            Fx.shake(0.12)
            Director.toast("A gate rumbles open")
        }
    }

    // Raises every leaf of a gate; true if any was open.
    static closeAll(gates) {
        var closed = false
        for (gate in gates) {
            if (gate.close()) closed = true
        }
        if (closed) Fx.shake(0.18)
        return closed
    }

    construct new(data) {
        super(data)

        _trx = component(Transform)
        _mf = component(MeshFilter)
        _mr = component(MeshRenderer)
        _coll = component(Collider)
    }

    transform { _trx }
    meshRenderer { _mr }

    #!property(type = "bool", default = false, tip = "Starts sunk in the floor (open), for an ambush to raise")
    startOpen { property("startOpen") }

    isOpen { _opening }

    start() {
        GameState.register(name, this)
        _closed = transform.position.copy
        _opening = startOpen
        _drop = startOpen ? 4.2 : 0
        transform.position = _closed - Vec3.up * _drop
    }

    // Starts sinking; false when already open. Gate.openAll announces it.
    open() {
        if (_opening) return false
        _opening = true
        Sfx.at("gate_open", transform.position)
        if (Online.isHost) rpc("netGate_", [true])
        return true
    }

    // Starts rising, faster than it sinks: it slams. False when already closed.
    close() {
        if (!_opening) return false
        _opening = false
        Sfx.at("gate_close", transform.position)
        if (Online.isHost) rpc("netGate_", [false])
        return true
    }

    // Online, on a client: the host opened (true) or closed it.
    #!rpc(replay = true)
    netGate_(open) { _opening = open }

    update() {
        var want = _opening ? 4.2 : 0
        if (_drop != want) {
            var speed = _opening ? 2.0 : 6.0
            _drop = _opening ? Math.min(want, _drop + Time.deltaTime * speed) : Math.max(want, _drop - Time.deltaTime * speed)
            transform.position = _closed - Vec3.up * _drop
            Fx.shake(_opening ? 0.03 : 0.05)
            if (Fx.rng.float() < 0.5) Fx.bigDust(_closed + Vec3.new(Fx.rng.float(-1, 1), 0.1, Fx.rng.float(-1, 1)) * 1, 2)
        }
    }
}

// A floor seal that lights up when stepped on. When every seal for a gate is lit
// ("Seal:GateB"), that gate opens.
#!components(Transform, MeshFilter, MeshRenderer)
class Seal is GameObject {
    construct new(data) {
        super(data)

        _trx = component(Transform)
        _mf = component(MeshFilter)
        _mr = component(MeshRenderer)
    }

    transform { _trx }
    meshRenderer { _mr }

    lit { _lit }

    start() {
        GameState.register(name, this)
        _lit = false
        _glow = 0
        _age = Fx.rng.float(0, 3)
    }

    update() {
        _age = _age + Time.deltaTime
        if (!_lit && !Online.puppet) {
            for (player in GameState.heroObjects) {
                if (!_lit && player.health > 0) {
                    var d = player.transform.position - transform.position
                    if (d.x.abs < 1 && d.z.abs < 1 && d.y.abs < 1.5) light()
                }
            }
        }

        if (_lit) {
            _glow = Math.min(1, _glow + Time.deltaTime * 3)
            meshRenderer.highlight = Vec4.new(1, 0.75, 0.35, 0.25 + _glow * 0.2)
            if (Fx.rng.float() < Time.deltaTime * 8) Fx.glow(transform.position + Vec3.new(Fx.rng.float(-0.8, 0.8), 0.1, Fx.rng.float(-0.8, 0.8)), Vec4.new(1, 0.7, 0.3, 1), 1)
        } else {
            meshRenderer.highlight = Vec4.new(0.55, 0.3, 1, 0.12 + (_age * 2.5).sin * 0.08)
            if (Fx.rng.float() < Time.deltaTime * 2) Fx.glow(transform.position + Vec3.new(Fx.rng.float(-0.8, 0.8), 0.1, Fx.rng.float(-0.8, 0.8)), Vec4.new(0.6, 0.35, 1, 0.8), 1)
        }
    }

    // Online, on a client: a hero lit it on the host.
    #!rpc(replay = true)
    netLight_() {
        _lit = true
        Fx.glow(transform.position + Vec3.up * 0.2, Vec4.new(1, 0.75, 0.35, 1), 20)
    }

    light() {
        _lit = true
        if (Online.isHost) rpc("netLight_", [])
        Sfx.at("button", transform.position)
        Fx.glow(transform.position + Vec3.up * 0.2, Vec4.new(1, 0.75, 0.35, 1), 20)

        var target = GameState.targetOf(name)
        var total = 0
        var done = 0
        for (s in GameState.find(name)) {
            total = total + 1
            if (s.lit) done = done + 1
        }
        if (done < total) {
            Director.toast("Seal %(done) of %(total) broken")
        } else {
            Gate.openAll(GameState.find(target))
        }
    }
}

// A cracked wall that is really loose stones: used, it crumbles into the floor and opens a
// hidden way on (the crypt's stair down to the Forgotten Vaults). Dust trickles from its
// cracks, the only sign it is not like the others. A gilded one (the Bone Sanctum's hoard) is
// a plain wall unless the run has a dare: then gold glitters in its cracks and it can be pushed.
class SecretWall is Interactable {
    construct new(data) {
        super(data)
    }

    #!property(type = "bool", default = false, tip = "Only found on a run with a dare (dares.wren): the gilded door")
    gilded { property("gilded") }

    // Whether it gives itself away at all on this run.
    found { !gilded || Dares.any }

    canInteract { !_opening && found }
    interactRadius { 2.4 }
    prompt { gilded ? "Push the gilded stones" : "Push the loose stones" }

    start() {
        super.start()
        _opening = false
        _drop = 0
        _closed = transform.position.copy
        _along = transform.rotation * Vec3.new(1, 0, 0)  // the wall's length
        _along = _along * (1 / _along.magnitude)
    }

    #!rpc(replay = true)
    netOpen_() { _opening = true }

    interact(player) {
        _opening = true
        if (Online.isHost) rpc("netOpen_", [])
        Sfx.at("gate_open", transform.position)
        Fx.shake(0.25)
        if (gilded) {
            Director.toast("The gilded stones give way... a hoard glitters beyond")
            Fx.gold(_closed + Vec3.up * 2)
            Achievements.unlock("ACH_GILDED")
            return
        }
        Director.toast("The wall gives way... stairs lead down into the dark")
    }

    update() {
        super.update()
        var dt = Time.deltaTime
        if (!_opening) {
            if (!found) return
            var at = _closed + _along * Fx.rng.float(-1.4, 1.4) + Vec3.up * Fx.rng.float(1, 3)
            if (gilded) {
                if (Fx.rng.float() < dt * 3) Fx.glow(at, Vec4.new(1, 0.8, 0.3, 1), 1)
                if (Fx.rng.float() < dt * 0.8) Fx.dust(at)
            } else if (Fx.rng.float() < dt * 1.2) {
                Fx.dust(at)
            }
            return
        }
        if (_drop < 4.2) {
            _drop = Math.min(4.2, _drop + dt * 1.6)
            transform.position = _closed - Vec3.up * _drop
            Fx.shake(0.04)
            if (Fx.rng.float() < 0.6) Fx.bigDust(_closed + _along * Fx.rng.float(-1.6, 1.6) + Vec3.up * 0.1, 2)
        }
    }
}

// The way out. "Exit" needs nothing; "Exit:clear" needs every enemy defeated first;
// "Exit:vaults" is the hidden stair from the crypt into the Forgotten Vaults.
// A locked exit stands dark: its light low and only a few grey motes drifting up. When the
// last guardian falls it wakes (light drawn in from all round, then a flare and a burst) and
// then shows its usual column of violet light.
class Exit is Interactable {
    construct new(data) {
        super(data)
    }

    prompt {
        if (GameState.targetOf(name) == "vaults") return "Descend into the Forgotten Vaults"
        if (GameState.inTraining) return "Descend to the Great Hall"
        if (GameState.inVaults && GameState.isLastLevel) return "Climb back to " + GameState.vaultReturn.title
        var next = GameState.levelIndex + 1
        if (next >= GameState.levels.count) return GameState.campaign.finalPrompt
        return "Descend to " + GameState.levels[next].title
    }

    interactRadius { 2.6 }

    start() {
        super.start()
        _age = 0
        _state = null   // "off", "waking" or "on"; decided on the first update
        _wake = 0       // seconds into waking
        _light = null
    }

    locked { GameState.targetOf(name) == "clear" && GameState.aliveEnemies > 0 }

    static wakeTime { 2.4 }   // the whole wake-up, burst included
    static burstAt { 1.3 }    // when the gathered light bursts

    // The ExitLight standing over this exit, if there is one.
    light {
        if (_light == null) {
            var p = transform.position
            var best = 3
            for (l in GameState.find("ExitLight")) {
                var d = l.transform.position - p
                d.y = 0
                if (d.magnitude < best) {
                    best = d.magnitude
                    _light = l
                }
            }
        }
        return _light
    }

    interact(player) {
        if (locked) {
            Sfx.play("denied")
            Director.toast("The guardians still stand")
            return
        }
        if (GameState.targetOf(name) == "vaults") {
            Achievements.unlock("ACH_VAULTS")
            Sfx.play("confirm")
            Director.toast("Nothing down here was meant to be found...")
            Director.warpTo(GameState.campaignById("vaults").levels[0])
            return
        }
        Sfx.play("confirm")
        Director.completeLevel()
    }

    update() {
        super.update()
        var dt = Time.deltaTime
        _age = _age + dt
        var p = transform.position

        if (locked) {
            // Guardians can turn up after the level starts (a boss): go dark again, quietly.
            _state = "off"
        } else if (_state == null) {
            _state = "on"
        } else if (_state == "off") {
            _state = "waking"
            _wake = 0
            Sfx.at("spell_cast", p, 1, 0.6)
            Director.toast("The way down opens")
        }

        if (_state == "off") {
            updateOff(p, dt)
        } else if (_state == "waking") {
            updateWaking(p, dt)
        } else {
            if (light != null) light.scale = 1
            updateOn(p, dt, 1)
        }
    }

    // Dark: the light down low and a few grey motes.
    updateOff(p, dt) {
        if (light != null) light.scale = 0.06
        if (Fx.rng.float() < dt * 3) {
            var a = Fx.rng.float(0, Num.pi * 2)
            var r = Fx.rng.float(0.2, 1.1)
            Fx.emit(p + Vec3.new(a.cos * r, 0.05, a.sin * r), Vec3.up * 0.25, 0.15, 1,
                Vec4.new(0.45, 0.42, 0.5, 0.5), Vec4.new(0.3, 0.3, 0.35, 0), 0.07, 1.6, 0.1, false)
        }
    }

    // Light drawn in from all round into a tightening spiral, a flare and a burst, then the
    // usual column, busy at first and settling.
    updateWaking(p, dt) {
        var before = _wake
        _wake = _wake + dt
        var t0 = Exit.burstAt
        var violet = Vec4.new(0.7, 0.45, 1, 1)
        var white = Vec4.new(0.95, 0.85, 1, 1)

        if (_wake < t0) {
            var k = _wake / t0                       // 0..1 through the gathering
            if (light != null) light.scale = 0.06 + k * k * 1.2
            // Motes on a ring that shrinks and spins faster, flowing in and up.
            var r = 3.2 * (1 - k) + 0.35
            var spin = _wake * (3 + k * 9)
            for (i in 0...3) {
                var a = spin + i * Num.pi * 2 / 3 + Fx.rng.float(-0.2, 0.2)
                var at = p + Vec3.new(a.cos * r, 0.15 + k * 1.2, a.sin * r)
                var inward = Vec3.new(-a.cos, 0.4, -a.sin) * (1.5 + k * 2)
                Fx.emit(at, inward, 0.1, 1, violet, Vec4.new(0.5, 0.3, 1, 0), 0.1 + k * 0.06, 0.45, 0, true)
            }
            Fx.shake(0.01 + k * 0.03)
        } else {
            if (before < t0) {
                // The burst: a flare, a ring along the floor and a fountain up the middle.
                Sfx.at("spell_hit", p, 1, 0.7)
                Fx.shake(0.12)
                if (light != null) light.scale = 3
                for (i in 0...36) {
                    var a = i * Num.pi * 2 / 36
                    var dir = Vec3.new(a.cos, 0.15, a.sin)
                    Fx.emit(p + Vec3.up * 0.2, dir * 6, 0.15, 1, white, Vec4.new(0.6, 0.35, 1, 0), 0.14, 0.6, 0, true)
                }
                Fx.emit(p + Vec3.up * 0.3, Vec3.up * 7, 0.9, 40, white, Vec4.new(0.6, 0.3, 1, 0), 0.12, 1.1, -4, true)
                Fx.glow(p + Vec3.up * 0.2, violet, 30)
            }
            var k = (_wake - t0) / (Exit.wakeTime - t0) // 0..1 through the settling
            if (light != null) light.scale = 1 + 2 * (1 - k) * (1 - k)
            updateOn(p, dt, 1 + 5 * (1 - k))
            if (_wake >= Exit.wakeTime) _state = "on"
        }
    }

    // The usual slow column of violet light; busier than usual while it wakes.
    updateOn(p, dt, busy) {
        if (Fx.rng.float() < dt * 14 * busy) {
            var a = Fx.rng.float(0, Num.pi * 2)
            var r = Fx.rng.float(0.2, 1.2)
            Fx.glow(p + Vec3.new(a.cos * r, 0.1, a.sin * r), Vec4.new(0.7, 0.45, 1, 0.9), busy > 1 ? 2 : 1)
        }
    }
}

// A splinter of a smashed prop: tumbles out along the blow, bounces, lies a moment, then sinks
// into the floor and is gone. No collider and no shadow, and the count follows the Particles
// setting, so a smash stays cheap.
#!components(Transform, MeshFilter, MeshRenderer)
class Debris is GameObject {
    construct new(data) {
        super(data)
        _trx = component(Transform)
        _mf = component(MeshFilter)
        _mr = component(MeshRenderer)
    }

    transform { _trx }

    // Throws count splinters from pos, mostly along dir, to land on the floor at ground.
    static burst(pos, dir, ground, count, size) {
        var n = Math.max(2, (count * Fx.particleScale).round)
        for (i in 0...n) {
            var d = GameObject.load("[assets]/GameObjects/Props/Splinter.gameobject")
            var a = Fx.rng.float(0, Num.pi * 2)
            var out = Vec3.new(a.cos, 0, a.sin) * Fx.rng.float(1.2, 2.8) + Vec3.new(dir.x, 0, dir.z) * Fx.rng.float(1.5, 3.5)
            var at = pos + Vec3.new(Fx.rng.float(-0.25, 0.25), Fx.rng.float(-0.3, 0.3), Fx.rng.float(-0.25, 0.25))
            d.launch(at, out + Vec3.up * Fx.rng.float(3, 6), ground, size * Fx.rng.float(0.6, 1.25))
        }
    }

    launch(pos, velocity, ground, size) {
        _vel = velocity
        _ground = ground
        _age = 0
        _resting = false
        _angles = Vec3.new(Fx.rng.float(0, 360), Fx.rng.float(0, 360), Fx.rng.float(0, 360))
        _spin = Vec3.new(Fx.rng.float(-720, 720), Fx.rng.float(-360, 360), Fx.rng.float(-720, 720))
        transform.scale = transform.scale * size
        transform.position = pos
        transform.rotation = Quat.euler(_angles.x, _angles.y, _angles.z)
    }

    start() {}

    update() {
        var dt = Time.deltaTime
        _age = _age + dt
        var pos = transform.position
        if (_age > 2.2) {
            // Sinks out of sight, then goes.
            pos.y = pos.y - dt * 0.35
            transform.position = pos
            if (_age > 2.8) destroy()
            return
        }
        if (_resting) return
        _vel.y = _vel.y - 18 * dt
        pos = pos + _vel * dt
        _angles = _angles + _spin * dt
        var floor = _ground + 0.02
        if (pos.y <= floor) {
            pos.y = floor
            if (_vel.y > -2.5) {
                // Settles flat where it fell.
                _resting = true
                transform.position = pos
                transform.rotation = Quat.euler(0, _angles.y, 0)
                return
            }
            _vel = Vec3.new(_vel.x * 0.45, -_vel.y * 0.35, _vel.z * 0.45)
            _spin = _spin * 0.5
        }
        transform.position = pos
        transform.rotation = Quat.euler(_angles.x, _angles.y, _angles.z)
    }
}

// A prop a blow, a bolt or a burst breaks apart: crates, boxes, stools, tables, bottles. Its kind
// picks the sound, the splinters and what (if anything) rolls out. The set dressing's pieces are
// these (levelgen.py BREAKS), so most of what furnishes a level can be wrecked.
#!components(Transform, MeshFilter, MeshRenderer)
class Breakable is GameObject {
    construct new(data) {
        super(data)
        _trx = component(Transform)
        _mf = component(MeshFilter)
        _mr = component(MeshRenderer)
    }

    transform { _trx }
    meshRenderer { _mr }

    #!property(type = "string", default = "crate", tip = "barrel, crate, trunk, furniture or pottery: the sound, the splinters and the loot")
    kind { property("kind") }

    // [splinters, their size, pitch, chance of a coin, most coins]
    static kinds {
        if (__kinds == null) {
            __kinds = {
                "barrel": [10, 1.0, 1.0, 0.6, 2],
                "crate": [7, 0.9, 0.85, 0.2, 1],
                "trunk": [7, 1.0, 0.75, 0.45, 3],
                "furniture": [5, 0.8, 1.15, 0, 0],
                "pottery": [0, 0, 1.7, 0.08, 1]
            }
        }
        return __kinds
    }

    // A bone pile (BonePile) is one too, and counts as a foe left standing.
    isPile { false }

    start() {
        GameState.addBreakable(this)
        _smashed = false
    }

    update() {}

    // Smashes it, struck from a direction. False if it was already smashed.
    smash(dir) {
        if (_smashed) return false
        _smashed = true
        GameState.removeBreakable(this)
        var k = kind
        if (k == null || !Breakable.kinds.containsKey(k)) k = "crate"
        var spec = Breakable.kinds[k]
        var base = transform.position
        var mid = base + Vec3.up * 0.6
        // Online, the host breaks it and its sound, sparks and loot reach clients from there;
        // set dressing differs with the Detail setting, so clients find theirs by where it stood.
        var puppet = Online.puppet
        if (!puppet) {
            if (k == "barrel") Achievements.barrelSmashed()
            Bounty.bump("smash")
            Online.smashed(base, dir)
            Sfx.at("barrel", mid, k == "pottery" ? 0.55 : 1, spec[2] * Fx.rng.float(0.9, 1.1))
        }
        if (k == "pottery") {
            if (!puppet) Fx.shards(mid, dir)
        } else {
            if (!puppet) {
                Fx.splinters(mid, dir)
                Fx.bigDust(base, 10)
                Fx.shake(0.05)
            }
            Debris.burst(mid, dir, base.y, spec[0], spec[1])
        }
        // Whatever stood on it comes down with it.
        Dresser.knockOff(this, base, 0.9)
        if (!puppet) spill(base)
        destroy()
        return true
    }

    // What falls out, rolled once.
    spill(base) {
        var spec = Breakable.kinds[Breakable.kinds.containsKey(kind) ? kind : "crate"]
        if (spec[4] <= 0 || Fx.rng.float() >= spec[3]) return
        Pickup.burst(base + Vec3.up * 0.8, base.y, Fx.rng.int(1, spec[4] + 1), 0)
        Sfx.at("coins", base, 0.4)
    }
}

// A breakable that blocks: big crates, tables, barrel stacks. Shots stop on it, and break it.
#!components(Collider)
class BreakableSolid is Breakable {
    construct new(data) {
        super(data)
        _coll = component(Collider)
    }

    collider { _coll }
}

// A barrel (or keg) that the hero's attacks smash: a blade, a bolt, a spell or a burst, and
// skeleton spells too. What spills out is a gamble: a few coins most of the time, sometimes a
// potion, sometimes nothing, and on a looped run sometimes a minion that was hiding inside.
class Barrel is BreakableSolid {
    construct new(data) {
        super(data)
    }

    kind { "barrel" }

    #!property(type = "int", default = 1, min = 0, max = 10, tip = "Fewest coins inside, when it holds coins")
    minCoins { property("minCoins") }
    #!property(type = "int", default = 2, min = 0, max = 10, tip = "Most coins inside, when it holds coins")
    maxCoins { property("maxCoins") }
    #!property(type = "float", default = 0.1, min = 0, max = 1, tip = "Chance it holds a potion")
    potionChance { property("potionChance") }
    #!property(type = "float", default = 0.15, min = 0, max = 1, tip = "Chance it holds nothing at all")
    emptyChance { property("emptyChance") }
    #!property(type = "float", default = 0.15, min = 0, max = 1, tip = "Chance a minion bursts out, on looped story runs only")
    minionChance { property("minionChance") }

    // What falls out, rolled once.
    spill(base) {
        var roll = Fx.rng.float()
        var ambush = GameState.loop >= 1 && !GameState.inTraining && !GameState.onAerie
        if (ambush && roll < minionChance) {
            var obj = GameObject.load("[assets]/GameObjects/Skeletons/SkeletonMinion.gameobject")
            Online.spawned(obj, "[assets]/GameObjects/Skeletons/SkeletonMinion.gameobject")
            obj.transform.position = base + Vec3.up * 0.1
            obj.target = GameState.nearestHero(base)
            Fx.death(base)
            Sfx.at("bones", base, 0.9, 0.8)
            Director.toast("Something was hiding in the barrel")
            return
        }
        roll = roll - (ambush ? minionChance : 0)
        if (roll < potionChance) {
            Pickup.burst(base + Vec3.up * 0.8, base.y, 0, 1)
        } else if (roll < potionChance + emptyChance) {
            Fx.dust(base + Vec3.up * 0.3)
        } else {
            var coins = Fx.rng.int(minCoins, Math.max(minCoins, maxCoins) + 1) // end is exclusive
            if (coins > 0) {
                Pickup.burst(base + Vec3.up * 0.8, base.y, coins, 0)
                Sfx.at("coins", base, 0.5)
            }
        }
    }

    // Smashes every breakable within reach in front of a point (dot with fwd above cone; -1 all
    // round). True if any broke.
    static smashArc(origin, fwd, reach, cone) {
        var any = false
        for (b in GameState.breakables.toList) {
            // One the Detail setting took away is no longer there to hit.
            if (!b.isValid) {
                GameState.removeBreakable(b)
                continue
            }
            var d = b.transform.position - origin
            d.y = 0
            var m = d.magnitude
            if (m < reach && (m < 0.01 || Vec3.dot(d / m, fwd) > cone)) {
                if (b.smash(m < 0.01 ? fwd : d / m)) any = true
            }
        }
        return any
    }

    // Smashes every breakable within a radius of a point (a burst).
    static smashAround(center, radius, dir) { smashArc(center, dir, radius, -2) }
}

// A heap of bones that knits a minion back together every few seconds while a hero is near, two
// up at a time at most, until it is smashed: a target to go for first. It takes four blows (one
// per swing, bolt or spell); when it breaks, every minion it raised falls apart with it. Its
// minions carry no coins, so it can't be farmed; the heap itself holds a few. It counts as a foe
// left standing, so a cleared exit waits for it. levelgen.py places one on each B of a map.
class BonePile is BreakableSolid {
    construct new(data) {
        super(data)
    }

    #!property(type = "int", default = 4, min = 1, max = 20, tip = "Blows it takes to smash")
    hits { property("hits") }
    #!property(type = "float", default = 8, min = 2, max = 60, tip = "Seconds to knit each minion")
    period { property("period") }
    #!property(type = "int", default = 2, min = 1, max = 6, tip = "Most of its minions up at once")
    most { property("most") }
    #!property(type = "float", default = 13, min = 3, max = 40, tip = "How close a hero comes before it stirs (m)")
    wake { property("wake") }

    kind { "pottery" }
    isPile { true }

    // Seconds of green glow before a minion stands up.
    static knitTime { 1.6 }

    start() {
        super.start()
        _left = hits
        _t = period * 0.5
        _cool = 0
        _flash = 0
        _age = Fx.rng.float(0, 5)
        _minions = []
        _bits = []
        // What's left of the last ones to fall: a blade and a shield on the heap.
        var p = transform.position
        var r = transform.rotation
        var blade = GameObject.load("[assets]/GameObjects/Skeletons/Blade.gameobject")
        blade.transform.position = p + r * Vec3.new(-0.35, 0.62, 0.1)
        blade.transform.rotation = r * Quat.euler(80, 20, 0)
        blade.transform.scale = Vec3.new(0.006, 0.006, 0.006)
        _bits.add(blade)
        var shield = GameObject.load("[assets]/GameObjects/Skeletons/Shield.gameobject")
        shield.transform.position = p + r * Vec3.new(0.45, 0.55, -0.2)
        shield.transform.rotation = r * Quat.euler(-60, 0, 25)
        shield.transform.scale = Vec3.new(0.0065, 0.0065, 0.0065)
        _bits.add(shield)
    }

    update() {
        var dt = Time.deltaTime
        _age = _age + dt
        _cool = _cool - dt
        _flash = Math.max(0, _flash - dt * 5)
        _minions = _minions.where {|m| m.isValid && m.health > 0 }.toList

        var p = transform.position
        var near = GameState.nearestHero(p)
        var awake = near != null && (near.transform.position - p).magnitude < wake
        var knitting = false
        // Online, a client keeps the same clock for the glow; the host knits and sends it (netKnit_).
        if (awake && (Online.puppet || _minions.count < most)) {
            _t = _t - dt
            knitting = _t < BonePile.knitTime && _t > 0
            if (knitting && Fx.rng.float() < dt * 14 * Fx.particleScale) {
                Fx.glow(p + Vec3.new(Fx.rng.float(-0.6, 0.6), Fx.rng.float(0.1, 0.6), Fx.rng.float(-0.6, 0.6)), Vec4.new(0.55, 1, 0.5, 0.9), 1)
            }
            if (_t <= 0 && !Online.puppet) {
                _t = period
                raise()
            }
        }

        // Pale as old bone; green while it knits; white for a blink when struck.
        var glow = knitting ? 0.18 + (_age * 12).sin.abs * 0.2 : 0
        if (_flash > 0) {
            meshRenderer.highlight = Vec4.new(1, 0.95, 0.9, _flash * 0.7)
        } else if (glow > 0) {
            meshRenderer.highlight = Vec4.new(0.5, 1, 0.45, glow)
        } else {
            meshRenderer.highlight = Vec4.new(0.95, 0.9, 0.75, 0.22 + (_age * 1.5).sin * 0.04)
        }
    }

    raise() {
        var p = transform.position
        var pos = Waves.spotNear(p)
        var obj = GameObject.load("[assets]/GameObjects/Skeletons/SkeletonMinion.gameobject")
        Online.spawned(obj, "[assets]/GameObjects/Skeletons/SkeletonMinion.gameobject")
        obj.transform.position = pos
        obj.target = GameState.nearestHero(pos)
        obj.barren = true
        _minions.add(obj)
        Fx.death(pos)
        Fx.dust(p)
        Sfx.at("bones", pos, 0.9, 0.75)
        if (Online.isHost) rpc("netKnit_", [_t])
    }

    // Online, on a client: the host's knitting clock (a minion stood up, or a blow set it back).
    #!rpc(reliability = "unreliable")
    netKnit_(t) { _t = t }

    // Online, on a client: the host's pile took a blow. The host sends the sounds, dust, coins
    // and toast, and fells its minions; the client only cracks it and, at the last blow, takes it
    // away.
    #!rpc(replay = true)
    netBlow_(left) {
        _left = left
        _flash = 1
        if (_left > 0) return
        GameState.removeBreakable(this)
        for (b in _bits) b.destroy()
        destroy()
    }

    // A blow, from a swing, a bolt or a blast. One per swing: a sweep that touches it for several
    // frames still counts once.
    smash(dir) {
        if (Online.puppet || _left <= 0 || _cool > 0) return false
        _cool = 0.3
        _left = _left - 1
        _flash = 1
        if (Online.isHost) rpc("netBlow_", [_left])
        var p = transform.position
        Sfx.at("bones", p + Vec3.up * 0.4, 0.8, Fx.rng.float(1.0, 1.25))
        Fx.shards(p + Vec3.up * 0.5, dir)
        Fx.dust(p)
        Fx.shake(0.03)
        if (_left > 0) {
            // Struck, it is set back a little.
            _t = Math.max(_t, BonePile.knitTime + 1)
            if (Online.isHost) rpc("netKnit_", [_t])
            return true
        }
        GameState.removeBreakable(this)
        Bounty.bump("smash")
        Sfx.at("bones", p, 1, 0.7)
        Sfx.at("barrel", p, 0.6, 0.6)
        Fx.death(p)
        Fx.bigDust(p, 16)
        Fx.shake(0.1)
        Director.toast(_minions.count > 0 ? "The bone pile shatters, and its dead fall still" : "The bone pile shatters")
        for (m in _minions) {
            if (m.isValid && m.health > 0) m.getHit(Vec3.up, 99999)
        }
        for (b in _bits) b.destroy()
        Pickup.burst(p + Vec3.up * 0.8, p.y, Fx.rng.int(2, 4), 0)
        destroy()
        return true
    }
}

// An ambush: when the hero steps within reach, the gates named after the colon
// ("Ambush:CellGate", placed open with startOpen) slam shut, the dead rise around the room, and
// the gates only open again once every skeleton in the room has fallen.
#!components(Transform)
class Ambush is GameObject {
    construct new(data) {
        super(data)
        _trx = component(Transform)
    }

    transform { _trx }

    #!property(type = "float", default = 4.5, min = 1, max = 20, tip = "How close the hero comes before it springs (m)")
    radius { property("radius") }
    #!property(type = "float", default = 9, min = 1, max = 40, tip = "Skeletons this close when it springs must fall too (m)")
    roomRadius { property("roomRadius") }
    #!property(type = "string", default = "minion,minion,rogue", tip = "Skeletons that rise when it springs: minion, rogue, warrior, mage")
    spawns { property("spawns") }
    #!property(type = "string", default = "warrior", tip = "More that rise on looped story runs")
    loopSpawns { property("loopSpawns") }

    static files {
        return { "minion": "SkeletonMinion", "rogue": "SkeletonRogue", "warrior": "SkeletonWarrior", "mage": "SkeletonMage" }
    }

    // waiting, rising, fighting or done.
    state { _state }

    start() {
        GameState.register(name, this)
        _state = "waiting"
        _foes = []
        _queue = []
        _t = 0
    }

    update() {
        // Online the host springs it, and its dead come to clients from there.
        if (Online.puppet) return
        // The nearest hero standing springs it, and the dead come for them.
        var p = GameState.nearestHero(transform.position)
        if (p == null) return
        if (_state == "waiting") {
            var d = p.transform.position - transform.position
            d.y = 0
            if (d.magnitude < radius) spring(p)
        } else if (_state == "rising") {
            // The dead claw up one after another, already hunting.
            _t = _t - Time.deltaTime
            if (_t <= 0) {
                if (_queue.count > 0) {
                    raise(_queue.removeAt(0), p)
                    _t = 0.45
                } else {
                    _state = "fighting"
                }
            }
            hunt(p)
        } else if (_state == "fighting") {
            hunt(p)
            if (_foes.all {|e| !e.isValid || e.health <= 0 || e.ally }) clear()
        }
    }

    spring(p) {
        _state = "rising"
        _t = 0.6
        for (e in GameState.enemies) {
            if (e.isValid && e.health > 0 && !e.isBoss && !e.isTreasure) {
                var d = e.transform.position - transform.position
                d.y = 0
                if (d.magnitude < roomRadius) _foes.add(e)
            }
        }
        var kinds = spawns.split(",")
        if (GameState.loop >= 1 && loopSpawns != "") kinds = kinds + loopSpawns.split(",")
        for (k in kinds) {
            var kind = k.trim()
            if (Ambush.files.containsKey(kind)) _queue.add(kind)
        }
        Gate.closeAll(GameState.find(GameState.targetOf(name)))
        Fx.hitStop(0.08)
        Sfx.at("bones", transform.position, 1, 0.6)
        Director.toast("It's a trap! The gates slam shut")
        System.print("%(name) sprung: %(_foes.count) in the room, %(_queue.count) rising")
    }

    raise(kind, p) {
        var pos = Waves.spotNear(transform.position)
        var obj = GameObject.load("[assets]/GameObjects/Skeletons/%(Ambush.files[kind]).gameobject")
        Online.spawned(obj, "[assets]/GameObjects/Skeletons/%(Ambush.files[kind]).gameobject")
        obj.transform.position = pos
        obj.target = p
        _foes.add(obj)
        Fx.bigDust(pos, 14)
        Fx.death(pos)
        Sfx.at("bones", pos, 0.8, 0.8)
    }

    // Skeletons of the ambush never stand idle: they come for the hero.
    hunt(p) {
        for (e in _foes) {
            if (e.isValid && e.health > 0 && !e.blinded && !e.ally) {
                var s = e.state
                if (s == null || s == EnemyState.idle || s == EnemyState.roaming) {
                    e.target = p
                    e.state = EnemyState.seeking
                }
            }
        }
    }

    clear() {
        _state = "done"
        _foes.clear()
        Gate.openAll(GameState.find(GameState.targetOf(name)))
        Director.toast("The ambush is broken. The gates grind open")
        Achievements.unlock("ACH_AMBUSH")
        Sfx.play("confirm", 0.6)
        System.print("%(name) cleared")
    }
}
