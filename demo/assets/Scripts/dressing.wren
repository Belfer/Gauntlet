import "random" for Random
import "core" for Benchmark
import "math" for Math, Vec3, Quat
import "framework" for GameObject, Scene, Transform
import "gamestate" for GameState
import "fx" for Fx

// Set dressing: candles, crates, shelves, banners and rubble spawned around the level when it
// loads, so how much of it there is can follow the Detail setting.
//
// - levelgen.py bakes DressSockets into each level: anchors against walls, in corners and on
//   open floor, kept away from the way through, doorways and anything the hero uses. They can
//   be moved, deleted or placed by hand in the editor.
// - The Dresser fills each socket with a small vignette from a kit, picked by the socket's tag
//   and the level's theme, on a random stream seeded from the socket's position: a level looks
//   the same every time.
// - Every piece has a tier: 1 big pieces (with colliders, they block), 2 medium props, 3 fine
//   greeble (no shadows, no collision). Detail Low spawns tier 1, Medium tiers 1-2, High all;
//   changing the setting despawns or respawns pieces in place, no reload.
//
// Pieces are .gameobject assets in GameObjects/Dressing/ (written by levelgen.py). Their sizes
// below were read from the meshes at the levels' scale: the kit is chunky, a candle is 1 m tall,
// so small props standing on tables are scaled down.

// An anchor the Dresser fills. Its forward (+Z) points into the room, away from the wall.
#!components(Transform)
class DressSocket is GameObject {
    construct new(data) {
        super(data)
        _trx = component(Transform)
    }

    transform { _trx }

    #!property(type = "string", default = "wall", tip = "What sort of spot it is: wall, corner or floor")
    tag { property("tag") }
    #!property(type = "string", default = "", tip = "Kit to use (crypt, deep, vault, hall); empty: the level's own")
    kit { property("kit") }
    #!property(type = "bool", default = false, tip = "A narrow passage: only flat or wall-hung pieces, nothing that blocks")
    narrow { property("narrow") }

    start() { Dresser.add(this) }
}

class Dresser {
    // Detail setting (0 Low, 1 Medium, 2 High), set by Settings.apply.
    static detail { __detail == null ? 2 : __detail }
    static detail=(v) { __detail = v }

    // Most pieces each setting spawns in one level: a safety cap on top of the tiers.
    static budget { [40, 100, 180] }

    // Pieces spawned in the loaded level.
    static count { __count == null ? 0 : __count }

    static sync() {
        var path = Scene.path
        if (path != __path) {
            __path = path
            __sockets = []
            __pending = []
            __applied = null
            __count = 0
            __reported = false
        }
    }

    static add(socket) {
        sync()
        __pending.add(socket)
    }

    // Called every frame by the Director: plans new sockets, then follows the Detail setting.
    static update() {
        sync()
        if (__pending.count > 0) {
            for (s in __pending) {
                if (s.isValid) __sockets.add(plan(s))
            }
            __pending.clear()
            __applied = null
        }
        if (__applied != detail && __sockets.count > 0) apply()
    }

    // The level's own kit.
    static theme {
        var file = GameState.level.file
        if (file.contains("Deep/")) return "deep"
        if (file.contains("Vaults/")) return "vault"
        if (file.contains("Hoard/")) return "hoard"
        if (file == "main.scene") return "hall"
        return "crypt"
    }

    // --- Planning: which pieces go in a socket, and where ---

    // [socket, pieces: [asset, position, rotation, scale, tier], spawned: [obj or null]]
    static plan(socket) {
        var pos = socket.transform.position
        var rng = Random.new(((pos.x * 10).round * 92821 + (pos.z * 10).round * 68917 + (pos.y * 10).round * 7).abs + 1)
        var kitName = socket.kit != "" ? socket.kit : theme
        var kit = Kits.get(kitName)
        var options = kit[socket.tag]
        if (options == null) options = Kits.get("crypt")[socket.tag]
        var pieces = []
        if (options != null && options.count > 0) {
            if (socket.narrow) options = options.where {|v| Kits.isFlat(v) }.toList
            if (options.count > 0) {
                var vignette = options[rng.int(0, options.count)]
                var rot = socket.transform.rotation
                for (p in vignette) {
                    // [asset, x, y, z, yaw, tier, scale]
                    // Free-standing pieces turn a little each; wall-hung ones (at the wall, z under 0.25) stay square.
                    var jitter = p[5] >= 2 && p[3] > 0.25 ? rng.float(-14, 14) : 0
                    var local = Vec3.new(p[1] + (p[5] == 3 ? rng.float(-0.08, 0.08) : 0), p[2], p[3])
                    var at = pos + rot * local
                    var q = rot * Quat.euler(0, p[4] + jitter, 0)
                    pieces.add([p[0], at, q, p.count > 6 ? p[6] : 1, p[5]])
                }
            }
        }
        return [socket, pieces, List.filled(pieces.count, null)]
    }

    // --- Spawning to the Detail setting ---

    static apply() {
        __applied = detail
        var maxTier = detail + 1
        var cap = budget[detail]
        // Take away what this setting doesn't show.
        var n = 0
        for (s in __sockets) {
            for (i in 0...s[1].count) {
                var obj = s[2][i]
                if (obj == false) continue
                if (obj != null) {
                    if (!obj.isValid) {
                        // Smashed: it stays gone, whatever the setting.
                        s[2][i] = false
                    } else if (s[1][i][4] > maxTier) {
                        obj.destroy()
                        s[2][i] = null
                    } else {
                        n = n + 1
                    }
                }
            }
        }
        // Then fill in, big pieces first, until the cap.
        for (tier in 1..maxTier) {
            for (s in __sockets) {
                for (i in 0...s[1].count) {
                    var p = s[1][i]
                    if (p[4] == tier && s[2][i] == null && n < cap) {
                        s[2][i] = spawn(p)
                        n = n + 1
                    }
                }
            }
        }
        __count = n
        if (Benchmark.requested && !__reported) {
            __reported = true
            Benchmark.note("Set dressing in %(GameState.level.title): %(n) pieces from %(__sockets.count) sockets (detail %(detail))")
        }
    }

    // A piece was broken (Breakable.smash): it stays gone, and the small things standing on it
    // (candles, bottles on a table) fall with it.
    static knockOff(broken, pos, radius) {
        if (__sockets == null) return
        for (s in __sockets) {
            for (i in 0...s[1].count) {
                var obj = s[2][i]
                if (obj == null || obj == false) continue
                if (obj == broken) {
                    s[2][i] = false
                } else if (obj.isValid) {
                    var d = obj.transform.position - pos
                    if (d.y > 0.35 && d.y < 2 && d.x * d.x + d.z * d.z < radius * radius) {
                        s[2][i] = false
                        if (GameState.breakables.contains(obj)) {
                            obj.smash(Vec3.up)
                        } else {
                            Fx.dust(obj.transform.position)
                            obj.destroy()
                        }
                    }
                }
            }
        }
    }

    static spawn(p) {
        var obj = GameObject.load("[assets]/GameObjects/Dressing/%(p[0]).gameobject")
        obj.transform.position = p[1]
        obj.transform.rotation = p[2]
        if (p[3] != 1) obj.transform.scale = obj.transform.scale * p[3]
        return obj
    }
}

// The vignettes, per kit and socket tag. Each is a list of pieces:
// [asset, x (along the wall), y (up), z (into the room), yaw, tier, scale]
// A wall socket sits on the wall's face. The kit's wall-hung meshes stand out along their own +Z,
// some from a little behind their origin (banners, shelves), hence their small negative z.
class Kits {
    // Vignettes with nothing that blocks: allowed in narrow passages.
    static isFlat(v) {
        for (p in v) {
            if (p[5] == 1) return false
        }
        return true
    }

    static get(name) {
        if (__kits == null) build()
        return __kits.containsKey(name) ? __kits[name] : __kits["crypt"]
    }

    static build() {
        var candles = [
            ["CandleTriple", 0, 0, 0.45, 0, 2, 0.8],
            ["CandleMelted", 0.45, 0, 0.3, 30, 3, 0.6],
            ["CandleThin", -0.4, 0, 0.55, 0, 3, 0.7]
        ]
        var crypt = {
            "wall": [
                // A shelf of candles, wax pooled below.
                [["ShelfCandles", 0, 1.5, 0.02, 0, 2], ["CandleMelted", 0.35, 0, 0.35, 0, 3, 0.5]],
                // Supplies left by the last expedition.
                [["CratesStacked", -0.5, 0, 1.15, 90, 1], ["BoxSmall", 0.95, 0, 0.6, 15, 2]],
                // A table with a candle and a bottle, a stool pushed back.
                [["TableSmall", 0, 0, 0.6, 0, 1], ["CandleLit", 0.18, 1.0, 0.6, 0, 3, 0.4],
                 ["Bottle", -0.2, 1.0, 0.5, 0, 3, 0.4], ["Stool", 0.75, 0, 1.0, 20, 3]],
                // A faded banner.
                [["BannerRed", 0, 0, -0.3, 0, 2]],
                [["BannerThin", 0, 0, -0.3, 0, 2], ["CandleMelted", 0.5, 0, 0.35, 0, 3, 0.6]],
                // A broken trophy, and a keyring nobody came back for.
                [["SwordShieldBroken", 0, 1.9, 0.1, 0, 2], ["KeyringHanging", 1.0, 2.3, 0.18, 0, 3]],
                // A trunk with loose coins and a candle stub.
                [["TrunkMedium", 0, 0, 0.55, 0, 1], ["CoinsSmall", 0.75, 0, 0.5, 40, 3, 0.5],
                 ["CandleMelted", -0.7, 0, 0.4, 0, 3, 0.6]],
                // Stacked barrels.
                [["BarrelStack", 0, 0, 0.62, 0, 1]],
                // Just wax and dust.
                [["CandleMelted", -0.3, 0, 0.35, 0, 3, 0.7], ["CandleThin", 0.25, 0, 0.3, 0, 3, 0.6]],
                [["Shelves", 0, 0, -0.2, 0, 2], ["Bottle", 0.4, 0, 0.35, 0, 3, 0.5]]
            ],
            "corner": [
                candles,
                [["BoxLarge", 0, 0, 1.0, 45, 1], ["BoxSmall", 0.9, 0, 0.4, 20, 2], ["CandleMelted", -0.7, 0, 0.5, 0, 3, 0.6]],
                [["BarrelStack", 0, 0, 0.9, 45, 1], ["CandleThin", 0.8, 0, 0.3, 0, 3, 0.6]],
                [["Column", 0, 0, 0.6, 0, 1], ["CandleLit", 0, 1.4, 0.6, 0, 3, 0.4]],
                [["FloorBroken", 0, 0.012, 1.0, 0, 3], ["CandleMelted", 0.3, 0, 0.3, 0, 3, 0.6]]
            ],
            "floor": [
                [["FloorBroken", 0, 0.012, 0, 0, 3]],
                [["FloorWeeds", 0, 0.012, 0, 90, 3]],
                [["TableBroken", 0, 0, 0, 30, 1], ["Chair", 1.3, 0, 0.6, 100, 2], ["Plate", -0.5, 0, 0.9, 0, 3, 0.6]],
                [["FloorBroken", 0, 0.012, 0, 0, 3], ["CandleMelted", 0.5, 0, -0.4, 0, 3, 0.6]],
                [["Plate", 0, 0, 0, 0, 3, 0.7], ["Bottle", 0.45, 0, 0.2, 0, 3, 0.5]]
            ]
        }
        // Vesper's Hoard: her counting rooms, gold on every shelf and in every corner.
        var hoard = {
            "wall": [
                // Her colours.
                [["BannerYellow", 0, 0, -0.3, 0, 2]],
                [["BannerShieldYellow", 0, 0, -0.3, 0, 2], ["CoinsSmall", 0.6, 0, 0.45, 20, 3, 0.6]],
                [["BannerTripleYellow", 0, 0, -0.3, 0, 2]],
                // A gilded trophy over a stack of coin.
                [["SwordShieldGold", 0, 1.9, 0.1, 0, 2], ["CoinsMedium", 0.4, 0, 0.45, 0, 3, 0.8]],
                // Strongboxes nobody gets to open.
                [["ChestGoldDecor", 0, 0, 0.55, 0, 1], ["CoinsSmall", 0.85, 0, 0.5, 40, 3, 0.6]],
                [["TrunkLarge", 0, 0, 0.6, 0, 1], ["CoinsMedium", -0.85, 0, 0.45, 0, 3, 0.7]],
                // The counting table: candles, a plate of coin, her keys.
                [["TableSmall", 0, 0, 0.6, 0, 1], ["CandleLit", 0.2, 1.0, 0.6, 0, 3, 0.4],
                 ["CoinsSmall", -0.2, 1.0, 0.55, 0, 3, 0.4], ["Keyring", 0.75, 0, 1.0, 30, 3, 0.8]],
                [["ShelfCandles", 0, 1.5, 0.02, 0, 2], ["CoinsMedium", 0.35, 0, 0.4, 0, 3, 0.7]]
            ],
            "corner": [
                [["CoinsLarge", 0, 0, 0.8, 45, 2], ["CoinsSmall", 0.8, 0, 0.3, 10, 3, 0.7]],
                [["ChestGoldDecor", 0, 0, 0.9, 45, 1], ["CandleMelted", 0.8, 0, 0.3, 0, 3, 0.6]],
                candles,
                [["Column", 0, 0, 0.6, 0, 1], ["CoinsSmall", 0, 1.4, 0.6, 0, 3, 0.5]]
            ],
            "floor": [
                [["CoinsMedium", 0, 0, 0, 0, 3]],
                [["CoinsSmall", 0, 0, 0, 0, 3], ["CoinsSmall", 0.5, 0, 0.4, 60, 3, 0.7]],
                [["Plate", 0, 0, 0, 0, 3, 0.7], ["CoinsSmall", 0.45, 0, 0.2, 0, 3, 0.5]]
            ]
        }
        __kits = { "crypt": crypt, "hoard": hoard }
    }
}
