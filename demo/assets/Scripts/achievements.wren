import "core" for Data, DataTarget

// Achievements, kept in the player's save (Achievements, one bit per entry of list, so the
// order of list must never change: add new ones at the end). Each id is shaped like a Steam
// achievement API name, and is meant to be the EOS achievement id as well, so a platform layer
// can mirror them one to one: set Achievements.sink to a function that takes the id, and it is
// called for every unlock (and once per unlocked id by Achievements.resync, for a platform that
// connects late). The Director shows the banner for each (see popups).
class Achievements {
    // [id, name, how to earn it]
    static list {
        return [
            ["ACH_FIRST_VICTORY", "Into the Light", "Finish the story."],
            ["ACH_TRUE_END", "Rock Bottom", "Reach the bottom of the Deep."],
            ["ACH_UNCHAINED", "Chains Broken", "Bring down the Unchained."],
            ["ACH_ALL_HEROES", "Full Roster", "Win a story run with every hero."],
            ["ACH_VAULTS", "Not Meant to Be Found", "Find the way into the Forgotten Vaults."],
            ["ACH_AMBUSH", "Not Today", "Break an ambush."],
            ["ACH_COOPER", "Cooper's Bane", "Smash 30 barrels."],
            ["ACH_DARE_GLASS", "Glass Bones", "Win a run on the Glass Bones dare."],
            ["ACH_DARE_DRY", "Dry Throat", "Win a run on the No Potions dare."],
            ["ACH_DARE_TORCHLESS", "Torchless", "Win a run on the Torchless dare."],
            ["ACH_DARE_SWARM", "Swarm", "Win a run on the Swarm dare."],
            ["ACH_DARE_IRON", "Iron Will", "Win a run on the Iron Will dare."],
            ["ACH_DARE_UNSEEN", "Unseen", "Win a run on the Unseen dare."],
            ["ACH_ALL_DARES", "Every Dare at Once", "Win a run with all six dares."],
            ["ACH_GILDED", "The Gilded Door", "Open the gilded door in the Bone Sanctum."],
            ["ACH_GILDED_CATCH", "Fool's Gold", "Catch a gilded skeleton before it slips away."],
            ["ACH_BLOOD_MOON", "Red Harvest", "Finish a level under a blood moon."],
            ["ACH_CURSED", "Should Have Known", "Clear the dead that rise from a cursed chest."],
            ["ACH_HOARD", "Name Your Price", "Close Vesper's ledger: win Vesper's Hoard."],
            ["ACH_PAUPER", "Pauper's Crown", "Beat Vesper with under 100 greed on the ledger."],
            ["ACH_REFLECTION", "Unflattering", "Break your reflection in the Mirror Vault without taking a hit."],
            ["ACH_IN_THE_DARK", "In the Dark", "Beat Vesper without lighting a single brazier."]
        ]
    }

    static count { list.count }
    static index(id) {
        var l = list
        for (i in 0...l.count) {
            if (l[i][0] == id) return i
        }
        return -1
    }

    static bits { Data.getInt("Achievements", 0, DataTarget.player) }
    static unlocked(id) {
        var i = index(id)
        return i >= 0 && (bits >> i) & 1 == 1
    }
    static unlockedCount {
        var n = 0
        for (i in 0...count) n = n + ((bits >> i) & 1)
        return n
    }

    // Unlocks an achievement once: saved, shown, and passed to the platform sink.
    static unlock(id) {
        var i = index(id)
        if (i < 0) Fiber.abort("Unknown achievement %(id)")
        if ((bits >> i) & 1 == 1) return false
        Data.setInt("Achievements", bits | (1 << i), DataTarget.player)
        System.print("Achievement unlocked: %(id) (%(list[i][1]))")
        if (__popups == null) __popups = []
        __popups.add([i, 0])
        if (__sink != null) __sink.call(id)
        return true
    }

    // Where unlocks go besides the save: a Fn taking the id (a Steam or EOS binding).
    static sink { __sink }
    static sink=(fn) { __sink = fn }

    // Hands every achievement already unlocked to the sink, e.g. once the platform connects.
    static resync() {
        if (__sink == null) return
        for (i in 0...count) {
            if ((bits >> i) & 1 == 1) __sink.call(list[i][0])
        }
    }

    // Banners waiting or showing: [index into list, seconds shown]. The Director draws them.
    static popups {
        if (__popups == null) __popups = []
        return __popups
    }

    // --- Counters behind the counted achievements ---

    static barrelSmashed() {
        var n = Data.getInt("Barrels Smashed", 0, DataTarget.player) + 1
        Data.setInt("Barrels Smashed", n, DataTarget.player)
        if (n >= 30) unlock("ACH_COOPER")
    }
}
