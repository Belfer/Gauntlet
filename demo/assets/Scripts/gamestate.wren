import "core" for Data, DataTarget
import "device" for Input, Players
import "math" for Math, Vec3, Vec4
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
    unlockHint { _unlockHint != null ? _unlockHint : "Defeat the Unchained to unlock" }
    unlockHint=(v) { _unlockHint = v }

    // The hero's training room (a Level of the "training" campaign).
    training { _training }
    training=(v) { _training = v }

    file { "[assets]/GameObjects/Characters/%(_name).gameobject" }
}

// One local player in the party: the device they play with, the hero they picked, and what
// they carry through the run (health, potions, gold and the merchant's upgrades are each
// player's own). The party survives scene loads, like the rest of GameState.
class PartyMember {
    construct new(slot, pad) {
        _slot = slot
        _pad = pad
        _hero = null
        _obj = null
        resetRun()
    }

    // 0 for the first player, and so on.
    slot { _slot }
    name { "P%(_slot + 1)" }
    // Each player's own colour, for their reticle, panel and pad light.
    color { PartyMember.colors[_slot % 4] }
    static colors { [Vec4.new(1, 0.78, 0.35, 1), Vec4.new(0.4, 0.72, 1, 1), Vec4.new(0.45, 0.95, 0.5, 1), Vec4.new(1, 0.45, 0.75, 1)] }

    // Their device's player (Players, in "device"), or null for the one player before anyone
    // joined, who plays with whatever device they pick up.
    pad { _pad }
    pad=(v) { _pad = v }

    // The device their actions are read from: every device while they play alone.
    device {
        if (_pad == null || GameState.party.count <= 1) return Input.anyDevice
        var d = _pad.device
        return d == Input.noDevice ? Input.noDevice : d
    }
    // Whether they aim with the mouse (a pad player aims with the right stick).
    hasMouse { device == Input.anyDevice || device == Input.keyboardMouse }
    // Whether their pad was unplugged and nobody has taken their place yet.
    isDeviceLost { _pad != null && GameState.party.count > 1 && _pad.isDeviceLost }

    pressed(action) { Input.isActionPressed(action, device) }
    justPressed(action) { Input.isActionJustPressed(action, device) }
    vector(left, right, down, up) { Input.getVector(left, right, down, up, device) }

    // Shakes their pad (every pad while they play alone).
    rumble(low, high, seconds) {
        var d = device
        if (d >= 0) {
            Input.rumble(d, low, high, seconds)
        } else if (d == Input.anyDevice) {
            for (i in 0...Input.maxGamepads) {
                if (Input.isGamepadConnected(i)) Input.rumble(i, low, high, seconds)
            }
        }
    }

    // The hero they picked (a GameState.heroes entry), and the one standing in the level.
    hero { _hero }
    hero=(v) { _hero = v }
    obj { _obj != null && _obj.isValid ? _obj : null }
    obj=(v) { _obj = v }

    // Whether their hero is in the level and on their feet.
    standing { obj != null && obj.health > 0 && !obj.isDown }

    resetRun() {
        _gold = 0
        _potions = 1
        _health = 100
        _maxHealth = 100
        _vigor = 0
        _whetstone = 0
        _secondWinds = 0
        _ironRind = 0
        _boneCharm = false
        _fury = 0
        _flask = 0
        _furyTime = 0
        markLevelStart()
    }

    markLevelStart() { _levelStart = [_gold, _potions, _health, _maxHealth, _vigor, _whetstone, _secondWinds, _ironRind, _boneCharm, _fury, _flask] }
    restoreLevelStart() {
        var s = _levelStart
        _gold = s[0]
        _potions = s[1]
        _health = s[2]
        _maxHealth = s[3]
        _vigor = s[4]
        _whetstone = s[5]
        _secondWinds = s[6]
        _ironRind = s[7]
        _boneCharm = s[8]
        _fury = s[9]
        _flask = s[10]
        _furyTime = 0
    }

    gold { _gold }
    gold=(v) { _gold = v }
    potions { _potions }
    potions=(v) { _potions = v }
    health { _health }
    health=(v) { _health = v }
    maxHealth { _maxHealth }
    maxHealth=(v) { _maxHealth = v }
    vigor { _vigor }
    vigor=(v) { _vigor = v }
    whetstone { _whetstone }
    whetstone=(v) { _whetstone = v }
    secondWinds { _secondWinds }
    secondWinds=(v) { _secondWinds = v }
    // Whetstones, and a Fury Draught while it burns.
    might { 1 + _whetstone * 0.15 + (_furyTime > 0 ? 0.5 : 0) }
    // Iron Rind plates bought (each: hits taken land 10% softer), and what hits are multiplied by.
    ironRind { _ironRind }
    ironRind=(v) { _ironRind = v }
    toughness { [1, 0.9, 0.81][_ironRind] }
    // Bone Charm: every skeleton they fell drops one more coin.
    boneCharm { _boneCharm }
    boneCharm=(v) { _boneCharm = v }
    // Consumables on the belt besides potions: Fury Draughts and Thunder Flasks.
    fury { _fury }
    fury=(v) { _fury = v }
    flask { _flask }
    flask=(v) { _flask = v }
    // Seconds of fury left: more might, quicker feet.
    furyTime { _furyTime }
    furyTime=(v) { _furyTime = v }
    furious { _furyTime > 0 }

    toString { name }
}

// State that lives across scene loads (Wren statics survive Scene.load), plus
// per-scene registries that gameplay objects add themselves to in start().
class GameState {
    static init() {
        var story = [
            Level.new("main.scene", "The Great Hall", "LEVEL 1",
                "Find the lever and reach the crypt stairs",
                "Left mouse or RT attacks, right mouse or LT blocks or dodges. Aim with the cursor or the right stick."),
            Level.new("Scenes/crypt.scene", "The Crypt", "LEVEL 2",
                "Step on every seal to open the gate",
                "Chests hold gold and potions. Q (X on a pad) drinks a potion."),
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
            Level.new("Scenes/Vaults/pit.scene", "The Bone Pit", "VAULT III  -  CHALLENGE",
                "Survive five waves of the horde",
                "They come from every side. Keep moving, and save your potions for the last waves.")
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
        // Vesper's Hoard: the last campaign, opened by the true ending (Hoard Open). The trader
        // was the Gilded Sin all along; her hoard is where the gold the heroes spent went.
        var hoard = [
            Level.new("Scenes/Hoard/counting.scene", "The Counting House", "HOARD I",
                "Find the keys to Vesper's strongboxes",
                "Every coin you pick up, Vesper counts. You will face them all again at the end."),
            Level.new("Scenes/Hoard/mint.scene", "The Mint", "HOARD II",
                "Pull the levers to reach the stair",
                "Molten gold spits up through the grates. Watch the smoke, then step aside."),
            Level.new("Scenes/Hoard/tithe.scene", "The Tithe Halls", "HOARD III",
                "Pay or fight your way through",
                "Every door has a price. Pay it in gold, or sound the horn and fight for it."),
            Level.new("Scenes/Hoard/mirror.scene", "The Mirror Vault", "HOARD IV",
                "Break your reflection",
                "It knows every move you do. So do you: you learned them in training."),
            Level.new("Scenes/Hoard/throne.scene", "The Gilded Throne", "FINAL",
                "Close Vesper's ledger",
                "Block her coins back at her. In the dark, light the braziers. Leave her nothing to spend.")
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
                "Learn the claymore", "Swings are slow to chain but cut wide. Every hit that lands turns the next blow aside."),
            Level.new("Scenes/Training/necromancer.scene", "The Barrow", "TRAINING",
                "Learn the grave staff", "What you kill yourself rises strongest. What the others kill rises weak.")
        ]
        __campaigns = [
            Campaign.new("main", "The Bone Sanctum", story,
                "THE BONE SANCTUM IS CLEANSED", "Claim the sanctum"),
            Campaign.new("deep", "The Deep", deep,
                "THE DEEP FALLS SILENT", "Climb back to the light"),
            Campaign.new("training", "Training", training,
                "TRAINING COMPLETE", "Descend to the Great Hall"),
            Campaign.new("vaults", "The Forgotten Vaults", vaults,
                "THE FORGOTTEN VAULTS ARE SEALED", "Climb out of the vaults"),
            Campaign.new("hoard", "Vesper's Hoard", hoard,
                "VESPER'S LEDGER IS CLOSED", "Claim the hoard")
        ]
        __heroes = [
            Hero.new("barbarian", "Barbarian", "AXE AND SHIELD",
                "Chains a four-hit combo and swings spells back at their casters.",
                "Right mouse / LT: block", Vec4.new(0.95, 0.45, 0.25, 1)),
            Hero.new("archer", "Archer", "CROSSBOW",
                "Fires heavy bolts from afar; the last of each five fans out in a spread.",
                "Right mouse / LT: dodge roll", Vec4.new(0.45, 0.85, 0.45, 1)),
            Hero.new("wizard", "Wizard", "STAFF",
                "Casts fast arcane bolts; every fourth one bursts.",
                "Right mouse / LT: force field", Vec4.new(0.45, 0.65, 1, 1)),
            Hero.new("highlander", "Highlander", "CLAYMORE",
                "Slow, wide, two-handed swings that cut through crowds; the third spins all the way round.",
                "Right mouse / LT: whirlwind", Vec4.new(0.35, 0.75, 0.6, 1)),
            Hero.new("necromancer", "Necromancer", "GRAVE STAFF",
                "Quick staff combos up close. Turns the dead against each other.",
                "Right: tap to turn, hold to mark", Vec4.new(0.7, 1, 0.35, 1))
        ]
        // Their training rooms, in the same order.
        for (i in 0...__heroes.count) __heroes[i].training = training[i]
        // The highlander joins after the Unchained falls.
        __heroes[3].lock = Fn.new { GameState.demigodSlain }
        // The necromancer joins once the whole game is won: Vesper's ledger closed.
        __heroes[4].lock = Fn.new { GameState.vesperSlain }
        __heroes[4].unlockHint = "Defeat Vesper to unlock"
        // Where the sanctum warps to when the captive falls on the third run: the demigod's
        // arena. It belongs to no campaign; beating the demigod is the true end of the story.
        __aerie = Level.new("Scenes/aerie.scene", "The Bone Aerie", "TRUE FINAL",
            "Bring down the Unchained",
            "It feeds on fury. Hit it too hard, too fast, and the dead rise to answer.")
        __party = [PartyMember.new(0, null)]
        __acting = null
        __spawning = null
        __vaultReturn = null
        __god = false
        __consoleOpen = false
        resetRun()
        clearScene()
    }

    static heroes { __heroes }

    // --- The party (local co-op) ---

    // The players in this run, first player first. One member until others join on the hero
    // picker; each has their own hero, health, potions, gold and upgrades.
    static party { __party }
    static lead { __party[0] }
    static coop { __party.count > 1 }

    // The member whose turn it is: set while a hero updates, a pickup is collected or the shop
    // serves someone, so GameState.gold, potions, might... read theirs. The first player otherwise.
    static acting { __acting != null ? __acting : __party[0] }
    static acting=(v) { __acting = v }

    // The member a hero being loaded belongs to (read by Player's constructor).
    static spawning { __spawning }

    // Makes the party one member per device player (a list of Players' Player objects, first
    // player first); members already on a device keep their hero and what they carry.
    static setParty(pads) {
        var old = __party
        __party = []
        for (i in 0...pads.count) {
            var m = null
            for (o in old) {
                if (o.pad != null && o.pad == pads[i]) m = o
            }
            if (m == null && i == 0) m = old[0]
            if (m == null || __party.contains(m)) m = PartyMember.new(i, pads[i])
            m.pad = pads[i]
            __party.add(m)
        }
        if (__party.count == 0) __party.add(PartyMember.new(0, null))
        for (o in old) {
            if (!__party.contains(o) && o.obj != null) o.obj.despawn()
        }
    }

    // Back to one player, keeping the first member.
    static soloParty() {
        var first = __party[0]
        for (m in __party) {
            if (m != first && m.obj != null) m.obj.despawn()
        }
        first.pad = null
        __party = [first]
    }

    // The member a hero belongs to, or null.
    static memberOf(obj) {
        for (m in __party) {
            if (m.obj != null && m.obj == obj) return m
        }
        return null
    }

    // The heroes in the level, standing or down.
    static heroObjects {
        var out = []
        for (m in __party) {
            if (m.obj != null) out.add(m.obj)
        }
        return out
    }

    static anyStanding {
        for (m in __party) {
            if (m.standing) return true
        }
        return false
    }

    // The standing hero nearest a point, or null when everyone is down.
    static nearestHero(pos) {
        var best = null
        var bestD = 0
        for (m in __party) {
            if (m.standing) {
                var d = (m.obj.transform.position - pos).magnitude
                if (best == null || d < bestD) {
                    best = m.obj
                    bestD = d
                }
            }
        }
        return best
    }

    // Who a monster at pos goes after: it keeps its current hero while they stand, unless
    // another is a good deal closer; with everyone down it stays on (or picks) a fallen one.
    static pickTarget(current, pos) {
        var near = nearestHero(pos)
        if (near == null) {
            if (current != null && current.isValid) return current
            var all = heroObjects
            return all.count > 0 ? all[0] : null
        }
        if (current != null && current.isValid && current.health > 0 && !current.isDown && current != near) {
            var dc = (current.transform.position - pos).magnitude
            var dn = (near.transform.position - pos).magnitude
            if (dc < dn + 3) return current
        }
        return near
    }

    // How much more the monsters can take with more heroes: bosses get this much more health.
    static bossScale { 1 + (__party.count - 1) * 0.5 }

    // The hero picked by the first player, or null until one is picked.
    static hero { __party[0].hero }
    static hero=(v) { __party[0].hero = v }

    static resetRun() {
        __kills = 0
        __time = 0
        __greed = 0
        for (m in __party) m.resetRun()
        markLevelStart()
    }

    // Called when a level begins: remember the state so a retry restarts from here.
    static markLevelStart() {
        __levelStartKills = __kills
        __levelStartGreed = greed
        for (m in __party) m.markLevelStart()
    }

    static restoreLevelStart() {
        __kills = __levelStartKills
        __greed = __levelStartGreed == null ? 0 : __levelStartGreed
        for (m in __party) m.restoreLevelStart()
    }

    // --- Upgrades for the run (the acting member's) ---

    static maxHealth { acting.maxHealth }
    static maxHealth=(v) { acting.maxHealth = v }
    // Vigor bought (each: more health) and whetstones (each: more damage).
    static vigor { acting.vigor }
    static vigor=(v) { acting.vigor = v }
    static whetstone { acting.whetstone }
    static whetstone=(v) { acting.whetstone = v }
    // What the hero's hits are multiplied by: whetstones, and a Fury Draught while it burns.
    static might { acting.might }
    // Iron Rind plates bought, and what hits taken are multiplied by.
    static ironRind { acting.ironRind }
    static ironRind=(v) { acting.ironRind = v }
    static toughness { acting.toughness }
    // Bone Charm: every skeleton that falls drops one more coin.
    static boneCharm { acting.boneCharm }
    static boneCharm=(v) { acting.boneCharm = v }
    // Consumables on the belt besides potions: Fury Draughts and Thunder Flasks.
    static fury { acting.fury }
    static fury=(v) { acting.fury = v }
    static flask { acting.flask }
    static flask=(v) { acting.flask = v }
    // Seconds of fury left: more might, quicker feet.
    static furyTime { acting.furyTime }
    static furyTime=(v) { acting.furyTime = v }
    static furious { acting.furious }
    // Second winds carried: the next killing blow leaves the hero at half health instead.
    static secondWinds { acting.secondWinds }
    static secondWinds=(v) { acting.secondWinds = v }

    // Gold found by the whole party.
    static partyGold {
        var n = 0
        for (m in __party) n = n + m.gold
        return n
    }

    // How dark it is beyond the hero's light (ForwardPipeline.gloom): the Deep is dark.
    // With more heroes than the one lantern lights, the dark is a little kinder. A level can
    // bring its own dark for a while (gloomOverride: Vesper snuffing her braziers).
    static gloom {
        if (__gloomOverride != null) return __gloomOverride
        return (!onAerie && campaign.id == "deep") ? (coop ? 0.72 : 0.88) : 0
    }
    static gloomOverride { __gloomOverride }
    static gloomOverride=(v) { __gloomOverride = v }

    // --- Vesper's Hoard ---

    // Gold the party has picked up in the hoard this run (5 a coin). It never goes down when
    // gold is spent: Vesper counts what was taken, and spends it against the heroes at the end.
    static greed { __greed == null ? 0 : __greed }
    static greed=(v) { __greed = v }
    // While the last of her hoard is being spent, coins picked up no longer count.
    static greedFrozen { __greedFrozen == true }
    static greedFrozen=(v) { __greedFrozen = v }
    static inHoard { !onAerie && campaign.id == "hoard" }

    // Whether the true ending has opened Vesper's Hoard (the player save).
    static hoardOpen { Data.getBool("Hoard Open", false, DataTarget.player) }
    static hoardOpen=(v) { Data.setBool("Hoard Open", v, DataTarget.player) }
    // Whether Vesper has been beaten.
    static vesperSlain { Data.getBool("Vesper Slain", false, DataTarget.player) }
    static vesperSlain=(v) { Data.setBool("Vesper Slain", v, DataTarget.player) }

    static clearScene() {
        __bloodMoon = false
        __gloomOverride = null
        __greedFrozen = false
        __keys = 0
        __enemies = []
        __allies = []
        __reaper = null
        __projectiles = []
        __interactables = []
        __breakables = []
        __clouds = []
        __named = {}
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

    // Puts the acting member's hero (a heroes entry) at the start point, replacing theirs.
    static spawnHero(hero) { spawnHero(acting, hero) }

    static spawnHero(member, hero) {
        if (member.obj != null) member.obj.despawn()
        if (hero == null || __spawn == null) return null
        __spawning = member
        var obj = GameObject.load(hero.file)
        __spawning = null
        obj.transform.position = __spawn[0] + spawnOffset(member.slot)
        obj.transform.rotation = __spawn[1]
        // Online: the same id on every machine (Online.heroId), moved by the host.
        obj.netId = 536870912 + member.slot
        obj.syncTransform = true
        member.obj = obj
        return obj
    }

    // Every member's hero at the start point, side by side.
    static spawnParty() {
        for (m in __party) {
            if (m.hero != null) spawnHero(m, m.hero)
        }
    }

    // Where the slot-th hero stands, from the start point: the first on it, the others beside
    // and behind it.
    static spawnOffset(slot) {
        if (slot == 0 || __spawn == null) return Vec3.new(0, 0, 0)
        var o = [Vec3.new(1.4, 0, -0.6), Vec3.new(-1.4, 0, -0.6), Vec3.new(0, 0, -1.5)][(slot - 1) % 3]
        return __spawn[1] * o
    }

    // The view camera: kept when the hero is swapped on the start screen.
    static camera { __camera }
    static camera=(v) { __camera = v }

    static campaigns { __campaigns }

    // The vaults are a side quest: entering them remembers the story level that comes after the
    // one the hero left (or that level again when it is the last), and leaving them goes there.
    static leaveForVaults() {
        if (campaign.id == "vaults" && !onAerie) return
        var c = campaign
        if (onAerie || (c.id != "main" && c.id != "deep")) {
            __vaultReturn = __campaigns[0].levels[0]
        } else {
            __vaultReturn = c.levels[Math.min(levelIndex + 1, c.levels.count - 1)]
        }
    }

    // Where the vaults lead back to: the Great Hall when they were entered some other way.
    static vaultReturn { __vaultReturn != null ? __vaultReturn : __campaigns[0].levels[0] }
    static vaultReturn=(v) { __vaultReturn = v }
    static inVaults { !onAerie && campaign.id == "vaults" }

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

    // The acting member's gold, potions and health (the first player's outside a hero's turn).
    static gold { acting.gold }
    static gold=(v) { acting.gold = v }
    static kills { __kills }
    static kills=(v) { __kills = v }
    static potions { acting.potions }
    static potions=(v) { acting.potions = v }
    static health { acting.health }
    static health=(v) { acting.health = v }
    static time { __time }
    static time=(v) { __time = v }

    // The acting member's hero in the level, or null.
    static player { acting.obj }
    static player=(v) { acting.obj = v }

    static enemies { __enemies }
    static interactables { __interactables }

    static projectiles { __projectiles }
    static addProjectile(p) { __projectiles.add(p) }
    static removeProjectile(p) {
        var i = __projectiles.indexOf(p)
        if (i >= 0) __projectiles.removeAt(i)
    }

    // The dead fighting for the heroes (a necromancer's thralls, Skeleton.raise): out of the
    // enemies list, so blades and aim pass them by and they don't hold a level open.
    static allies { __allies }
    static addAlly(e) { __allies.add(e) }
    static removeAlly(e) {
        var i = __allies.indexOf(e)
        if (i >= 0) __allies.removeAt(i)
    }

    // The necromancer whose staff or poison is dealing the blow being struck right now (null:
    // anyone else's). Enemy.getHit remembers it on the killing blow (Enemy.reapedBy).
    static reaper { __reaper }
    static reaper=(v) { __reaper = v }

    static addEnemy(e) { __enemies.add(e) }
    static removeEnemy(e) {
        var i = __enemies.indexOf(e)
        if (i >= 0) __enemies.removeAt(i)
    }

    // Keys picked up in this level (for its LockedChest; shared by the party).
    static keys { __keys == null ? 0 : __keys }
    static keys=(v) { __keys = v }

    // A blood moon over this level (waves.wren): more dead, and each drops twice the coins.
    static bloodMoon { __bloodMoon == true }
    static bloodMoon=(v) { __bloodMoon = v }

    static aliveEnemies {
        var n = 0
        for (e in __enemies) {
            if (e.health > 0 && !e.isTreasure) n = n + 1
        }
        // Bone piles still raising the dead (BonePile in interactables.wren).
        for (b in __breakables) {
            if (b.isValid && b.isPile) n = n + 1
        }
        return n
    }

    // Smoke a bomber rogue threw (SmokeCloud in skeleton.wren): what is inside it is hidden.
    static clouds { __clouds }
    static addCloud(c) { __clouds.add(c) }
    static removeCloud(c) {
        var i = __clouds.indexOf(c)
        if (i >= 0) __clouds.removeAt(i)
    }
    // Whether a point is lost in smoke.
    static hidden(pos) {
        if (__clouds == null) return false
        for (c in __clouds) {
            if (c.isValid && c.covers(pos)) return true
        }
        return false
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
