import "core" for Data, DataTarget
import "math" for Math, Vec4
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

// A run of levels played in order. "main" is the story; the others are hidden, reached
// with cheat codes or the console (see cheats.wren).
class Campaign {
    construct new(id, name, levels, victoryLine, finalPrompt) {
        _id = id
        _name = name
        _levels = levels
        _victoryLine = victoryLine
        _finalPrompt = finalPrompt
    }

    id { _id }
    name { _name }
    levels { _levels }
    victoryLine { _victoryLine }   // over "Victory" on the end screen
    finalPrompt { _finalPrompt }   // on the last level's exit
}

// A playable hero, picked on the start screen.
class Hero {
    construct new(id, name, title, blurb, controls, color) {
        _locked = null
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

    // A hero the picker shows locked until this returns true (null: always open).
    lock=(fn) { _locked = fn }
    unlocked { _locked == null || _locked.call() }
    // What the locked card says.
    unlockHint { "Defeat the Unchained to unlock" }

    // The hero's training room (a Level of the "training" campaign).
    training { _training }
    training=(v) { _training = v }

    file { "[assets]/GameObjects/Characters/%(_name).gameobject" }
}

// State that lives across scene loads (Wren statics survive Scene.load), plus
// per-scene registries that gameplay objects add themselves to in start().
class GameState {
    static init() {
        var story = [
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
        var vaults = [
            Level.new("Scenes/Vaults/ossuary.scene", "The Ossuary", "VAULT I",
                "Break the three seals",
                "You found the Forgotten Vaults. Nothing down here was meant to be found."),
            Level.new("Scenes/Vaults/cinders.scene", "The Cinder Galleries", "VAULT II",
                "Pull the levers to reach the stairs",
                "Mages hang back behind the lava. Close the distance or block their spells."),
            Level.new("Scenes/Vaults/throne.scene", "The Hollow Throne", "VAULT III",
                "Destroy the throne guard",
                "Lure the warriors apart; fighting two at once is how heroes end up in vaults.")
        ]
        // Below the aerie: where the demigod's fall drops you, and the true end of the story.
        var deep = [
            Level.new("Scenes/Deep/breach.scene", "The Breach", "THE DEEP I",
                "Pull the lever beyond the lava",
                "Down here your lantern is the only light. Rogues strike, then fall back into the dark."),
            Level.new("Scenes/Deep/galleries.scene", "The Spike Galleries", "THE DEEP II",
                "Break the three seals",
                "Spikes rise in waves. Watch the floor, and lure skeletons onto them."),
            Level.new("Scenes/Deep/heart.scene", "The Heart of the Deep", "THE DEEP III",
                "Destroy everything that still stands",
                "This is the last of them. Spend your gold before you go in.")
        ]
        // Each hero's training room, played before their first run (tutorial.wren).
        var training = [
            Level.new("Scenes/Training/barbarian.scene", "The Yard", "TRAINING",
                "Learn the axe and shield", "Blocking also turns spells back at whoever cast them."),
            Level.new("Scenes/Training/archer.scene", "The Gallery", "TRAINING",
                "Learn the crossbow", "Bolts fly far. Let the dead come to you, then step away."),
            Level.new("Scenes/Training/wizard.scene", "The Cloister", "TRAINING",
                "Learn the staff", "Count your bolts: the fourth one bursts and hits everything around it."),
            Level.new("Scenes/Training/highlander.scene", "The Glen Pit", "TRAINING",
                "Learn the claymore", "Swings are slow to chain but cut wide. Every hit that lands turns the next blow aside.")
        ]
        __campaigns = [
            Campaign.new("main", "The Bone Sanctum", story,
                "THE BONE SANCTUM IS CLEANSED", "Claim the sanctum"),
            Campaign.new("deep", "The Deep", deep,
                "THE DEEP FALLS SILENT", "Climb back to the light"),
            Campaign.new("training", "Training", training,
                "TRAINING COMPLETE", "Descend to the Great Hall"),
            Campaign.new("vaults", "The Forgotten Vaults", vaults,
                "THE FORGOTTEN VAULTS ARE SEALED", "Take the hollow throne")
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
                "Right mouse: force field", Vec4.new(0.45, 0.65, 1, 1)),
            Hero.new("highlander", "Highlander", "CLAYMORE",
                "Slow, wide, two-handed swings that cut through crowds; the third spins all the way round.",
                "Right mouse: whirlwind", Vec4.new(0.35, 0.75, 0.6, 1))
        ]
        // Their training rooms, in the same order.
        for (i in 0...__heroes.count) __heroes[i].training = training[i]
        // The highlander joins after the Unchained falls.
        __heroes[3].lock = Fn.new { GameState.demigodSlain }
        // Where the sanctum warps to when the captive falls on the third run: the demigod's
        // arena. It belongs to no campaign; beating the demigod is the true end of the story.
        __aerie = Level.new("Scenes/aerie.scene", "The Bone Aerie", "TRUE FINAL",
            "Bring down the Unchained",
            "It feeds on fury. Hit it too hard, too fast, and the dead rise to answer.")
        __hero = null
        __god = false
        __consoleOpen = false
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
        // Bought from the merchant, for this run (see shop.wren).
        __maxHealth = 100
        __vigor = 0
        __whetstone = 0
        __secondWinds = 0
        __ironRind = 0
        __boneCharm = false
        __fury = 0
        __smoke = 0
        __furyTime = 0
        markLevelStart()
    }

    // Called when a level begins: remember the state so a retry restarts from here.
    static markLevelStart() {
        __levelStart = { "gold": __gold, "kills": __kills, "potions": __potions, "health": __health,
            "maxHealth": __maxHealth, "vigor": __vigor, "whetstone": __whetstone, "secondWinds": __secondWinds,
            "ironRind": __ironRind, "boneCharm": __boneCharm, "fury": __fury, "smoke": __smoke }
    }

    static restoreLevelStart() {
        __gold = __levelStart["gold"]
        __kills = __levelStart["kills"]
        __potions = __levelStart["potions"]
        __health = __levelStart["health"]
        __maxHealth = __levelStart["maxHealth"]
        __vigor = __levelStart["vigor"]
        __whetstone = __levelStart["whetstone"]
        __secondWinds = __levelStart["secondWinds"]
        __ironRind = __levelStart["ironRind"]
        __boneCharm = __levelStart["boneCharm"]
        __fury = __levelStart["fury"]
        __smoke = __levelStart["smoke"]
        __furyTime = 0
    }

    // --- Upgrades for the run ---

    static maxHealth { __maxHealth }
    static maxHealth=(v) { __maxHealth = v }
    // Vigor bought (each: more health) and whetstones (each: more damage).
    static vigor { __vigor }
    static vigor=(v) { __vigor = v }
    static whetstone { __whetstone }
    static whetstone=(v) { __whetstone = v }
    // What the hero's hits are multiplied by: whetstones, and a Fury Draught while it burns.
    static might { 1 + __whetstone * 0.15 + (__furyTime > 0 ? 0.5 : 0) }
    // Iron Rind plates bought (each: hits taken land 10% softer), and what hits are multiplied by.
    static ironRind { __ironRind }
    static ironRind=(v) { __ironRind = v }
    static toughness { [1, 0.9, 0.81][__ironRind] }
    // Bone Charm: every skeleton that falls drops one more coin.
    static boneCharm { __boneCharm }
    static boneCharm=(v) { __boneCharm = v }
    // Consumables on the belt besides potions: Fury Draughts (F) and Smoke Bombs (R).
    static fury { __fury }
    static fury=(v) { __fury = v }
    static smoke { __smoke }
    static smoke=(v) { __smoke = v }
    // Seconds of fury left: more might, quicker feet.
    static furyTime { __furyTime }
    static furyTime=(v) { __furyTime = v }
    static furious { __furyTime > 0 }
    // Second winds carried: the next killing blow leaves the hero at half health instead.
    static secondWinds { __secondWinds }
    static secondWinds=(v) { __secondWinds = v }

    // How dark it is beyond the hero's light (ForwardPipeline.gloom): the Deep is dark.
    static gloom { (!onAerie && campaign.id == "deep") ? 0.88 : 0 }

    static clearScene() {
        __enemies = []
        __projectiles = []
        __interactables = []
        __breakables = []
        __named = {}
        __player = null
        __camera = null
        __spawn = null
        __boss = null
    }

    // The boss of the loaded level (the demigod), shown in a bar along the top; null if none.
    static boss { __boss }
    static boss=(v) { __boss = v }

    // --- Progress kept between sessions (the player save) ---

    // Story runs won, counting a run that ends with the demigod.
    // A demo build can start further along (the "Demo Runs Won" project setting): the count never
    // reads below it.
    static runsFinished { Math.max(Data.getInt("Runs Finished", 0, DataTarget.player), Data.getInt("Demo Runs Won", 0, DataTarget.game)) }
    static runsFinished=(v) { Data.setInt("Runs Finished", v, DataTarget.player) }

    // Whether the demigod has ever been beaten: the true ending.
    static demigodSlain { Data.getBool("Demigod Slain", false, DataTarget.player) }
    static demigodSlain=(v) { Data.setBool("Demigod Slain", v, DataTarget.player) }

    // Two runs won: on this one the captive in the sanctum rises as the demigod when he falls.
    // A demo build (the "Demo Unchained" project setting) skips the wait: he rises every run.
    static ascends { runsFinished >= 2 || Data.getBool("Demo Unchained", false, DataTarget.game) }

    // Which pass through the story this is: 0 the first (the levels as built), 1 the second
    // (reinforcements, new kinds of skeleton), 2 the third and every run after (more of them,
    // and the captive rises). See waves.wren.
    static loop { ascends ? 2 : Math.min(runsFinished, 2) }

    // Heroes that have won a story run (Heroes Won, a bit per entry of heroes).
    static heroWon(hero) { (Data.getInt("Heroes Won", 0, DataTarget.player) >> __heroes.indexOf(hero)) & 1 == 1 }
    static markHeroWon(hero) {
        var i = __heroes.indexOf(hero)
        if (i >= 0) Data.setInt("Heroes Won", Data.getInt("Heroes Won", 0, DataTarget.player) | (1 << i), DataTarget.player)
    }
    // Heroes that have finished (or skipped) their training room (Heroes Trained, a bit each).
    static trained(hero) { (Data.getInt("Heroes Trained", 0, DataTarget.player) >> __heroes.indexOf(hero)) & 1 == 1 }
    static markTrained(hero) {
        var i = __heroes.indexOf(hero)
        if (i >= 0) Data.setInt("Heroes Trained", Data.getInt("Heroes Trained", 0, DataTarget.player) | (1 << i), DataTarget.player)
    }
    static inTraining { !onAerie && campaign.id == "training" }

    // The first open hero that hasn't won a run yet, or null when every one has.
    static untriedHero {
        for (h in __heroes) {
            if (h.unlocked && !heroWon(h)) return h
        }
        return null
    }

    // The demigod's arena (a Level), and whether it is the loaded scene.
    static aerie { __aerie }
    static onAerie { Scene.path.replace("\\", "/").endsWith(__aerie.file) }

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

    static campaigns { __campaigns }

    // A campaign by id ("main", "vaults"), or null.
    static campaignById(id) {
        for (c in __campaigns) {
            if (c.id == id) return c
        }
        return null
    }

    // The campaign the loaded scene belongs to: the main one for any scene in none.
    static campaign {
        var path = Scene.path.replace("\\", "/")
        for (c in __campaigns) {
            for (l in c.levels) {
                if (path.endsWith(l.file)) return c
            }
        }
        return __campaigns[0]
    }

    // The levels of the campaign being played.
    static levels { campaign.levels }

    // Cheats (see cheats.wren): the hero takes no damage while god is on, and ignores
    // the keyboard while the console is open.
    static god { __god }
    static god=(v) { __god = v }
    static consoleOpen { __consoleOpen }
    static consoleOpen=(v) { __consoleOpen = v }

    static levelIndex {
        var path = Scene.path.replace("\\", "/")
        var list = levels
        for (i in 0...list.count) {
            if (path.endsWith(list[i].file)) return i
        }
        return 0
    }

    static level { onAerie ? __aerie : levels[levelIndex] }
    static isLastLevel { !onAerie && levelIndex == levels.count - 1 }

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

    // Barrels and other things the hero's attacks smash (Barrel in interactables.wren).
    static breakables { __breakables }
    static addBreakable(o) { __breakables.add(o) }
    static removeBreakable(o) {
        var i = __breakables.indexOf(o)
        if (i >= 0) __breakables.removeAt(i)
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
    // Every registered name in this scene.
    static names { __named.keys }

    // "Lever:GateA" -> "GateA"
    static targetOf(name) {
        var i = name.indexOf(":")
        return i >= 0 ? name[(i + 1)..-1] : ""
    }
}
