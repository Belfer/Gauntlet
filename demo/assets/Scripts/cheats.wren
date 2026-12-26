import "core" for Time
import "device" for Input, Key
import "math" for Math, Vec3, Vec4
import "graphics" for UI
import "gamestate" for GameState
import "fx" for Fx, Sfx
import "director" for Director
import "bounty" for Bounty
import "waves" for Waves
import "online" for Online
import "network" for Network

// Cheats, two ways in:
// - Codes typed during play (no box, just type the word): see codes below.
//   VAULTS opens the hidden campaign, the Forgotten Vaults.
// - A console on the ` key (Escape or ` closes it): type "help" for its commands.
//   The game pauses while it is open (not online: the others play on).
// Online only the host cheats: it runs the game, and what it changes reaches everyone. A
// client's console only shows help.
class Cheats {
    static init() {
        __buffer = ""
        __line = ""
        __history = []
        __recall = -1
        __log = []
        __caret = 0
        __repeat = 0
        __open = 0         // slide-in amount, 0..1
        __letters = [
            ["a", Key.a], ["b", Key.b], ["c", Key.c], ["d", Key.d], ["e", Key.e], ["f", Key.f], ["g", Key.g],
            ["h", Key.h], ["i", Key.i], ["j", Key.j], ["k", Key.k], ["l", Key.l], ["m", Key.m], ["n", Key.n],
            ["o", Key.o], ["p", Key.p], ["q", Key.q], ["r", Key.r], ["s", Key.s], ["t", Key.t], ["u", Key.u],
            ["v", Key.v], ["w", Key.w], ["x", Key.x], ["y", Key.y], ["z", Key.z]
        ]
        __digits = [
            ["0", Key.digit0], ["1", Key.digit1], ["2", Key.digit2], ["3", Key.digit3], ["4", Key.digit4],
            ["5", Key.digit5], ["6", Key.digit6], ["7", Key.digit7], ["8", Key.digit8], ["9", Key.digit9]
        ]
        say("Gauntlet console. Type help for commands.", dim)
    }

    // Typed during play, as words: each is checked against the last letters pressed.
    static codes {
        return {
            "vaults":    Fn.new { enterVaults() },
            "homeward":  Fn.new { warp("main", 1) },
            "deathless": Fn.new { toggleGod() },
            "midas":     Fn.new { addGold(500) },
            "elixir":    Fn.new {
                addPotions(3)
                heal()
            }
        }
    }

    static update(dt) {
        if (Input.getKeyOnce(Key.backquote)) {
            setOpen(!GameState.consoleOpen)
        } else if (GameState.consoleOpen && Input.getKeyOnce(Key.escape)) {
            setOpen(false)
        } else if (GameState.consoleOpen) {
            typeConsole(dt)
        } else {
            watchCodes()
        }

        __open = Math.damp(__open, GameState.consoleOpen ? 1 : 0, 16, dt)
        __caret = __caret + dt
        if (__open > 0.01) drawConsole()
    }

    // --- Codes ---

    static watchCodes() {
        if (Online.puppet) return
        for (l in __letters) {
            if (Input.getKeyOnce(l[1])) {
                __buffer = __buffer + l[0]
                if (__buffer.count > 16) __buffer = __buffer[-16..-1]
                for (entry in codes) {
                    if (__buffer.endsWith(entry.key)) {
                        __buffer = ""
                        Sfx.play("confirm")
                        entry.value.call()
                        return
                    }
                }
            }
        }
    }

    // --- Console ---

    static setOpen(v) {
        if (v == GameState.consoleOpen) return
        GameState.consoleOpen = v
        __buffer = ""
        __recall = -1
        var s = Director.state
        if ((s == "play" || s == "fadeIn") && !Online.active) Time.scale = v ? 0 : 1
        Sfx.play("swing", 0.3)
    }

    static typeConsole(dt) {
        for (l in __letters) {
            if (Input.getKeyOnce(l[1])) __line = __line + l[0]
        }
        for (d in __digits) {
            if (Input.getKeyOnce(d[1])) __line = __line + d[0]
        }
        if (Input.getKeyOnce(Key.space)) __line = __line + " "

        // Backspace repeats while held.
        if (Input.getKeyOnce(Key.backspace)) {
            erase()
            __repeat = 0.4
        } else if (Input.getKey(Key.backspace)) {
            __repeat = __repeat - dt
            if (__repeat <= 0) {
                erase()
                __repeat = 0.04
            }
        }

        // Up and down walk back through earlier commands.
        if (Input.getKeyOnce(Key.up) && __history.count > 0) {
            __recall = __recall < 0 ? __history.count - 1 : Math.max(0, __recall - 1)
            __line = __history[__recall]
        }
        if (Input.getKeyOnce(Key.down) && __recall >= 0) {
            __recall = __recall + 1
            if (__recall >= __history.count) {
                __recall = -1
                __line = ""
            } else {
                __line = __history[__recall]
            }
        }

        if (Input.getKeyOnce(Key.tab)) complete()

        if (Input.getKeyOnce(Key.enter)) {
            var line = __line.trim()
            __line = ""
            __recall = -1
            if (line != "") {
                if (__history.count == 0 || __history[-1] != line) __history.add(line)
                say("> " + line, bright)
                run(line)
            }
        }
        if (__line.count > 60) __line = __line[0...60]
    }

    static erase() {
        if (__line.count > 0) __line = __line[0...(__line.count - 1)]
    }

    // Tab finishes a command name, or a campaign name after warp.
    static complete() {
        var words = __line.split(" ")
        var options = words.count <= 1 ? commands.map { |c| c[0] }.toList : (words[0] == "warp" && words.count == 2 ? GameState.campaigns.map { |c| c.id }.toList : [])
        var last = words[-1]
        var hits = options.where { |o| o.startsWith(last) }.toList
        if (hits.count == 1) {
            words[-1] = hits[0]
            __line = words.join(" ") + " "
        } else if (hits.count > 1) {
            say(hits.join("  "), dim)
        }
    }

    // name, arguments, what it does
    static commands {
        return [
            ["help", "", "list the commands"],
            ["campaigns", "", "list the campaigns and their levels"],
            ["warp", "<campaign> [level]", "go to a level: warp vaults 2, or just vaults 2, or 2"],
            ["next", "", "skip to the next level"],
            ["restart", "", "start this level again"],
            ["win", "", "finish this level as if the exit was reached"],
            ["god", "", "take no damage (again to turn off)"],
            ["hero", "[name]", "list the heroes, or swap to one where you stand: hero highlander"],
            ["goto", "<name> [player]", "move next to a named object: goto SecretWall, goto Exit, goto Merchant 2"],
            ["heal", "", "restore full health"],
            ["gold", "[amount] [player]", "add gold (100), to the first player or another: gold 50 2"],
            ["potions", "[amount]", "add potions (3)"],
            ["flasks", "[amount]", "add Thunder Flasks (3)"],
            ["moon", "", "raise a blood moon over this level"],
            ["killall", "", "destroy every skeleton in the level"],
            ["plunge", "[skeleton]", "drop the hero, or the nearest skeleton, below the world (the death plane)"],
            ["aerie", "", "go to the demigod's arena, the true final fight"],
            ["elite", "[trait]", "make a skeleton an elite: hasted, vampiric, splitting or warded"],
            ["variants", "[count]", "swap skeletons for variants: shieldbearer, necromancer, archer, bomber (1)"],
            ["bounty", "[kind | bump]", "show Vesper's bounty, post one (bounty chest) or count one towards it"],
            ["runs", "[count]", "show or set the story runs won (3rd run: the captive rises; 0 resets the save)"],
            ["greed", "[amount]", "show or set the greed on Vesper's ledger (Vesper's Hoard)"],
            ["openhoard", "[0 | 1]", "open Vesper's Hoard on the title and hero picker (0 closes it again)"],
            ["unlockall", "[0 | 1]", "unlock every hero and Vesper's Hoard, online for everyone in the game (0 locks them again)"],
            ["clear", "", "clear the console"],
            ["close", "", "close the console (or press ` / Escape)"]
        ]
    }

    static run(line) {
        var args = line.split(" ").where { |w| w != "" }.toList
        var cmd = args.removeAt(0)
        if (Online.puppet && cmd != "help") return say("online, only the host can use commands", bad)
        // Shortcuts: "vaults 2" is "warp vaults 2"; a bare "2" warps within this campaign.
        if (GameState.campaignById(cmd) != null) {
            args.insert(0, cmd)
            cmd = "warp"
        } else if (Num.fromString(cmd) != null) {
            args = [GameState.campaign.id, cmd]
            cmd = "warp"
        }
        if (cmd == "help") {
            for (c in commands) say("%(c[0]) %(c[1])".trim() + "  -  " + c[2], normal)
        } else if (cmd == "campaigns" || cmd == "levels") {
            for (c in GameState.campaigns) {
                say("%(c.id)  -  %(c.name)", bright)
                for (i in 0...c.levels.count) say("    %(i + 1)  %(c.levels[i].title)", normal)
            }
        } else if (cmd == "warp") {
            if (args.count == 0) return say("usage: warp <campaign> [level]   (see campaigns)", bad)
            var n = args.count > 1 ? Num.fromString(args[1]) : 1
            if (n == null) return say("level must be a number", bad)
            warp(args[0], n)
        } else if (cmd == "next") {
            var i = GameState.levelIndex + 1
            if (i >= GameState.levels.count) return say("this is the last level of %(GameState.campaign.name)", bad)
            say("skipping to " + GameState.levels[i].title, good)
            close()
            Director.warpTo(GameState.levels[i])
        } else if (cmd == "win") {
            close()
            Director.completeLevel()
        } else if (cmd == "restart") {
            close()
            Director.warpTo(GameState.level)
        } else if (cmd == "god") {
            toggleGod()
        } else if (cmd == "hero") {
            swapHero(args.count > 0 ? args[0] : null)
        } else if (cmd == "goto") {
            if (args.count == 0) return say("goto <name>: SecretWall, Exit, Lever:GateA...", bad)
            if (args.count < 2) return gotoObject(args[0])
            // Another player of the party: goto Merchant 2.
            var n = Num.fromString(args[1])
            var party = GameState.party
            if (n == null || !n.isInteger || n < 1 || n > party.count) return say("player must be 1 to %(party.count)", bad)
            GameState.acting = party[n - 1]
            gotoObject(args[0])
            GameState.acting = null
        } else if (cmd == "heal") {
            heal()
        } else if (cmd == "gold") {
            var n = args.count > 0 ? Num.fromString(args[0]) : 100
            if (n == null) return say("amount must be a number", bad)
            if (args.count < 2) return addGold(n)
            var who = Num.fromString(args[1])
            var party = GameState.party
            if (who == null || !who.isInteger || who < 1 || who > party.count) return say("player must be 1 to %(party.count)", bad)
            GameState.acting = party[who - 1]
            addGold(n)
            GameState.acting = null
        } else if (cmd == "flasks") {
            var n = args.count > 0 ? Num.fromString(args[0]) : 3
            if (n == null) return say("amount must be a number", bad)
            GameState.flask = Math.max(0, GameState.flask + n)
            say("flasks: %(GameState.flask)", good)
        } else if (cmd == "moon") {
            if (GameState.bloodMoon) return say("the moon is already up", bad)
            Director.toast(Waves.raiseBloodMoon())
            say("a blood moon rises", good)
        } else if (cmd == "potions") {
            var n = args.count > 0 ? Num.fromString(args[0]) : 3
            if (n == null) return say("amount must be a number", bad)
            addPotions(n)
        } else if (cmd == "plunge") {
            var p = GameState.player
            if (p == null) return say("no hero in this level", bad)
            var who = p
            if (args.count > 0) {
                who = null
                var best = 1e9
                for (e in GameState.enemies) {
                    var m = (e.transform.position - p.transform.position).magnitude
                    if (e.health > 0 && m < best) {
                        best = m
                        who = e
                    }
                }
                if (who == null) return say("no skeleton standing", bad)
            }
            var at = who.transform.position
            who.transform.position = Vec3.new(at.x, -20, at.z)
            say("dropped below the world", good)
        } else if (cmd == "killall") {
            var n = 0
            for (e in GameState.enemies.toList) {
                if (e.health > 0 && e.isValid) {
                    e.getHit(Vec3.new(0, 0, 1), 100000)
                    n = n + 1
                }
            }
            say("destroyed %(n) skeleton" + (n == 1 ? "" : "s"), good)
        } else if (cmd == "aerie") {
            say("warping to " + GameState.aerie.title, good)
            close()
            Director.warpTo(GameState.aerie)
        } else if (cmd == "elite") {
            var trait = args.count > 0 ? args[0] : null
            if (trait != null && !["hasted", "vampiric", "splitting", "warded"].contains(trait)) return say("traits: hasted, vampiric, splitting, warded", bad)
            var line = Waves.raiseElite(trait)
            say(line != null ? line : "no skeleton to make an elite", line != null ? good : bad)
        } else if (cmd == "variants") {
            var n = args.count > 0 ? Num.fromString(args[0]) : 1
            if (n == null || n < 1) return say("count must be 1 or more", bad)
            say("swapped %(Waves.swapVariants(n))", good)
        } else if (cmd == "bounty") {
            if (args.count > 0 && args[0] == "bump") {
                Bounty.bump(Bounty.id)
            } else if (args.count > 0) {
                if (!Bounty.kinds.any {|k| k[0] == args[0] }) return say("kinds: " + Bounty.kinds.map {|k| k[0] }.join(", "), bad)
                Bounty.post(args[0])
            }
            say(Bounty.spec == null ? "no bounty" : "%(Bounty.text)  %(Bounty.count)/%(Bounty.goal)" + (Bounty.done ? "  (paid)" : ""), good)
        } else if (cmd == "runs") {
            if (args.count > 0) {
                var n = Num.fromString(args[0])
                if (n == null || n < 0 || !n.isInteger) return say("count must be a whole number", bad)
                GameState.runsFinished = n
                if (n == 0) {
                    // A fresh save.
                    GameState.demigodSlain = false
                    GameState.hoardOpen = false
                    GameState.vesperSlain = false
                }
            }
            var runs = GameState.runsFinished
            say("story runs won: %(runs)" + (GameState.ascends ? "  (the captive rises this run)" : ""), good)
        } else if (cmd == "greed") {
            if (args.count > 0) {
                var n = Num.fromString(args[0])
                if (n == null || n < 0 || !n.isInteger) return say("greed must be a whole number", bad)
                GameState.greed = n
            }
            say("greed on the ledger: %(GameState.greed)" + (GameState.greedFrozen ? "  (closed)" : ""), good)
        } else if (cmd == "openhoard") {
            GameState.hoardOpen = !(args.count > 0 && args[0] == "0")
            say(GameState.hoardOpen ? "Vesper's Hoard is open" : "Vesper's Hoard is closed", good)
        } else if (cmd == "unlockall") {
            var v = !(args.count > 0 && args[0] == "0")
            unlockAll_(v)
            // Each player's unlocks live in their own save: the host sends them to every client.
            if (Online.isHost) Network.rpc(Cheats, "unlockAll_", [v])
            say(v ? "every hero and Vesper's Hoard unlocked" + (Online.isHost ? ", for everyone in the game" : "") : "back to a fresh save's locks", good)
        } else if (cmd == "clear") {
            __log.clear()
        } else if (cmd == "close" || cmd == "exit" || cmd == "quit") {
            close()
        } else {
            say("unknown command: %(cmd)  (try help)", bad)
            Sfx.play("denied")
        }
    }

    static close() { setOpen(false) }

    // The unlocks a finished game earns: the Highlander (the Unchained slain), the Necromancer
    // (Vesper slain) and Vesper's Hoard. Run here and, online, on each client from the host.
    static unlockAll_(v) {
        GameState.demigodSlain = v
        GameState.vesperSlain = v
        GameState.hoardOpen = v
        if (Online.puppet) Director.toast(v ? "Every hero answers the call" : "The heroes are locked again")
    }

    // --- Actions (shared by codes and commands) ---

    static warp(id, n) {
        var c = GameState.campaignById(id)
        if (c == null) {
            say("no campaign called %(id)  (try campaigns)", bad)
            Director.toast("Nothing answers")
            return
        }
        if (n < 1 || n > c.levels.count || !n.isInteger) {
            say("%(c.name) has levels 1 to %(c.levels.count)", bad)
            return
        }
        var level = c.levels[n - 1]
        say("warping to %(c.name): %(level.title)", good)
        close()
        Director.warpTo(level)
    }

    static enterVaults() {
        if (GameState.campaign.id == "vaults") {
            Director.toast("The vaults already hold you")
            return
        }
        Director.toast("The floor gives way...")
        Fx.shake(0.4)
        warp("vaults", 1)
    }

    static toggleGod() {
        GameState.god = !GameState.god
        var text = GameState.god ? "Deathless: nothing can touch you" : "Deathless: off"
        Director.toast(text)
        say(GameState.god ? "god mode on" : "god mode off", good)
    }

    static heal() {
        var p = GameState.player
        if (p != null && p.health > 0) p.health = p.maxHealth
        GameState.health = 100
        Director.toast("Wounds close")
        say("healed", good)
    }

    static addGold(n) {
        GameState.gold = Math.max(0, GameState.gold + n)
        Director.toast("+%(n) gold")
        say("gold is now %(GameState.gold)", good)
    }

    static addPotions(n) {
        GameState.potions = Math.max(0, GameState.potions + n)
        Director.toast("+%(n) potions")
        say("potions: %(GameState.potions)", good)
    }

    // --- Drawing ---

    static normal { Vec4.new(0.85, 0.82, 0.78, 1) }
    static bright { Vec4.new(1, 0.88, 0.6, 1) }
    static dim { Vec4.new(0.6, 0.56, 0.52, 1) }
    static good { Vec4.new(0.6, 1, 0.65, 1) }
    static bad { Vec4.new(1, 0.45, 0.4, 1) }

    // Lists the heroes, or swaps the one in play for another (by id or name prefix) where they
    // stand, keeping health and everything carried; locked heroes are allowed.
    static swapHero(name) {
        var heroes = GameState.heroes
        if (name == null) {
            for (h in heroes) {
                var tags = (h == GameState.hero ? "  (playing)" : "") + (h.unlocked ? "" : "  (locked)")
                say("%(h.id)  -  %(h.name), %(h.title)" + tags, h == GameState.hero ? bright : normal)
            }
            return
        }
        var pick = null
        for (h in heroes) {
            if (pick == null && (h.id.startsWith(name) || h.name.startsWith(name))) pick = h
        }
        if (pick == null) return say("no hero called %(name)   (hero lists them)", bad)
        var old = GameState.player
        if (old == null || GameState.hero == null) return say("pick a hero on the start screen first", bad)
        if (pick == GameState.hero) return say("already the %(pick.name)", normal)
        var pos = old.transform.position.copy
        var rot = old.transform.rotation
        GameState.health = Math.min(old.health, GameState.maxHealth)
        GameState.hero = pick
        var obj = GameState.spawnHero(pick)
        obj.transform.position = pos
        obj.transform.rotation = rot
        Fx.bigDust(pos, 16)
        Sfx.play("confirm")
        say("now playing the %(pick.name)", good)
    }

    // Respawns the hero a couple of metres from the first registered object of that name
    // (interactables and gates register themselves), on the side toward the hero.
    static gotoObject(name) {
        // Any case, and part of the name is enough: goto secret, goto vaults.
        var hits = GameState.find(name)
        if (hits.count == 0) {
            var want = lower(name)
            var best = null
            for (n in GameState.names) {
                var l = lower(n)
                if (GameState.find(n).count > 0) {
                    if (l == want) {
                        best = n          // an exact match wins
                    } else if (best == null && l.contains(want)) {
                        best = n
                    }
                }
            }
            if (best != null) {
                name = best
                hits = GameState.find(best)
            }
        }
        if (hits.count == 0) return say("nothing called %(name) here", bad)
        var old = GameState.player
        var hero = GameState.acting.hero
        if (old == null || hero == null) return say("pick a hero on the start screen first", bad)
        var at = hits[0].transform.position
        var to = old.transform.position - at
        to = Vec3.new(to.x, 0, to.z)
        to = to.magnitude > 0.01 ? to * (2.2 / to.magnitude) : Vec3.new(0, 0, 2.2)
        var pos = Vec3.new(at.x + to.x, old.transform.position.y, at.z + to.z)
        var rot = old.transform.rotation
        GameState.health = Math.min(old.health, GameState.maxHealth)
        var obj = GameState.spawnHero(hero)
        obj.transform.position = pos
        obj.transform.rotation = rot
        Fx.bigDust(pos, 12)
        say("moved to %(name)", good)
    }

    static lower(s) {
        var out = ""
        for (c in s.codePoints) out = out + String.fromCodePoint(c >= 65 && c <= 90 ? c + 32 : c)
        return out
    }

    static say(text, color) {
        __log.add([text, color])
        if (__log.count > 200) __log.removeAt(0)
    }

    static drawConsole() {
        var w = UI.width
        var h = (UI.height * 0.42).floor
        var y0 = -h * (1 - __open)
        var a = __open
        UI.rect(0, y0, w, h, Vec4.new(0.02, 0.015, 0.03, 0.9 * a))
        UI.rect(0, y0 + h, w, 2, Vec4.new(0.85, 0.65, 0.35, 0.6 * a))

        var size = 18
        var lh = 22
        var inputY = y0 + h - 34
        UI.rect(12, inputY - 6, w - 24, 30, Vec4.new(1, 1, 1, 0.05 * a))
        var caret = (__caret * 2).floor % 2 == 0 ? "_" : " "
        UI.text("> " + __line + caret, 22, inputY, size, Vec4.new(1, 0.95, 0.85, a), 0)

        // Newest line at the bottom, as many as fit.
        var y = inputY - 14 - lh
        var i = __log.count - 1
        while (i >= 0 && y > y0 + 8) {
            var c = __log[i][1]
            UI.text(__log[i][0], 22, y, size, Vec4.new(c.x, c.y, c.z, c.w * a), 0)
            y = y - lh
            i = i - 1
        }
        UI.text("` or Esc to close   Tab completes   Up for history", w - 22, y0 + 10, 16, Vec4.new(0.6, 0.56, 0.52, 0.8 * a), 2)
    }
}
