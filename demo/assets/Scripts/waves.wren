import "math" for Math, Vec3
import "physics" for Physics, CollisionFlags
import "framework" for GameObject
import "gamestate" for GameState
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
            "warrior": "SkeletonWarrior", "mage": "SkeletonMage"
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
            obj.transform.position = pos
            Fx.dust(pos)
        }
        return GameState.levelIndex == 0 ? omen(loop) : null
    }

    // Chance a level is visited by a gilded skeleton (skeleton.wren SkeletonGilded).
    static gildedChance { 0.3 }

    // Called by the Director once a level is in play: now and then, a gilded skeleton wanders
    // the far side of the level. Not in training, the aerie or the Bone Pit. True if one came.
    static gilded() {
        if (GameState.inTraining || GameState.onAerie || GameState.level.file.endsWith("pit.scene")) return false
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
