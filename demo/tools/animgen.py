"""Authors animation clips for Gilded Sin's rigs as JSON .animation files.

A clip is written as poses over time: each pose starts from a frame of one of the rig's own
clips and turns bones about the character's axes (x: its left, y: up, z: its front), about
each bone's own joint, so "upperarm.l about z by -60" lifts the left arm out to the side
whatever the arm's own axes are. Poses in between are blended with eased slerps, and the
clip is baked at 30 keys a second for every channel the rig's clips animate.

    python animgen.py demon            writes the Gilded Sin's clips (Vesper's demon stage)
    python animgen.py demon --preview  also draws each one as stick figures, front and side,
                                       into tools/out/<clip>.png (to check a pose reads)

The clips are plain JSON with stable ids (uuid5 of their path), so rerunning rewrites them
in place and every reference to them stays good.
"""
import json
import math
import os
import struct
import sys
import uuid
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ASSETS = os.path.normpath(os.path.join(HERE, "..", "assets"))
FPS = 30


# --- Quaternions (x, y, z, w) and vectors ---------------------------------------------------

def qmul(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by,
            aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw,
            aw * bw - ax * bx - ay * by - az * bz)


def qinv(q):
    return (-q[0], -q[1], -q[2], q[3])


def qnorm(q):
    n = math.sqrt(sum(c * c for c in q)) or 1
    return tuple(c / n for c in q)


def qaxis(axis, deg):
    x, y, z = axis
    n = math.sqrt(x * x + y * y + z * z)
    h = math.radians(deg) / 2
    s = math.sin(h) / n
    return (x * s, y * s, z * s, math.cos(h))


def qrot(q, v):
    p = qmul(qmul(q, (v[0], v[1], v[2], 0)), qinv(q))
    return p[:3]


def slerp(a, b, t):
    d = sum(x * y for x, y in zip(a, b))
    if d < 0:
        b = tuple(-c for c in b)
        d = -d
    if d > 0.9995:
        return qnorm(tuple(x + (y - x) * t for x, y in zip(a, b)))
    th = math.acos(min(1, d))
    s = math.sin(th)
    wa = math.sin((1 - t) * th) / s
    wb = math.sin(t * th) / s
    return tuple(wa * x + wb * y for x, y in zip(a, b))


def lerp3(a, b, t):
    return tuple(x + (y - x) * t for x, y in zip(a, b))


def ease(t):
    return t * t * (3 - 2 * t)


AXES = {"x": (1, 0, 0), "y": (0, 1, 0), "z": (0, 0, 1)}


# --- Rigs and their clips -------------------------------------------------------------------

class Rig:
    def __init__(self, folder, prefix):
        self.folder = os.path.join(ASSETS, folder)
        self.prefix = prefix
        self.path = "[assets]/" + folder.replace("\\", "/") + "/"
        sk = load(os.path.join(self.folder, prefix + "0.skeleton"))["skeleton"]
        self.bones = sk["bones"]
        self.parent = {b["name"]: b["parent"] for b in self.bones}
        self.rest = {}
        for b in self.bones:
            m = b["local"]
            self.rest[b["name"]] = (tuple(m[12:15]), mat_quat(m), (1, 1, 1))
        # Parents before children.
        self.order = []
        seen = set()

        def visit(n):
            if n in seen or n not in self.parent:
                return
            p = self.parent[n]
            if p in self.parent:
                visit(p)
            seen.add(n)
            self.order.append(n)
        for b in self.bones:
            visit(b["name"])
        self.clips = {}

    def clip(self, name):
        if name not in self.clips:
            data = load(os.path.join(self.folder, self.prefix + name + ".animation"))["animation"]
            self.clips[name] = Clip(data)
        return self.clips[name]

    # The rig's pose (bone -> (position, rotation, scale), local) at a time of one of its clips.
    def sample(self, clip, seconds):
        c = self.clip(clip)
        pose = dict(self.rest)
        for n in c.channels:
            pose[n] = c.at(n, seconds * c.tps)
        return pose

    # Model-space rotations and positions of every bone in a pose.
    def globals(self, pose):
        rot = {}
        pos = {}
        for n in self.order:
            p, q, _ = pose[n]
            par = self.parent[n]
            if par in rot:
                rot[n] = qmul(rot[par], q)
                pos[n] = tuple(a + b for a, b in zip(pos[par], qrot(rot[par], p)))
            else:
                rot[n] = q
                pos[n] = p
        return pos, rot


def mat_quat(m):
    # Column-major 4x4: m[c*4 + r].
    def e(r, c):
        return m[c * 4 + r]
    sx = math.sqrt(e(0, 0) ** 2 + e(1, 0) ** 2 + e(2, 0) ** 2) or 1
    sy = math.sqrt(e(0, 1) ** 2 + e(1, 1) ** 2 + e(2, 1) ** 2) or 1
    sz = math.sqrt(e(0, 2) ** 2 + e(1, 2) ** 2 + e(2, 2) ** 2) or 1
    r = [[e(i, 0) / sx, e(i, 1) / sy, e(i, 2) / sz] for i in range(3)]
    tr = r[0][0] + r[1][1] + r[2][2]
    if tr > 0:
        s = math.sqrt(tr + 1) * 2
        return qnorm(((r[2][1] - r[1][2]) / s, (r[0][2] - r[2][0]) / s, (r[1][0] - r[0][1]) / s, s / 4))
    if r[0][0] > r[1][1] and r[0][0] > r[2][2]:
        s = math.sqrt(1 + r[0][0] - r[1][1] - r[2][2]) * 2
        return qnorm((s / 4, (r[0][1] + r[1][0]) / s, (r[0][2] + r[2][0]) / s, (r[2][1] - r[1][2]) / s))
    if r[1][1] > r[2][2]:
        s = math.sqrt(1 + r[1][1] - r[0][0] - r[2][2]) * 2
        return qnorm(((r[0][1] + r[1][0]) / s, s / 4, (r[1][2] + r[2][1]) / s, (r[0][2] - r[2][0]) / s))
    s = math.sqrt(1 + r[2][2] - r[0][0] - r[1][1]) * 2
    return qnorm(((r[0][2] + r[2][0]) / s, (r[1][2] + r[2][1]) / s, s / 4, (r[1][0] - r[0][1]) / s))


class Clip:
    def __init__(self, data):
        self.duration = data["duration"]
        self.tps = data.get("ticksPerSecond") or 30
        self.channels = data["channels"]

    def at(self, name, tick):
        c = self.channels[name]
        tick = max(0, min(self.duration, tick))
        return (key(c["position"], tick, False), key(c["rotation"], tick, True), key(c["scale"], tick, False))


def key(keys, tick, rot):
    if len(keys) == 1 or tick <= keys[0][0]:
        return tuple(keys[0][1:])
    for a, b in zip(keys, keys[1:]):
        if a[0] <= tick <= b[0]:
            t = (tick - a[0]) / ((b[0] - a[0]) or 1)
            return slerp(tuple(a[1:]), tuple(b[1:]), t) if rot else lerp3(a[1:], b[1:], t)
    return tuple(keys[-1][1:])


# --- Poses ----------------------------------------------------------------------------------

class Pose:
    """A frame of a source clip, with bones turned about the character's axes and the hips
    moved. turns: {bone: [(axis, degrees), ...]} applied in order; lift: hips offset in model
    space (metres)."""

    def __init__(self, clip, at=0.0, turns=None, lift=(0, 0, 0)):
        self.clip = clip
        self.at = at
        self.turns = turns or {}
        self.lift = lift

    def plus(self, turns=None, lift=(0, 0, 0), at=None):
        t = {k: list(v) for k, v in self.turns.items()}
        for k, v in (turns or {}).items():
            t.setdefault(k, []).extend(v)
        return Pose(self.clip, self.at if at is None else at, t, lift3(self.lift, lift))

    def build(self, rig):
        pose = rig.sample(self.clip, self.at)
        if self.lift != (0, 0, 0):
            p, q, s = pose["hips"]
            # The hips' parents carry no rotation in these rigs: model space is their space.
            pose["hips"] = (tuple(a + b for a, b in zip(p, self.lift)), q, s)
        if not self.turns:
            return pose
        rot = {}
        for n in rig.order:
            p, q, s = pose[n]
            par = rig.parent[n]
            parent = rot.get(par, (0, 0, 0, 1))
            if n in self.turns:
                # local' = parent^-1 * W * parent * local: a model-space turn about this joint.
                w = (0, 0, 0, 1)
                for axis, deg in self.turns[n]:
                    w = qmul(qaxis(AXES[axis], deg), w)
                q = qnorm(qmul(qmul(qmul(qinv(parent), w), parent), q))
                pose[n] = (p, q, s)
            rot[n] = qmul(parent, q)
        return pose


def lift3(a, b):
    return tuple(x + y for x, y in zip(a, b))


def blend(a, b, t):
    out = {}
    for n in a:
        pa, qa, sa = a[n]
        pb, qb, sb = b.get(n, a[n])
        out[n] = (lerp3(pa, pb, t), slerp(qa, qb, t), lerp3(sa, sb, t))
    return out


class Authored:
    """A clip made of (seconds, Pose or callable(seconds) -> Pose) keys, eased between."""

    def __init__(self, name, length, keys, loop=False, events=None):
        self.name = name
        self.length = length
        self.keys = keys
        self.loop = loop
        self.events = events or []

    def pose_at(self, rig, t):
        def get(k, t):
            pose = k[1](t) if callable(k[1]) else k[1]
            return pose.build(rig)
        keys = self.keys
        if t <= keys[0][0]:
            return get(keys[0], t)
        for a, b in zip(keys, keys[1:]):
            if a[0] <= t <= b[0]:
                u = (t - a[0]) / ((b[0] - a[0]) or 1)
                shape = b[2] if len(b) > 2 else ease
                return blend(get(a, t), get(b, t), shape(u))
        return get(keys[-1], t)

    def bake(self, rig, channels):
        ticks = int(round(self.length * FPS))
        frames = [self.pose_at(rig, i / FPS) for i in range(ticks + 1)]
        if self.loop:
            frames[-1] = frames[0]
        out = {}
        for n in channels:
            pos, rot, scl = [], [], []
            last = None
            for i, f in enumerate(frames):
                p, q, s = f[n]
                if last is not None:
                    # Keep each rotation in the hemisphere of the one before (no flips).
                    if sum(x * y for x, y in zip(q, last)) < 0:
                        q = tuple(-c for c in q)
                last = q
                pos.append([i] + [r(v) for v in p])
                rot.append([i] + [r(v) for v in q])
                scl.append([i] + [r(v) for v in s])
            out[n] = {"position": squash(pos), "rotation": squash(rot), "scale": squash(scl)}
        return {"name": self.name, "duration": ticks, "ticksPerSecond": FPS,
                "events": [{"time": e[0], "name": e[1]} for e in self.events], "channels": out}


def r(v):
    return float("%.7g" % v)


def squash(keys):
    """Drops keys a straight line between their neighbours already gives."""
    if len(keys) <= 2:
        return keys
    out = [keys[0]]
    for i in range(1, len(keys) - 1):
        a, b, c = out[-1], keys[i], keys[i + 1]
        t = (b[0] - a[0]) / (c[0] - a[0])
        if any(abs(a[j] + (c[j] - a[j]) * t - b[j]) > 1e-4 for j in range(1, len(b))):
            out.append(b)
    out.append(keys[-1])
    if all(k[1:] == out[0][1:] for k in out):
        return [out[0], [out[-1][0]] + out[0][1:]]
    return out


def write_clip(rig, clip, events_format=None):
    channels = sorted(rig.clip("Idle_1").channels.keys())
    data = clip.bake(rig, channels)
    path = os.path.join(rig.folder, rig.prefix + clip.name + ".animation")
    asset_path = rig.path + rig.prefix + clip.name + ".animation"
    doc = {"meta": {"format": 2, "uuid": str(uuid.uuid5(uuid.NAMESPACE_URL, "gauntlet:" + asset_path)),
                    "type": "Animation", "version": 1},
           "animation": data}
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(dump(doc))
    print("wrote", os.path.relpath(path, ASSETS), "(%d ticks)" % data["duration"])
    return path


def dump(doc):
    """JSON in the layout the engine writes: one key per line as a number array."""
    text = json.dumps(doc, indent=4)
    out = []
    lines = text.split("\n")
    i = 0
    while i < len(lines):
        line = lines[i]
        # Collapse arrays of numbers ("[" then numbers then "]") onto one line.
        if line.rstrip().endswith("[") and i + 1 < len(lines):
            j = i + 1
            nums = []
            while j < len(lines) and is_num(lines[j].strip().rstrip(",")):
                nums.append(lines[j].strip().rstrip(","))
                j += 1
            if nums and j < len(lines) and lines[j].strip().startswith("]"):
                out.append(line.rstrip() + ", ".join(nums) + lines[j].strip())
                i = j + 1
                continue
        out.append(line)
        i += 1
    return "\n".join(out) + "\n"


def is_num(s):
    try:
        float(s)
        return True
    except ValueError:
        return False


def load(path):
    with open(path, encoding="utf-8") as f:
        return json.load(f)


# --- Preview: stick figures into a PNG ------------------------------------------------------

LIMBS = [("hips", "spine"), ("spine", "chest"), ("chest", "head"),
         ("chest", "upperarm.l"), ("upperarm.l", "lowerarm.l"), ("lowerarm.l", "wrist.l"), ("wrist.l", "hand.l"),
         ("chest", "upperarm.r"), ("upperarm.r", "lowerarm.r"), ("lowerarm.r", "wrist.r"), ("wrist.r", "hand.r"),
         ("hips", "upperleg.l"), ("upperleg.l", "lowerleg.l"), ("lowerleg.l", "foot.l"), ("foot.l", "toes.l"),
         ("hips", "upperleg.r"), ("upperleg.r", "lowerleg.r"), ("lowerleg.r", "foot.r"), ("foot.r", "toes.r")]


def preview(rig, clip, path, frames=8):
    cell = 150
    w, h = cell * frames, cell * 2
    img = bytearray(b"\x16\x16\x1c" * (w * h))

    def px(x, y, c):
        if 0 <= x < w and 0 <= y < h:
            o = (y * w + x) * 3
            img[o:o + 3] = bytes(c)

    def line(a, b, c):
        x0, y0 = int(a[0]), int(a[1])
        x1, y1 = int(b[0]), int(b[1])
        n = max(abs(x1 - x0), abs(y1 - y0), 1)
        for i in range(n + 1):
            x = x0 + (x1 - x0) * i // n
            y = y0 + (y1 - y0) * i // n
            for dx in (0, 1):
                for dy in (0, 1):
                    px(x + dx, y + dy, c)

    scale = 55
    for f in range(frames):
        t = clip.length * f / max(1, frames - 1)
        pos, rot = rig.globals(clip.pose_at(rig, t))
        head_top = tuple(a + b for a, b in zip(pos["head"], qrot(rot["head"], (0, 0.45, 0))))
        pos["headtop"] = head_top
        for view in range(2):
            ox, oy = f * cell + cell // 2, view * cell + cell - 12
            # Floor line.
            line((f * cell + 8, oy), (f * cell + cell - 8, oy), (60, 60, 70))
            for a, b in LIMBS + [("head", "headtop")]:
                pa, pb = pos[a], pos[b]
                ax = (-pa[0] if view == 0 else pa[2]) * scale + ox
                bx = (-pb[0] if view == 0 else pb[2]) * scale + ox
                ay = oy - pa[1] * scale
                by = oy - pb[1] * scale
                side = a.endswith(".l") or b.endswith(".l")
                right = a.endswith(".r") or b.endswith(".r")
                c = (240, 190, 70) if side else ((90, 170, 255) if right else (230, 230, 230))
                line((ax, ay), (bx, by), c)
    raw = b"".join(b"\x00" + bytes(img[y * w * 3:(y + 1) * w * 3]) for y in range(h))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xffffffff)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + \
        chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(png)
    print("drew", path)


# --- The Gilded Sin -------------------------------------------------------------------------
# Vesper's demon stage (vesper.wren, Vesper.demon* slots). The rogue's rig, scaled up: it
# floats with its legs drawn up under it, arms wide and clawed, and every attack is a whole-body
# move readable from across the hall.

def demon_base(t=0.0):
    """Hovering: drifting up and down, legs drawn up under it, arms open and slowly breathing."""
    bob = math.sin(t * math.pi) * 0.05
    sway = math.sin(t * math.pi + 0.8)
    return Pose("Idle_1", (t * 0.5) % 1.0, {
        "hips": [("x", 3)],
        "spine": [("x", 3)],
        "chest": [("x", 3), ("z", sway * 2)],
        "head": [("x", 6), ("z", -sway * 2)],
        "upperarm.l": [("z", 55 + sway * 5), ("y", -20)],
        "upperarm.r": [("z", -55 - sway * 5), ("y", 20)],
        "lowerarm.l": [("x", -40)],
        "lowerarm.r": [("x", -40)],
        "wrist.l": [("x", -30)],
        "wrist.r": [("x", -30)],
        "upperleg.l": [("x", -30), ("z", 6)],
        "upperleg.r": [("x", -18), ("z", -6)],
        "lowerleg.l": [("x", 70)],
        "lowerleg.r": [("x", 55)],
        "foot.l": [("x", 40)],
        "foot.r": [("x", 35)],
    }, (0, 0.28 + bob, 0))


def demon_hover():
    return Authored("Demon_Hover", 2.0, [(t / 10, demon_base(t / 10)) for t in range(0, 21)], loop=True)


def demon_slam():
    """Both arms up over its head, then down into the floor (the ring and the nova): the strike
    lands at 0.75 s."""
    up = demon_base(0).plus({
        "spine": [("x", -10)], "chest": [("x", -12)], "head": [("x", -12)],
        "upperarm.l": [("z", 105), ("x", -15)], "upperarm.r": [("z", -105), ("x", -15)],
    }, (0, 0.18, -0.05))
    down = demon_base(0).plus({
        "hips": [("x", 10)], "spine": [("x", 12)], "chest": [("x", 12)], "head": [("x", -15)],
        "upperarm.l": [("z", -55), ("x", -85)], "upperarm.r": [("z", 55), ("x", -85)],
        "lowerarm.l": [("x", 30)], "lowerarm.r": [("x", 30)],
        "upperleg.l": [("x", -20)], "upperleg.r": [("x", -20)],
    }, (0, -0.2, 0.08))
    return Authored("Demon_Slam", 1.5, [
        (0.0, demon_base(0)),
        (0.45, up),
        (0.62, up.plus({"chest": [("x", -4)]})),
        (0.75, down, lambda u: u * u),
        (1.05, down.plus({"chest": [("x", 4)]})),
        (1.5, demon_base(0)),
    ], events=[(0.75, "impact")])


def demon_sweep():
    """Winds round to its right with an arm held out, then turns its whole body through the beam."""
    arm = {"upperarm.r": [("z", -35)], "lowerarm.r": [("x", 35)]}
    wind = demon_base(0).plus(dict(arm, **{
        "hips": [("y", -50)], "spine": [("y", -20)], "chest": [("y", -25), ("x", 6)],
    }), (0, 0.05, 0))
    through = demon_base(0).plus(dict(arm, **{
        "hips": [("y", 60)], "spine": [("y", 25)], "chest": [("y", 30), ("x", 4)],
    }), (0, 0.05, 0))
    return Authored("Demon_Sweep", 2.4, [
        (0.0, demon_base(0)),
        (0.6, wind),
        (0.9, wind.plus({"chest": [("y", -6)]})),
        (1.9, through, lambda u: u),
        (2.4, demon_base(0)),
    ])


def demon_roar():
    """Throws its head back and its arms wide, and shakes (phases, the pull, its rising)."""
    def shake(t):
        j = math.sin(t * 70) * 3
        return demon_base(0).plus({
            "hips": [("x", -4)], "spine": [("x", -12)], "chest": [("x", -16 + j)],
            "head": [("x", -30 + j * 1.5), ("z", j)],
            "upperarm.l": [("z", 40), ("y", 30)], "upperarm.r": [("z", -40), ("y", -30)],
            "wrist.l": [("x", 30)], "wrist.r": [("x", 30)],
        }, (0, 0.2, -0.05))
    gather = demon_base(0).plus({
        "spine": [("x", 15)], "chest": [("x", 18)], "head": [("x", 10)],
        "upperarm.l": [("z", -45), ("x", -40)], "upperarm.r": [("z", 45), ("x", -40)],
    }, (0, -0.06, 0))
    return Authored("Demon_Roar", 1.8, [
        (0.0, demon_base(0)),
        (0.3, gather),
        (0.5, shake),
        (1.4, shake),
        (1.8, demon_base(0)),
    ])


def demon_cast():
    """Arms up to the ceiling, then flung down and out at the heroes (the rain, the grates)."""
    high = demon_base(0).plus({
        "spine": [("x", -10)], "chest": [("x", -12)], "head": [("x", -18)],
        "upperarm.l": [("z", 70)], "upperarm.r": [("z", -70)],
        "lowerarm.l": [("x", 30)], "lowerarm.r": [("x", 30)],
    }, (0, 0.12, 0))
    fling = demon_base(0).plus({
        "spine": [("x", 12)], "chest": [("x", 12)], "head": [("x", -6)],
        "upperarm.l": [("z", -45), ("x", -75)], "upperarm.r": [("z", 45), ("x", -75)],
        "lowerarm.l": [("x", 35)], "lowerarm.r": [("x", 35)],
        "wrist.l": [("x", 30)], "wrist.r": [("x", 30)],
    }, (0, 0.05, 0.05))
    return Authored("Demon_Cast", 1.3, [
        (0.0, demon_base(0)),
        (0.4, high),
        (0.55, high.plus({"chest": [("x", -4)]})),
        (0.7, fling, lambda u: u * u),
        (0.95, fling),
        (1.3, demon_base(0)),
    ])


def demon_rise():
    """Out of the Merchant's fall: from where she lies, up onto one knee, standing with its arms
    out, and off the floor (3.2 s, the second part of the morph)."""
    lying = Pose("Death_A_26", 0.8)
    kneel = Pose("Idle_1", 0, {
        "hips": [("x", 15)], "spine": [("x", 15)], "chest": [("x", 15)], "head": [("x", 10)],
        "upperarm.l": [("x", -30)], "upperarm.r": [("x", -30)],
        "upperleg.l": [("x", -80)], "upperleg.r": [("x", -5)],
        "lowerleg.l": [("x", 85)], "lowerleg.r": [("x", 95)],
    }, (0, -0.34, 0))
    stand = demon_base(0).plus({
        "spine": [("x", -12)], "chest": [("x", -14)], "head": [("x", -24)],
        "upperarm.l": [("z", 30)], "upperarm.r": [("z", -30)],
    }, (0, -0.15, 0))
    return Authored("Demon_Rise", 3.2, [
        (0.0, lying),
        (0.3, lying),
        (1.2, kneel),
        (1.6, kneel.plus({"chest": [("x", 6)]})),
        (2.5, stand),
        (3.2, demon_base(0)),
    ])


DEMON = [demon_hover, demon_slam, demon_sweep, demon_roar, demon_cast, demon_rise]


def main(argv):
    if not argv or argv[0] != "demon":
        print(__doc__)
        return 1
    rig = Rig("Models/Characters/RogueHooded", "RogueHooded_")
    for make in DEMON:
        clip = make()
        write_clip(rig, clip)
        if "--preview" in argv:
            preview(rig, clip, os.path.join(HERE, "out", clip.name + ".png"))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
