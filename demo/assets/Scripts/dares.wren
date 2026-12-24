import "core" for Data, DataTarget
import "gamestate" for GameState
import "achievements" for Achievements
import "framework" for DataAsset

// One dare: Data/Dares/<id>.data, edited in the Inspector. What it does is Dares' (apply, and
// the checks for Dares.on(id) around the game).
class DareData is DataAsset {
    #!property(type = "string", default = "", tip = "The name the picker shows")
    title { property("title") }

    #!property(type = "string", default = "", tip = "The line under it")
    blurb { property("blurb") }

    #!property(type = "int", default = 0, min = 0, max = 200, tip = "Gold it pays up front")
    gold { property("gold") }

    #!property(type = "string", default = "", tip = "The achievement unlocked by winning a run with it")
    achievement { property("achievement") }
}

// Dares: handicaps picked after the hero, before a story run, once a run has been won. Each
// pays gold up front (Iron Will pays nothing: there would be nowhere to spend it), a run with
// any dare shows the gilded door in the Bone Sanctum, and winning one marks it beaten (Dares
// Beaten, one bit per entry of all) and unlocks its achievement. They hold until the next run
// is started from the hero picker; a level retry keeps them.
class Dares {
    // In the picker's order. Saves keep which were beaten as one bit per entry, so new dares go at
    // the end.
    static all { ["glass", "dry", "torchless", "swarm", "iron", "unseen"] }

    // Its data asset (Data/Dares/<id>.data), loaded once.
    static data(id) {
        if (__data == null) __data = {}
        if (!__data.containsKey(id)) {
            var d = DataAsset.load("[assets]/Data/Dares/%(id).data")
            if (d == null) System.print("Dares: no data asset for %(id)")
            __data[id] = d
        }
        return __data[id]
    }

    static name(id) { data(id) == null ? null : data(id).title }
    static blurb(id) { data(id) == null ? "" : data(id).blurb }
    static gold(id) { data(id) == null ? 0 : data(id).gold }
    static achievement(id) { data(id) == null ? null : data(id).achievement }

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
