import "math" for Math, Vec3
import "gamestate" for GameState
import "fx" for Fx, Sfx

// What the merchant sells (Merchant in deep.wren; the Director draws the shop). Gold from
// chests and skeletons buys potions and healing, and upgrades that last the rest of the run.
class Shop {
    static items { ["potion", "mend", "vigor", "whetstone", "wind"] }

    static name(item) {
        return {
            "potion": "Potion",
            "mend": "Mend",
            "vigor": "Vigor",
            "whetstone": "Whetstone",
            "wind": "Second Wind"
        }[item]
    }

    static blurb(item) {
        if (item == "potion") return "One more for the belt. Q drinks it."
        if (item == "mend") return "Closes every wound, here and now."
        if (item == "vigor") return "+20 most health, and heals 20. (%(GameState.vigor) of 3)"
        if (item == "whetstone") return "Every hit lands 15\% harder. (%(GameState.whetstone) of 3)"
        if (item == "wind") return "The next killing blow leaves you at half health instead."
        return ""
    }

    // Its price now, or null once it can't be bought again.
    static price(item) {
        if (item == "potion") return 12
        if (item == "mend") return 15
        if (item == "vigor") return GameState.vigor < 3 ? [30, 55, 90][GameState.vigor] : null
        if (item == "whetstone") return GameState.whetstone < 3 ? [35, 65, 100][GameState.whetstone] : null
        if (item == "wind") return 70
        return null
    }

    static player { GameState.player != null && GameState.player.isValid ? GameState.player : null }

    // Why it can't be bought right now (besides gold), or null.
    static reason(item) {
        if (price(item) == null) return "SOLD OUT"
        var p = player
        if (item == "potion" && GameState.potions >= 9) return "BELT FULL"
        if (item == "mend" && p != null && p.health >= GameState.maxHealth) return "UNHURT"
        if (item == "wind" && GameState.secondWinds > 0) return "CARRIED"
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
        }
        if (p != null) GameState.health = p.health
        Sfx.play("coins")
        Sfx.play("confirm", 0.6)
        if (p != null) Fx.gold(p.transform.position + Vec3.up)
        return true
    }
}
