import "math" for Vec4
import "framework" for Scene, GameObject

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

// A playable hero, picked on the start screen.
class Hero {
    construct new(id, name, title, blurb, controls, color) {
        _id = id
        _name = name
        _title = title
        _blurb = blurb
        _controls = controls
        _color = color
    }

    id { _id }
    name { _name }
    title { _title }
    blurb { _blurb }
    controls { _controls }
    color { _color }
    file { "[assets]/GameObjects/Characters/%(_name).gameobject" }
}

// State that lives across scene loads (Wren statics survive Scene.load), plus
// per-scene registries that gameplay objects add themselves to in start().
class GameState {
    static init() {
        __levels = [
            Level.new("main.scene", "The Great Hall", "LEVEL 1",
                "Find the lever and reach the crypt stairs",
                "Left mouse attacks, right mouse blocks or dodges. Aim with the cursor."),
            Level.new("Scenes/crypt.scene", "The Crypt", "LEVEL 2",
                "Step on every seal to open the gate",
                "Chests hold gold and potions. Press Q to drink a potion."),
            Level.new("Scenes/sanctum.scene", "The Bone Sanctum", "FINAL LEVEL",
                "Destroy the guardians",
                "Warriors hit hard but are slow. Strike, then step back.")
        ]
        __heroes = [
            Hero.new("barbarian", "Barbarian", "AXE AND SHIELD",
                "Chains a four-hit combo and swings spells back at their casters.",
                "Right mouse: block", Vec4.new(0.95, 0.45, 0.25, 1)),
            Hero.new("archer", "Archer", "CROSSBOW",
                "Fires heavy bolts from afar. Keep moving and keep your distance.",
                "Right mouse: dodge roll", Vec4.new(0.45, 0.85, 0.45, 1)),
            Hero.new("wizard", "Wizard", "STAFF",
                "Casts fast arcane bolts; every fourth one bursts.",
                "Right mouse: force field", Vec4.new(0.45, 0.65, 1, 1))
        ]
        __hero = null
        resetRun()
        clearScene()
    }

    static heroes { __heroes }

    // The hero picked for this run, or null until one is picked.
    static hero { __hero }
    static hero=(v) { __hero = v }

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
        __camera = null
        __spawn = null
    }

    // The level's start point (position, rotation), where the hero appears.
    static spawn { __spawn }
    static spawn=(v) { __spawn = v }

    // Puts a hero (a heroes entry) at the start point, replacing the current one.
    static spawnHero(hero) {
        if (__player != null) __player.despawn()
        var obj = GameObject.load(hero.file)
        obj.transform.position = __spawn[0].copy
        obj.transform.rotation = __spawn[1]
        __player = obj
        return obj
    }

    // The view camera: kept when the hero is swapped on the start screen.
    static camera { __camera }
    static camera=(v) { __camera = v }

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
