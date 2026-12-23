"""Draws Gauntlet's icon, the back of a closed gold gauntlet on a dark rounded square, at every size the
engine and editor need, with no dependencies:

  engine/resources/icon.svg                 the logo as a vector (docs, the web)
  engine/resources/icon.ico                 Windows: the executables' icon (16 to 256 px)
  engine/resources/icon.png                 256 px, for anything else that wants a picture
  engine/src/gauntlet/engine/modules/window/app_icon.hpp  64 px RGBA pixels: the window icon at run time

The editor's start screen draws the same shapes from logo_shapes.hpp (LauncherView::DrawLogo).
Run it after changing the design (python tools/make_icon.py), and commit the results.
"""
import math
import os
import struct
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RESOURCES = os.path.join(ROOT, 'engine', 'resources')

# The logo, in a 64x64 viewBox: the back of a closed gauntlet in antique gold, its thumb a sharp
# plate in front, on a dark rounded square with a warm glow and a thin bronze rim.
BACKGROUND = (0x23, 0x28, 0x33)
GOLD = (0xd6, 0xa3, 0x30)
SHADOW = (0x74, 0x4a, 0x0e)     # the gold in shadow: the right and lower edge of each plate
GLINT = (0xff, 0xee, 0xb0)      # short highlights where the light catches
GLOW = (0x55, 0x3c, 0x26)       # behind the fist, fading out from GLOW_CENTRE over GLOW_RADIUS
GLOW_CENTRE, GLOW_RADIUS = (32.0, 34.0), 27.0
RIM = (0x6b, 0x47, 0x25)        # a thin line just inside the square's edge
RIM_INSET, RIM_WIDTH = 2.6, 1.0
RECT = (2.0, 2.0, 62.0, 62.0, 13.0)  # x0, y0, x1, y1, corner radius
SMALL = 24  # at this size and below the rim and the shapes marked as detail are left out


def _grow(poly, d):
    """A convex polygon with every edge moved out by d (in by a negative d)."""
    cx = sum(p[0] for p in poly) / len(poly)
    cy = sum(p[1] for p in poly) / len(poly)
    lines = []
    for i in range(len(poly)):
        (ax, ay), (bx, by) = poly[i], poly[(i + 1) % len(poly)]
        ex, ey = bx - ax, by - ay
        length = math.hypot(ex, ey)
        nx, ny = ey / length, -ex / length
        if (ax - cx) * nx + (ay - cy) * ny < 0:
            nx, ny = -nx, -ny
        lines.append(((ax + nx * d, ay + ny * d), (ex, ey)))
    out = []
    for i in range(len(lines)):
        (p1, d1), (p2, d2) = lines[i - 1], lines[i]
        t = ((p2[0] - p1[0]) * d2[1] - (p2[1] - p1[1]) * d2[0]) / (d1[0] * d2[1] - d1[1] * d2[0])
        out.append((round(p1[0] + d1[0] * t, 2), round(p1[1] + d1[1] * t, 2)))
    return out


def _rect(x0, y0, x1, y1):
    return ('poly', [(x0, y0), (x1, y0), (x1, y1), (x0, y1)])


# Painted in order, each over the last: (colour, shape, detail). ('poly', points) is a convex
# polygon (at most 5 corners), ('seg', a, b, width) a round-capped stroke, ('circle', centre,
# radius) a disc. The editor draws the same list (logo_shapes.hpp, written below).
FINGERS = [(20.6, 19), (27.6, 15.5), (34.6, 16.5), (41.6, 20.5)]  # x, top of each curled finger
THUMB = [(12.8, 29.8), (22.0, 29.8), (22.0, 38.4), (18.4, 43.0)]
SHAPES = []
for x, top in FINGERS:
    SHAPES += [
        (SHADOW, ('seg', (x, top), (x, 30), 7.0), False),
        (GOLD, ('seg', (x - 0.8, top - 0.1), (x - 0.8, 30), 5.4), False),
        (GLINT, ('seg', (x - 2.3, top + 0.8), (x - 2.3, top + 5.0), 0.8), True),
    ]
SHAPES += [
    (SHADOW, ('poly', [(17.1, 27), (45.1, 27), (45.1, 44), (19, 44)]), False),     # back of the hand
    (GOLD, ('poly', [(17.1, 27), (42.6, 27), (42.6, 41.6), (18.8, 41.6)]), False),
    (SHADOW, ('poly', [(15.5, 46.5), (47.5, 46.5), (47.5, 52), (31.5, 59), (15.5, 52)]), False),  # cuff
    (GOLD, ('poly', [(15.5, 46.5), (47.5, 46.5), (47.5, 49.6), (31.5, 56.4), (15.5, 49.6)]), False),
    (GLINT, _rect(17, 46.5, 27, 47.3), True),
    (BACKGROUND, ('seg', (24.1, 12), (24.1, 27.5), 1.6), False),                  # between fingers
    (BACKGROUND, ('seg', (31.1, 12), (31.1, 27.5), 1.6), False),
    (BACKGROUND, ('seg', (38.1, 12), (38.1, 27.5), 1.6), False),
    (BACKGROUND, ('seg', (14, 28.2), (48, 28.2), 1.6), False),                    # knuckles
    (BACKGROUND, ('circle', (33, 35.5), 1.9), True),                              # rivets
    (BACKGROUND, ('circle', (39.5, 35.5), 1.9), True),
    (BACKGROUND, ('poly', _grow(THUMB, 1.5)), False),                             # thumb, in front
    (SHADOW, ('poly', THUMB), False),
    (GOLD, ('poly', [(round(x - 0.5, 2), round(y - 0.6, 2)) for x, y in _grow(THUMB, -0.9)]), False),
    (GLINT, ('seg', (THUMB[0][0] + 1.6, THUMB[0][1] + 0.5), (THUMB[0][0] + 4.4, THUMB[0][1] + 0.5), 0.8), True),
    (BACKGROUND, _rect(13, 44, 50, 46.5), False),                                 # wrist
    (BACKGROUND, ('poly', [(27.5, 50), (35.5, 50), (31.5, 53.5)]), False),        # a notch in the cuff
]


def _hex(c):
    return f'#{c[0]:02x}{c[1]:02x}{c[2]:02x}'


def _svg_shape(colour, s):
    c = _hex(colour)
    if s[0] == 'poly':
        return f'<path d="M' + ' L'.join(f'{x:g} {y:g}' for x, y in s[1]) + f' Z" fill="{c}"/>'
    if s[0] == 'seg':
        (x1, y1), (x2, y2), w = s[1], s[2], s[3]
        return f'<line x1="{x1:g}" y1="{y1:g}" x2="{x2:g}" y2="{y2:g}" stroke="{c}" stroke-width="{w:g}" stroke-linecap="round"/>'
    (cx, cy), r = s[1], s[2]
    return f'<circle cx="{cx:g}" cy="{cy:g}" r="{r:g}" fill="{c}"/>'


_INSET = 2 + RIM_INSET
SVG = ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64" width="256" height="256">\n'
       '  <!-- Generated by tools/make_icon.py. Don\'t edit. -->\n'
       f'  <defs><radialGradient id="glow"><stop offset="0" stop-color="{_hex(GLOW)}"/>'
       f'<stop offset="1" stop-color="{_hex(GLOW)}" stop-opacity="0"/></radialGradient></defs>\n'
       f'  <rect x="2" y="2" width="60" height="60" rx="13" fill="{_hex(BACKGROUND)}"/>\n'
       f'  <circle cx="{GLOW_CENTRE[0]:g}" cy="{GLOW_CENTRE[1]:g}" r="{GLOW_RADIUS:g}" fill="url(#glow)"/>\n'
       f'  <rect x="{_INSET:g}" y="{_INSET:g}" width="{64 - 2 * _INSET:g}" height="{64 - 2 * _INSET:g}" rx="{13 - RIM_INSET:g}"'
       f' fill="none" stroke="{_hex(RIM)}" stroke-width="{RIM_WIDTH:g}"/>\n'
       + ''.join(f'  {_svg_shape(c, s)}\n' for c, s, _ in SHAPES)
       + '</svg>\n')


def _cpp_float(v):
    t = f'{v:g}'
    return (t if '.' in t else t + '.0') + 'f'


def _cpp_colour(c):
    return f'IM_COL32(0x{c[0]:02x}, 0x{c[1]:02x}, 0x{c[2]:02x}, 0xff)'


def _cpp_shapes():
    """The shapes as a C++ table for the editor's start screen."""
    lines = []
    for colour, s, _ in SHAPES:
        if s[0] == 'poly':
            vals = [v for pt in s[1] for v in pt]
            kind, n = 'POLY', len(s[1])
        elif s[0] == 'seg':
            vals = [*s[1], *s[2], s[3]]
            kind, n = 'SEG', 0
        else:
            vals = [*s[1], s[2]]
            kind, n = 'CIRCLE', 0
        vals += [0] * (10 - len(vals))
        lines.append(f'\t{{ LogoShape::{kind}, {n}, {_cpp_colour(colour)}, {{ ' + ', '.join(_cpp_float(v) for v in vals) + ' } },')
    return ('// Generated by tools/make_icon.py. Don\'t edit.\n'
            '// The logo in a 64x64 box: its background, glow and rim, then its shapes painted in order\n'
            '// (LauncherView::DrawLogo).\n'
            '#pragma once\n#include <imgui.h>\n\n'
            'struct LogoShape\n{\n'
            '\tenum Kind { POLY, SEG, CIRCLE } kind;\n'
            '\tint count;    // POLY: corners (at most 5)\n'
            '\tImU32 colour;\n'
            '\tfloat v[10];  // POLY: x y per corner; SEG: x1 y1 x2 y2 width; CIRCLE: x y radius\n'
            '};\n\n'
            f'constexpr ImU32 LOGO_BACKGROUND = {_cpp_colour(BACKGROUND)};\n'
            f'constexpr ImU32 LOGO_GLOW = {_cpp_colour(GLOW)};\n'
            f'constexpr float LOGO_GLOW_X = {_cpp_float(GLOW_CENTRE[0])}, LOGO_GLOW_Y = {_cpp_float(GLOW_CENTRE[1])}, LOGO_GLOW_RADIUS = {_cpp_float(GLOW_RADIUS)};\n'
            f'constexpr ImU32 LOGO_RIM = {_cpp_colour(RIM)};\n'
            f'constexpr float LOGO_RIM_INSET = {_cpp_float(RIM_INSET)}, LOGO_RIM_WIDTH = {_cpp_float(RIM_WIDTH)};\n\n'
            'inline const LogoShape LOGO_SHAPES[] = {\n' + '\n'.join(lines) + '\n};\n')


def rect_distance(px, py):
    """Signed distance to the rounded square (negative inside)."""
    x0, y0, x1, y1, r = RECT
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    hx, hy = (x1 - x0) / 2 - r, (y1 - y0) / 2 - r
    qx, qy = abs(px - cx) - hx, abs(py - cy) - hy
    return math.hypot(max(qx, 0.0), max(qy, 0.0)) + min(max(qx, qy), 0.0) - r


def segment_distance(px, py, a, b):
    dx, dy = b[0] - a[0], b[1] - a[1]
    ll = dx * dx + dy * dy or 1e-9
    t = max(0.0, min(1.0, ((px - a[0]) * dx + (py - a[1]) * dy) / ll))
    return math.hypot(a[0] + dx * t - px, a[1] + dy * t - py)


def polygon_distance(px, py, poly):
    """Signed distance to a polygon (negative inside)."""
    d = min(segment_distance(px, py, poly[i], poly[(i + 1) % len(poly)]) for i in range(len(poly)))
    inside = False
    for i in range(len(poly)):
        (ax, ay), (bx, by) = poly[i], poly[(i + 1) % len(poly)]
        if (ay > py) != (by > py) and px < ax + (py - ay) * (bx - ax) / (by - ay):
            inside = not inside
    return -d if inside else d


def coverage(distance, pixel):
    """Anti-aliased coverage of a shape at `distance` (viewBox units) from its edge."""
    v = 0.5 - distance / pixel
    return 0.0 if v <= 0 else 1.0 if v >= 1 else v


def shape_distance(px, py, s):
    if s[0] == 'poly':
        return polygon_distance(px, py, s[1])
    if s[0] == 'seg':
        return segment_distance(px, py, s[1], s[2]) - s[3] / 2
    return math.hypot(px - s[1][0], py - s[1][1]) - s[2]


def mix(a, b, t):
    return tuple(a[k] + (b[k] - a[k]) * t for k in range(3))


def render(size):
    pixel = 64.0 / size
    small = size <= SMALL
    shapes = [(c, sh) for c, sh, detail in SHAPES if not (small and detail)]
    rows = []
    for j in range(size):
        row = bytearray()
        py = (j + 0.5) * pixel
        for i in range(size):
            px = (i + 0.5) * pixel
            edge = rect_distance(px, py)
            alpha = coverage(edge, pixel)
            if alpha <= 0:
                row += b'\0\0\0\0'
                continue
            g = max(0.0, 1.0 - math.hypot(px - GLOW_CENTRE[0], py - GLOW_CENTRE[1]) / GLOW_RADIUS)
            colour = mix(BACKGROUND, GLOW, g * g * (3 - 2 * g))
            if not small:
                colour = mix(colour, RIM, coverage(abs(edge + RIM_INSET) - RIM_WIDTH / 2, pixel))
            if 9 <= px <= 55 and 8 <= py <= 61:
                for c, sh in shapes:
                    t = coverage(shape_distance(px, py, sh), pixel)
                    if t > 0:
                        colour = mix(colour, c, t)
            row += bytes((round(colour[0]), round(colour[1]), round(colour[2]), round(255 * alpha)))
        rows.append(bytes(row))
    return rows


def png(size, rows):
    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data) & 0xffffffff)
    raw = b''.join(b'\0' + r for r in rows)
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', size, size, 8, 6, 0, 0, 0))
            + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))


SIZES = [16, 20, 24, 32, 40, 48, 64, 128, 256]


def ico(pngs):
    """An .ico with PNG entries (Windows Vista and later)."""
    header = struct.pack('<HHH', 0, 1, len(SIZES))
    entries, data = b'', b''
    offset = 6 + 16 * len(SIZES)
    for s in SIZES:
        blob = pngs[s]
        entries += struct.pack('<BBBBHHII', s % 256, s % 256, 0, 0, 1, 32, len(blob), offset + len(data))
        data += blob
    return header + entries + data


def pixels_header(rows):
    words = []
    for row in rows:
        for i in range(0, len(row), 4):
            r, g, b, a = row[i:i + 4]
            words.append(f'0x{a:02x}{b:02x}{g:02x}{r:02x}')  # little-endian RGBA bytes
    lines = [', '.join(words[k:k + 8]) + ',' for k in range(0, len(words), 8)]
    return ('// Generated by tools/make_icon.py. Don\'t edit.\n'
            '// Gauntlet\'s icon, 64x64, as RGBA bytes (one uint32_t per pixel, little-endian).\n'
            '#pragma once\n#include <cstdint>\n\n'
            'constexpr int APP_ICON_SIZE = 64;\n'
            'inline constexpr uint32_t APP_ICON_PIXELS[APP_ICON_SIZE * APP_ICON_SIZE] = {\n'
            + ''.join(f'\t{l}\n' for l in lines) +
            '};\n')


def main():
    images = {s: render(s) for s in SIZES}
    pngs = {s: png(s, images[s]) for s in SIZES}
    os.makedirs(RESOURCES, exist_ok=True)
    open(os.path.join(RESOURCES, 'icon.svg'), 'w', encoding='utf8', newline='\n').write(SVG)
    open(os.path.join(RESOURCES, 'icon.ico'), 'wb').write(ico(pngs))
    open(os.path.join(RESOURCES, 'icon.png'), 'wb').write(pngs[256])
    header = os.path.join(ROOT, 'engine', 'src', 'gauntlet', 'engine', 'modules', 'window', 'app_icon.hpp')
    open(header, 'w', encoding='utf8', newline='\n').write(pixels_header(images[64]))
    logo = os.path.join(ROOT, 'engine', 'src', 'gauntlet', 'editor', 'views', 'logo_shapes.hpp')
    open(logo, 'w', encoding='utf8', newline='\n').write(_cpp_shapes())
    print('Wrote engine/resources/icon.svg, icon.ico, icon.png, engine/src/gauntlet/engine/modules/window/app_icon.hpp'
          ' and engine/src/gauntlet/editor/views/logo_shapes.hpp')


if __name__ == '__main__':
    main()
