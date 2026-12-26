import "core" for Time
import "math" for Math, Vec3, Vec4, Quat
import "framework" for GameObject, Transform
import "gamestate" for GameState
import "online" for Online
import "fx" for Fx, Sfx
import "director" for Director
import "enemy" for EnemyState
import "waves" for Waves
import "shop" for Shop
import "interactables" for Interactable, LockedChest, Gate, Pickup
import "skeleton" for SkeletonWarrior
import "deep" for FireVent

// Vesper's Hoard (VESPERS_HOARD_PLAN.md): the last campaign, opened by the true ending. The
// pieces of its levels that the rest of the game doesn't have: strongboxes, the tithe gates and
// their horns, molten vents, loose coin and Vesper's gilded guards. Vesper herself is in
// vesper.wren, her reflections in mirror.wren.

// One of Vesper's strongboxes: a gold chest that a key opens (one of her guards carries it,
// Waves.hoardKeys), with something off her shelves inside, a lasting upgrade or a draught for
// the belt (Shop.strongboxItem), for whoever opens it.
class Strongbox is LockedChest {
    construct new(data) {
        super(data)
    }

    minCoins { 3 }
    maxCoins { 5 }
    hasPotion { false }

    prompt { GameState.keys > 0 ? "Unlock the strongbox" : "Locked strongbox" }

    interact(player) {
        if (GameState.keys <= 0) {
            Sfx.play("denied")
            Director.toast("Locked. One of Vesper's guards carries the key")
            return
        }
        var item = Shop.strongboxItem
        Shop.give(item)
        Director.toast(GameState.coop ? "%(GameState.acting) takes a %(Shop.name(item)) from the strongbox" : "In the strongbox: a %(Shop.name(item))")
        System.print("%(name) opened: %(item)")
        Fx.gold(transform.position + Vec3.up)
        // Spends the key and opens the lid.
        super.interact(player)
    }
}

// A post by a tithe gate ("Tithe:HallGate" opens the gate named HallGate): paying its price
// opens the gate, and strikes as much off Vesper's ledger. Who pays is whoever uses it. The
// horn beside it (TitheHorn) is the other way through.
class TithePost is Interactable {
    construct new(data) {
        super(data)
    }

    #!property(type = "int", default = 60, min = 0, max = 999, tip = "Gold it takes to open the gate")
    price { property("price") }

    gates { GameState.find(GameState.targetOf(name)) }
    gateOpen { gates.any {|g| g.isOpen } }

    canInteract { !_paid && !gateOpen }
    prompt { "Pay the tithe: %(price) gold" }
    interactRadius { 2.4 }

    start() {
        super.start()
        _paid = false
        // The tithe, stacked on the post.
        _coins = GameObject.load("[assets]/GameObjects/Dressing/CoinsLarge.gameobject")
        _coins.transform.position = transform.position + Vec3.up * 1.12
        _coins.transform.rotation = transform.rotation
    }

    interact(player) {
        if (GameState.gold < price) {
            Sfx.play("denied")
            Director.toast("The tithe is %(price) gold. Or sound the horn, and fight for the way")
            return
        }
        GameState.gold = GameState.gold - price
        GameState.greed = Math.max(0, GameState.greed - price)
        pay_()
        if (Online.isHost) rpc("netPaid_", [])
        Gate.openAll(gates)
        Fx.gold(transform.position + Vec3.up * 1.3)
        Fx.number(transform.position + Vec3.up * 0.4, "-%(price)", Vec3.new(1, 0.85, 0.3))
        Director.toast(GameState.coop ? "%(GameState.acting) pays the tithe. It comes off the ledger" : "Tithe paid. It comes off the ledger")
        System.print("%(name) paid: %(price)")
    }

    // Online, on a client: the host's hero paid it.
    #!rpc(replay = true)
    netPaid_() { pay_() }

    pay_() {
        if (_paid) return
        _paid = true
        Sfx.at("coins", transform.position, 0.9)
        if (_coins != null) _coins.destroy()
        _coins = null
    }

    update() {
        super.update()
        if (_coins != null && _coins.isValid) _coins.meshRenderer.highlight = meshRenderer.highlight
        if (canInteract && !focused) meshRenderer.highlight = Vec4.new(1, 0.8, 0.3, 0.05 + (Time.time * 1.5).sin * 0.03)
    }
}

// A war horn on a post by a tithe gate ("Horn:HallGate"): sounding it is refusing the tithe.
// Vesper's guards rise around it, and the gate opens once they have all fallen.
class TitheHorn is Interactable {
    construct new(data) {
        super(data)
    }

    #!property(type = "string", default = "gilded,minion,rogue", tip = "Who rises when it sounds: gilded, minion, rogue, warrior, mage")
    spawns { property("spawns") }

    gates { GameState.find(GameState.targetOf(name)) }
    gateOpen { gates.any {|g| g.isOpen } }

    canInteract { _state == "waiting" && !gateOpen }
    prompt { "Sound the horn: fight for the way" }
    interactRadius { 2.4 }

    start() {
        super.start()
        _state = "waiting"
        _foes = []
        _queue = []
        _t = 0
    }

    interact(player) {
        _state = "rising"
        _t = 0.8
        for (k in spawns.split(",")) {
            var kind = k.trim()
            if (Waves.files.containsKey(kind)) _queue.add(kind)
        }
        // A bigger party, a bigger answer.
        for (i in 1...GameState.party.count) _queue.add(i % 2 == 1 ? "minion" : "rogue")
        sounded_()
        if (Online.isHost) rpc("netSounded_", [])
        Fx.hitStop(0.06)
        Director.toast("The horn sounds. Vesper's guards answer")
        System.print("%(name) sounded: %(_queue.count) rising")
    }

    // Online, on a client: the host's hero sounded it.
    #!rpc(replay = true)
    netSounded_() { sounded_() }

    sounded_() {
        if (_state == "waiting") _state = "rising"
        Sfx.at("whoosh", transform.position, 1, 0.35)
        Sfx.at("bones", transform.position, 0.8, 0.5)
        Fx.shake(0.15)
    }

    update() {
        super.update()
        if (canInteract && !focused) meshRenderer.highlight = Vec4.new(1, 0.3, 0.15, 0.06 + (Time.time * 2.3).sin * 0.04)
        if (Online.puppet) return
        if (_state == "rising") {
            _t = _t - Time.deltaTime
            if (_t <= 0) {
                if (_queue.count > 0) {
                    raise(_queue.removeAt(0))
                    _t = 0.45
                } else {
                    _state = "fighting"
                }
            }
            hunt()
        } else if (_state == "fighting") {
            hunt()
            if (_foes.all {|e| !e.isValid || e.health <= 0 }) clear()
        }
    }

    raise(kind) {
        var path = "[assets]/GameObjects/Skeletons/%(Waves.files[kind]).gameobject"
        var pos = Waves.spotNear(transform.position)
        var obj = GameObject.load(path)
        Online.spawned(obj, path)
        obj.transform.position = pos
        obj.target = GameState.nearestHero(transform.position)
        _foes.add(obj)
        Fx.bigDust(pos, 14)
        Fx.death(pos)
        Sfx.at("bones", pos, 0.8, 0.8)
    }

    // Those it raised never stand idle.
    hunt() {
        var p = GameState.nearestHero(transform.position)
        if (p == null) return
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
        if (!gateOpen) {
            Gate.openAll(gates)
            Director.toast("The way is won, not bought")
        }
        Sfx.play("confirm", 0.6)
        System.print("%(name) cleared")
    }
}

// A grate over Vesper's furnaces: a fire vent whose flame is molten gold. With dormant set it
// stays quiet until Vesper calls it (vesper.wren).
class MoltenVent is FireVent {
    construct new(data) {
        super(data)
    }

    #!property(type = "bool", default = false, tip = "Fires only when Vesper calls it, not on its own cycle")
    dormant { property("dormant") }

    cycling { !dormant }

    flameFrom { Vec4.new(1, Fx.rng.float(0.75, 0.9), 0.3, 1) }
    flameTo { Vec4.new(1, 0.55, 0.05, 0) }
    coreFrom { Vec4.new(1, 0.95, 0.6, 0.95) }
    coreTo { Vec4.new(1, 0.7, 0.15, 0) }
}

// Gold lying loose on the floor of the hoard: coins scatter from it once the level is in play.
// Every one taken is on the ledger.
#!components(Transform)
class LooseCoins is GameObject {
    construct new(data) {
        super(data)
        _trx = component(Transform)
    }

    transform { _trx }

    #!property(type = "int", default = 6, min = 1, max = 40, tip = "Coins lying here")
    count { property("count") }

    start() {
        _spilled = false
    }

    update() {
        // The host spills them once everyone is in the level (online, clients get its coins).
        if (_spilled || Online.puppet || Director.state != "play") return
        _spilled = true
        var at = transform.position
        for (i in 0...count) {
            var a = Fx.rng.float(0, Num.pi * 2)
            var s = Fx.rng.float(0.3, 1.4)
            Pickup.spawn("coin", at + Vec3.new(0, 0.4, 0), Vec3.new(a.cos * s, Fx.rng.float(1.5, 3), a.sin * s), at.y)
        }
    }
}

// Vesper's gilded guard: a warrior in her colours, with a heavier purse. It carries her keys,
// and answers her horns.
class SkeletonGildedGuard is SkeletonWarrior {
    construct new(data) {
        super(data)
    }

    #!property(type = "float", default = 160, min = 1, max = 500, tip = "Hit points")
    maxHealth { (property("maxHealth") * GameState.bossScale).round }
    #!property(type = "float", default = 16, min = 0, max = 60, tip = "Damage per hit")
    damage { property("damage") }
    #!property(type = "int", default = 8, min = 0, max = 20, tip = "Coins dropped on death")
    loot { property("loot") }

    update() {
        super.update()
        if (isValid && health > 0 && elite == null && !keybearer && !flashing) {
            meshRenderer.highlight = Vec4.new(1, 0.78, 0.25, 0.2 + (Time.time * 2.5).sin * 0.05)
        }
    }
}
