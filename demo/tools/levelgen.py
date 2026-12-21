"""Builds the Dungeon demo's levels and the prefabs the gameplay scripts spawn.

    python demo/tools/levelgen.py

- Writes small prefabs (chest lid, coin, potion, lever handle, skeleton weapons).
- Adds interactables and torches to the hand-made hall (main.scene). Running it again
  replaces what it added before, so the script can be re-run safely.
- Generates the crypt and the sanctum from ASCII maps (one character = a 4x4 m cell).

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


def light(intensity=6.0, color=(1.0, 0.42, 0.24), linear=0.2, quadratic=0.06):
    return ("Light", {"intensity": float(intensity), "constant": 1.0, "linear": float(linear),
                      "quadratic": float(quadratic), "cutoff": 0.0, "outerCutoff": 0.0, "color": v3(*color)})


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
    if class_name.startswith("Skeleton"):
        return "Enemies"
    if class_name in ("Player", "Chest", "Lever", "Gate", "Seal", "Exit"):
        return "Gameplay"
    if class_name in ("Torch", "LightSource") or name == "GenTorchMount":
        return "Lights"
    if class_name in ("LavaGlow", "InvisibleCollider") or name.startswith("Lava"):
        return "Level/Lava"
    if name.startswith("FloorTile"):
        return "Level/Floors"
    if class_name == "WallCap" or name in ("Wall", "WallArched", "Pillar", "GenDoorway", "GenCap"):
        return "Level/Walls"
    return "Props"


def prop(name, x=0.0, text=""):
    return {"name": name, "value": {"x": float(x), "y": 0.0, "z": 0.0, "w": 0.0}, "text": text}


def go_from_json(g):
    comps = [(c.get("polymorphic_name"), c["ptr_wrapper"].get("data", {})) for c in g["components"]]
    obj = GameObject(g["name"], g["className"], comps, g.get("asset", ""), g.get("properties", []))
    obj.raw = g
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


AMBIENCE = "[assets]/Audio/Music/dungeon_ambience.ogg"


def sound_source(name, pos, clip, volume=1.0, pitch=1.0, spatial=True, min_distance=2.0, max_distance=20.0):
    """An object that only plays a sound: an ambience bed (spatial off) or a positioned loop."""
    return GameObject(name, "SoundSource", [transform(pos), ("AudioSource", {
        "clip": clip, "volume": float(volume), "pitch": float(pitch), "loop": True, "playOnStart": True,
        "spatial": spatial, "minDistance": float(min_distance), "maxDistance": float(max_distance)})])


def add_sounds(objs):
    """The level's ambience over the player's start and, over each lava pit, a low rumble."""
    if any(o.class_name == "SoundSource" for o in objs):
        return objs
    start = next(dict(o.components)["Transform"]["position"] for o in objs if o.class_name == "Player")
    out = objs + [sound_source("Ambience", (start["x"], start["y"] + 2.0, start["z"]), AMBIENCE, 0.5, spatial=False)]
    for o in objs:
        if o.class_name == "LavaGlow":
            p = dict(o.components)["Transform"]["position"]
            out.append(sound_source("LavaRumble", (p["x"], p["y"], p["z"]), AMBIENCE, 0.5, 0.55, True, 1.5, 9.0))
    return out


def invisible_box(pos, half, rot=(0, 0, 0, 1)):
    return GameObject("InvisibleCollider", "InvisibleCollider",
                      [transform(pos, rot), collider("box", (0, 0, 0), half)])


def torch(pos, facing):
    """A wall torch whose base sits at pos on the wall face, pointing along facing (deg)."""
    q = yaw(facing)
    out = []
    mount = static("GenTorchMount", "torch_mounted_torch_mounted_0.mesh", pos, q)
    mount.components[2] = mesh_renderer(shadows=0)  # it sits inside its own light
    out.append(mount)
    a = math.radians(facing)
    flame = (pos[0] + math.sin(a) * 0.5, pos[1] + 0.75, pos[2] + math.cos(a) * 0.5)
    out.append(GameObject("Torch", "Torch", [transform(flame), light(5.5)], GAMEOBJECTS + "Props/Torch.gameobject"))
    return out


def chest(pos, facing, potion=False):
    return GameObject("Chest", "Chest", [transform(pos, yaw(facing), (S, S, S)),
                                         mesh_filter(ENV + "chest_chest_0.mesh"), mesh_renderer(),
                                         collider("box", (0, 0.45, 0), (0.8, 0.45, 0.6))],
                      GAMEOBJECTS + "Props/Chest.gameobject", [prop("hasPotion", 1)] if potion else [])


def lever(pos, facing, target):
    return GameObject("Lever:" + target, "Lever", [transform(pos, yaw(facing), (0.008, 0.006, 0.008)),
                                                   mesh_filter(ENV + "column_column_0.mesh"), mesh_renderer(),
                                                   collider("box", (0, 0.45, 0), (0.3, 0.45, 0.3))])


def gate(pos, facing, name, leaf="wall_doorway_wall_doorway_door_1.mesh"):
    # The leaf is a child node of the doorway mesh: Z-up, metres, hinge offset baked in its matrix.
    q = qmul(yaw(facing), pitch(-90))
    return GameObject(name, "Gate", [transform(pos, q, (1, 1, 1)), mesh_filter(ENV + leaf), mesh_renderer(),
                                     collider("box", (0, 0, 2.0), (1.0, 0.3, 2.0))])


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
                                                       light(7.0, (0.55, 0.3, 1.0), 0.25, 0.08)]))
    return out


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
    }[kind]
    anims = {
        "Mage": ["Idle_41", "Walking_B_90", "Hit_A_39", "Death_A_25", "1H_Ranged_Shoot_8", "Cheer_24"],
        "Minion": ["Idle_41", "Walking_D_Skeletons_93", "Hit_A_39", "Death_A_25", "1H_Melee_Attack_Chop_1", "Cheer_24",
                   "Running_A_54", "1H_Melee_Attack_Slice_Diagonal_3"],
        "Warrior": ["Idle_41", "Walking_D_Skeletons_93", "Hit_B_40", "Death_A_25", "1H_Melee_Attack_Chop_1", "Cheer_24",
                    "Running_A_54", "1H_Melee_Attack_Slice_Diagonal_3"],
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
    for kind in ("Minion", "Warrior"):
        write_material("Models/Skeletons/Skeleton_%s/Skeleton_%s_0.material" % (kind, kind), "SkinnedSimpleLit.shader", skel_tex)
    for name in ("Skeleton_Axe_0", "Skeleton_Blade_0", "Skeleton_Shield_Large_A_0"):
        write_material("Models/Skeletons/Objects/%s.material" % name, "GlowSimpleLit.shader", skel_tex)
    write_material("Models/Characters/Objects/sword_1handed_0.material", "GlowSimpleLit.shader",
                   "[assets]/Models/Characters/Textures/knight_texture.texture")


def write_gameobject_assets(templates):
    """The .gameobject assets the levels' skeletons, chests and torches are made from.
    Values tuned on these in the editor apply to every object that doesn't set its own."""
    for kind in ("Mage", "Minion", "Warrior"):
        obj = skeleton_character(templates["mage"], kind, (0, 0, 0), 0)
        obj.name = "Skeleton" + kind
        obj.asset = ""
        keep_values(obj, os.path.join(ROOT, "GameObjects", "Skeletons", obj.name + ".gameobject"))
    props = os.path.join(ROOT, "GameObjects", "Props")
    obj = chest((0, 0, 0), 0)
    obj.asset = ""
    fit_colliders([obj])
    keep_values(obj, os.path.join(props, "Chest.gameobject"))
    obj = torch((0, 0, 0), 0)[1]
    obj.asset = ""
    keep_values(obj, os.path.join(props, "Torch.gameobject"))


def keep_values(obj, path):
    # Values tuned in the editor survive regenerating the asset.
    if os.path.exists(path):
        with open(path) as f:
            old = json.load(f)["gameobject"]
        obj.properties = old.get("properties", [])
    save_prefab(path, obj)


def write_prefabs():
    write_materials()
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

    def __init__(self, rows, seed, templates):
        self.rows = [r.ljust(max(len(x) for x in rows), "#") for r in rows]
        self.rng = random.Random(seed)
        self.t = templates
        self.objs = []

    def solid(self, r, c):
        if r < 0 or c < 0 or r >= len(self.rows) or c >= len(self.rows[0]):
            return True
        return self.rows[r][c] == "#"

    def center(self, r, c, y=0.0):
        return (c * self.CELL, y, r * self.CELL)

    def build(self, gates, y=0.0):
        rng = self.rng
        wall_meshes = ["wall_wall_0.mesh"] * 6 + ["wall_cracked_wall_cracked_0.mesh", "wall_arched_wall_arched_0.mesh"]
        floor_meshes = ["floor_tile_large_floor_tile_large_0.mesh"] * 5 + ["floor_tile_large_rocks_floor_tile_large_rocks_0.mesh"]
        vertices = {}
        torch_slots = []

        for r, row in enumerate(self.rows):
            for c, ch in enumerate(row):
                if ch == "#":
                    continue
                x, _, z = self.center(r, c, y)
                mesh = rng.choice(floor_meshes)
                if ch == "~":
                    lava = lambda rr, cc: 0 <= rr < len(self.rows) and 0 <= cc < len(self.rows[0]) and self.rows[rr][cc] == "~"
                    sides = [(dc, dr) for dr, dc in ((-1, 0), (1, 0), (0, -1), (0, 1)) if not lava(r + dr, c + dc)]
                    self.objs += lava_pit((x, y, z), sides)
                else:
                    self.objs.append(floor((x, y, z), mesh))

                # Walls on every edge that faces a solid cell. Wall meshes are 1 m thick and centred
                # on the cell boundary.
                for dr, dc, along_z, facing in ((-1, 0, False, 0), (1, 0, False, 180), (0, -1, True, 90), (0, 1, True, -90)):
                    if not self.solid(r + dr, c + dc):
                        continue
                    wx = x + dc * self.CELL * 0.5
                    wz = z + dr * self.CELL * 0.5
                    # A wall that would hide floor behind it (on the far side from the camera)
                    # becomes a barrier: every camera-side wall, side walls of a solid cell with
                    # floor right behind it, and far walls with floor up to two cells behind.
                    mesh = "wall_wall_0.mesh" if dr == -1 else rng.choice(wall_meshes)
                    reach = {-1: (), 0: (1,), 1: (1, 2)}[dr]
                    low = dr == -1 or any(not self.solid(r + dr + k, c + dc) for k in reach)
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
            if self.rows[cell[0]][cell[1]] in "GHX":
                continue
            if all((pos[0] - u[0]) ** 2 + (pos[2] - u[2]) ** 2 > 7.5 ** 2 for u in used):
                used.append(pos)
                self.objs += torch(pos, facing)
            if len(used) >= 14:
                break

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
                elif ch == "w":
                    self.objs.append(skeleton_character(self.t["mage"], "Warrior", (x, y + 0.3, z), 180))
                elif ch in "cC":
                    facing, off = self.against_wall(r, c)
                    self.objs.append(chest((x + off[0], y, z + off[1]), facing, potion=(ch == "c")))
                elif ch == "L":
                    facing, off = self.against_wall(r, c)
                    self.objs.append(lever((x + off[0], y, z + off[1]), facing, gates["L"]))
                elif ch == "S":
                    self.objs.append(seal(p, gates["S"]))
                elif ch in "GH":
                    along_z = not self.solid(r, c - 1)  # passage runs along x -> doorway spans z
                    self.objs += doorway(p, along_z)
                    self.objs.append(gate(p, 90 if along_z else 0, gates[ch]))
                elif ch == "X":
                    self.objs += exit_marker(p, needs_clear=gates.get("X") == "clear")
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
                elif ch == "b":
                    self.objs.append(static("Barrel", "barrel_large_barrel_large_0.mesh", jitter[:1] + (y,) + jitter[2:],
                                            col=collider("capsule", (0, 1, 0), (1, 1, 1), 0.5, 0.5)))
        return self.objs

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


CRYPT = [
    "#############",
    "#...#########",
    "#.P.#.......#",
    "#.C...S.m.S.#",
    "#...#.......#",
    "##.##.n.....#",
    "##.##.S..m..#",
    "#...#####H###",
    "#.n.#...n..##",
    "#.c.#..X...##",
    "#...#......##",
    "#############",
]

SANCTUM = [
    "#############",
    "#####...#####",
    "#####.X.#####",
    "##.........##",
    "##.w.o.o.w.##",
    "##.m.....m.##",
    "##.o~.n.~o.##",
    "##..~.n.~..##",
    "######G######",
    "#..L#...#...#",
    "#.n.....P.c.#",
    "#############",
]


# Meshes whose shape a box would get wrong: L-shaped corners, doorways (their opening), stairs
# (their steps). Their colliders are their own triangles; every other mesh gets a fitted box.
EXACT_MESHES = ("wall_corner", "barrier_corner", "wall_doorway", "stairs")
FIT_SKIP = ("Exit",)  # triggers, not solid shapes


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
    crypt = MapBuilder(CRYPT, 7, templates).build({"S": "GateB", "H": "GateB"})
    save_scene(os.path.join(ROOT, "Scenes", "crypt.scene"), add_sounds(fit_colliders(crypt)))
    sanctum = MapBuilder(SANCTUM, 11, templates).build({"L": "GateC", "G": "GateC", "X": "clear"})
    save_scene(os.path.join(ROOT, "Scenes", "sanctum.scene"), add_sounds(fit_colliders(sanctum)))

    resave(["[assets]/main.scene", "[assets]/Scenes/crypt.scene", "[assets]/Scenes/sanctum.scene"])


def resave(scenes):
    """Loads and saves each scene in the editor, which adds each object's world bounds
    ("bounds" for meshes, "colliderBounds" for collision) so the layout can be checked from the files."""
    import subprocess
    exe = os.path.join(ROOT, "..", "..", "out", "build", "windows", "Release", "GauntletEditor.exe")
    if not os.path.exists(exe):
        print("skipped bounds: build the editor first")
        return
    for scene in scenes:  # one process per scene, so entity ids never clash
        r = subprocess.run([exe, os.path.join(ROOT, "..", "Dungeon.project"), "--resave", scene], cwd=os.path.join(ROOT, ".."), capture_output=True, text=True)
        print("resaved" if r.returncode == 0 else "FAILED to resave", scene)


if __name__ == "__main__":
    main()
