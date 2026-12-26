"""Builds the Gilded Sin demo's levels and the prefabs the gameplay scripts spawn.

    python demo/tools/levelgen.py

- Writes small prefabs (chest lid, coin, potion, lever handle, skeleton weapons).
- Adds interactables and torches to the hand-made hall (main.scene). Running it again
  replaces what it added before, so the script can be re-run safely.
- Generates the crypt and the sanctum from ASCII maps (one character = a 4x4 m cell).
- Generates the hidden campaign, the Forgotten Vaults (Scenes/Vaults/), reached in game with
  the VAULTS cheat code or the console (` then "warp vaults").

    python demo/tools/levelgen.py vaults   # only the vaults: leaves main.scene alone

Map key: # rock, . floor, P start, n/m/w minion/mage/warrior, c chest with a potion, C chest,
L/K levers (opening gates[ch]), G/H gates in a doorway, S seal (all break -> gates["S"]),
X exit (gates["X"] == "clear": every skeleton must fall first), o pillar, ~ lava, b barrels (2-3 that break),
N the captive (the sanctum minion who becomes the final boss), D the demigod (the boss itself),
r rogue, ^ spike trap, M the merchant (gold for upgrades), A an ambush (springs when the hero comes
close: gates[A] slam shut until the room is clear), a a gate that starts open for an ambush to close,
F a fire vent (a grate by the lava that bursts into flame on a cycle),
O an open grate (a hole: skeletons fall to their end, heroes climb out hurt), Q a grate that a lever
opens (named gates["Q"]: a lever with the same name drops it), T a grate that opens on a timer,
B a bone pile (raises minions until it is smashed).

    python demo/tools/levelgen.py boss     # only the boss: its assets, the sanctum and the aerie
    python demo/tools/levelgen.py deep     # the Deep and everything with a merchant: leaves main.scene alone

Scenes are cereal JSON. Component templates are copied from main.scene so the data
layout always matches what the engine writes; ids are assigned on save.
"""

import copy
import json
import math
import os
import random

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "assets")
ENV = "[assets]/Models/Environment/"
ENV_MAT = ENV + "floor_tile_large_0.material"  # every dungeon prop shares one texture atlas
GEN_CLASSES = {"Chest", "Lever", "Gate", "Exit", "Seal", "Torch"}
WALL_Q = (0.0, -0.7071068, 0.0, 0.7071068)


# --- Math -------------------------------------------------------------------------------

def yaw(deg):
    r = math.radians(deg) * 0.5
    return (0.0, math.sin(r), 0.0, math.cos(r))


def pitch(deg):
    r = math.radians(deg) * 0.5
    return (math.sin(r), 0.0, 0.0, math.cos(r))


def qmul(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by,
            aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw,
            aw * bw - ax * bx - ay * by - az * bz)


def v3(x, y, z):
    return {"x": float(x), "y": float(y), "z": float(z)}


def q4(q):
    return {"x": float(q[0]), "y": float(q[1]), "z": float(q[2]), "w": float(q[3])}


def res(path):
    return {"storage": 1, "filename": path} if path else {"storage": 0}


# --- Components ---------------------------------------------------------------------------

def transform(pos, rot=(0, 0, 0, 1), scale=(1, 1, 1)):
    return ("Transform", {"position": v3(*pos), "rotation": q4(rot), "scale": v3(*scale)})


def mesh_filter(*meshes):
    return ("MeshFilter", {"meshes": [res(m) for m in meshes]})


def mesh_renderer(material=ENV_MAT, shadows=1):
    return ("MeshRenderer", {"materials": [res(material)], "shadowCastingMode": shadows,
                             "receiveShadows": True, "contributeGI": True, "receiveGI": True})


def collider(shape="box", center=(0, 0, 0), size=(1, 1, 1), radius=1.0, height=1.0, axis=1):
    shapes = {"box": 1, "sphere": 2, "capsule": 3}
    return ("Collider", {"shape": {"value0": shapes[shape]}, "center": v3(*center), "size": v3(*size),
                         "radius": float(radius), "height": float(height), "axis": {"value0": axis},
                         "scale": v3(1, 1, 1), "isConcave": False, "mesh": {"storage": 0}, "fitToMesh": False})


HERO_LAYER = 4  # Layers.hero in render.wren: the hero and what they carry


def light(intensity=6.0, color=(1.0, 0.42, 0.24), linear=0.2, quadratic=0.06, ignore=0):
    """ignore: MeshRenderer layers that cast no shadow from it (HERO_LAYER for lights the hero
    stands under, so they don't throw a big dark blot of the hero across the floor)."""
    return ("Light", {"intensity": float(intensity), "constant": 1.0, "linear": float(linear),
                      "quadratic": float(quadratic), "cutoff": 0.0, "outerCutoff": 0.0, "color": v3(*color),
                      "shadowIgnoreLayers": int(ignore)})


class GameObject:
    def __init__(self, name, class_name, components, asset="", properties=None):
        self.name = name
        self.class_name = class_name
        self.components = components  # list of (type, data)
        self.asset = asset            # .gameobject asset the object's property values fall back to
        self.properties = properties or []
        self.folder = None            # hierarchy folder; None picks one from the class and name


def folder_for(class_name, name):
    """The hierarchy folder an object goes in, so generated levels come out organized."""
    if class_name == "SoundSource":
        return "Audio"
    if class_name.startswith("Skeleton") or class_name in ("Captive", "Demigod", "Warden", "Vesper"):
        return "Enemies"
    if class_name in ("Merchant", "SpikeTrap", "FireVent", "Grate", "BonePile", "Lantern", "HordeGate") or name == "HordeGrate":
        return "Gameplay"
    if class_name in ("Strongbox", "TithePost", "TitheHorn", "MoltenVent", "LooseCoins", "Brazier", "MirrorSpawn"):
        return "Gameplay"
    if class_name in ("Player", "Chest", "Lever", "Gate", "Seal", "Exit", "SecretWall", "Ambush"):
        return "Gameplay"
    if class_name == "DressSocket":
        return "Dressing"
    if class_name in ("Torch", "LightSource") or name == "GenTorchMount":
        return "Lights"
    if name.startswith("FloorTile"):
        return "Level/Floors"
    if class_name in ("LavaGlow", "InvisibleCollider") or name.startswith("Lava"):
        return "Level/Lava"
    if class_name == "WallCap" or name in ("Wall", "WallArched", "Pillar", "GenDoorway", "GenCap"):
        return "Level/Walls"
    return "Props"


def prop(name, x=0.0, text=""):
    return {"name": name, "value": {"x": float(x), "y": 0.0, "z": 0.0, "w": 0.0}, "text": text}


def go_from_json(g):
    if "components" not in g:
        return instance_from_json(g)
    comps = [(c.get("polymorphic_name"), c["ptr_wrapper"].get("data", {})) for c in g["components"]]
    obj = GameObject(g["name"], g["className"], comps, g.get("asset", ""), g.get("properties", []))
    obj.raw = g
    obj.folder = g.get("folder")
    return obj


def asset_components(path):
    """The components of a .gameobject asset, as (type, data) with every type named."""
    with open(os.path.join(ROOT, path.replace("[assets]/", ""))) as f:
        raw = json.load(f)["gameobject"]["components"]
    names = {c["polymorphic_id"] & 0x7FFFFFFF: c["polymorphic_name"] for c in raw if "polymorphic_name" in c}
    return [(names[c["polymorphic_id"] & 0x7FFFFFFF], copy.deepcopy(c["ptr_wrapper"].get("data", {}))) for c in raw]


def instance_from_json(g):
    """A placed instance of a .gameobject asset (the engine saves only what it overrides): its
    asset's components with the overrides on top."""
    overrides = g.get("overrides", {}).get("components", {})
    comps = [(t, dict(d, **overrides.get(t, {}))) for t, d in asset_components(g["asset"])]
    obj = GameObject(g["name"], g["className"], comps, g.get("asset", ""), g.get("properties", []))
    obj.raw = None
    obj.folder = g.get("folder")
    return obj


class Archive:
    """Assigns cereal polymorphic and pointer ids in the order the objects are written."""

    def __init__(self):
        self.types = {}
        self.ptr = 0

    def component(self, type_name, data):
        out = {}
        if type_name not in self.types:
            self.types[type_name] = len(self.types) + 1
            out["polymorphic_id"] = 0x80000000 | self.types[type_name]
            out["polymorphic_name"] = type_name
        else:
            out["polymorphic_id"] = self.types[type_name]
        self.ptr += 1
        out["ptr_wrapper"] = {"id": 0x80000000 | self.ptr, "data": data}
        return out

    def game_object(self, obj, entity_id, folder=False):
        out = {"name": obj.name, "className": obj.class_name, "entity": {"id": entity_id},
               "components": [self.component(t, d) for t, d in obj.components],
               "asset": obj.asset, "properties": obj.properties}
        if folder:
            out["folder"] = obj.folder if obj.folder is not None else folder_for(obj.class_name, obj.name)
        return out


def resolve_types(objs):
    """Objects read from a scene only carry the type name on its first occurrence."""
    names = {}
    for obj in objs:
        raw = getattr(obj, "raw", None)
        if raw is None:
            continue
        for i, c in enumerate(raw["components"]):
            if "polymorphic_name" in c:
                names[c["polymorphic_id"] & 0x7FFFFFFF] = c["polymorphic_name"]
    for obj in objs:
        raw = getattr(obj, "raw", None)
        if raw is None:
            continue
        obj.components = [(names[c["polymorphic_id"] & 0x7FFFFFFF], c["ptr_wrapper"].get("data", {}))
                          for c in raw["components"]]


def save_scene(path, objs):
    ar = Archive()
    out = {"scene": {"gameObjects": [ar.game_object(o, 7400000000000000000 + i, folder=True) for i, o in enumerate(objs)]}}
    with open(path, "w", newline="\n") as f:
        json.dump(out, f, indent=4)
    print("wrote", os.path.relpath(path, ROOT), len(objs), "objects")


def save_prefab(path, obj):
    ar = Archive()
    out = {"gameobject": ar.game_object(obj, 0)}
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", newline="\n") as f:
        json.dump(out, f, indent=4)
    print("wrote", os.path.relpath(path, ROOT))


# --- Builders ---------------------------------------------------------------------------

S = 0.01                # environment meshes are authored in cm
GAMEOBJECTS = "[assets]/GameObjects/"
# Walls are 4 m tall so the top-down camera can see over them; their colliders stay 8 m
# so nothing can be thrown or jumped over.
WALL_SCALE = (S, S, S)
# Walls between the camera and the room (the -z side) use the kit's low barrier pieces
# (1.1-1.4 m) at their native size, so the camera sees over them without squashed meshes.
BARRIER = "barrier_column_barrier_column_0.mesh"
BARRIER_CORNER = "barrier_corner_barrier_corner_0.mesh"
BARRIER_HALF = "barrier_colum_half_barrier_colum_half_0.mesh"
LOW_CAP = 0.6
LAVA_MAT = "[assets]/Materials/Lava.material"


def static(name, mesh, pos, rot=(0, 0, 0, 1), scale=(S, S, S), col=None):
    comps = [transform(pos, rot, scale), mesh_filter(ENV + mesh), mesh_renderer()]
    if col is None:
        return GameObject(name, "Item", comps)
    return GameObject(name, "StaticModel", comps + [col])


def floor(pos, mesh="floor_tile_large_floor_tile_large_0.mesh"):
    return static("FloorTileLarge", mesh, pos, col=collider("box", (0, 0, 0), (2, 0.05, 2)))


def wall(pos, along_z, mesh="wall_wall_0.mesh", low=False):
    return static("Wall", BARRIER if low else mesh, pos, WALL_Q if along_z else (0, 0, 0, 1), WALL_SCALE,
                  collider("box", (0, 4, 0), (2, 4, 0.5)))


def pillar(pos):
    return static("Pillar", "pillar_pillar_0.mesh", pos, col=collider("box", (0, 4, 0), (0.6, 4, 0.6)))


LAVA_ROCK_MAT = "[assets]/Materials/LavaRock.material"
LAVA_DEPTH = 1.8  # the lava surface sits this far below the floor (LavaLevel in LavaRock.material's shader)
PLAIN_TILE = "floor_tile_large_floor_tile_large_0.mesh"


def lava_pit(pos, open_sides):
    """A pit of lava sunk into a floor cell: the lava surface 1.8 m down, and a rock wall glowing
    towards the heat on every side where the floor stops (open_sides: (dx, dz) per side)."""
    x, y, z = pos
    lava = floor((x, y - LAVA_DEPTH - 0.05, z), PLAIN_TILE)
    lava.name = "LavaPool"
    lava.components[2] = ("MeshRenderer", dict(mesh_renderer(LAVA_MAT, 0)[1], receiveShadows=False))
    out = [lava]
    # Floor tiles stood on edge, top face turned into the pit, top edge at floor level.
    s45 = math.sqrt(0.5)
    turns = {(1, 0): (0, 0, s45, s45), (-1, 0): (0, 0, -s45, s45), (0, 1): (-s45, 0, 0, s45), (0, -1): (s45, 0, 0, s45)}
    for dx, dz in open_sides:
        wall = static("LavaPitWall", PLAIN_TILE, (x + dx * 2.05, y - 2.0, z + dz * 2.05), turns[(dx, dz)])
        wall.components[2] = ("MeshRenderer", dict(mesh_renderer(LAVA_ROCK_MAT, 0)[1]))
        out.append(wall)
    return out


def lava_glow(pos, half_x, half_z):
    """The light over a lava pit, which also throws embers and smoke off its surface."""
    return GameObject("LavaGlow", "LavaGlow", [transform(pos), light(2.6, (1.0, 0.32, 0.06), 0.22, 0.08)],
                      properties=[prop("halfX", half_x), prop("halfZ", half_z), prop("depth", LAVA_DEPTH + 0.9)])


AMBIENCE = "[assets]/Audio/Music/MerchantManala_Ambient.ogg"
RUMBLE = "[assets]/Audio/Music/dungeon_ambience.ogg"


def sound_source(name, pos, clip, volume=1.0, pitch=1.0, spatial=True, min_distance=2.0, max_distance=20.0):
    """An object that only plays a sound: an ambience bed (spatial off) or a positioned loop."""
    return GameObject(name, "SoundSource", [transform(pos), ("AudioSource", {
        "clip": clip, "volume": float(volume), "pitch": float(pitch), "loop": True, "playOnStart": True,
        "spatial": spatial, "minDistance": float(min_distance), "maxDistance": float(max_distance)})])


def add_sounds(objs):
    """The level's ambience over the player's start and, over each lava pit, a low rumble."""
    if any(o.class_name == "SoundSource" for o in objs):
        # A level loaded from disk keeps its sources, brought up to the current clips.
        for o in objs:
            src = dict(o.components).get("AudioSource") if o.class_name == "SoundSource" else None
            if src is not None and o.name == "Ambience":
                src["clip"], src["volume"] = AMBIENCE, 0.3
            elif src is not None and o.name == "LavaRumble":
                src["clip"] = RUMBLE
        return objs
    start = next(dict(o.components)["Transform"]["position"] for o in objs if o.class_name == "Player")
    out = objs + [sound_source("Ambience", (start["x"], start["y"] + 2.0, start["z"]), AMBIENCE, 0.3, spatial=False)]
    for o in objs:
        if o.class_name == "LavaGlow":
            p = dict(o.components)["Transform"]["position"]
            out.append(sound_source("LavaRumble", (p["x"], p["y"], p["z"]), RUMBLE, 0.5, 0.55, True, 1.5, 9.0))
    return out


def invisible_box(pos, half, rot=(0, 0, 0, 1)):
    return GameObject("InvisibleCollider", "InvisibleCollider",
                      [transform(pos, rot), collider("box", (0, 0, 0), half)])


def torch(pos, facing, color=None):
    """A wall torch whose base sits at pos on the wall face, pointing along facing (deg)."""
    q = yaw(facing)
    out = []
    mount = static("GenTorchMount", "torch_mounted_torch_mounted_0.mesh", pos, q)
    mount.components[2] = mesh_renderer(shadows=0)  # it sits inside its own light
    out.append(mount)
    a = math.radians(facing)
    flame = (pos[0] + math.sin(a) * 0.5, pos[1] + 0.75, pos[2] + math.cos(a) * 0.5)
    out.append(GameObject("Torch", "Torch", [transform(flame), light(5.5) if color is None else light(4.5, color)],
                          GAMEOBJECTS + "Props/Torch.gameobject"))
    return out


def chest(pos, facing, potion=False, coins=None):
    """A chest; coins: (fewest, most) inside instead of the usual 3 to 5."""
    props = [prop("hasPotion", 1)] if potion else []
    if coins:
        props += [prop("minCoins", coins[0]), prop("maxCoins", coins[1])]
    return GameObject("Chest", "Chest", [transform(pos, yaw(facing), (S, S, S)),
                                         mesh_filter(ENV + "chest_chest_0.mesh"), mesh_renderer(),
                                         collider("box", (0, 0.45, 0), (0.8, 0.45, 0.6))],
                      GAMEOBJECTS + "Props/Chest.gameobject", props)


BARREL_MESHES = ("barrel_large_barrel_large_0.mesh", "barrel_small_barrel_small_0.mesh", "keg_keg_0.mesh")


def barrel(pos, facing=0.0, mesh=BARREL_MESHES[0]):
    """A barrel the hero's attacks smash for coins, a potion or a lurking minion (Barrel in interactables.wren)."""
    return GameObject("Barrel", "Barrel", [transform(pos, yaw(facing), (S, S, S)), mesh_filter(ENV + mesh), mesh_renderer(),
                                           collider("box", (0, 0.5, 0), (0.5, 0.5, 0.5))],
                      GAMEOBJECTS + "Props/Barrel.gameobject")


def barrel_cluster(pos, wall_dir, seed):
    """Two or three barrels huddled against a wall (wall_dir: unit (dx, dz) towards it, or (0, 0)).
    Its own random stream, so adding barrels to a map leaves everything else where it was."""
    rng = random.Random(seed)
    x, y, z = pos
    wx, wz = wall_dir
    along = (wz, wx) if (wx or wz) else (1.0, 0.0)  # runs along the wall
    x, z = x + wx * 1.1, z + wz * 1.1
    out = []
    count = rng.choice((2, 3, 3))
    for i, k in enumerate((0.0, 0.95, -0.95)[:count]):
        mesh = BARREL_MESHES[0] if i == 0 else rng.choice(BARREL_MESHES)
        jx, jz = rng.uniform(-0.15, 0.15), rng.uniform(-0.15, 0.15)
        out.append(barrel((x + along[0] * k + jx, y, z + along[1] * k + jz), rng.uniform(0, 360), mesh))
    return out


# --- Set dressing (dressing.wren) ---------------------------------------------------------------

# The pieces the Dresser spawns into sockets: [asset name, model, collider, casts shadows]. Big
# pieces block and cast shadows; the small ones do neither, so they stay cheap. Pieces named in
# BREAKS smash into splinters when struck (interactables.wren Breakable), as the given kind.
DRESSING = [
    ("CandleTriple", "candle_triple", False, False),
    ("CandleLit", "candle_lit", False, False),
    ("CandleMelted", "candle_melted", False, False),
    ("CandleThin", "candle_thin_lit", False, False),
    ("Bottle", "bottle_A_brown", False, False),
    ("Plate", "plate", False, False),
    ("CoinsSmall", "coin_stack_small", False, False),
    ("Stool", "stool", False, False),
    ("ShelfCandles", "shelf_small_candles", False, False),
    ("Shelves", "shelves", False, False),
    ("BannerRed", "banner_red", False, False),
    ("BannerThin", "banner_thin_red", False, False),
    ("SwordShieldBroken", "sword_shield_broken", False, False),
    ("KeyringHanging", "keyring_hanging", False, False),
    ("FloorBroken", "floor_tile_small_broken_A", False, False),
    ("FloorWeeds", "floor_tile_small_weeds_A", False, False),
    ("CratesStacked", "crates_stacked", True, True),
    ("BoxSmall", "box_small", True, True),
    ("BoxLarge", "box_large", True, True),
    ("TableSmall", "table_small", True, True),
    ("TableBroken", "table_medium_broken", True, True),
    ("Chair", "chair", True, False),
    ("TrunkMedium", "trunk_medium_B", True, True),
    ("BarrelStack", "barrel_small_stack", True, True),
    ("Column", "column", True, True),
]

BREAKS = {
    "BarrelStack": "barrel", "CratesStacked": "crate", "BoxSmall": "crate", "BoxLarge": "crate",
    "TrunkMedium": "trunk", "TableSmall": "furniture", "TableBroken": "furniture", "Chair": "furniture",
    "Stool": "furniture", "Bottle": "pottery", "Plate": "pottery",
}

# The splinters a smashed prop throws: a sliver of the wooden floor's planks (Debris).
SPLINTER_SCALE = (S * 0.13, S * 0.9, S * 0.3)


def write_dressing_assets():
    folder = os.path.join(ROOT, "GameObjects", "Dressing")
    for name, model, solid, shadows in DRESSING:
        comps = [transform((0, 0, 0), scale=(S, S, S)), mesh_filter(ENV + "%s_%s_0.mesh" % (model, model)),
                 mesh_renderer(shadows=1 if shadows else 0)]
        kind = BREAKS.get(name)
        props = [prop("kind", 0, kind)] if kind else []
        if solid:
            obj = fit_colliders([GameObject(name, "BreakableSolid" if kind else "StaticModel",
                                            comps + [collider("box")], "", props)])[0]
        else:
            obj = GameObject(name, "Breakable" if kind else "Item", comps, "", props)
        save_prefab(os.path.join(folder, name + ".gameobject"), obj)
    splinter = GameObject("Splinter", "Debris", [
        transform((0, 0, 0), scale=SPLINTER_SCALE),
        mesh_filter(ENV + "floor_wood_small_floor_wood_small_0.mesh"), mesh_renderer(shadows=0)])
    save_prefab(os.path.join(ROOT, "GameObjects", "Props", "Splinter.gameobject"), splinter)


def dress_socket(pos, facing, tag, narrow=False):
    props = [prop("tag", 0, tag)] + ([prop("narrow", 1)] if narrow else [])
    return GameObject("DressSocket", "DressSocket", [transform(pos, yaw(facing))], "", props)


def lever(pos, facing, target):
    return GameObject("Lever:" + target, "Lever", [transform(pos, yaw(facing), (0.008, 0.006, 0.008)),
                                                   mesh_filter(ENV + "column_column_0.mesh"), mesh_renderer(),
                                                   collider("box", (0, 0.45, 0), (0.3, 0.45, 0.3))])


def gate(pos, facing, name, leaf="wall_doorway_wall_doorway_door_1.mesh", start_open=False):
    # The leaf is a child node of the doorway mesh: Z-up, metres, hinge offset baked in its matrix.
    q = qmul(yaw(facing), pitch(-90))
    return GameObject(name, "Gate", [transform(pos, q, (1, 1, 1)), mesh_filter(ENV + leaf), mesh_renderer(),
                                     collider("box", (0, 0, 2.0), (1.0, 0.3, 2.0))],
                      "", [prop("startOpen", 1)] if start_open else [])


def ambush(pos, target):
    """Springs when the hero comes close: the gates named target slam shut until the room is clear."""
    return GameObject("Ambush:" + target, "Ambush", [transform(pos)])


def doorway(pos, along_z):
    """A 4 m wall with a 2 m arched opening; its collider is its own mesh (see fit_colliders)."""
    rot = WALL_Q if along_z else (0, 0, 0, 1)
    return [static("GenDoorway", "wall_doorway_wall_doorway_0.mesh", pos, rot, WALL_SCALE, collider())]


def seal(pos, target):
    return GameObject("Seal:" + target, "Seal", [transform((pos[0], pos[1] + 0.06, pos[2]), scale=(0.009, 0.01, 0.009)),
                                                 mesh_filter(ENV + "floor_tile_small_floor_tile_small_0.mesh"),
                                                 mesh_renderer(shadows=0)])


def exit_marker(pos, needs_clear=False):
    name = "Exit:clear" if needs_clear else "Exit"
    out = [GameObject(name, "Exit", [transform((pos[0], pos[1] + 0.03, pos[2]), scale=(S, S, S)),
                                     mesh_filter(ENV + "floor_tile_big_grate_floor_tile_big_grate_0.mesh"),
                                     mesh_renderer(shadows=0),
                                     collider("box", (0, -4, 0), (0.5, 0.5, 0.5))])]
    out.append(GameObject("ExitLight", "LightSource", [transform((pos[0], pos[1] + 2.0, pos[2])),
                                                       light(7.0, (0.55, 0.3, 1.0), 0.25, 0.08, HERO_LAYER)]))
    return out


def secret_wall(pos, along_z, gilded=False):
    """Loose stones that look like any cracked wall: used, they sink away (SecretWall in
    interactables.wren). Placed on a cell boundary, like a wall. A gilded one only gives itself
    away on a run with a dare (dares.wren)."""
    return GameObject("SecretWall", "SecretWall", [transform(pos, WALL_Q if along_z else (0, 0, 0, 1), WALL_SCALE),
                                                   mesh_filter(ENV + "wall_cracked_wall_cracked_0.mesh"), mesh_renderer(),
                                                   collider("box", (0, 4, 0), (2, 4, 0.5))],
                      "", [prop("gilded", 1)] if gilded else [])


def vault_stair(pos):
    """The hidden way into the Forgotten Vaults: an exit with a dim, cold light."""
    return [GameObject("Exit:vaults", "Exit", [transform((pos[0], pos[1] + 0.03, pos[2]), scale=(S, S, S)),
                                                mesh_filter(ENV + "floor_tile_big_grate_floor_tile_big_grate_0.mesh"),
                                                mesh_renderer(shadows=0),
                                                collider("box", (0, -4, 0), (0.5, 0.5, 0.5))]),
            GameObject("ExitLight", "LightSource", [transform((pos[0], pos[1] + 2.0, pos[2])),
                                                    light(4.0, (0.35, 0.75, 0.6), 0.25, 0.08, HERO_LAYER)])]


def horde_gate(pos):
    """An alcove the horde climbs out of (HordeGate in horde.wren): a grate glowing a sick red."""
    x, y, z = pos
    grate = static("HordeGrate", "floor_tile_big_grate_floor_tile_big_grate_0.mesh", (x, y + 0.03, z))
    grate.components[2] = mesh_renderer(shadows=0)
    return [grate, GameObject("HordeGate", "HordeGate", [transform((x, y + 1.6, z)), light(4.0, (1.0, 0.25, 0.15), 0.25, 0.09)])]


# --- Characters (cloned from the mage in main.scene) ------------------------------------------

def skeleton_character(template, kind, pos, facing):
    obj = copy.deepcopy(template)
    obj.raw = None
    base = "[assets]/Models/Skeletons/Skeleton_%s/Skeleton_%s_" % (kind, kind)
    parts = {
        "Mage": ["Skeleton_Mage_Skull_8", "Skeleton_Mage_Jaw_5", "Skeleton_Mage_Body_3", "Skeleton_Mage_ArmLeft_1",
                 "Skeleton_Mage_ArmRight_2", "Skeleton_Mage_LegLeft_6", "Skeleton_Mage_LegRight_7"],
        "Minion": ["Skeleton_Minion_Head_5", "Skeleton_Minion_Jaw_6", "Skeleton_Minion_Body_2", "Skeleton_Minion_ArmLeft_0",
                   "Skeleton_Minion_ArmRight_1", "Skeleton_Minion_LegLeft_7", "Skeleton_Minion_LegRight_8",
                   "Skeleton_Minion_Cloak_3"],
        "Warrior": ["Skeleton_Warrior_Helmet_0", "Skeleton_Warrior_Head_6", "Skeleton_Warrior_Jaw_7", "Skeleton_Warrior_Body_3",
                    "Skeleton_Warrior_ArmLeft_1", "Skeleton_Warrior_ArmRight_2", "Skeleton_Warrior_LegLeft_8",
                    "Skeleton_Warrior_LegRight_9", "Skeleton_Warrior_Cloak_4"],
        "Rogue": ["Skeleton_Rogue_Hood_1", "Skeleton_Rogue_Head_6", "Skeleton_Rogue_Jaw_7", "Skeleton_Rogue_Body_4",
                  "Skeleton_Rogue_ArmLeft_2", "Skeleton_Rogue_ArmRight_3", "Skeleton_Rogue_LegLeft_8",
                  "Skeleton_Rogue_LegRight_9", "Skeleton_Rogue_Cape_0"],
    }[kind]
    anims = {
        "Mage": ["Idle_41", "Walking_B_90", "Hit_A_39", "Death_A_25", "1H_Ranged_Shoot_8", "Cheer_24"],
        "Minion": ["Idle_41", "Walking_D_Skeletons_93", "Hit_A_39", "Death_A_25", "1H_Melee_Attack_Chop_1", "Cheer_24",
                   "Running_A_54", "1H_Melee_Attack_Slice_Diagonal_3"],
        "Warrior": ["Idle_41", "Walking_D_Skeletons_93", "Hit_B_40", "Death_A_25", "1H_Melee_Attack_Chop_1", "Cheer_24",
                    "Running_A_54", "1H_Melee_Attack_Slice_Diagonal_3"],
        "Rogue": ["Idle_41", "Walking_D_Skeletons_93", "Hit_A_39", "Death_A_25", "Dualwield_Melee_Attack_Stab_38", "Cheer_24",
                  "Running_B_55", "Dualwield_Melee_Attack_Slice_37"],
    }[kind]
    obj.name = kind + "Skeleton"
    obj.class_name = "Skeleton" + kind
    obj.asset = GAMEOBJECTS + "Skeletons/Skeleton%s.gameobject" % kind
    obj.properties = []
    comps = []
    for t, d in obj.components:
        d = copy.deepcopy(d)
        if t == "Transform":
            scale = 1.25 if kind == "Warrior" else 1.0
            d = transform(pos, yaw(facing), (scale, scale, scale))[1]
        elif t == "MeshFilter":
            d = {"meshes": [res(base + p + ".mesh") for p in parts]}
        elif t == "MeshRenderer":
            d["materials"] = [res(base + "0.material")]
        elif t == "Animator":
            d = {"skeleton": res(base + "0.skeleton"), "animations": [res(base + a + ".animation") for a in anims]}
        comps.append((t, d))
    obj.components = comps
    return obj


MINION = "[assets]/Models/Skeletons/Skeleton_Minion/Skeleton_Minion_"
MINION_PARTS = ["Skeleton_Minion_Head_5", "Skeleton_Minion_Jaw_6", "Skeleton_Minion_Body_2", "Skeleton_Minion_ArmLeft_0",
                "Skeleton_Minion_ArmRight_1", "Skeleton_Minion_LegLeft_7", "Skeleton_Minion_LegRight_8",
                "Skeleton_Minion_Cloak_3"]
# Clips the captive plays on top of a minion's, in this order after them (Captive in boss.wren).
CAPTIVE_ANIMS = ["Death_C_Skeletons_Resurrect_31", "Spellcast_Raise_76"]
# The demigod's body, in the order of the animation slots in boss.wren (BoneAvatar).
DEMIGOD_ANIMS = ["Jump_Idle_46", "Spellcast_Shoot_77", "Spellcast_Summon_78", "Hit_B_40", "Death_C_Skeletons_30",
                 "Taunt_80", "Jump_Land_48", "Idle_Combat_42", "Spawn_Air_72", "Jump_Start_47"]


def captive(template, pos, facing):
    """The minion locked behind the sanctum gate. On the third finished run he rises as the demigod."""
    obj = skeleton_character(template, "Minion", pos, facing)
    obj.name = "Captive"
    obj.class_name = "Captive"
    obj.asset = GAMEOBJECTS + "Skeletons/Captive.gameobject"
    for t, d in obj.components:
        if t == "Animator":
            d["animations"] += [res(MINION + a + ".animation") for a in CAPTIVE_ANIMS]
    return obj


def demigod(template, pos, facing):
    """The boss's hitbox: a tall capsule on the ground with no mesh of its own. The body it flies
    above it in is a separate object (DemigodBody.gameobject), loaded and animated by the script."""
    obj = skeleton_character(template, "Minion", pos, facing)
    obj.name = "Demigod"
    obj.class_name = "Demigod"
    obj.asset = GAMEOBJECTS + "Skeletons/Demigod.gameobject"
    comps = []
    for t, d in obj.components:
        if t == "MeshFilter":
            d = {"meshes": []}
        elif t == "Animator":
            d["animations"] = d["animations"][:1]
        elif t == "CharacterController":
            d = dict(d, offset=v3(0, 1.6, 0), width=0.8, height=1.6)
        comps.append((t, d))
    obj.components = comps
    return obj


def demigod_body():
    return GameObject("DemigodBody", "BoneAvatar", [
        transform((0, 0, 0)),
        mesh_filter(*[MINION + p + ".mesh" for p in MINION_PARTS]),
        mesh_renderer(MINION + "0.material"),
        ("Animator", {"skeleton": res(MINION + "0.skeleton"),
                      "animations": [res(MINION + a + ".animation") for a in DEMIGOD_ANIMS]})])


# The warden of the Deep, in the order of the animation slots of Warden in warden.wren.
WARDEN_ANIMS = ["Idle_Combat_42", "Walking_D_Skeletons_93", "Hit_B_40", "Death_C_Skeletons_30",
                "2H_Melee_Attack_Chop_10", "Taunt_80", "Running_A_54", "2H_Melee_Attack_Spin_12",
                "1H_Melee_Attack_Jump_Chop_2", "Spellcast_Summon_78", "Skeletons_Awaken_Standing_71",
                "Skeleton_Inactive_Standing_Pose_67", "Block_Hit_22"]
WARDEN_SCALE = 2.2


def warden(template, pos, facing):
    """The boss at the heart of the Deep: a skeleton warrior grown huge, with axe and shield."""
    obj = skeleton_character(template, "Warrior", pos, facing)
    base = "[assets]/Models/Skeletons/Skeleton_Warrior/Skeleton_Warrior_"
    obj.name = "Warden"
    obj.class_name = "Warden"
    obj.asset = GAMEOBJECTS + "Skeletons/Warden.gameobject"
    comps = []
    for t, d in obj.components:
        if t == "Transform":
            d = transform(pos, yaw(facing), (WARDEN_SCALE,) * 3)[1]
        elif t == "Animator":
            d = dict(d, animations=[res(base + a + ".animation") for a in WARDEN_ANIMS])
        elif t == "CharacterController":
            d = dict(d, offset=v3(0, 1.8, 0), width=0.9, height=1.8)
        comps.append((t, d))
    obj.components = comps
    return obj


SPIKE_BASE = "floor_tile_big_spikes_floor_tile_big_spikes_0.mesh"


VENT_BASE = "floor_tile_big_grate_floor_tile_big_grate_0.mesh"


def fire_vent(pos, phase):
    """A grate by the lava that bursts into a column of flame on a cycle (deep.wren FireVent)."""
    return GameObject("FireVent", "FireVent", [transform(pos)], properties=[prop("phase", phase)])


def bone_pile(pos, facing=0.0):
    """A heap of bones that raises minions until it is smashed (BonePile in interactables.wren):
    a stone rubble heap squashed low, which the script tints the colour of old bone."""
    return GameObject("BonePile", "BonePile", [transform(pos, yaw(facing), BONE_PILE_SCALE), mesh_filter(ENV + "rubble_large_rubble_large_0.mesh"),
                                               mesh_renderer(), collider("box", (0, 0.35, 0), (0.7, 0.35, 0.6))],
                      GAMEOBJECTS + "Props/BonePile.gameobject")


BONE_PILE_SCALE = (S * 0.24, S * 0.27, S * 0.55)


GRATE_SHUT = "floor_tile_big_grate_floor_tile_big_grate_0.mesh"
GRATE_OPEN = "floor_tile_big_grate_open_floor_tile_big_grate_open_0.mesh"


def grate(pos, name="Grate", start_open=False, period=0.0, phase=0.0):
    """A grate over a shaft (deep.wren Grate), on an invisible floor: it draws both its looks."""
    props = []
    if start_open:
        props.append(prop("startOpen", True))
    if period:
        props += [prop("period", period), prop("phase", phase)]
    floor_box = invisible_box((pos[0], pos[1] - 0.05, pos[2]), (2, 0.05, 2))
    floor_box.name = "FloorTileGrate"
    return [floor_box,
            GameObject(name, "Grate", [transform(pos)], properties=props)]


def spike_trap(pos, phase):
    """The spikes of a trap tile (the tile itself is the floor): they rise and drop on a cycle."""
    return GameObject("SpikeTrap", "SpikeTrap", [transform(pos, scale=(S, S, S)),
                                                 mesh_filter(ENV + "floor_tile_big_spikes_spikes_1.mesh"), mesh_renderer()],
                      properties=[prop("phase", phase)])


HOODED = "[assets]/Models/Characters/RogueHooded/RogueHooded_"
HOODED_PARTS = ["Rogue_ArmLeft_0", "Rogue_ArmRight_1", "Rogue_Body_2", "Rogue_Cape_5", "Rogue_Head_Hooded_11",
                "Rogue_LegLeft_3", "Rogue_LegRight_4"]
# Animation slots, in the order of Merchant in deep.wren.
MERCHANT_ANIMS = ["Idle_1", "Interact_22", "Cheer_23", "Use_Item_20"]


def merchant_character(pos, facing):
    return GameObject("Merchant", "Merchant", [
        transform(pos, yaw(facing)),
        mesh_filter(*[HOODED + p + ".mesh" for p in HOODED_PARTS]),
        mesh_renderer(HOODED + "0.material"),
        ("Animator", {"skeleton": res(HOODED + "0.skeleton"),
                      "animations": [res(HOODED + a + ".animation") for a in MERCHANT_ANIMS]}),
        collider("capsule", (0, 1, 0), (1, 1, 1), 0.45, 1.0)], GAMEOBJECTS + "Characters/Merchant.gameobject")


def merchant(pos, facing):
    """The hooded trader, with a lamp over his stall, a gold chest and a stack of coins."""
    a = math.radians(facing)
    side = (math.cos(a), -math.sin(a))
    x, y, z = pos
    out = [merchant_character(pos, facing)]
    out.append(GameObject("MerchantLamp", "LightSource", [transform((x, y + 2.6, z)), light(4.5, (1.0, 0.66, 0.32), 0.16, 0.05)]))
    out.append(static("MerchantChest", "chest_gold_chest_gold_0.mesh", (x + side[0] * 1.3, y, z + side[1] * 1.3), yaw(facing),
                      col=collider()))
    out.append(static("MerchantCoins", "coin_stack_large_coin_stack_large_0.mesh", (x - side[0] * 1.2, y, z - side[1] * 1.2), yaw(facing)))
    return out


def lantern(pos):
    """The light the hero carries in the Deep (Lantern in deep.wren follows them)."""
    return GameObject("Lantern", "Lantern", [transform((pos[0], pos[1] + 2.4, pos[2])), light(4.0, (1.0, 0.72, 0.42), 0.14, 0.045, HERO_LAYER)])


def player_at(template, pos, facing):
    obj = copy.deepcopy(template)
    obj.raw = None
    obj.components = [(t, transform(pos, yaw(facing))[1] if t == "Transform" else copy.deepcopy(d))
                      for t, d in obj.components]
    return obj


# --- Prefabs ---------------------------------------------------------------------------------

def write_material(path, shader, texture):
    data = {"material": {"shader": res("[assets]/Shaders/" + shader),
                         "textures": [{"key": "Albedo", "value": res(texture)}]}}
    with open(os.path.join(ROOT, path.replace("[assets]/", "")), "w", newline="\n") as f:
        json.dump(data, f, indent=4)


def write_materials():
    # The imported materials for these meshes came without a shader.
    skel_tex = "[assets]/Models/Skeletons/Textures/skeleton_texture.texture"
    for kind in ("Minion", "Warrior", "Rogue"):
        write_material("Models/Skeletons/Skeleton_%s/Skeleton_%s_0.material" % (kind, kind), "SkinnedSimpleLit.shader", skel_tex)
    write_material("Models/Characters/RogueHooded/RogueHooded_0.material", "SkinnedSimpleLit.shader",
                   "[assets]/Models/Characters/Textures/rogue_texture.texture")
    for name in ("Skeleton_Axe_0", "Skeleton_Blade_0", "Skeleton_Shield_Large_A_0", "Skeleton_Shield_Large_B_0", "Skeleton_Crossbow_0"):
        write_material("Models/Skeletons/Objects/%s.material" % name, "GlowSimpleLit.shader", skel_tex)
    write_material("Models/Characters/Objects/smokebomb_0.material", "GlowSimpleLit.shader",
                   "[assets]/Models/Characters/Textures/rogue_texture.texture")
    write_material("Models/Characters/Objects/sword_1handed_0.material", "GlowSimpleLit.shader",
                   "[assets]/Models/Characters/Textures/knight_texture.texture")


def write_gameobject_assets(templates):
    """The .gameobject assets the levels' skeletons, chests and torches are made from.
    Values tuned on these in the editor apply to every object that doesn't set its own."""
    write_dressing_assets()
    for kind in ("Mage", "Minion", "Warrior", "Rogue"):
        obj = skeleton_character(templates["mage"], kind, (0, 0, 0), 0)
        obj.name = "Skeleton" + kind
        obj.asset = ""
        keep_values(obj, os.path.join(ROOT, "GameObjects", "Skeletons", obj.name + ".gameobject"))
    write_boss_assets(templates)
    props = os.path.join(ROOT, "GameObjects", "Props")
    obj = chest((0, 0, 0), 0)
    obj.asset = ""
    fit_colliders([obj])
    keep_values(obj, os.path.join(props, "Chest.gameobject"))
    obj = torch((0, 0, 0), 0)[1]
    obj.asset = ""
    keep_values(obj, os.path.join(props, "Torch.gameobject"))
    obj = barrel((0, 0, 0))
    obj.asset = ""
    fit_colliders([obj])
    keep_values(obj, os.path.join(props, "Barrel.gameobject"))


def write_boss_assets(templates):
    skel = os.path.join(ROOT, "GameObjects", "Skeletons")
    for obj in (captive(templates["mage"], (0, 0, 0), 0), demigod(templates["mage"], (0, 0, 0), 0)):
        obj.asset = ""
        keep_values(obj, os.path.join(skel, obj.name + ".gameobject"))
    save_prefab(os.path.join(skel, "DemigodBody.gameobject"), demigod_body())
    obj = warden(templates["mage"], (0, 0, 0), 0)
    obj.asset = ""
    keep_values(obj, os.path.join(skel, "Warden.gameobject"))
    obj = merchant_character((0, 0, 0), 0)
    obj.asset = ""
    keep_values(obj, os.path.join(ROOT, "GameObjects", "Characters", "Merchant.gameobject"))


def keep_values(obj, path):
    # Values tuned in the editor survive regenerating the asset.
    if os.path.exists(path):
        with open(path) as f:
            old = json.load(f)["gameobject"]
        obj.properties = old.get("properties", [])
    save_prefab(path, obj)


# --- The highlander --------------------------------------------------------------------------

KNIGHT = "[assets]/Models/Characters/Knight/Knight_"
# The knight without his helmet: a bare-headed highlander in a tartan cape and tabard.
HIGHLANDER_PARTS = ["Knight_Head_3", "Knight_Body_2", "Knight_ArmLeft_0", "Knight_ArmRight_1",
                    "Knight_LegLeft_4", "Knight_LegRight_5", "Knight_Cape_6"]
# Animation slots, in the order of Highlander in highlander.wren.
HIGHLANDER_ANIMS = ["2H_Melee_Idle_34", "Idle_1", "Running_A_6", "Running_Strafe_Left_9", "Running_Strafe_Right_8",
                    "Walking_Backwards_5", "2H_Melee_Attack_Spinning_39", "2H_Melee_Attack_Slice_36",
                    "2H_Melee_Attack_Chop_35", "2H_Melee_Attack_Spin_38", "Hit_A_24", "Death_A_26"]
TEXTURES = os.path.join(ROOT, "Models", "Characters", "Textures")


def write_tartan_texture():
    """highlander_texture: the knight's palette with its two red swatches (cape and tabard)
    woven into a green and navy tartan. A .texture is a 25-byte header then 1024x1024 RGBA,
    bottom row first."""
    with open(os.path.join(TEXTURES, "knight_texture.texture"), "rb") as f:
        data = bytearray(f.read())
    size = 1024
    G, N, R, Y, K = (30, 84, 56), (24, 34, 74), (176, 32, 38), (220, 186, 74), (16, 18, 20)
    sett = [(N, 5), (K, 1), (N, 1), (K, 1), (G, 7), (R, 1), (G, 7), (K, 1), (N, 1), (K, 1), (N, 5), (Y, 1)]
    stripe = []
    for color, width in sett:
        stripe += [color] * width
    period = len(stripe)

    def px(x, y):
        o = 25 + ((size - 1 - y) * size + x) * 4
        return o

    for x0, y0 in ((0, 256), (256, 512)):  # the red swatches, in image coordinates
        mid = data[px(x0 + 40, y0 + 128):px(x0 + 40, y0 + 128) + 3]
        ref = (mid[0] * 0.3 + mid[1] * 0.59 + mid[2] * 0.11) or 1
        for y in range(y0, y0 + 256):
            for x in range(x0, x0 + 128):
                o = px(x, y)
                lum = data[o] * 0.3 + data[o + 1] * 0.59 + data[o + 2] * 0.11
                shade = max(0.45, min(1.35, lum / ref))
                a, b = stripe[x % period], stripe[y % period]
                # A 2/2 twill: alternate warp and weft along diagonals, softened by their mix.
                w = a if ((x + y) // 2) % 2 == 0 else b
                for i in range(3):
                    data[o + i] = int(max(0, min(255, (w[i] * 0.6 + (a[i] + b[i]) * 0.2) * shade)))
    with open(os.path.join(TEXTURES, "highlander_texture.texture"), "wb") as f:
        f.write(data)
    print("wrote Models/Characters/Textures/highlander_texture.texture")


def write_hero_assets():
    write_tartan_texture()
    write_material("Models/Characters/Knight/Highlander_0.material", "SkinnedSimpleLit.shader",
                   "[assets]/Models/Characters/Textures/highlander_texture.texture")
    write_material("Models/Characters/Objects/sword_2handed_0.material", "GlowSimpleLit.shader",
                   "[assets]/Models/Characters/Textures/knight_texture.texture")
    chars = os.path.join(ROOT, "GameObjects", "Characters")

    # The barbarian's asset, with the knight's body, palette and clips.
    with open(os.path.join(chars, "Barbarian.gameobject")) as f:
        hero = json.load(f)
    g = hero["gameobject"]
    g["name"] = "Highlander"
    g["className"] = "Highlander"
    for c in g["components"]:
        d = c["ptr_wrapper"]["data"]
        if c["polymorphic_name"] == "MeshFilter":
            d["meshes"] = [res(KNIGHT + p + ".mesh") for p in HIGHLANDER_PARTS]
        elif c["polymorphic_name"] == "MeshRenderer":
            d["materials"] = [res(KNIGHT.replace("Knight_", "Highlander_") + "0.material")]
        elif c["polymorphic_name"] == "Animator":
            d["skeleton"] = res(KNIGHT + "0.skeleton")
            d["animations"] = [res(KNIGHT + a + ".animation") for a in HIGHLANDER_ANIMS]
    with open(os.path.join(chars, "Highlander.gameobject"), "w", newline="\n") as f:
        json.dump(hero, f, indent=4)
    print("wrote GameObjects/Characters/Highlander.gameobject")

    # The claymore he carries: the axe's asset with the two-handed sword.
    with open(os.path.join(chars, "Axe1H.gameobject")) as f:
        sword = json.load(f)
    g = sword["gameobject"]
    g["name"] = "Claymore"
    for c in g["components"]:
        d = c["ptr_wrapper"]["data"]
        if c["polymorphic_name"] == "Transform":
            d["position"] = v3(0, 0, 0)
        elif c["polymorphic_name"] == "MeshFilter":
            d["meshes"] = [res("[assets]/Models/Characters/Objects/sword_2handed_sword_2handed_0.mesh")]
        elif c["polymorphic_name"] == "MeshRenderer":
            d["materials"] = [res("[assets]/Models/Characters/Objects/sword_2handed_0.material")]
    with open(os.path.join(chars, "Claymore.gameobject"), "w", newline="\n") as f:
        json.dump(sword, f, indent=4)
    print("wrote GameObjects/Characters/Claymore.gameobject")


# --- The necromancer ------------------------------------------------------------------------

ROGUE_HOODED = "[assets]/Models/Characters/RogueHooded/RogueHooded_"
# The hooded rogue in grave colours: a violet-black cloak and hood, ashen skin.
NECROMANCER_PARTS = ["Rogue_Head_Hooded_11", "Rogue_Body_2", "Rogue_ArmLeft_0", "Rogue_ArmRight_1",
                     "Rogue_LegLeft_3", "Rogue_LegRight_4", "Rogue_Cape_5"]
# Animation slots, in the order of Necromancer in necromancer.wren.
NECROMANCER_ANIMS = ["2H_Melee_Idle_34", "Idle_1", "Running_A_6", "Running_Strafe_Left_9", "Running_Strafe_Right_8",
                     "Walking_Backwards_5", "Spellcasting_63", "2H_Melee_Attack_Slice_36", "2H_Melee_Attack_Stab_37",
                     "2H_Melee_Attack_Chop_35", "2H_Melee_Attack_Spin_38", "Hit_A_24", "Death_A_26",
                     "Spellcast_Shoot_60", "Spellcast_Raise_61"]


def write_necromancer_texture():
    """necromancer_texture: the rogue's palette with its greens and leathers turned to a
    violet-black and its skin ashen; the bright swatches of the bottom row are left alone. A
    .texture is "GRES", the length of its JSON asset header, that header, a 25-byte image
    header, then 1024x1024 RGBA, bottom row first. It gets an asset id of its own (kept when
    the file is written again)."""
    import colorsys
    import struct
    import uuid
    with open(os.path.join(TEXTURES, "rogue_texture.texture"), "rb") as f:
        src = f.read()
    n = struct.unpack("<I", src[4:8])[0]
    source_id = json.loads(src[8:8 + n])["uuid"]
    data = bytearray(src[8 + n:])
    out = os.path.join(TEXTURES, "necromancer_texture.texture")
    keep = None
    if os.path.exists(out):
        with open(out, "rb") as f:
            old = f.read()
        if old[:4] == b"GRES":
            m = struct.unpack("<I", old[4:8])[0]
            keep = json.loads(old[8:8 + m]).get("uuid")
    if keep == source_id:
        keep = None
    size = 1024
    for iy in range(768):  # image rows 0..767 (the bottom swatch row is left as it is)
        for x in range(size):
            o = 25 + ((size - 1 - iy) * size + x) * 4
            r, g, b = data[o] / 255, data[o + 1] / 255, data[o + 2] / 255
            h, sat, v = colorsys.rgb_to_hsv(r, g, b)
            deg = h * 360
            skin = deg < 45 and v > 0.78 and sat < 0.5
            if skin:
                # Ashen: most of the colour drained, a little cooler.
                nr, ng, nb = colorsys.hsv_to_rgb(0.75, sat * 0.18, min(1, v * 0.97))
            elif sat > 0.25 and 70 < deg < 200:
                # Green and teal cloth: deep violet.
                nr, ng, nb = colorsys.hsv_to_rgb(0.76, min(1, sat * 0.9), v * 0.62)
            elif sat > 0.2 and deg < 50:
                # Leather: near black, a touch of violet.
                nr, ng, nb = colorsys.hsv_to_rgb(0.78, 0.3, v * 0.38)
            elif sat <= 0.2:
                # Greys and steel: darker, colder.
                nr, ng, nb = colorsys.hsv_to_rgb(0.7, sat * 0.5 + 0.05, v * 0.7)
            else:
                continue
            data[o], data[o + 1], data[o + 2] = int(nr * 255), int(ng * 255), int(nb * 255)
    header = json.dumps({"format": 2, "uuid": keep or str(uuid.uuid4()), "type": "Texture", "version": 1},
                        separators=(",", ":")).encode()
    with open(out, "wb") as f:
        f.write(b"GRES" + struct.pack("<I", len(header)) + header + bytes(data))
    print("wrote Models/Characters/Textures/necromancer_texture.texture")


def write_necromancer_assets():
    write_necromancer_texture()
    write_material("Models/Characters/RogueHooded/Necromancer_0.material", "SkinnedSimpleLit.shader",
                   "[assets]/Models/Characters/Textures/necromancer_texture.texture")
    chars = os.path.join(ROOT, "GameObjects", "Characters")
    # The archer's asset, with the hooded body, the grave palette and her clips.
    with open(os.path.join(chars, "Archer.gameobject")) as f:
        hero = json.load(f)
    hero.pop("meta", None)
    g = hero["gameobject"]
    g["name"] = "Necromancer"
    g["className"] = "Necromancer"
    g["properties"] = []
    for c in g["components"]:
        d = c["ptr_wrapper"]["data"]
        if c["polymorphic_name"] == "MeshFilter":
            d["meshes"] = [res(ROGUE_HOODED + p + ".mesh") for p in NECROMANCER_PARTS]
        elif c["polymorphic_name"] == "MeshRenderer":
            d["materials"] = [res("[assets]/Models/Characters/RogueHooded/Necromancer_0.material")]
        elif c["polymorphic_name"] == "Animator":
            d["skeleton"] = res(ROGUE_HOODED + "0.skeleton")
            d["animations"] = [res(ROGUE_HOODED + a + ".animation") for a in NECROMANCER_ANIMS]
    path = os.path.join(chars, "Necromancer.gameobject")
    if os.path.exists(path):
        with open(path) as f:
            old = json.load(f)
        if "meta" in old:
            hero["meta"] = old["meta"]
    with open(path, "w", newline="\n") as f:
        json.dump(hero, f, indent=4)
    print("wrote GameObjects/Characters/Necromancer.gameobject")
    copy_asset(path, os.path.join(chars, "ReflectionNecromancer.gameobject"), "ReflectionNecromancer", "ReflectionNecromancer")


def write_key_assets():
    """The gold chest a key opens, its lid, the key that drops, and the key a keybearer carries
    over its head (LockedChest, Pickup and Skeleton in the game's scripts)."""
    props = os.path.join(ROOT, "GameObjects", "Props")
    save_prefab(os.path.join(props, "LockedChest.gameobject"),
                GameObject("LockedChest", "LockedChest", [transform((0, 0, 0), scale=(S, S, S)),
                                                          mesh_filter(ENV + "chest_gold_chest_gold_0.mesh"), mesh_renderer(),
                                                          collider("box", (0, 0.45, 0), (0.8, 0.45, 0.6))]))
    save_prefab(os.path.join(props, "ChestGoldLid.gameobject"),
                GameObject("ChestGoldLid", "Item", [transform((0, 0, 0)), mesh_filter(ENV + "chest_gold_chest_gold_lid_1.mesh"), mesh_renderer()]))
    save_prefab(os.path.join(props, "Key.gameobject"),
                GameObject("Key", "Pickup", [transform((0, 0, 0), scale=(0.007, 0.007, 0.007)),
                                             mesh_filter(ENV + "key_key_0.mesh"), mesh_renderer()]))
    save_prefab(os.path.join(props, "KeyMark.gameobject"),
                GameObject("KeyMark", "Item", [transform((0, 0, 0), scale=(0.01, 0.01, 0.01)),
                                               mesh_filter(ENV + "key_key_0.mesh"), mesh_renderer(shadows=0)]))


def write_grate_assets():
    """The two looks of a grate over a shaft (Grate in deep.wren swaps them)."""
    props = os.path.join(ROOT, "GameObjects", "Props")
    for name, mesh in (("GrateShut", GRATE_SHUT), ("GrateOpen", GRATE_OPEN)):
        save_prefab(os.path.join(props, name + ".gameobject"),
                    GameObject(name, "Item", [transform((0, 0, 0), scale=(S, S, S)), mesh_filter(ENV + mesh), mesh_renderer()]))


def write_variant_assets():
    """The skeleton variants (skeleton.wren): each the asset of its kind under a new class, and
    their props, a spiked shield and a crossbow."""
    skel = os.path.join(ROOT, "GameObjects", "Skeletons")
    for name, base in (("SkeletonShieldbearer", "SkeletonWarrior"), ("SkeletonNecromancer", "SkeletonMage"),
                       ("SkeletonArcher", "SkeletonMage"), ("SkeletonBomber", "SkeletonRogue")):
        with open(os.path.join(skel, base + ".gameobject")) as f:
            doc = json.load(f)
        doc["gameobject"]["name"] = name
        doc["gameobject"]["className"] = name
        with open(os.path.join(skel, name + ".gameobject"), "w", newline="\n") as f:
            json.dump(doc, f, indent=4)
        print("wrote", os.path.relpath(os.path.join(skel, name + ".gameobject"), ROOT))
    obj = "[assets]/Models/Skeletons/Objects/"
    for name, mesh in (("ShieldSpiked", "Skeleton_Shield_Large_B"), ("Crossbow", "Skeleton_Crossbow")):
        save_prefab(os.path.join(skel, name + ".gameobject"),
                    GameObject(name, "Item", [transform((0, 0, 0)), mesh_filter(obj + mesh + "_" + mesh + "_0.mesh"),
                                              mesh_renderer(obj + mesh + "_0.material")]))
    chars = "[assets]/Models/Characters/Objects/"
    save_prefab(os.path.join(skel, "SmokeCloud.gameobject"), GameObject("SmokeCloud", "SmokeCloud", [transform((0, 0, 0))]))
    save_prefab(os.path.join(skel, "SmokeBomb.gameobject"),
                GameObject("SmokeBomb", "Item", [transform((0, 0, 0)), mesh_filter(chars + "smokebomb_smokebomb_0.mesh"),
                                                 mesh_renderer(chars + "smokebomb_0.material")]))


def write_prefabs():
    write_materials()
    write_hero_assets()
    write_necromancer_assets()
    write_key_assets()
    write_grate_assets()
    write_variant_assets()
    pile = fit_colliders([bone_pile((0, 0, 0))])[0]
    pile.asset = ""
    save_prefab(os.path.join(ROOT, "GameObjects", "Props", "BonePile.gameobject"), pile)
    props = os.path.join(ROOT, "GameObjects", "Props")
    save_prefab(os.path.join(props, "ChestLid.gameobject"),
                GameObject("ChestLid", "Item", [transform((0, 0, 0)), mesh_filter(ENV + "chest_chest_lid_1.mesh"), mesh_renderer()]))
    save_prefab(os.path.join(props, "Coin.gameobject"),
                GameObject("Coin", "Pickup", [transform((0, 0, 0), scale=(0.013, 0.013, 0.013)),
                                              mesh_filter(ENV + "coin_coin_0.mesh"), mesh_renderer()]))
    save_prefab(os.path.join(props, "Potion.gameobject"),
                GameObject("Potion", "Pickup", [transform((0, 0, 0), scale=(0.007, 0.007, 0.007)),
                                                mesh_filter(ENV + "bottle_A_green_bottle_A_green_0.mesh"), mesh_renderer()]))
    save_prefab(os.path.join(props, "LeverHandle.gameobject"),
                GameObject("LeverHandle", "Item", [transform((0, 0, 0), scale=(0.6, 0.6, 0.6)),
                                                   mesh_filter("[assets]/Models/Characters/Objects/sword_1handed_sword_1handed_0.mesh"),
                                                   mesh_renderer("[assets]/Models/Characters/Objects/sword_1handed_0.material")]))
    skel = os.path.join(ROOT, "GameObjects", "Skeletons")
    obj = "[assets]/Models/Skeletons/Objects/"
    for name, mesh, mat in (("Blade", "Skeleton_Blade_Skeleton_Blade_0", "Skeleton_Blade_0"),
                            ("Axe", "Skeleton_Axe_Skeleton_Axe_0", "Skeleton_Axe_0"),
                            ("Shield", "Skeleton_Shield_Large_A_Skeleton_Shield_Large_A_0", "Skeleton_Shield_Large_A_0")):
        save_prefab(os.path.join(skel, name + ".gameobject"),
                    GameObject(name, "Item", [transform((0, 0, 0)), mesh_filter(obj + mesh + ".mesh"),
                                              mesh_renderer(obj + mat + ".material")]))


# --- Level 1: the hall ----------------------------------------------------------------------

def load_scene(path):
    with open(path) as f:
        objs = [go_from_json(g) for g in json.load(f)["scene"]["gameObjects"]]
    resolve_types(objs)
    return objs


def patch_hall(objs):
    # Drop the cameras saved into the scene (the player makes its own) and anything we added last time.
    objs = [o for o in objs if o.class_name != "ThirdPersonCamera" and o.class_name not in GEN_CLASSES
            and not o.name.startswith("Gen") and o.name != "ExitLight"]
    # The hall's hand-placed barrel and keg break like the generated ones.
    for o in objs:
        if o.class_name == "StaticModel" and o.name in ("BarrelLarge", "Keg"):
            o.name, o.class_name, o.asset = "Barrel", "Barrel", GAMEOBJECTS + "Props/Barrel.gameobject"

    tiles = []
    for o in objs:
        mf = next((m for t, m in o.components if t == "MeshFilter"), None)
        if mf and mf["meshes"] and "floor_tile_large" in mf["meshes"][0]["filename"]:
            tp = next(m for t, m in o.components if t == "Transform")["position"]
            tiles.append((tp["x"], tp["y"], tp["z"]))

    def tile_at(x, y, z):
        return any(abs(tx - x) <= 2.1 and abs(ty - y) < 0.5 and abs(tz - z) < 0.6 for tx, ty, tz in tiles)

    def is_near(x, y, z):
        # Floor on the far (+z) side and none on the camera side, or a lower floor level
        # right behind it (the upper room's far wall would hide the stairs and the hall).
        if tile_at(x, y, z + 2) and not tile_at(x, y, z - 2):
            return True
        return any(tile_at(x, y - 4, z + k) for k in (2, 4, 6, 8))

    def parts(o):
        comps = dict(o.components)
        mf = comps.get("MeshFilter")
        name = mf["meshes"][0].get("filename", "").split("/")[-1] if mf and mf["meshes"] else ""
        return comps.get("Transform"), mf, comps.get("MeshRenderer"), name

    def to_barrier(o, mesh):
        trx, mf, mr, _ = parts(o)
        mf["meshes"][0]["filename"] = ENV + mesh
        mr["materials"] = [res(ENV_MAT)]
        trx["scale"] = v3(S, S, S)

    # Halve the wall height for the top-down camera (meshes only; colliders keep their height).
    for o in objs:
        trx, _, _, name = parts(o)
        if trx and name.startswith(("wall_", "pillar_")) and trx["scale"]["y"] > 0.015:
            trx["scale"]["y"] = trx["scale"]["y"] * 0.5

    # Walls on the camera side become barrier pieces. Corners at the ends of a barrier run
    # (like the ones beside the stairs) follow it down, so no tall stubs are left standing.
    near = []
    for o in objs:
        trx, _, _, name = parts(o)
        if trx and name.startswith("wall_") and is_near(trx["position"]["x"], trx["position"]["y"], trx["position"]["z"]):
            near.append(o)
    lines = [parts(o)[0]["position"] for o in near if not parts(o)[3].startswith("wall_corner")]
    for o in objs:
        trx, _, _, name = parts(o)
        if o in near or not trx or not name.startswith("wall_corner"):
            continue
        p = trx["position"]
        if any(abs(q["y"] - p["y"]) < 0.5 and abs(q["z"] - p["z"]) < 0.5 and abs(q["x"] - p["x"]) < 4.5 for q in lines):
            near.append(o)
    # A doorway on a barrier line (the top of the stairs) keeps its opening: the doorway goes,
    # and two short barrier pieces with their own colliders stand either side, posts at the gap.
    gaps, gap_objs = [], []
    for o in objs:
        comps = dict(o.components)
        trx, col = comps.get("Transform"), comps.get("Collider")
        cmesh = ((col or {}).get("mesh") or {}).get("filename", "")
        if not trx or "wall_doorway" not in cmesh:
            continue
        p = trx["position"]
        if not is_near(p["x"], p["y"], p["z"]):
            continue
        p["x"] = round((p["x"] - 1) / 2) * 2 + 1  # back on the 2 m grid if it was nudged
        if o in near:
            near.remove(o)
        gap_objs.append(o)
        gaps.append((p["x"], p["y"], p["z"]))
    objs[:] = [o for o in objs if not any(o is g for g in gap_objs)]

    for o in near:
        to_barrier(o, BARRIER_CORNER if parts(o)[3].startswith("wall_corner") else BARRIER)

    # The sloped caps on the stairwell walls stood 8 m over the hall floor, right in front of
    # the camera, and their colliders floated over the stairs. The stairs mesh has its own side
    # walls, so they go, along with what earlier runs left of them (bare colliders named WallArched).
    objs[:] = [o for o in objs if not parts(o)[3].startswith("wall_half_endcap_sloped")
               and not (o.class_name == "InvisibleCollider" and o.name == "WallArched")]

    for o in objs:
        if o.class_name in ("SkeletonMage", "SkeletonMinion", "SkeletonWarrior"):
            o.asset = GAMEOBJECTS + "Skeletons/%s.gameobject" % o.class_name

    add = []
    for x, y, z in gaps:
        # barrier_colum_half spans local x 0..2 with its post at 0.
        add.append(static("GenBarrier", BARRIER_HALF, (x - 2, y, z), yaw(180), col=collider("box", (0, 0, 0), (1, 1, 1))))
        add.append(static("GenBarrier", BARRIER_HALF, (x + 2, y, z), col=collider("box", (0, 0, 0), (1, 1, 1))))
    # Lever in the east end of the great hall opens the gate into the rubble room.
    add.append(lever((13.0, 1.0, 9.5), -90, "GateA"))
    # The wide gate is two leaves hinged at either side of the opening.
    add.append(gate((-14.0, 1.0, 24.0), 180, "GateA", "wall_doorway_scaffold_wall_doorway_scaffold_door_1.mesh"))
    add.append(gate((-16.0, 1.0, 24.0), 0, "GateA", "wall_doorway_scaffold_wall_doorway_scaffold_door_1.mesh"))
    # A chest by the start to teach E, a potion chest at the end of the west corridor.
    add.append(chest((9.5, 5.0, -16.4), 0))
    add.append(chest((-19.6, 1.0, 21.5), 90, potion=True))
    add.append(chest((11.5, 1.0, 1.4), 0))
    add += exit_marker((-15.0, 1.0, 30.5))
    # Torches along the hall and corridor walls.
    for x in (-13.0, -5.0, 11.0):
        add += torch((x, 2.6, 0.5), 0)
    for x in (3.0, 11.0):
        add += torch((x, 2.6, 11.5), 180)
    add += torch((-20.5, 2.6, 18.0), 90)
    add += torch((-0.5, 6.6, -12.0), 90)
    add += torch((10.5, 6.6, -10.0), -90)
    return objs + add


# --- Generated levels -----------------------------------------------------------------------

class MapBuilder:
    """Turns an ASCII map into floors, walls, pillars, torches and the objects in it."""

    CELL = 4.0

    def __init__(self, rows, seed, templates, floors=None, torch_color=None, torches=14):
        self.rows = [r.ljust(max(len(x) for x in rows), "#") for r in rows]
        self.seed = seed
        self.dress = False              # bake set-dressing sockets (dressing.wren)
        self.rng = random.Random(seed)
        self.t = templates
        self.objs = []
        self.floors = floors            # floor meshes to pick from (default: the dungeon's tiles)
        self.torch_color = torch_color  # torch light colour (default: warm flame)
        self.torches = torches          # most torches in the level

    def solid(self, r, c):
        if r < 0 or c < 0 or r >= len(self.rows) or c >= len(self.rows[0]):
            return True
        return self.rows[r][c] == "#"

    # Solid, or a gilded alcove (Y): from the room in front it is a wall like any other, so
    # the rest of the level comes out the same with or without it.
    def blocks(self, r, c):
        return self.solid(r, c) or self.alcove(r, c)

    def alcove(self, r, c):
        return 0 <= r < len(self.rows) and 0 <= c < len(self.rows[0]) and self.rows[r][c] == "Y"

    def gilded_alcove(self, r, c, y, vertices):
        """Y: a treasure alcove behind a gilded secret wall in the room in front of it (the
        wall itself comes with that room's walls). Its own floor and walls draw no randomness."""
        x, _, z = self.center(r, c, y)
        self.objs.append(floor((x, y, z), "floor_tile_large_floor_tile_large_0.mesh"))
        # No pillars either side of the way in: they would frame the gilded wall and give it away.
        mouth = set()
        for dr, dc in ((-1, 0), (1, 0), (0, -1), (0, 1)):
            if not self.solid(r + dr, c + dc):
                for s in (-1, 1):
                    mouth.add((round(x + dc * self.CELL * 0.5 + (s * self.CELL * 0.5 if dr else 0), 1),
                               round(z + dr * self.CELL * 0.5 + (s * self.CELL * 0.5 if dc else 0), 1)))
        for dr, dc, along_z in ((-1, 0, False), (1, 0, False), (0, -1, True), (0, 1, True)):
            if not self.solid(r + dr, c + dc):
                continue
            wx = x + dc * self.CELL * 0.5
            wz = z + dr * self.CELL * 0.5
            reach = {-1: (), 0: (1,), 1: (1, 2)}[dr]
            low = dr == -1 or any(not self.solid(r + dr + k, c + dc) for k in reach)
            self.objs.append(wall((wx, y, wz), along_z, "wall_wall_0.mesh", low=low))
            for s in (-1, 1):
                key = (round(wx, 1), round(wz + s * self.CELL * 0.5, 1)) if along_z else (round(wx + s * self.CELL * 0.5, 1), round(wz, 1))
                if key in mouth:
                    continue
                v = vertices.setdefault(key, {"dirs": set(), "tall": False})
                v["dirs"].add("z" if along_z else "x")
                v["tall"] |= not low

    def center(self, r, c, y=0.0):
        return (c * self.CELL, y, r * self.CELL)

    def build(self, gates, y=0.0):
        rng = self.rng
        wall_meshes = ["wall_wall_0.mesh"] * 6 + ["wall_cracked_wall_cracked_0.mesh", "wall_arched_wall_arched_0.mesh"]
        floor_meshes = ["floor_tile_large_floor_tile_large_0.mesh"] * 5 + ["floor_tile_large_rocks_floor_tile_large_rocks_0.mesh"]
        if self.floors:
            floor_meshes = self.floors
        vertices = {}
        torch_slots = []

        for r, row in enumerate(self.rows):
            for c, ch in enumerate(row):
                if ch == "#":
                    continue
                if ch == "Y":
                    self.gilded_alcove(r, c, y, vertices)
                    continue
                x, _, z = self.center(r, c, y)
                mesh = rng.choice(floor_meshes)
                if ch == "^":
                    mesh = SPIKE_BASE
                if ch in "Ffd":
                    mesh = VENT_BASE
                if ch in "OQT":
                    pass  # the grate draws its own floor
                elif ch == "~":
                    lava = lambda rr, cc: 0 <= rr < len(self.rows) and 0 <= cc < len(self.rows[0]) and self.rows[rr][cc] == "~"
                    sides = [(dc, dr) for dr, dc in ((-1, 0), (1, 0), (0, -1), (0, 1)) if not lava(r + dr, c + dc)]
                    self.objs += lava_pit((x, y, z), sides)
                else:
                    self.objs.append(floor((x, y, z), mesh))

                # Walls on every edge that faces a solid cell. Wall meshes are 1 m thick and centred
                # on the cell boundary.
                for dr, dc, along_z, facing in ((-1, 0, False, 0), (1, 0, False, 180), (0, -1, True, 90), (0, 1, True, -90)):
                    if not self.blocks(r + dr, c + dc):
                        continue
                    wx = x + dc * self.CELL * 0.5
                    wz = z + dr * self.CELL * 0.5
                    # A wall that would hide floor behind it (on the far side from the camera)
                    # becomes a barrier: every camera-side wall, side walls of a solid cell with
                    # floor right behind it, and far walls with floor up to two cells behind.
                    mesh = "wall_wall_0.mesh" if dr == -1 else rng.choice(wall_meshes)
                    reach = {-1: (), 0: (1,), 1: (1, 2)}[dr]
                    low = dr == -1 or any(not self.blocks(r + dr + k, c + dc) for k in reach)
                    if self.alcove(r + dr, c + dc):
                        self.objs.append(secret_wall((wx, y, wz), along_z, gilded=True))
                    else:
                        self.objs.append(wall((wx, y, wz), along_z, mesh, low=low))
                    # Remember both ends of the segment for pillars.
                    for s in (-1, 1):
                        if along_z:
                            key = (round(wx, 1), round(wz + s * self.CELL * 0.5, 1))
                        else:
                            key = (round(wx + s * self.CELL * 0.5, 1), round(wz, 1))
                        v = vertices.setdefault(key, {"dirs": set(), "tall": False})
                        v["dirs"].add("z" if along_z else "x")
                        v["tall"] |= not low
                    # Candidate torch spot on the inner face of this wall (not on the low parapets).
                    fx = wx - dc * 0.5
                    fz = wz - dr * 0.5
                    if not low:
                        torch_slots.append(((fx, y + 2.6, fz), facing, (r, c)))

        # Dark caps on solid cells next to the floor. Cells on the camera side of a room sit
        # at parapet height so they never hide the floor behind them.
        for r, row in enumerate(self.rows):
            for c, ch in enumerate(row):
                if ch != "#":
                    continue
                around = [(r + dr, c + dc) for dr in (-1, 0, 1) for dc in (-1, 0, 1) if dr or dc]
                if all(self.solid(*n) for n in around):
                    continue
                low = not self.solid(r + 1, c) or not self.solid(r + 1, c - 1) or not self.solid(r + 1, c + 1)
                x, _, z = self.center(r, c, y)
                cap_y = y + (LOW_CAP if low else 3.95)
                self.objs.append(GameObject("GenCap", "WallCap", [transform((x, cap_y, z), scale=(S * 1.01, S, S * 1.01)),
                                                                  mesh_filter(ENV + "floor_tile_large_floor_tile_large_0.mesh"),
                                                                  mesh_renderer(shadows=0)]))

        # Pillars where wall runs meet at a corner hide the seams. Corners made only of
        # barriers need none: the barrier posts already cover them.
        for (vx, vz), v in vertices.items():
            if len(v["dirs"]) > 1 and v["tall"]:
                self.objs.append(pillar((vx, y, vz)))

        # Torches: spread out, roughly one per two wall segments.
        rng.shuffle(torch_slots)
        used = []
        for pos, facing, cell in torch_slots:
            if self.rows[cell[0]][cell[1]] in "GHXZVah123":
                continue
            if all((pos[0] - u[0]) ** 2 + (pos[2] - u[2]) ** 2 > 7.5 ** 2 for u in used):
                used.append(pos)
                self.objs += torch(pos, facing, self.torch_color)
            if len(used) >= self.torches:
                break
        self.torch_spots = used

        # Objects in the map.
        for r, row in enumerate(self.rows):
            for c, ch in enumerate(row):
                x, _, z = self.center(r, c, y)
                p = (x, y, z)
                jitter = (x + rng.uniform(-0.8, 0.8), y + 0.3, z + rng.uniform(-0.8, 0.8))
                if ch == "P":
                    self.objs.append(player_at(self.t["player"], (x, y + 0.3, z), self.face_open(r, c)))
                elif ch == "m":
                    self.objs.append(skeleton_character(self.t["mage"], "Mage", jitter, rng.uniform(0, 360)))
                elif ch == "n":
                    self.objs.append(skeleton_character(self.t["mage"], "Minion", jitter, rng.uniform(0, 360)))
                elif ch == "r":
                    self.objs.append(skeleton_character(self.t["mage"], "Rogue", jitter, rng.uniform(0, 360)))
                elif ch == "^":
                    self.objs.append(spike_trap(p, (r + c) * 0.45))
                elif ch == "F":
                    self.objs.append(fire_vent(p, (r * 3 + c) * 0.7 % 4.6))
                elif ch == "B":
                    self.objs.append(bone_pile(p, (r * 37 + c * 53) % 360))
                elif ch == "O":
                    self.objs += grate(p, start_open=True)
                elif ch == "Q":
                    self.objs += grate(p, gates["Q"])
                elif ch == "T":
                    self.objs += grate(p, period=6.5, phase=(r * 2 + c) * 1.3 % 6.5)
                elif ch == "M":
                    facing, off = self.against_wall(r, c)
                    if off == (0, 0):
                        facing = 180
                    self.objs += merchant((x + off[0] * 0.6, y, z + off[1] * 0.6), facing)
                elif ch == "N":
                    self.objs.append(captive(self.t["mage"], jitter, rng.uniform(0, 360)))
                elif ch == "D":
                    self.objs.append(demigod(self.t["mage"], (x, y + 0.3, z), 180))
                elif ch == "W":
                    self.objs.append(warden(self.t["mage"], (x, y + 0.3, z), self.face_open(r, c)))
                elif ch == "w":
                    self.objs.append(skeleton_character(self.t["mage"], "Warrior", (x, y + 0.3, z), 180))
                elif ch in "cC":
                    facing, off = self.against_wall(r, c)
                    self.objs.append(chest((x + off[0], y, z + off[1]), facing, potion=(ch == "c")))
                elif ch in "LK":
                    facing, off = self.against_wall(r, c)
                    self.objs.append(lever((x + off[0], y, z + off[1]), facing, gates[ch]))
                elif ch == "S":
                    self.objs.append(seal(p, gates["S"]))
                elif ch in "GHa":
                    along_z = not self.solid(r, c - 1)  # passage runs along x -> doorway spans z
                    self.objs += doorway(p, along_z)
                    self.objs.append(gate(p, 90 if along_z else 0, gates[ch], start_open=(ch == "a")))
                elif ch == "A":
                    self.objs.append(ambush(p, gates["A"]))
                elif ch == "X":
                    self.objs += exit_marker(p, needs_clear=gates.get("X") == "clear")
                elif ch == "Z":
                    # A passage cell closed off by loose stones on its west edge.
                    self.objs.append(secret_wall((x - self.CELL * 0.5, y, z), True))
                elif ch == "V":
                    self.objs += vault_stair(p)
                elif ch == "Y":
                    # The hoard behind the gilded wall.
                    facing, off = self.against_wall(r, c)
                    self.objs.append(chest((x + off[0], y, z + off[1]), facing, potion=True, coins=(35, 50)))
                elif ch == "o":
                    self.objs.append(pillar(p))
                elif ch == "~":
                    # Lava can't be walked over: a low invisible box sits over each pit.
                    lava = invisible_box((x, y + 1.0, z), (1.9, 1.0, 2.0))
                    lava.name = "LavaBlocker"
                    self.objs.append(lava)
                    # One glow per run of lava down the map, over its middle.
                    if not (r > 0 and self.rows[r - 1][c] == "~"):
                        run = 1
                        while r + run < len(self.rows) and self.rows[r + run][c] == "~":
                            run += 1
                        self.objs.append(lava_glow((x, y + 0.9, z + (run - 1) * self.CELL * 0.5), 1.8, run * 2.0 - 0.2))
                elif ch == "h":
                    self.objs += horde_gate(p)
                elif ch == "b":
                    _, off = self.against_wall(r, c)
                    self.objs += barrel_cluster(p, off, r * 1000 + c)
        if self.dress:
            self.objs += self.sockets(y)
        return self.objs

    # Cells the dressing keeps clear of: the start, exits, doorways, the secret wall, anything used.
    KEEP_CLEAR = "PXGHZVMLKSCcbNDW^~AaYFOQTB$fdugjkvE123UR"

    def low_wall(self, r, c, dr, dc):
        # The same rule build() uses: camera-side walls and walls with floor behind are low.
        reach = {-1: (), 0: (1,), 1: (1, 2)}[dr]
        return dr == -1 or any(not self.solid(r + dr + k, c + dc) for k in reach)

    def path_cells(self):
        """Cells on the shortest walks from the start to everything the hero has to reach."""
        start = find(self.rows, "P")
        if start is None:
            return set()
        prev, todo = {start: None}, [start]
        for cell in todo:
            r, c = cell
            for dr, dc in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                n = (r + dr, c + dc)
                if n not in prev and not self.solid(*n) and self.rows[n[0]][n[1]] != "~":
                    prev[n] = cell
                    todo.append(n)
        out = set()
        for r, row in enumerate(self.rows):
            for c, ch in enumerate(row):
                if ch in "XGHZVLKSCcM$UR123k" and (r, c) in prev:
                    cell = (r, c)
                    while cell is not None:
                        out.add(cell)
                        cell = prev[cell]
        return out

    def sockets(self, y=0.0):
        """Anchors for the Dresser: against tall walls, in corners, and on open floor off the way through.
        Its own random stream, so the rest of the level is the same with or without them."""
        rng = random.Random(self.seed * 7919 + 1)
        path = self.path_cells()
        torches = getattr(self, "torch_spots", [])
        out = []
        h = self.CELL * 0.5 - 0.5  # cell centre to wall face
        for r, row in enumerate(self.rows):
            for c, ch in enumerate(row):
                if self.solid(r, c) or ch in self.KEEP_CLEAR:
                    continue
                if any(self.rows[r + dr][c + dc] in "XGHZVa123" for dr, dc in ((1, 0), (-1, 0), (0, 1), (0, -1))
                       if not self.solid(r + dr, c + dc)):
                    continue
                x, _, z = self.center(r, c, y)
                narrow = (self.solid(r - 1, c) and self.solid(r + 1, c)) or (self.solid(r, c - 1) and self.solid(r, c + 1))
                tall = [(dr, dc) for dr, dc in ((-1, 0), (1, 0), (0, -1), (0, 1))
                        if self.solid(r + dr, c + dc) and not self.low_wall(r, c, dr, dc)]
                cornered = set()
                for dr, _ in [e for e in tall if e[1] == 0]:
                    for _, dc in [e for e in tall if e[0] == 0]:
                        if rng.random() < 0.6:
                            cornered |= {(dr, 0), (0, dc)}
                            facing = math.degrees(math.atan2(-dc, -dr))
                            out.append(dress_socket((x + dc * (h - 0.05), y, z + dr * (h - 0.05)), facing, "corner", narrow))
                for dr, dc in tall:
                    if (dr, dc) in cornered or rng.random() > 0.75:
                        continue
                    fx, fz = x + dc * h, z + dr * h
                    if any(abs(t[0] - fx) < 0.6 and abs(t[2] - fz) < 0.6 for t in torches):
                        shift = rng.choice((-1.0, 1.0))  # beside the torch, not under it
                        fx, fz = fx + abs(dr) * shift, fz + abs(dc) * shift
                    facing = math.degrees(math.atan2(-dc, -dr))
                    out.append(dress_socket((fx, y, fz), facing, "wall", narrow))
                if not narrow and (r, c) not in path and rng.random() < 0.2:
                    out.append(dress_socket((x + rng.uniform(-0.8, 0.8), y, z + rng.uniform(-0.8, 0.8)),
                                            rng.choice((0, 90, 180, 270)), "floor"))
        return out

    def face_open(self, r, c):
        # Face the longest open run from the start cell.
        best, facing = -1, 0
        for dr, dc, f in ((1, 0, 0), (-1, 0, 180), (0, 1, 90), (0, -1, -90)):
            n = 0
            while not self.solid(r + dr * (n + 1), c + dc * (n + 1)):
                n += 1
            if n > best:
                best, facing = n, f
        return facing

    def against_wall(self, r, c):
        # Push the object towards an adjacent wall and face it into the room.
        for dr, dc, f in ((-1, 0, 0), (1, 0, 180), (0, -1, 90), (0, 1, -90)):
            if self.solid(r + dr, c + dc):
                return f, (dc * 1.0, dr * 1.0)
        return 0, (0, 0)


# Z: loose stones in the east wall of the exit room hide a stair into the Forgotten Vaults (V).
# A: the side room below the start, with the potion chest, is an ambush: the corridor gate (a)
# slams shut behind the hero until the dead that rise there have fallen.
CRYPT = [
    "################",
    "#M..############",
    "#.P.#...T...####",
    "#.C...S.m.S.####",
    "#b..#.......####",
    "##.##.n...T.####",
    "##a##.S..m..####",
    "#...#####H######",
    "#An.#...n..#...#",
    "#.c.#..X...Z.V.#",
    "#...#b...B.#.c.#",
    "################",
]

# Y: behind the start room's far wall, a hoard that a gilded secret wall only gives away on a
# run with a dare (dares.wren).
SANCTUM = [
    "#############",
    "#####...#####",
    "#####.X.#####",
    "##........b##",
    "##.w.o.o.w.##",
    "##.m.....m.##",
    "##.o~.n.~o.##",
    "##.F~.N.~F.##",
    "######G######",
    "#b.L#...#.M.#",
    "#.n.....P.c.#",
    "#####Y#######",
]


# The demigod's arena, where the sanctum warps to when the captive falls for the third time: open
# ground for a flyer, four pillars to hide from its fire behind, two potions at the start, and no
# way out but through it. The hero starts on the camera side, so the drake is up the screen.
AERIE = [
    "###############",
    "#####cMP.c#####",
    "###.........###",
    "##...........##",
    "##..o.....o..##",
    "#.............#",
    "#.............#",
    "#.............#",
    "##..o.....o..##",
    "##.....D.....##",
    "###.........###",
    "#####.....#####",
    "###############",
]


def build_aerie(templates):
    assert len({len(r) for r in AERIE}) == 1, "aerie: rows differ in length"
    builder = MapBuilder(AERIE, 13, templates)
    objs = builder.build({})
    # Open ground has few tall walls for torches: braziers of soul-fire light the floor, warm
    # by the pillars and violet over the middle where the drake circles.
    lights = [((r, c), (1.0, 0.45, 0.2), 6.0) for r, c in ((4, 4), (4, 10), (8, 4), (8, 10))]
    lights += [((6, 7), (0.6, 0.35, 1.0), 7.0), ((2, 7), (1.0, 0.5, 0.25), 5.0), ((10, 7), (0.6, 0.35, 1.0), 5.0)]
    for (r, c), color, power in lights:
        x, _, z = builder.center(r, c)
        objs.append(GameObject("ArenaLight", "LightSource", [transform((x, 3.2, z)), light(power, color, 0.12, 0.03)]))
    save_scene(os.path.join(ROOT, "Scenes", "aerie.scene"), add_sounds(fit_colliders(objs)))
    return "[assets]/Scenes/aerie.scene"


def build_sanctum(templates):
    sanctum = MapBuilder(SANCTUM, 11, templates).build({"L": "GateC", "G": "GateC", "X": "clear"})
    save_scene(os.path.join(ROOT, "Scenes", "sanctum.scene"), add_sounds(fit_colliders(sanctum)))
    return "[assets]/Scenes/sanctum.scene"


# --- The Deep (below the aerie, after the demigod falls) -------------------------------------

# Bare earth and broken stone, cold soul-fire on the few torches, and a lantern the hero carries:
# beyond its light the screen falls dark (Gloom in Composite.shader).
DEEP_FLOORS = (["floor_dirt_large_floor_dirt_large_0.mesh"] * 3 + ["floor_dirt_large_rocky_floor_dirt_large_rocky_0.mesh"] * 2
               + ["floor_tile_large_rocks_floor_tile_large_rocks_0.mesh"])
DEEP_TORCH = (0.45, 0.55, 1.0)

# Where you land: the trader has followed you down. A lever past the lava opens the way on.
BREACH = [
    "###############",
    "#...#####....b#",
    "#.P.M####.r.r.#",
    "#.c......F~...#",
    "#...####..~.L.#",
    "##.#####..~F..#",
    "##.##.....###G#",
    "#..r..^^..###.#",
    "#.B...^^..#...#",
    "#.n...r...#.X.#",
    "#b........#...#",
    "###############",
]

# Three seals among the spikes open the gallery gate; spikes guard the stair below, and a lever by
# its door drops the grates between them (Q) under whatever is chasing you.
GALLERIES = [
    "#################",
    "#...#..........b#",
    "#.P.#.S.^^^.m.S.#",
    "#.M.....^^^...B.#",
    "#...#.r.^^^..r..#",
    "##.##.....S.....#",
    "##.######H#######",
    "##.###.....K.####",
    "#.c.##.^^^^^.####",
    "#b..##.rQ.Qr.####",
    "######.^^^^^.####",
    "#######..X..#####",
    "#################",
]

# The last hall: everything still standing down here, and the way back to the light.
HEART = [
    "###############",
    "######...######",
    "######.X.######",
    "##b.........b##",
    "##...o.r.o...##",
    "##..r..W..r..##",
    "##.o.m.^.m.o.##",
    "##~F...^...F~##",
    "##~.n.....n.~##",
    "#####.....#####",
    "#####.M.P.#####",
    "#####..c..#####",
    "###############",
]

DEEP = [
    ("breach", BREACH, 41, {"L": "BreachGate", "G": "BreachGate"}),
    ("galleries", GALLERIES, 43, {"S": "GalleryGate", "H": "GalleryGate", "K": "GalleryPit", "Q": "GalleryPit"}),
    ("heart", HEART, 47, {"X": "clear"}),
]


def reachable(rows, a, b):
    """Whether cell b can be walked to from cell a (gates count as open, lava as solid)."""
    seen, todo = {a}, [a]
    while todo:
        r, c = todo.pop()
        for dr, dc in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            n = (r + dr, c + dc)
            if n not in seen and 0 <= n[0] < len(rows) and 0 <= n[1] < len(rows[0]) and rows[n[0]][n[1]] not in "#~":
                seen.add(n)
                todo.append(n)
    return b in seen


def find(rows, ch):
    return next((r, c) for r, row in enumerate(rows) for c, x in enumerate(row) if x == ch)


def build_deep(templates):
    folder = os.path.join(ROOT, "Scenes", "Deep")
    os.makedirs(folder, exist_ok=True)
    scenes = []
    for name, rows, seed, gates in DEEP:
        assert len({len(r) for r in rows}) == 1, name + ": rows differ in length"
        assert reachable(rows, find(rows, "P"), find(rows, "X")), name + ": no way from the start to the exit"
        builder = MapBuilder(rows, seed, templates, floors=DEEP_FLOORS, torch_color=DEEP_TORCH, torches=5)
        objs = builder.build(gates)
        objs.append(lantern(builder.center(*find(rows, "P"))))
        save_scene(os.path.join(folder, name + ".scene"), add_sounds(fit_colliders(objs)))
        scenes.append("[assets]/Scenes/Deep/%s.scene" % name)
    return scenes


# --- Training rooms: one per hero, played before their first run ----------------------------
# The hero learns their moves in the small room at the top (tutorial.wren); that opens the gate
# to an arena laid out for their weapon, and the stairs below it lead to the Great Hall.

YARD = [  # barbarian: mages to turn spells back on, minions to chain the combo into
    "#############",
    "#####...#####",
    "#####.P.#####",
    "#####c..#####",
    "######G######",
    "##.........##",
    "##.........##",
    "##..m...m..##",
    "##.........##",
    "##...n.n...##",
    "######.######",
    "#####.X.#####",
    "#############",
]

GALLERY = [  # archer: lava between the hero and the dead, so there's room to shoot
    "###############",
    "######...######",
    "######.P.######",
    "######c..######",
    "#######G#######",
    "#.............#",
    "#.~~~~~.~~~~~.#",
    "#.............#",
    "#..r...w...r..#",
    "#.............#",
    "#######.#######",
    "######.X.######",
    "###############",
]

CLOISTER = [  # wizard: a pack of minions among pillars, for bursts and the force field
    "#############",
    "####.....####",
    "####..P..####",
    "####c....####",
    "######G######",
    "#...........#",
    "#...........#",
    "#.o..n.n..o.#",
    "#...n...n...#",
    "#.o..n.n..o.#",
    "######.######",
    "#####.X.#####",
    "#############",
]

GLEN = [  # highlander: a crowd to wade into and whirl through
    "###############",
    "######...######",
    "######.P.######",
    "######c..######",
    "#######G#######",
    "##...........##",
    "##...........##",
    "##.n.n...n.n.##",
    "##...n.w.n...##",
    "##.n.n...n.n.##",
    "#######.#######",
    "######.X.######",
    "###############",
]

BARROW = [  # necromancer: a pack to mark and finish, a warrior and mages to turn
    "#############",
    "####.....####",
    "####..P..####",
    "####c....####",
    "######G######",
    "#...........#",
    "#..n.....n..#",
    "#....n.n....#",
    "#.m...w...m.#",
    "#....n.n....#",
    "######.######",
    "#####.X.#####",
    "#############",
]

TRAINING = [
    ("barbarian", YARD, 61),
    ("archer", GALLERY, 62),
    ("wizard", CLOISTER, 63),
    ("highlander", GLEN, 64),
    ("necromancer", BARROW, 65),
]


def build_training(templates, only=None):
    folder = os.path.join(ROOT, "Scenes", "Training")
    os.makedirs(folder, exist_ok=True)
    scenes = []
    for name, rows, seed in TRAINING:
        if only is not None and name not in only:
            continue
        assert len({len(r) for r in rows}) == 1, name + ": rows differ in length"
        assert reachable(rows, find(rows, "P"), find(rows, "X")), name + ": no way from the start to the exit"
        objs = MapBuilder(rows, seed, templates, torches=16).build({"G": "TrainingGate", "X": "clear"})
        save_scene(os.path.join(folder, name + ".scene"), add_sounds(fit_colliders(objs)))
        scenes.append("[assets]/Scenes/Training/%s.scene" % name)
    return scenes


# --- The Forgotten Vaults (hidden campaign) -------------------------------------------------

# Three seals open the way down to the exit.
OSSUARY = [
    "###############",
    "#..b#.....#...#",
    "#.P.#.n.S.#.c.#",
    "#.C...........#",
    "#...#.mB..#.n.#",
    "##.######.###.#",
    "#.S..n..#.....#",
    "#...O...o..m..#",
    "#..n..m.#..S..#",
    "#.B.....#..b..#",
    "#######H#######",
    "#####.....#####",
    "#####..X..#####",
    "#####.....#####",
    "###############",
]

# A lever in the first room opens the galleries; mages shoot across a river of lava; a lever at
# its far end opens the stair room.
CINDERS = [
    "#################",
    "#.....#.........#",
    "#.P...#.m.~~~.m.#",
    "#.....G..F~~~...#",
    "#.c.L.#.n.~~~.n.#",
    "#.....#...~~~F..#",
    "#######.b.~~~.K.#",
    "#######..F~~~...#",
    "#######..T.T..n.#",
    "###########H#####",
    "#########.....###",
    "#########..X..###",
    "#########.c..b###",
    "#################",
]

# The Bone Pit, a challenge to end the vaults: no skeletons at the start; the horde (horde.wren)
# climbs out of the alcoves (h) in five waves, and PitGate opens onto the exit when the last falls.
PIT = [
    "#################",
    "#######...#######",
    "#######.X.#######",
    "#######...#######",
    "########G########",
    "##h...........h##",
    "##.............##",
    "##..o...c...o..##",
    "#h.............h#",
    "##......P......##",
    "##..o.......o..##",
    "##.............##",
    "##h.....C.....h##",
    "#################",
]

VAULTS = [
    ("ossuary", OSSUARY, 23, {"S": "VaultGate", "H": "VaultGate"}),
    ("cinders", CINDERS, 29, {"L": "GalleryGate", "G": "GalleryGate", "K": "StairGate", "H": "StairGate"}),
    ("pit", PIT, 37, {"G": "PitGate"}),
]


def build_vaults(templates):
    folder = os.path.join(ROOT, "Scenes", "Vaults")
    os.makedirs(folder, exist_ok=True)
    scenes = []
    for name, rows, seed, gates in VAULTS:
        assert len({len(r) for r in rows}) == 1, name + ": rows differ in length"
        objs = MapBuilder(rows, seed, templates).build(gates)
        if name == "pit":
            # The arena is wider than its wall torches reach: lights hang over the pillars and,
            # wider, over the middle (the renderer takes 32 lights; this level uses 27).
            for r, row in enumerate(rows):
                for c, ch in enumerate(row):
                    if ch in "oPc":
                        wide = ch != "o"
                        objs.append(GameObject("PitLight", "LightSource", [transform((c * MapBuilder.CELL, 3.5 if wide else 3.0, r * MapBuilder.CELL)),
                                                                           light(6.0, (1.0, 0.5, 0.25), 0.09 if wide else 0.16, 0.018 if wide else 0.04)]))
        save_scene(os.path.join(folder, name + ".scene"), add_sounds(fit_colliders(objs)))
        scenes.append("[assets]/Scenes/Vaults/%s.scene" % name)
    return scenes


def build_crypt(templates):
    builder = MapBuilder(CRYPT, 7, templates)
    builder.dress = True  # the first level dressed by the Dresser; the others follow
    return builder.build({"S": "GateB", "H": "GateB", "A": "CellGate", "a": "CellGate"})


# --- Vesper's Hoard (Scenes/Hoard/): the last campaign, opened by the true ending ---------------
# New map key: $ a strongbox (a gold chest one of Vesper's guards has the key to), f a molten vent
# (a fire vent of molten gold, on its own cycle), d a dormant one (only Vesper fires it),
# u a gilded guard, g loose coins, j a heap of gold, k a brazier (lights the dark in Vesper's
# fight), v Vesper, E where a reflection rises in the Mirror Vault, 1 2 3 tithe gates (named
# gates[digit]), U a tithe post and R its horn (gates["U"] and gates["R"]: lists, one per post or
# horn in reading order: (gate, price) for a post, the gate for a horn).

HOARD_TORCH = (1.0, 0.62, 0.25)
HOARD_FLOORS = ["floor_tile_large_floor_tile_large_0.mesh"] * 6 + ["floor_tile_large_rocks_floor_tile_large_rocks_0.mesh"]

# Gold for the hoard's dressing kit (Kits in dressing.wren): written by the hoard command only.
HOARD_DRESSING = [
    ("CoinsMedium", "coin_stack_medium", False, False),
    ("CoinsLarge", "coin_stack_large", False, True),
    ("BannerYellow", "banner_yellow", False, False),
    ("BannerShieldYellow", "banner_shield_yellow", False, False),
    ("BannerTripleYellow", "banner_triple_yellow", False, False),
    ("SwordShieldGold", "sword_shield_gold", False, False),
    ("ChestGoldDecor", "chest_gold", True, True),
    ("TrunkLarge", "trunk_large_A", True, True),
    ("Keyring", "keyring", False, False),
]

VESPER_ANIMS = ["Idle_1", "Walking_A_2", "Running_A_6", "Hit_A_24", "Death_A_26", "Throw_21",
                "Dualwield_Melee_Attack_Slice_41", "Dualwield_Melee_Attack_Stab_42", "Dodge_Forward_15",
                "Spellcast_Raise_61", "Spellcast_Long_62", "Use_Item_20", "Cheer_23", "Dodge_Backward_16",
                "Interact_22",
                # The Gilded Sin's own (tools/animgen.py), slots 15 on.
                "Demon_Hover", "Demon_Slam", "Demon_Sweep", "Demon_Roar", "Demon_Rise", "Demon_Cast"]
VESPER_SCALE = 1.15


def vesper(template, pos, facing):
    """Vesper, the Gilded Sin: the hooded trader of the Deep, on her own ground."""
    obj = skeleton_character(template, "Rogue", pos, facing)
    obj.name = "Vesper"
    obj.class_name = "Vesper"
    obj.asset = GAMEOBJECTS + "Characters/Vesper.gameobject"
    comps = []
    for t, d in obj.components:
        if t == "Transform":
            d = transform(pos, yaw(facing), (VESPER_SCALE,) * 3)[1]
        elif t == "MeshFilter":
            d = {"meshes": [res(HOODED + p + ".mesh") for p in HOODED_PARTS]}
        elif t == "MeshRenderer":
            d = dict(d, materials=[res(HOODED + "0.material")])
        elif t == "Animator":
            d = {"skeleton": res(HOODED + "0.skeleton"), "animations": [res(HOODED + a + ".animation") for a in VESPER_ANIMS]}
        comps.append((t, d))
    obj.components = comps
    return obj


def strongbox(pos, facing):
    return GameObject("Strongbox", "Strongbox", [transform(pos, yaw(facing), (S, S, S)),
                                                 mesh_filter(ENV + "chest_gold_chest_gold_0.mesh"), mesh_renderer(),
                                                 collider("box", (0, 0.45, 0), (0.8, 0.45, 0.6))])


def tithe_post(pos, facing, gate_name, price):
    return GameObject("Tithe:" + gate_name, "TithePost", [transform(pos, yaw(facing), (0.009, 0.0072, 0.009)),
                                                          mesh_filter(ENV + "column_column_0.mesh"), mesh_renderer(),
                                                          collider("box", (0, 0.45, 0), (0.3, 0.45, 0.3))],
                      "", [prop("price", price)])


def tithe_horn(pos, facing, gate_name):
    return GameObject("Horn:" + gate_name, "TitheHorn", [transform(pos, yaw(facing), (0.009, 0.0072, 0.009)),
                                                         mesh_filter(ENV + "column_column_0.mesh"), mesh_renderer(),
                                                         collider("box", (0, 0.45, 0), (0.3, 0.45, 0.3))])


def molten_vent(pos, phase, dormant=False):
    props = [prop("phase", phase)] + ([prop("dormant", 1)] if dormant else [])
    return GameObject("MoltenVent", "MoltenVent", [transform(pos)], properties=props)


def brazier(pos):
    """A brazier in Vesper's hall: dark until a hero lights it (Brazier in vesper.wren)."""
    return GameObject("Brazier", "Brazier", [transform(pos, scale=(S * 2.2, S * 2.2, S * 2.2)),
                                             mesh_filter(ENV + "torch_torch_0.mesh"), mesh_renderer(),
                                             collider("box", (0, 0.6, 0), (0.4, 0.6, 0.4)),
                                             light(0.0, (1.0, 0.7, 0.3), 0.09, 0.02)])


def gold_heap(pos, facing):
    a = math.radians(facing)
    side = (math.cos(a), -math.sin(a))
    x, y, z = pos
    return [static("GoldHeap", "coin_stack_large_coin_stack_large_0.mesh", pos, yaw(facing), (S * 1.6, S * 1.6, S * 1.6), col=collider()),
            static("GoldHeapChest", "chest_gold_chest_gold_0.mesh", (x + side[0] * 1.2, y, z + side[1] * 1.2), yaw(facing + 20), col=collider()),
            static("GoldHeapCoins", "coin_stack_medium_coin_stack_medium_0.mesh", (x - side[0] * 1.1, y, z - side[1] * 1.0), yaw(facing - 30))]


class HoardBuilder(MapBuilder):
    """The MapBuilder with the hoard's pieces."""

    def build(self, gates, y=0.0):
        rows = self.rows
        # The new pieces are cells MapBuilder sees as floor; tithe gates are doorways like G.
        objs = MapBuilder.build(self, gates, y)
        posts = list(gates.get("U", []))
        horns = list(gates.get("R", []))
        for r, row in enumerate(rows):
            for c, ch in enumerate(row):
                x, _, z = self.center(r, c, y)
                p = (x, y, z)
                if ch == "$":
                    facing, off = self.against_wall(r, c)
                    objs.append(strongbox((x + off[0], y, z + off[1]), facing))
                elif ch in "fd":
                    objs.append(molten_vent(p, (r * 3 + c) * 0.7 % 4.6, dormant=(ch == "d")))
                elif ch == "u":
                    objs.append(gilded_guard(self.t["mage"], (x, y + 0.3, z), self.rng.uniform(0, 360)))
                elif ch == "g":
                    objs.append(GameObject("LooseCoins", "LooseCoins", [transform((x + self.rng.uniform(-0.6, 0.6), y, z + self.rng.uniform(-0.6, 0.6)))]))
                elif ch == "j":
                    objs += gold_heap(p, self.rng.choice((0, 90, 180, 270)))
                elif ch == "k":
                    objs.append(brazier(p))
                elif ch == "v":
                    objs.append(vesper(self.t["mage"], (x, y + 0.3, z), 0))
                elif ch == "E":
                    objs.append(GameObject("MirrorSpawn", "MirrorSpawn", [transform((x, y + 0.3, z))]))
                elif ch in "123":
                    along_z = not self.solid(r, c - 1)
                    objs += doorway(p, along_z)
                    objs.append(gate(p, 90 if along_z else 0, gates[ch]))
                elif ch == "U":
                    facing, off = self.against_wall(r, c)
                    name, price = posts.pop(0)
                    objs.append(tithe_post((x + off[0], y, z + off[1]), facing, name, price))
                elif ch == "R":
                    facing, off = self.against_wall(r, c)
                    objs.append(tithe_horn((x + off[0], y, z + off[1]), facing, horns.pop(0)))
        assert not posts and not horns, "more tithe posts or horns named than placed"
        return objs


def gilded_guard(template, pos, facing):
    obj = skeleton_character(template, "Warrior", pos, facing)
    obj.name = "GildedGuard"
    obj.class_name = "SkeletonGildedGuard"
    obj.asset = GAMEOBJECTS + "Skeletons/SkeletonGildedGuard.gameobject"
    return obj


# The keys are with the guards; the strongboxes wait in the side rooms. Coin lies loose about.
COUNTING = [
    "#################",
    "#...#####...g...#",
    "#.P.#####.n...$.#",
    "#...........r...#",
    "##.######...g...#",
    "##.######.o...o.#",
    "#g..n..##...u...#",
    "#.o...o##.#####.#",
    "#..r...##.#####.#",
    "#$..g..##.n.....#",
    "####.####...m...#",
    "####.#######..###",
    "##.....w....g.###",
    "##.u......X...###",
    "#################",
]

# The mint: a lever by the start opens the vent hall; the stair is shut until the second lever.
MINT = [
    "#################",
    "#.P.#...........#",
    "#.L.G.f.f.f.f.f.#",
    "#.c.#.n.......r.#",
    "#####.f.f.f.f.f.#",
    "#g..........u...#",
    "#.#######.#######",
    "#.#.K...#.#.....#",
    "#.#.....#.H..X..#",
    "#.#.f.f.#.#.....#",
    "#.#..u..#.#######",
    "#....r....u..$..#",
    "#################",
]

# Three halls, three tithe gates: pay at the post, or sound the horn beside it and fight.
TITHE = [
    "###################",
    "#.....#.....#.....#",
    "#.P...#..n..#..r..#",
    "#.....1..u..2.....#",
    "#.c...#..g..#..u..#",
    "#.U.R.#.U.R.#.U.R.#",
    "#############3#####",
    "#########.........#",
    "#########.r..w..g.#",
    "#########....X....#",
    "###################",
]

# A round vault and nothing in it, until the heroes walk in: each meets their own reflection.
MIRROR = [
    "#############",
    "#####.X.#####",
    "###.......###",
    "##..o...o..##",
    "##.E.....E.##",
    "##....j....##",
    "##.E.....E.##",
    "##..o...o..##",
    "###.......###",
    "#####.P.#####",
    "#####...#####",
    "#############",
]

# Vesper's hall: braziers in the corners, molten grates in the floor, and her, counting.
THRONE = [
    "#################",
    "#######.X.#######",
    "#######...#######",
    "##k...........k##",
    "##..d.d.v.d.d..##",
    "##.............##",
    "##.o..d...d..o.##",
    "##.............##",
    "##..d.d...d.d..##",
    "##k...........k##",
    "######.....######",
    "######..P..######",
    "#################",
]

HOARD = [
    ("counting", COUNTING, 53, {}, 12),
    ("mint", MINT, 59, {"L": "MintGate", "G": "MintGate", "K": "StairGate", "H": "StairGate"}, 10),
    ("tithe", TITHE, 61, {"1": "Tithe1", "2": "Tithe2", "3": "Tithe3", "U": [("Tithe1", 40), ("Tithe2", 60), ("Tithe3", 80)],
                          "R": ["Tithe1", "Tithe2", "Tithe3"]}, 12),
    ("mirror", MIRROR, 67, {"X": "clear"}, 8),
    ("throne", THRONE, 71, {"X": "clear"}, 6),
]


def hoard_reachable(rows, gates):
    """Whether the exit can be reached from the start, opening gates only once what opens them
    (a lever, a seal, a tithe post) has been reached without them."""
    openers = {}
    for ch, target in gates.items():
        if ch in "LKSUR" and isinstance(target, str):
            openers.setdefault(target, set()).add(ch)
    tithe = {name for name, _ in gates.get("U", [])}
    shut = {ch: gates[ch] for ch in "GH123" if ch in gates}
    opened = set()
    start = find(rows, "P")
    while True:
        seen, todo = {start}, [start]
        while todo:
            r, c = todo.pop()
            for dr, dc in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                n = (r + dr, c + dc)
                if n in seen or not (0 <= n[0] < len(rows) and 0 <= n[1] < len(rows[0])):
                    continue
                ch = rows[n[0]][n[1]]
                if ch in "#~" or (ch in shut and shut[ch] not in opened):
                    continue
                seen.add(n)
                todo.append(n)
        got = set(opened)
        for (r, c) in seen:
            ch = rows[r][c]
            if ch in "LK" and ch in gates:
                got.add(gates[ch])
        posts = [(r, c) for r, row in enumerate(rows) for c, ch in enumerate(row) if ch == "U"]
        for i, cell in enumerate(posts):
            if cell in seen:
                got.add(gates["U"][i][0])
        if got == opened:
            return find(rows, "X") in seen
        opened = got


def write_hoard_assets(templates):
    """Only what the hoard adds: its dressing pieces, the gilded guard, Vesper and her daggers,
    and the reflections of the Mirror Vault. New files are written in the old resource format;
    run the editor's --migrate-assets once after (the hoard command prints how)."""
    folder = os.path.join(ROOT, "GameObjects", "Dressing")
    for name, model, solid, shadows in HOARD_DRESSING:
        comps = [transform((0, 0, 0), scale=(S, S, S)), mesh_filter(ENV + "%s_%s_0.mesh" % (model, model)),
                 mesh_renderer(shadows=1 if shadows else 0)]
        obj = fit_colliders([GameObject(name, "StaticModel", comps + [collider("box")])])[0] if solid else GameObject(name, "Item", comps)
        keep_asset(os.path.join(folder, name + ".gameobject"), obj)
    skel = os.path.join(ROOT, "GameObjects", "Skeletons")
    copy_asset(os.path.join(skel, "SkeletonWarrior.gameobject"), os.path.join(skel, "SkeletonGildedGuard.gameobject"),
               "SkeletonGildedGuard", "SkeletonGildedGuard")
    chars = os.path.join(ROOT, "GameObjects", "Characters")
    obj = vesper(templates["mage"], (0, 0, 0), 0)
    obj.asset = ""
    keep_asset(os.path.join(chars, "Vesper.gameobject"), obj)
    keep_asset(os.path.join(chars, "VesperDagger.gameobject"),
               GameObject("VesperDagger", "Item", [transform((0, 0, 0)), mesh_filter("[assets]/Models/Characters/Objects/dagger_dagger_0.mesh"),
                                                   mesh_renderer("[assets]/Models/Characters/Objects/dagger_0.material", shadows=0)]))
    # The imported dagger material came without a shader: the rogue's palette, lit like the
    # other carried weapons. Edited in place, so its asset id stays.
    mat_path = os.path.join(ROOT, "Models", "Characters", "Objects", "dagger_0.material")
    with open(mat_path) as f:
        mat = json.load(f)
    with open(os.path.join(ROOT, "Models", "Characters", "Objects", "axe_1handed_0.material")) as f:
        shader = json.load(f)["material"]["shader"]
    with open(os.path.join(ROOT, "Models", "Characters", "RogueHooded", "RogueHooded_0.material")) as f:
        albedo = json.load(f)["material"]["textures"]
    mat["material"]["shader"] = shader
    mat["material"]["textures"] = albedo
    with open(mat_path, "w", newline="\n") as f:
        json.dump(mat, f, indent=4)
    # A reflection of each hero: their asset, under a class of the dead (mirror.wren).
    for hero in ("Barbarian", "Archer", "Wizard", "Highlander", "Necromancer"):
        copy_asset(os.path.join(chars, hero + ".gameobject"), os.path.join(chars, "Reflection" + hero + ".gameobject"),
                   "Reflection" + hero, "Reflection" + hero)


def keep_asset(path, obj):
    """Writes a new .gameobject in the old format, or updates one already migrated (keeping its id
    and tuned property values)."""
    if os.path.exists(path):
        with open(path) as f:
            old = json.load(f)
        obj.properties = old["gameobject"].get("properties", [])
        if "meta" in old:
            ar = Archive()
            out = {"meta": old["meta"], "gameobject": ar.game_object(obj, 0)}
            with open(path, "w", newline="\n") as f:
                json.dump(out, f, indent=4)
            print("updated", os.path.relpath(path, ROOT))
            return
    save_prefab(path, obj)


def copy_asset(src, dst, name, class_name):
    """A .gameobject that is another one under a new name and class, without its tuned values
    (the new class has its own defaults), and with an asset id of its own."""
    import uuid
    with open(src) as f:
        doc = json.load(f)
    keep = None
    if os.path.exists(dst):
        with open(dst) as f:
            keep = json.load(f).get("meta", {}).get("uuid")
    doc["gameobject"]["name"] = name
    doc["gameobject"]["className"] = class_name
    doc["gameobject"]["properties"] = []
    if "meta" in doc:
        doc["meta"] = dict(doc["meta"], uuid=keep or str(uuid.uuid4()))
    with open(dst, "w", newline="\n") as f:
        json.dump(doc, f, indent=4)
    print("wrote", os.path.relpath(dst, ROOT))


def build_hoard(templates):
    folder = os.path.join(ROOT, "Scenes", "Hoard")
    os.makedirs(folder, exist_ok=True)
    scenes = []
    for name, rows, seed, gates, torches in HOARD:
        assert len({len(r) for r in rows}) == 1, name + ": rows differ in length"
        assert hoard_reachable(rows, gates), name + ": no way from the start to the exit"
        builder = HoardBuilder(rows, seed, templates, floors=HOARD_FLOORS, torch_color=HOARD_TORCH, torches=torches)
        builder.dress = True
        objs = builder.build(gates)
        if name == "throne":
            objs.append(lantern(builder.center(*find(rows, "P"))))
        save_scene(os.path.join(folder, name + ".scene"), add_sounds(fit_colliders(objs)))
        scenes.append("[assets]/Scenes/Hoard/%s.scene" % name)
    return scenes


def read_templates():
    """The player and mage the generated levels clone, read from the hall (which is not changed)."""
    hall = load_scene(os.path.join(ROOT, "main.scene"))
    return {
        "player": next(o for o in hall if o.class_name == "Player"),
        "mage": next(o for o in hall if o.class_name == "SkeletonMage"),
    }


# Meshes whose shape a box would get wrong: L-shaped corners, doorways (their opening), stairs
# (their steps). Their colliders are their own triangles; every other mesh gets a fitted box.
EXACT_MESHES = ("wall_corner", "barrier_corner", "wall_doorway", "stairs")
FIT_SKIP = ("Exit", "Merchant")  # triggers, and a character with its own capsule


def fit_colliders(objs):
    """Every collider on an object with a mesh is sized from that mesh by the engine (fitToMesh),
    so it always matches what's drawn, at the object's scale."""
    for o in objs:
        comps = dict(o.components)
        col, mf = comps.get("Collider"), comps.get("MeshFilter")
        if col is None or not mf or not mf.get("meshes") or o.class_name in FIT_SKIP:
            continue
        mesh = mf["meshes"][0].get("filename", "").split("/")[-1]
        # A door leaf moves on its own, and a body with a RigidBody can't be concave: both boxes.
        exact = (mesh.startswith(EXACT_MESHES) and "_door_" not in mesh
                 and "RigidBody" not in comps and o.class_name != "Gate")
        col["shape"] = {"value0": 4 if exact else 1}
        col["isConcave"] = exact
        col["center"] = v3(0, 0, 0)
        col["scale"] = v3(1, 1, 1)
        col["mesh"] = {"storage": 0}
        col["fitToMesh"] = True
    return objs


def main():
    write_prefabs()

    hall_path = os.path.join(ROOT, "main.scene")
    hall = load_scene(hall_path)
    templates = {
        "player": next(o for o in hall if o.class_name == "Player"),
        "mage": next(o for o in hall if o.class_name == "SkeletonMage"),
    }
    write_gameobject_assets(templates)
    save_scene(hall_path, add_sounds(fit_colliders(patch_hall(hall))))

    os.makedirs(os.path.join(ROOT, "Scenes"), exist_ok=True)
    crypt = build_crypt(templates)
    save_scene(os.path.join(ROOT, "Scenes", "crypt.scene"), add_sounds(fit_colliders(crypt)))
    sanctum = build_sanctum(templates)
    aerie = build_aerie(templates)
    vaults = build_vaults(templates)
    deep = build_deep(templates)
    training = build_training(templates)

    resave(["[assets]/main.scene", "[assets]/Scenes/crypt.scene", sanctum, aerie] + vaults + deep + training)


def resave(scenes):
    """Loads and saves each scene in the editor, which adds each object's world bounds
    ("bounds" for meshes, "colliderBounds" for collision) so the layout can be checked from the files."""
    import subprocess
    # GAUNTLET_EDITOR names another build's editor (a worktree without its own build).
    exe = os.environ.get("GAUNTLET_EDITOR") or os.path.join(ROOT, "..", "..", "out", "build", "windows", "Release", "GauntletEditor.exe")
    if not os.path.exists(exe):
        print("skipped bounds: build the editor first")
        return
    for scene in scenes:  # one process per scene, so entity ids never clash
        path = os.path.join(ROOT, scene.replace("[assets]/", ""))
        with open(path, "rb") as f:
            before = f.read()
        r = subprocess.run([exe, os.path.join(ROOT, "..", "GildedSin.project"), "--resave", scene], cwd=os.path.join(ROOT, ".."), capture_output=True, text=True)
        with open(path, "rb") as f:
            after = f.read()
        # A script that fails to compile leaves the scene's objects unknown, and the editor then
        # saves an empty scene: keep the generated file and show why.
        if b'"gameObjects": []' in after and b'"gameObjects": []' not in before:
            with open(path, "wb") as f:
                f.write(before)
            errors = [l for l in (r.stdout + r.stderr).splitlines() if "Error" in l][:6]
            print("FAILED to resave (kept the generated file)", scene, *errors, sep="\n  ")
            continue
        print("resaved" if r.returncode == 0 else "FAILED to resave", scene)


if __name__ == "__main__":
    import sys
    if sys.argv[1:] == ["training"]:
        resave(build_training(read_templates()))
    elif sys.argv[1:] == ["necromancer"]:
        # Only the necromancer: her assets and her training room. Then, from demo/, migrate the
        # new assets to asset ids (GauntletEditor GildedSin.project --migrate-assets).
        write_necromancer_assets()
        resave(build_training(read_templates(), only=["necromancer"]))
    elif sys.argv[1:] == ["vaults"]:
        resave(build_vaults(read_templates()))
    elif sys.argv[1:] == ["deep"]:
        templates = read_templates()
        write_prefabs()
        write_gameobject_assets(templates)
        crypt = build_crypt(templates)
        save_scene(os.path.join(ROOT, "Scenes", "crypt.scene"), add_sounds(fit_colliders(crypt)))
        resave(["[assets]/Scenes/crypt.scene", build_sanctum(templates), build_aerie(templates)] + build_deep(templates))
    elif sys.argv[1:] == ["hoard"]:
        # Only Vesper's Hoard: its assets and its five levels. Then, from demo/, migrate the new
        # assets to asset ids and resave the scenes (see resave):
        #   GauntletEditor GildedSin.project --migrate-assets
        templates = read_templates()
        write_hoard_assets(templates)
        resave(build_hoard(templates))
    elif sys.argv[1:] == ["boss"]:
        templates = read_templates()
        write_boss_assets(templates)
        resave([build_sanctum(templates), build_aerie(templates)])
    else:
        main()
