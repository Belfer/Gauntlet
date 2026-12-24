import "math" for Math, Vec3
import "gamestate" for GameState
import "fx" for Fx, Sfx
import "dares" for Dares

// What the merchant sells (Merchant in deep.wren; the Director draws the shop). Gold from
// chests and skeletons buys potions and healing, and upgrades that last the rest of the run.
class Shop {
    static items { ["potion", "mend", "vigor", "rind", "whetstone", "charm", "wind", "fury", "flask"] }

    static name(item) {
        return {
            "potion": "Potion",
            "mend": "Mend",
            "vigor": "Vigor",
            "whetstone": "Whetstone",
            "wind": "Second Wind",
            "rind": "Iron Rind",
            "charm": "Bone Charm",
            "fury": "Fury Draught",
            "flask": "Thunder Flask"
        }[item]
    }

    // Item text; {action} tokens are drawn as the shopper's buttons (Prompts.hint).
    static blurb(item) {
        if (item == "potion") return "One more for the belt. {potion} drinks it."
        if (item == "mend") return "Closes every wound, here and now."
        if (item == "vigor") return "+20 most health, and heals 20. (%(GameState.vigor) of 3)"
        if (item == "whetstone") return "Every hit lands 15\% harder. (%(GameState.whetstone) of 3)"
        if (item == "wind") return "The next killing blow leaves you at half health instead."
        if (item == "rind") return "Every hit you take lands 10\% softer. (%(GameState.ironRind) of 2)"
        if (item == "charm") return "Every skeleton you fell drops one more coin. Pays off over a long run."
        if (item == "fury") return "{fury} drinks it: 8 seconds of +50\% might and quicker feet. (%(GameState.fury) carried)"
        if (item == "flask") return "{flask} smashes it at your feet: a blast that hurts the dead around you and throws them back. (%(GameState.flask) carried)"
        return ""
    }

    // Its price now, or null once it can't be bought again.
    static price(item) {
        if (item == "potion") return 12
        if (item == "mend") return 15
        if (item == "vigor") return GameState.vigor < 3 ? [30, 55, 90][GameState.vigor] : null
        if (item == "whetstone") return GameState.whetstone < 3 ? [35, 65, 100][GameState.whetstone] : null
        if (item == "wind") return 70
        if (item == "rind") return GameState.ironRind < 2 ? [40, 80][GameState.ironRind] : null
        if (item == "charm") return GameState.boneCharm ? null : 45
        if (item == "fury") return 20
        if (item == "flask") return 22
        return null
    }

    // What one of Vesper's strongboxes holds (and each hero's stake at the start of her hoard),
    // for the acting member: a lasting upgrade or a draught for the belt that they can still use,
    // else a potion.
    static strongboxItems { ["whetstone", "rind", "vigor", "wind", "fury", "flask"] }
    static strongboxItem {
        var options = strongboxItems.where {|item| reason(item) == null }.toList
        if (options.count == 0) return Dares.on("dry") ? "mend" : "potion"
        return options[Fx.rng.int(0, options.count)]
    }

    static player { GameState.player != null && GameState.player.isValid ? GameState.player : null }

    // Why it can't be bought right now (besides gold), or null.
    static reason(item) {
        if (price(item) == null) return "SOLD OUT"
        var p = player
        if (item == "potion" && Dares.on("dry")) return "NO BELT"
        if (item == "potion" && GameState.potions >= 9) return "BELT FULL"
        if (item == "mend" && p != null && p.health >= GameState.maxHealth) return "UNHURT"
        if (item == "wind" && GameState.secondWinds > 0) return "CARRIED"
        if (item == "charm" && (GameState.isLastLevel || GameState.onAerie)) return "TOO LATE"
        if (item == "fury" && GameState.fury >= 3) return "BELT FULL"
        if (item == "flask" && GameState.flask >= 3) return "BELT FULL"
        return null
    }

    static canBuy(item) { reason(item) == null && GameState.gold >= price(item) }

    // Buys it if it can: true when it was bought.
    static buy(item) {
        if (!canBuy(item)) {
            Sfx.play("denied")
            return false
        }
        GameState.gold = GameState.gold - price(item)
        give(item)
        var p = player
        Sfx.play("coins")
        Sfx.play("confirm", 0.6)
        if (p != null) Fx.gold(p.transform.position + Vec3.up)
        return true
    }

    // What one of them does for the acting member (GameState.acting), however it was got:
    // bought here, or found in one of Vesper's strongboxes (hoard.wren).
    static give(item) {
        var p = player
        if (item == "potion") {
            GameState.potions = GameState.potions + 1
        } else if (item == "mend") {
            if (p != null) p.health = GameState.maxHealth
        } else if (item == "vigor") {
            GameState.vigor = GameState.vigor + 1
            GameState.maxHealth = GameState.maxHealth + 20
            if (p != null) p.health = Math.min(p.health + 20, GameState.maxHealth)
        } else if (item == "whetstone") {
            GameState.whetstone = GameState.whetstone + 1
        } else if (item == "wind") {
            GameState.secondWinds = GameState.secondWinds + 1
        } else if (item == "rind") {
            GameState.ironRind = GameState.ironRind + 1
        } else if (item == "charm") {
            GameState.boneCharm = true
        } else if (item == "fury") {
            GameState.fury = GameState.fury + 1
        } else if (item == "flask") {
            GameState.flask = GameState.flask + 1
        }
        if (p != null) GameState.health = p.health
    }
}
