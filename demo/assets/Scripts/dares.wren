import "core" for Data, DataTarget
import "gamestate" for GameState
import "achievements" for Achievements

// Dares: handicaps picked after the hero, before a story run, once a run has been won. Each
// pays gold up front (Iron Will pays nothing: there would be nowhere to spend it), a run with
// any dare shows the gilded door in the Bone Sanctum, and winning one marks it beaten (Dares
// Beaten, one bit per entry of all) and unlocks its achievement. They hold until the next run
// is started from the hero picker; a level retry keeps them.
class Dares {
    static all { ["glass", "dry", "torchless", "swarm", "iron", "unseen"] }

    static name(id) {
        return {
            "glass": "Glass Bones", "dry": "No Potions", "torchless": "Torchless",
            "swarm": "Swarm", "iron": "Iron Will", "unseen": "Unseen"
        }[id]
    }

    static blurb(id) {
        if (id == "glass") return "Half the health, all run long."
        if (id == "dry") return "No belt: potions are worth coins instead."
        if (id == "torchless") return "The dark of the Deep on every level."
        if (id == "swarm") return "The dead turn out in their greatest number."
        if (id == "iron") return "Vesper won't trade with you. Pride only."
        if (id == "unseen") return "No health bars over the dead."
        return ""
    }

    static gold(id) {
        return { "glass": 60, "dry": 40, "torchless": 50, "swarm": 50, "iron": 0, "unseen": 25 }[id]
    }

    static achievement(id) {
        return {
            "glass": "ACH_DARE_GLASS", "dry": "ACH_DARE_DRY", "torchless": "ACH_DARE_TORCHLESS",
            "swarm": "ACH_DARE_SWARM", "iron": "ACH_DARE_IRON", "unseen": "ACH_DARE_UNSEEN"
        }[id]
    }

    // The picker is offered once the story has been won.
    static unlocked { GameState.runsFinished > 0 || GameState.demigodSlain }

    static active {
        if (__active == null) __active = []
        return __active
    }
    static on(id) { active.contains(id) }
    static any { active.count > 0 }
    static toggle(id) {
        if (on(id)) {
            active.remove(id)
        } else {
            active.add(id)
        }
    }
    static clear() { __active = [] }

    // The gold the dares picked pay up front.
    static purse {
        var g = 0
        for (id in active) g = g + gold(id)
        return g
    }

    // The run begins (the Director's startRun, after resetRun): health, belt and purse, for
    // every player in the party.
    static begin() {
        if (!any) return
        System.print("Dares: %(active.map {|id| name(id) }.join(", ")) (+%(purse) gold each)")
        for (m in GameState.party) apply(m)
        GameState.markLevelStart()
    }

    // One player's share of the dares: at the start of the run, or on joining it.
    static apply(m) {
        if (!any) return
        m.gold = m.gold + purse
        if (on("glass")) {
            m.maxHealth = 50
            m.health = 50
            if (m.obj != null) m.obj.health = 50
        }
        if (on("dry")) m.potions = 0
    }

    // A story run was won: every dare in it is beaten.
    static won() {
        if (!any) return
        var beaten = Data.getInt("Dares Beaten", 0, DataTarget.player)
        for (id in active) {
            beaten = beaten | (1 << all.indexOf(id))
            Achievements.unlock(achievement(id))
        }
        Data.setInt("Dares Beaten", beaten, DataTarget.player)
        if (active.count == all.count) Achievements.unlock("ACH_ALL_DARES")
    }

    static beaten(id) { (Data.getInt("Dares Beaten", 0, DataTarget.player) >> all.indexOf(id)) & 1 == 1 }
}
