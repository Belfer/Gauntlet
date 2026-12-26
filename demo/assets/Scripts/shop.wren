import "math" for Math, Vec3
import "gamestate" for GameState
import "fx" for Fx, Sfx
import "dares" for Dares
import "framework" for DataAsset

// One thing the merchant sells: Data/Shop/<item>.data, edited in the Inspector. What it does when
// bought, and why it can't be, are Shop's (give, reason).
class ShopItemData is DataAsset {
    #!property(type = "string", default = "", tip = "The name the shop shows")
    title { property("title") }

    #!property(type = "string", default = "", tip = "The line under it. {owned} is how many the shopper has; {action} tokens are drawn as their buttons")
    blurb { property("blurb") }

    #!property(type = "string", default = "10", tip = "Its price; for an upgrade, one price per purchase, e.g. 30, 55, 90")
    prices { property("prices").split(",").map {|p| Num.fromString(p.trim()) }.toList }

    #!property(type = "bool", default = false, tip = "Sold out once each of its prices has been paid")
    limited { property("limited") }
}

// What the merchant sells (Merchant in deep.wren; the Director draws the shop). Gold from
// chests and skeletons buys potions and healing, and upgrades that last the rest of the run.
class Shop {
    static items { ["potion", "mend", "vigor", "rind", "whetstone", "charm", "wind", "fury", "flask"] }

    // Its data asset (Data/Shop/<item>.data), loaded once; null for an item that has none.
    static data(item) {
        if (__data == null) __data = {}
        if (!__data.containsKey(item)) {
            var d = DataAsset.load("[assets]/Data/Shop/%(item).data")
            if (d == null) System.print("Shop: no data asset for %(item)")
            __data[item] = d
        }
        return __data[item]
    }

    static name(item) {
        var d = data(item)
        return d == null ? null : d.title
    }

    // How many of it the acting member has: upgrades bought, draughts carried.
    static owned(item) {
        if (item == "vigor") return GameState.vigor
        if (item == "whetstone") return GameState.whetstone
        if (item == "rind") return GameState.ironRind
        if (item == "charm") return GameState.boneCharm ? 1 : 0
        if (item == "fury") return GameState.fury
        if (item == "flask") return GameState.flask
        return 0
    }

    // Item text; {action} tokens are drawn as the shopper's buttons (Prompts.hint).
    static blurb(item) {
        var d = data(item)
        return d == null ? "" : d.blurb.replace("{owned}", "%(owned(item))")
    }

    // Its price now, or null once it can't be bought again.
    static price(item) {
        var d = data(item)
        if (d == null) return null
        var prices = d.prices
        if (!d.limited) return prices[0]
        var n = owned(item)
        return n < prices.count ? prices[n] : null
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
        if (p != null) Fx.spend(p.transform.position + Vec3.up)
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
