import "framework" for Scene

// One entry per level, in play order.
class Level {
    construct new(file, title, subtitle, objective, tip) {
        _file = file
        _title = title
        _subtitle = subtitle
        _objective = objective
        _tip = tip
    }

    file { _file }
    path { "[assets]/" + _file }
    title { _title }
    subtitle { _subtitle }
    objective { _objective }
    tip { _tip }
}

// State that lives across scene loads (Wren statics survive Scene.load), plus
// per-scene registries that gameplay objects add themselves to in start().
class GameState {
    static init() {
        __levels = [
            Level.new("main.scene", "The Great Hall", "LEVEL 1",
                "Find the lever and reach the crypt stairs",
                "Swing into a spell to send it back. Hold right mouse to block."),
            Level.new("Scenes/crypt.scene", "The Crypt", "LEVEL 2",
                "Step on every seal to open the gate",
                "Chests hold gold and potions. Press Q to drink a potion."),
            Level.new("Scenes/sanctum.scene", "The Bone Sanctum", "FINAL LEVEL",
                "Destroy the guardians",
                "Warriors hit hard but are slow. Strike, then step back.")
        ]
        resetRun()
        clearScene()
    }

    static resetRun() {
        __gold = 0
        __kills = 0
        __potions = 1
        __health = 100
        __time = 0
        __levelStart = { "gold": 0, "kills": 0, "potions": 1, "health": 100 }
    }

    // Called when a level begins: remember the state so a retry restarts from here.
    static markLevelStart() {
        __levelStart = { "gold": __gold, "kills": __kills, "potions": __potions, "health": __health }
    }

    static restoreLevelStart() {
        __gold = __levelStart["gold"]
        __kills = __levelStart["kills"]
        __potions = __levelStart["potions"]
        __health = __levelStart["health"]
    }

    static clearScene() {
        __enemies = []
        __projectiles = []
        __interactables = []
        __named = {}
        __player = null
    }

    static levels { __levels }

    static levelIndex {
        var path = Scene.path.replace("\\", "/")
        for (i in 0...__levels.count) {
            if (path.endsWith(__levels[i].file)) return i
        }
        return 0
    }

    static level { __levels[levelIndex] }
    static isLastLevel { levelIndex == __levels.count - 1 }

    static gold { __gold }
    static gold=(v) { __gold = v }
    static kills { __kills }
    static kills=(v) { __kills = v }
    static potions { __potions }
    static potions=(v) { __potions = v }
    static health { __health }
    static health=(v) { __health = v }
    static time { __time }
    static time=(v) { __time = v }

    static player { __player }
    static player=(v) { __player = v }

    static enemies { __enemies }
    static interactables { __interactables }

    static projectiles { __projectiles }
    static addProjectile(p) { __projectiles.add(p) }
    static removeProjectile(p) {
        var i = __projectiles.indexOf(p)
        if (i >= 0) __projectiles.removeAt(i)
    }

    static addEnemy(e) { __enemies.add(e) }
    static removeEnemy(e) {
        var i = __enemies.indexOf(e)
        if (i >= 0) __enemies.removeAt(i)
    }

    static aliveEnemies {
        var n = 0
        for (e in __enemies) {
            if (e.health > 0) n = n + 1
        }
        return n
    }

    static addInteractable(o) { __interactables.add(o) }
    static removeInteractable(o) {
        var i = __interactables.indexOf(o)
        if (i >= 0) __interactables.removeAt(i)
    }

    // Objects link to each other by name, e.g. a lever named "Lever:GateA" opens the object named "GateA".
    static register(name, obj) {
        if (!__named.containsKey(name)) __named[name] = []
        __named[name].add(obj)
    }

    static find(name) { __named.containsKey(name) ? __named[name] : [] }

    // "Lever:GateA" -> "GateA"
    static targetOf(name) {
        var i = name.indexOf(":")
        return i >= 0 ? name[(i + 1)..-1] : ""
    }
}
