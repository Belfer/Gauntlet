import "math" for Math, Vec3, Quat
import "physics" for Physics, CollisionFlags
import "framework" for GameObject
import "gamestate" for GameState
import "online" for Online
import "network" for Network
import "fx" for Fx, Sfx
import "dares" for Dares

// The first runs through the story loop on purpose: each pass the dead come back in greater
// number and new kinds, a hint that the sanctum isn't done with the hero. The first pass is the
// levels as built (the tutorial), the second adds a few skeletons of kinds those levels don't
// have, the third adds more again and the captive rises. Every run after plays like the third.
class Waves {
    // Skeletons added to each level of the story, per loop (GameState.loop).
    static extras {
        return [
            [],
            ["rogue", "rogue", "warrior"],
            ["rogue", "rogue", "warrior", "mage", "rogue", "warrior"]
        ]
    }

    static files {
        return {
            "minion": "SkeletonMinion", "rogue": "SkeletonRogue",
            "warrior": "SkeletonWarrior", "mage": "SkeletonMage",
            "shieldbearer": "SkeletonShieldbearer", "necromancer": "SkeletonNecromancer", "archer": "SkeletonArcher",
            "bomber": "SkeletonBomber", "gilded": "SkeletonGildedGuard"
        }
    }

    // What the hero is told as the first level of a looped run begins.
    static omen(loop) {
        if (loop == 1) return "The dead have been busy since you left."
        if (loop == 2) return "More of them every time. Something below is calling them."
        return null
    }

    // Called by the Director once a level is in play. Returns a line to tell the hero, or null.
    static reinforce() {
        if (GameState.campaign.id != "main" || GameState.onAerie) return null
        var loop = GameState.loop
        // The Swarm dare: the third pass's numbers whatever the pass.
        var kinds = extras[Dares.on("swarm") ? 2 : loop].toList
        // More heroes, more dead: two more for each player after the first.
        for (i in 1...GameState.party.count) kinds.addAll(i % 2 == 1 ? ["rogue", "minion"] : ["warrior", "rogue"])
        if (kinds.count == 0) return null

        // Grow out of the skeletons already there, away from where the hero starts.
        var start = GameState.spawn != null ? GameState.spawn[0] : null
        var anchors = []
        for (e in GameState.enemies) {
            if (e.isValid && e.health > 0 && !e.isBoss && e.type.name != "Captive") {
                var far = start == null || (e.transform.position - start).magnitude > 9
                if (far) anchors.add(e)
            }
        }
        if (anchors.count == 0) return null

        for (i in 0...kinds.count) {
            var anchor = anchors[(i * 7 + Fx.rng.int(0, anchors.count)) % anchors.count]
            var pos = spotNear(anchor.transform.position)
            var obj = GameObject.load("[assets]/GameObjects/Skeletons/%(files[kinds[i]]).gameobject")
            Online.spawned(obj, "[assets]/GameObjects/Skeletons/%(files[kinds[i]]).gameobject")
            obj.transform.position = pos
            Fx.dust(pos)
        }
        return GameState.levelIndex == 0 ? omen(loop) : null
    }

    // Where the after-the-story events (blood moons, cursed chests) happen: looped story runs, the
    // Deep and the vaults; never training, the aerie or the Bone Pit.
    static eventful {
        if (GameState.inTraining || GameState.onAerie || GameState.level.file.endsWith("pit.scene") || hoardArena) return false
        var id = GameState.campaign.id
        return (id == "main" && GameState.loop >= 1) || id == "deep" || id == "vaults" || id == "hoard"
    }

    // The rooms of Vesper's Hoard that are one fight, laid out for it: the Mirror Vault and her throne.
    static hoardArena { GameState.inHoard && (GameState.level.file.endsWith("mirror.scene") || GameState.level.file.endsWith("throne.scene")) }

    // Called by the Director once a level is in play, first of all: a few skeletons away from the
    // start are swapped for a variant of their kind, a warrior for a shieldbearer, a mage for a
    // necromancer or a crossbow archer, a rogue for a bomber (one a level at most: its smoke is
    // best rare) (skeleton.wren). None in training, the aerie, the Bone Pit
    // or the Great Hall on the first run; one on the rest of the first run; up to three after.
    // Returns how many were swapped.
    static variants() {
        if (GameState.inTraining || GameState.onAerie || GameState.level.file.endsWith("pit.scene") || hoardArena) return 0
        var first = GameState.campaign.id == "main" && GameState.loop == 0
        if (first && GameState.levelIndex == 0) return 0
        return swapVariants(first ? 1 : (eventful ? 3 : 1))
    }

    static swapVariants(n) {
        var start = GameState.spawn != null ? GameState.spawn[0] : null
        var picks = []
        for (e in GameState.enemies) {
            var kind = e.isValid && e.health > 0 ? e.type.name : null
            if ((kind == "SkeletonWarrior" || kind == "SkeletonMage" || kind == "SkeletonRogue") && (start == null || (e.transform.position - start).magnitude > 9)) picks.add(e)
        }
        var done = 0
        var bombers = 0
        while (done < n && picks.count > 0) {
            var e = picks.removeAt(Fx.rng.int(0, picks.count))
            var was = e.type.name
            if (was == "SkeletonRogue" && bombers > 0) continue
            if (was == "SkeletonRogue") bombers = bombers + 1
            var kind = was == "SkeletonWarrior" ? "shieldbearer" : (was == "SkeletonRogue" ? "bomber" : (Fx.rng.float() < 0.5 ? "necromancer" : "archer"))
            var pos = e.transform.position.copy
            var rot = e.transform.rotation
            e.onDeath() // gone, props and all, without a death
            var obj = GameObject.load("[assets]/GameObjects/Skeletons/%(files[kind]).gameobject")
            Online.spawned(obj, "[assets]/GameObjects/Skeletons/%(files[kind]).gameobject")
            obj.transform.position = pos
            obj.transform.rotation = rot
            done = done + 1
        }
        return done
    }

    // Chance a level where the events happen has an elite (Skeleton.makeElite).
    static eliteChance { 0.5 }

    // Called by the Director once a level is in play: where the events happen, now and then one
    // skeleton away from the start becomes an elite with a trait. Returns what to tell the heroes,
    // or null.
    static elites() {
        if (!eventful || Fx.rng.float() >= eliteChance) return null
        return raiseElite(null)
    }

    // trait: one of Skeleton.eliteTraits, or null for any.
    static raiseElite(trait) {
        var start = GameState.spawn != null ? GameState.spawn[0] : null
        var picks = []
        for (e in GameState.enemies) {
            if (e.isValid && e.health > 0 && !e.isBoss && !e.isTreasure && e.type.name.startsWith("Skeleton") && e.elite == null) {
                if (start == null || (e.transform.position - start).magnitude > 9) picks.add(e)
            }
        }
        if (picks.count == 0) return null
        var e = picks[Fx.rng.int(0, picks.count)]
        var traits = ["hasted", "vampiric", "splitting", "warded"].where {|t| e.canBeElite(t) }.toList
        var t = trait != null ? trait : traits[Fx.rng.int(0, traits.count)]
        e.makeElite(t)
        var name = {"hasted": "Hasted", "vampiric": "Vampiric", "splitting": "Splitting", "warded": "Warded"}[t]
        return "An elite skeleton stalks this place: %(name)"
    }

    // Chance a level of those starts under a blood moon.
    static bloodMoonChance { 0.2 }

    // Called by the Director once a level is in play: now and then a blood moon rises. Half again
    // as many skeletons (four more at most, for the Chromebook), and every kill drops twice the
    // coins (Skeleton.getHit). Returns the omen to tell the heroes, or null.
    static bloodMoon() {
        if (!eventful || Fx.rng.float() >= bloodMoonChance) return null
        return raiseBloodMoon()
    }

    static raiseBloodMoon() {
        GameState.bloodMoon = true
        if (Online.isHost) Network.rpc(Waves, "moon_", [])
        var start = GameState.spawn != null ? GameState.spawn[0] : null
        var foes = []
        var anchors = []
        for (e in GameState.enemies) {
            if (e.isValid && e.health > 0 && !e.isBoss && !e.isTreasure) {
                foes.add(e)
                if (start == null || (e.transform.position - start).magnitude > 9) anchors.add(e)
            }
        }
        var n = Math.min(4, (foes.count * 0.5).round)
        var kinds = ["minion", "rogue", "minion", "warrior"]
        for (i in 0...(anchors.count > 0 ? n : 0)) {
            var pos = spotNear(anchors[Fx.rng.int(0, anchors.count)].transform.position)
            var obj = GameObject.load("[assets]/GameObjects/Skeletons/%(files[kinds[i]]).gameobject")
            Online.spawned(obj, "[assets]/GameObjects/Skeletons/%(files[kinds[i]]).gameobject")
            obj.transform.position = pos
            Fx.dust(pos)
        }
        Sfx.stinger("defeat")
        return "A blood moon rises. The dead are restless, and their pockets heavy."
    }

    // Online: the moon rises on clients too (red sky, double coins on the HUD), and for one
    // that joins later in the level.
    #!rpc(replay = true)
    static moon_() { GameState.bloodMoon = true }

    // Called by the Director once a level is in play: where the events happen, one chest in the
    // level, away from where the heroes start, is cursed (Chest.curse in interactables.wren). The
    // hoard behind the gilded door never is. Returns it, or null.
    static curseChest() {
        if (!eventful) return null
        var start = GameState.spawn != null ? GameState.spawn[0] : null
        var chests = GameState.interactables.where {|o|
            return o.type.name == "Chest" && o.canInteract && o.maxCoins <= 30 &&
                (start == null || (o.transform.position - start).magnitude > 10)
        }.toList
        if (chests.count == 0) return null
        var chest = chests[Fx.rng.int(0, chests.count)]
        chest.curse()
        return chest
    }

    // Chance a level has a gold chest whose key one of the dead carries.
    static lockedChance { 0.4 }

    // Called by the Director once a level is in play: now and then a gold chest, locked, stands
    // in the level and one skeleton carries its key. Not in training, the aerie or the Bone Pit.
    static keys() {
        if (GameState.inTraining || GameState.onAerie || GameState.level.file.endsWith("pit.scene")) return null
        // The hoard has its own locks: its strongboxes (hoardKeys).
        if (GameState.inHoard) return null
        if (Fx.rng.float() >= lockedChance) return null
        return placeLockedChest()
    }

    // The chest near one skeleton far from the start, its key with another. The chest, or null.
    static placeLockedChest() {
        var start = GameState.spawn != null ? GameState.spawn[0] : null
        var far = []
        for (e in GameState.enemies) {
            if (e.isValid && e.health > 0 && !e.isBoss && !e.isTreasure && e.type.name.startsWith("Skeleton") &&
                (start == null || (e.transform.position - start).magnitude > 9)) far.add(e)
        }
        if (far.count < 2) return null
        var bearer = far[Fx.rng.int(0, far.count)]
        // The chest by the skeleton farthest from the bearer: the key has to be carried over.
        var anchor = null
        var best = -1
        for (e in far) {
            var d = (e.transform.position - bearer.transform.position).magnitude
            if (e != bearer && d > best) {
                best = d
                anchor = e
            }
        }
        var pos = spotNear(anchor.transform.position)
        var chest = GameObject.load("[assets]/GameObjects/Props/LockedChest.gameobject")
        Online.spawned(chest, "[assets]/GameObjects/Props/LockedChest.gameobject")
        chest.syncTransform = false
        chest.transform.position = Vec3.new(pos.x, anchor.transform.position.y, pos.z)
        if (start != null) {
            var to = start - pos
            chest.transform.rotation = Quat.euler(0, Math.degrees(to.x.atan(to.z)), 0)
        }
        bearer.giveKey()
        return chest
    }

    // Called by the Director once a level is in play: in Vesper's Hoard, one of the dead away from
    // the start carries the key to each of the level's strongboxes (hoard.wren). Where there
    // aren't enough of them, a gilded guard rises by the box with its key. Returns how many keys
    // were handed out.
    static hoardKeys() {
        if (!GameState.inHoard) return 0
        var boxes = GameState.interactables.where {|o| o.type.name == "Strongbox" && o.canInteract }.toList
        if (boxes.count == 0) return 0
        var start = GameState.spawn != null ? GameState.spawn[0] : null
        var bearers = []
        for (e in GameState.enemies) {
            if (e.isValid && e.health > 0 && !e.isTreasure && e.type.name.startsWith("Skeleton") && !e.keybearer &&
                (start == null || (e.transform.position - start).magnitude > 9)) bearers.add(e)
        }
        var n = 0
        for (box in boxes) {
            var bearer = null
            if (bearers.count > 0) {
                bearer = bearers.removeAt(Fx.rng.int(0, bearers.count))
            } else {
                var path = "[assets]/GameObjects/Skeletons/SkeletonGildedGuard.gameobject"
                bearer = GameObject.load(path)
                Online.spawned(bearer, path)
                bearer.transform.position = spotNear(box.transform.position + Vec3.up * 0.1)
                Fx.dust(bearer.transform.position)
            }
            bearer.giveKey()
            n = n + 1
        }
        return n
    }

    // Chance a level is visited by a gilded skeleton (skeleton.wren SkeletonGilded).
    static gildedChance { 0.3 }

    // Called by the Director once a level is in play: now and then, a gilded skeleton wanders
    // the far side of the level. Not in training, the aerie or the Bone Pit. True if one came.
    static gilded() {
        if (GameState.inTraining || GameState.onAerie || GameState.level.file.endsWith("pit.scene") || hoardArena) return false
        if (Fx.rng.float() >= gildedChance) return false
        return spawnGilded() != null
    }

    // One gilded skeleton near a skeleton far from where the heroes start: it, or null.
    static spawnGilded() {
        var start = GameState.spawn != null ? GameState.spawn[0] : null
        var anchors = []
        for (e in GameState.enemies) {
            if (e.isValid && e.health > 0 && !e.isBoss && (start == null || (e.transform.position - start).magnitude > 14)) anchors.add(e)
        }
        if (anchors.count == 0) return null
        var pos = spotNear(anchors[Fx.rng.int(0, anchors.count)].transform.position)
        var obj = GameObject.load("[assets]/GameObjects/Skeletons/SkeletonGilded.gameobject")
        Online.spawned(obj, "[assets]/GameObjects/Skeletons/SkeletonGilded.gameobject")
        obj.transform.position = pos
        return obj
    }

    // A free spot on the floor a little way from a point: no wall between them, and floor
    // (not a lava cover) under it. Falls back to the point itself.
    static spotNear(p) {
        var walls = CollisionFlags.default | CollisionFlags.Static
        var eye = p + Vec3.up
        for (attempt in 0...8) {
            var a = Fx.rng.float(0, Num.pi * 2)
            var r = Fx.rng.float(1.3, 2.2)
            var dir = Vec3.new(a.cos, 0, a.sin)
            if (!Physics.sphereCast(eye, dir, r + 0.5, 0.45, walls, walls).hasHit) {
                var spot = p + dir * r
                var down = Physics.rayCast(spot + Vec3.up * 1.5, Vec3.new(0, -1, 0), 3, walls, walls)
                if (down.hasHit && down.point.y < p.y + 0.5) return Vec3.new(spot.x, p.y + 0.1, spot.z)
            }
        }
        return p + Vec3.new(0.4, 0.1, 0.4)
    }
}
