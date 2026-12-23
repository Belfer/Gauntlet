import "math" for Math
import "gamestate" for GameState
import "fx" for Fx, Sfx
import "network" for Network
import "online" for Online

// Vesper's board: each run he posts one bounty, a nudge towards something players tend to skip
// (trap kills, turning spells back, a long combo), and pays gold the moment it's done. Each kind
// is a counter bumped from the call site that already exists for it (bump(id)). Progress follows
// a retry like the gold does: back to where the level started (markLevelStart / restoreLevelStart,
// called by the Director). The Director shows the notices and the HUD line; the shop shows it too.
// Online, the host keeps the board: each change goes to clients as sync_, which only show it.
class Bounty {
    // [id, what to do (N: the goal), goal, gold]
    static kinds {
        return [
            ["trap", "Let traps kill N skeletons", 3, 75],
            ["reflect", "Turn N spells back on their casters", 4, 60],
            ["smash", "Smash N barrels, crates and furniture", 15, 50],
            ["dry", "Clear N levels without drinking a potion", 2, 60],
            ["combo", "Land a combo of N hits", 10, 55],
            ["mage", "Bring down N skeleton mages", 3, 50],
            ["chest", "Open N chests", 4, 45]
        ]
    }

    static spec { __spec }
    static id { __spec == null ? null : __spec[0] }
    static goal { __spec == null ? 0 : __spec[2] }
    static reward { __spec == null ? 0 : __spec[3] }
    static count { __count == null ? 0 : __count }
    static done { __done == true }
    static active { __spec != null && !done }
    static text { __spec == null ? "" : __spec[1].replace("N", "%(goal)") }

    // Lines for the Director to toast, oldest first.
    static notices {
        if (__notices == null) __notices = []
        return __notices
    }

    // A new run: a new bounty. Only heroes who can turn spells back (the barbarian's swing, the
    // wizard's field) are offered the reflect bounty.
    static post() {
        if (Online.puppet) return
        var reflects = GameState.party.any {|m| m.hero != null && (m.hero.name == "Barbarian" || m.hero.name == "Wizard") }
        var options = kinds.where {|k| k[0] != "reflect" || reflects }.toList
        start(options[Fx.rng.int(0, options.count)])
    }

    // Posts the bounty of that id (tests, the console).
    static post(kind) {
        var found = kinds.where {|k| k[0] == kind }.toList
        if (found.count > 0) start(found[0])
    }

    static start(spec) {
        if (Online.puppet) return
        __spec = spec
        __count = 0
        __done = false
        __drank = false
        __start = [0, false]
        notices.add("Vesper's board: %(text)  (+%(reward) gold)")
        System.print("Bounty: %(text)")
        share_(notices[-1])
    }

    static clear() {
        if (Online.puppet) return
        __spec = null
        __count = 0
        __done = false
        share_(null)
    }

    // Progress towards it: by is how much (1 by default).
    static bump(kind) { bump(kind, 1) }
    static bump(kind, by) {
        if (Online.puppet || !active || id != kind) return
        __count = Math.min(goal, count + by)
        if (__count >= goal) complete() else share_(null)
    }

    // The best so far of something that climbs and resets (the combo): reached n.
    static reach(kind, n) {
        if (Online.puppet || !active || id != kind || n <= count) return
        __count = Math.min(goal, n)
        if (__count >= goal) complete() else share_(null)
    }

    // A trap (spikes, a fire vent) has hurt obj: a skeleton it finished off counts.
    static trapHit(obj) {
        if (obj.health <= 0 && GameState.enemies.contains(obj)) bump("trap")
    }

    // The dry bounty: a potion drunk spoils this level; finishing a level unspoiled counts.
    static drank() {
        if (!Online.puppet) __drank = true
    }
    static levelDone() {
        if (!__drank && !GameState.inTraining) bump("dry")
    }

    static complete() {
        __done = true
        // Every hero in the party is paid (gold is each member's own).
        for (m in GameState.party) m.gold = m.gold + reward
        Sfx.play("coins", 0.8)
        Sfx.play("confirm", 0.6)
        notices.add("Bounty done: %(text)!  +%(reward) gold")
        System.print("Bounty done: %(text)")
        share_(notices[-1])
    }

    static markLevelStart() {
        if (Online.puppet) return
        __drank = false
        __start = [count, done]
    }

    static restoreLevelStart() {
        if (Online.puppet) return
        __drank = false
        if (__start != null) {
            __count = __start[0]
            __done = __start[1]
        }
        share_(null)
    }

    // --- Online ---

    // Host: the board as it stands now, and a notice to show with it (or null).
    static share_(notice) {
        if (Online.isHost) Network.rpc(Bounty, "sync_", [id, count, done, notice])
    }

    // Client: the host's board. Gold comes with the party's purses; the coins play here.
    #!rpc
    static sync_(kind, count, done, notice) {
        var found = kinds.where {|k| k[0] == kind }.toList
        __spec = found.count > 0 ? found[0] : null
        __count = count
        var paid = done && !Bounty.done
        __done = done
        if (notice != null) notices.add(notice)
        if (paid) {
            Sfx.play("coins", 0.8)
            Sfx.play("confirm", 0.6)
        }
    }
}
