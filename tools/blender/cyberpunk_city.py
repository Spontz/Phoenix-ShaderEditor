"""Procedural cyberpunk city at night: original geometry and textures, no third-party assets.

Usage: blender --background --factory-startup --python tools/blender/cyberpunk_city.py
"""
import math
import os
import sys

sys.path.append(os.path.dirname(__file__))
import bpy
import numpy as np
from mathutils import Matrix, Vector

import common as c

FRAMES = 900  # 30 s loop at 30 fps; divides the editor's default 60 s section
OUTPUT = os.path.join(os.path.dirname(__file__), "..", "..", "assets", "models", "CyberpunkCity",
                      "CyberpunkCity.glb")
CELL = 36.0   # one city block plus one street
STREET = 10.0

c.reset_scene(FRAMES)
rng = np.random.default_rng(2077)


# --- Textures ----------------------------------------------------------------------

def value_noise(size, cells):
    """Tileable smooth noise in [0, 1]."""
    grid = rng.random((cells, cells))
    x = np.arange(size) * cells / size
    i = x.astype(int)
    f = x - i
    f = f * f * (3 - 2 * f)
    a, b = grid[np.ix_(i % cells, i % cells)], grid[np.ix_(i % cells, (i + 1) % cells)]
    d, e = grid[np.ix_((i + 1) % cells, i % cells)], grid[np.ix_((i + 1) % cells, (i + 1) % cells)]
    top = a + (b - a) * f[None, :]
    bottom = d + (e - d) * f[None, :]
    return top + (bottom - top) * f[:, None]


FACADES = {
    # wall colour, window margins (x, y), chance lit, light palette, glass tint
    "office": ((0.085, 0.095, 0.115), (6, 30), 0.42, [(0.75, 0.9, 1.0), (0.45, 0.85, 1.0), (0.95, 0.95, 0.9)],
               (0.05, 0.08, 0.13)),
    "residential": ((0.13, 0.10, 0.095), (30, 28), 0.34,
                    [(1.0, 0.72, 0.36), (1.0, 0.55, 0.3), (0.95, 0.35, 0.8), (0.55, 0.85, 1.0)],
                    (0.05, 0.05, 0.08)),
    "glass": ((0.04, 0.06, 0.09), (3, 6), 0.14, [(0.35, 0.95, 0.95), (0.55, 0.6, 1.0)], (0.04, 0.09, 0.15)),
    "industrial": ((0.11, 0.095, 0.08), (36, 40), 0.22, [(1.0, 0.62, 0.18), (0.8, 1.0, 0.55)],
                   (0.04, 0.045, 0.05)),
}


def facade_textures(name):
    wall, (mx, my), lit_chance, palette, glass = FACADES[name]
    size, cell = 1024, 128
    grime = value_noise(size, 16)[..., None] * 0.5 + value_noise(size, 128)[..., None] * 0.5
    base = np.array(wall, np.float32) * (0.75 + 0.5 * grime)
    base[::cell // 2] *= 0.45   # panel joints
    base[:, ::cell] *= 0.6
    emission = np.zeros((size, size, 3), np.float32)
    orm = np.empty((size, size, 3), np.float32)
    orm[...] = (1.0, 0.72, 0.15)
    for row in range(8):
        floor_lit = rng.random() < 0.15 and name in ("office", "glass")  # whole floors working late
        floor_color = palette[rng.integers(len(palette))]
        for column in range(8):
            y0, y1 = row * cell + my, (row + 1) * cell - my // 2
            x0, x1 = column * cell + mx, (column + 1) * cell - mx
            base[y0 - 3:y1 + 3, x0 - 3:x1 + 3] = np.array(wall) * 0.3   # frame
            base[y0:y1, x0:x1] = glass
            orm[y0:y1, x0:x1] = (1.0, 0.07, 0.7)
            if not (floor_lit or rng.random() < lit_chance):
                continue
            color = np.array(floor_color if floor_lit else palette[rng.integers(len(palette))])
            height = y1 - y0
            shade = np.linspace(0.9, 0.4, height)[:, None, None] * rng.uniform(0.35, 0.9)
            window = np.ones((height, x1 - x0, 3)) * color * shade
            if rng.random() < 0.45:   # venetian blinds
                window[::7] *= 0.3
                window[1::7] *= 0.55
            if rng.random() < 0.35:   # curtain / furniture silhouettes
                width = x1 - x0
                start = rng.integers(0, max(width // 2, 1))
                window[height // 3:, start:start + width // 3] *= 0.3
            window[:, (x1 - x0) // 2 - 1:(x1 - x0) // 2 + 1] *= 0.25
            emission[y0:y1, x0:x1] = window
            base[y0:y1, x0:x1] = color * 0.25
    return (c.make_image(f"{name}_base", base), c.make_image(f"{name}_emission", emission),
            c.make_image(f"{name}_orm", orm, non_color=True))


def road_textures():
    size = 1024
    coordinate = (np.arange(size) + 0.5) / size * CELL
    x = np.repeat(coordinate[None, :], size, axis=0)
    y = np.repeat(coordinate[::-1][:, None], size, axis=1)
    dx, dy = np.minimum(x, CELL - x), np.minimum(y, CELL - y)
    grain = value_noise(size, 256)
    base = (0.055 + 0.04 * grain)[..., None] * np.array((1.0, 1.02, 1.08))
    base = base.astype(np.float32)
    for across, along, run in ((dx, dy, y), (dy, dx, x)):
        base[(across < 0.14) & (along > 8.0) & (run % 3.0 < 1.8)] = (0.75, 0.6, 0.15)   # centre line
        base[(np.abs(across - 4.45) < 0.08) & (along > 5.0)] = (0.5, 0.52, 0.55)        # lane edge
        base[(across < 4.3) & (along > 5.3) & (along < 7.6) & (across % 1.0 < 0.55)] = (0.55, 0.56, 0.6)  # crossing
    puddles = np.clip((value_noise(size, 12) * 0.7 + value_noise(size, 40) * 0.3 - 0.52) * 8.0, 0, 1)
    orm = np.empty((size, size, 3), np.float32)
    orm[..., 0] = 1.0
    orm[..., 1] = 0.55 - 0.50 * puddles + 0.1 * grain
    orm[..., 2] = 0.05 + 0.3 * puddles
    base *= (1.0 - 0.45 * puddles)[..., None]
    return c.make_image("road_base", base), c.make_image("road_orm", orm, non_color=True)


def billboard_texture(index):
    width, height = 512, 768
    u, v = np.meshgrid((np.arange(width) + 0.5) / width, (np.arange(height) + 0.5) / height)
    palettes = [((0.05, 0.0, 0.2), (1.0, 0.2, 0.6), (1.0, 0.85, 0.2)), ((0.0, 0.08, 0.12), (0.0, 0.9, 1.0), (0.9, 1.0, 1.0)),
                ((0.15, 0.0, 0.05), (1.0, 0.25, 0.1), (1.0, 0.75, 0.3)), ((0.02, 0.02, 0.1), (0.55, 0.25, 1.0), (0.2, 1.0, 0.7))]
    dark, main, accent = [np.array(p) for p in palettes[index]]
    image = dark + (main * 0.45 - dark) * (v ** 2)[..., None]
    radius = np.hypot(u - 0.5, (v - 0.38) * 1.5)
    sun = (radius < 0.3) & ~((v > 0.38) & ((v * 40).astype(int) % 3 == 0))
    image[sun] = (accent + (main - accent) * v[..., None] * 1.6).clip(0, 1)[sun]
    image[np.abs(radius - 0.36) < 0.008] = accent
    horizon = v > 0.62
    grid = (np.abs((u - 0.5) / np.maximum(v - 0.58, 1e-3) % 0.25 - 0.125) > 0.115) | ((1.0 / np.maximum(v - 0.6, 1e-3)) % 1.5 < 0.12)
    image[horizon] = dark
    image[horizon & grid] = main
    for k in range(3):  # fake copy lines
        line = (v > 0.84 + k * 0.042) & (v < 0.86 + k * 0.042) & (u > 0.14) & (u < 0.86 - k * 0.16)
        image[line & ((u * 23).astype(int) % 5 != 0)] = accent * 0.9
    border = (u < 0.025) | (u > 0.975) | (v < 0.018) | (v > 0.982)
    image[border] = accent
    image *= (0.9 + 0.1 * ((v * height).astype(int) % 4 < 2))[..., None]
    return c.make_image(f"billboard_{index}", image.astype(np.float32))


# --- Materials ----------------------------------------------------------------------

facade_materials = {}
for name in FACADES:
    base, emission, orm = facade_textures(name)
    facade_materials[name] = c.make_material(f"facade_{name}", metallic=1.0, roughness=1.0, base_image=base,
                                             orm_image=orm, emission_image=emission)
road_base, road_orm = road_textures()
road = c.make_material("road", metallic=1.0, roughness=1.0, base_image=road_base, orm_image=road_orm)
billboards = [c.make_material(f"billboard_{k}", color=(0.02, 0.02, 0.02), roughness=0.3,
                              emission_image=billboard_texture(k)) for k in range(4)]
roof = c.make_material("roof", color=(0.012, 0.013, 0.017), roughness=0.75)
metal = c.make_material("dark_metal", color=(0.022, 0.025, 0.033), metallic=0.8, roughness=0.55)
concrete = c.make_material("sidewalk", color=(0.016, 0.016, 0.02), roughness=0.85)
NEON = {name: c.make_material(f"neon_{name}", color=(0.02, 0.02, 0.02), roughness=0.4, emission=color)
        for name, color in (("cyan", (0.02, 0.85, 1.0)), ("magenta", (1.0, 0.03, 0.55)), ("yellow", (1.0, 0.7, 0.04)),
                            ("violet", (0.35, 0.08, 1.0)), ("red", (1.0, 0.03, 0.02)), ("white", (0.85, 0.9, 1.0)))}
NEON_NAMES = ["cyan", "magenta", "yellow", "violet"]

# Every vehicle shares one atlas material (one draw call per vehicle): each face samples one
# colour swatch for its base colour and emission.
SWATCHES = [((0.3, 0.01, 0.02), None), ((0.01, 0.05, 0.25), None), ((0.35, 0.3, 0.02), None),
            ((0.05, 0.05, 0.06), None), ((0.01, 0.03, 0.05), None), (None, (0.02, 0.85, 1.0)),
            (None, (1.0, 0.03, 0.55)), (None, (1.0, 0.7, 0.04)), (None, (0.35, 0.08, 1.0)),
            (None, (0.85, 0.9, 1.0)), (None, (1.0, 0.03, 0.02)), ((0.022, 0.025, 0.033), None)]
SWATCH_GLASS, SWATCH_NEON, SWATCH_WHITE, SWATCH_RED, SWATCH_METAL = 4, 5, 9, 10, 11


def swatch_images():
    base = np.full((8, 8 * len(SWATCHES), 3), 0.02, np.float32)
    emission = np.zeros_like(base)
    for k, (color, glow) in enumerate(SWATCHES):
        if color:
            base[:, 8 * k:8 * k + 8] = np.array(color) ** (1 / 2.2)
        if glow:
            emission[:, 8 * k:8 * k + 8] = glow
    return c.make_image("vehicle_base", base), c.make_image("vehicle_emission", emission)


vehicle_base, vehicle_emission = swatch_images()
vehicle_material = c.make_material("vehicle_atlas", metallic=0.6, roughness=0.22, base_image=vehicle_base,
                                   emission_image=vehicle_emission)


def use_swatch(obj, index):
    layer = obj.data.uv_layers.active or obj.data.uv_layers.new(name="UVMap")
    for loop in layer.data:
        loop.uv = ((index + 0.5) / len(SWATCHES), 0.5)
    obj.data.materials.clear()
    obj.data.materials.append(vehicle_material)
    return obj


def merge_parts(parts):
    """Joins parts into one mesh, in world space."""
    bpy.context.view_layer.update()
    for part in parts:
        part.data.transform(part.matrix_world)
        part.matrix_world = Matrix.Identity(4)
    bpy.ops.object.select_all(action="DESELECT")
    for part in parts:
        part.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    mesh = parts[0].data
    bpy.data.objects.remove(parts[0])
    return mesh


# --- Batched geometry (fast path for thousands of boxes and quads) ---------------------

batches = {}


def add_face(material, corners, uvs=None):
    batch = batches.setdefault(material.name, {"material": material, "v": [], "f": [], "uv": []})
    start = len(batch["v"])
    batch["v"].extend(corners)
    batch["f"].append(tuple(range(start, start + len(corners))))
    batch["uv"].append(uvs or [(0.0, 0.0)] * len(corners))


def add_box(material, x0, x1, y0, y1, z0, z1, top_material=None, uv_offset=(0.0, 0.0), bottom=False):
    """Axis aligned box. Side UVs are world scaled (one tile = 8 windows x 8 floors)."""
    sides = [((x0, y0), (x1, y0)), ((x1, y0), (x1, y1)), ((x1, y1), (x0, y1)), ((x0, y1), (x0, y0))]
    travelled = 0.0
    for (ax, ay), (bx, by) in sides:
        length = math.hypot(bx - ax, by - ay)
        u0, u1 = travelled / 14.4 + uv_offset[0], (travelled + length) / 14.4 + uv_offset[0]
        v0, v1 = z0 / 25.6 + uv_offset[1], z1 / 25.6 + uv_offset[1]
        add_face(material, [(ax, ay, z0), (bx, by, z0), (bx, by, z1), (ax, ay, z1)],
                 [(u0, v0), (u1, v0), (u1, v1), (u0, v1)])
        travelled += length
    add_face(top_material or material, [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)])
    if bottom:
        add_face(material, [(x0, y0, z0), (x0, y1, z0), (x1, y1, z0), (x1, y0, z0)])


def flush_batches(collection=None):
    objects = [c.add_mesh(f"batch_{name}", data["v"], data["f"], data["material"], uv=data["uv"],
                          collection=collection)
               for name, data in batches.items()]
    batches.clear()
    return objects


# --- Text -----------------------------------------------------------------------------

text_cache = {}


def text_geometry(body, size):
    key = (body, size)
    if key not in text_cache:
        curve = bpy.data.curves.new("text", "FONT")
        curve.body, curve.size, curve.align_x, curve.align_y = body, size, "CENTER", "CENTER"
        curve.resolution_u = 3
        curve.space_line = 0.95
        obj = bpy.data.objects.new("text", curve)
        bpy.context.scene.collection.objects.link(obj)
        mesh = bpy.data.meshes.new_from_object(obj.evaluated_get(bpy.context.evaluated_depsgraph_get()))
        bpy.data.objects.remove(obj)
        text_cache[key] = ([v.co.copy() for v in mesh.vertices], [list(p.vertices) for p in mesh.polygons])
        bpy.data.meshes.remove(mesh)
    return text_cache[key]


def add_text(body, size, origin, normal, material):
    """Flat lettering on a vertical surface whose outward direction is `normal`."""
    origin, normal = Vector(origin), Vector(normal)
    right = Vector((0, 0, 1)).cross(normal)
    points, polygons = text_geometry(body, size)
    for polygon in polygons:
        add_face(material, [origin + right * points[i].x + Vector((0, 0, points[i].y)) + normal * 0.06
                            for i in polygon])


# --- Buildings ----------------------------------------------------------------------------

SIGN_WORDS = ["NEON", "KIRA", "ZEN", "HOTEL", "24H", "RAMEN", "SYNTH", "NOVA", "BYTE", "ORBIT", "LUX",
              "サイバー", "ネオン", "ラーメン", "東京", "未来"]
FACES = [((1, 0, 0), "x1"), ((-1, 0, 0), "x0"), ((0, 1, 0), "y1"), ((0, -1, 0), "y0")]
statics = []


def face_point(bounds, face, along, z):
    """Point on one facade: `along` in [0, 1] across the face."""
    x0, x1, y0, y1 = bounds
    if face == "x1":
        return Vector((x1, y0 + along * (y1 - y0), z))
    if face == "x0":
        return Vector((x0, y1 - along * (y1 - y0), z))
    if face == "y1":
        return Vector((x1 - along * (x1 - x0), y1, z))
    return Vector((x0 + along * (x1 - x0), y0, z))


def rooftop_props(x0, x1, y0, y1, z):
    for _ in range(rng.integers(2, 7)):  # machinery
        w, d, h = rng.uniform(0.8, 2.8), rng.uniform(0.8, 2.8), rng.uniform(0.5, 1.8)
        if x1 - x0 > w + 1 and y1 - y0 > d + 1:
            px, py = rng.uniform(x0 + 0.5, x1 - w - 0.5), rng.uniform(y0 + 0.5, y1 - d - 0.5)
            add_box(metal, px, px + w, py, py + d, z, z + h)
    for dx0, dx1, dy0, dy1 in ((x0, x1, y0, y0 + 0.25), (x0, x1, y1 - 0.25, y1), (x0, x0 + 0.25, y0, y1),
                               (x1 - 0.25, x1, y0, y1)):  # parapet
        add_box(roof, dx0, dx1, dy0, dy1, z, z + 0.7)
    if rng.random() < 0.45:
        ax, ay = rng.uniform(x0 + 1, x1 - 1), rng.uniform(y0 + 1, y1 - 1)
        height = rng.uniform(4, 12)
        add_box(metal, ax - 0.1, ax + 0.1, ay - 0.1, ay + 0.1, z, z + height)
        for k in range(3):
            add_box(metal, ax - 1.0 + k * 0.25, ax + 1.0 - k * 0.25, ay - 0.05, ay + 0.05,
                    z + height * (0.45 + 0.18 * k), z + height * (0.45 + 0.18 * k) + 0.1)
        add_box(NEON["red"], ax - 0.22, ax + 0.22, ay - 0.22, ay + 0.22, z + height, z + height + 0.45, bottom=True)
    if rng.random() < 0.25:  # water tank on legs
        px, py = rng.uniform(x0 + 2, x1 - 2), rng.uniform(y0 + 2, y1 - 2)
        for lx in (-1, 1):
            for ly in (-1, 1):
                add_box(metal, px + lx * 1.0 - 0.1, px + lx * 1.0 + 0.1, py + ly * 1.0 - 0.1,
                        py + ly * 1.0 + 0.1, z, z + 1.6)
        statics.append(c.revolve([(0.001, 1.6), (1.5, 1.6), (1.5, 4.2), (0.001, 5.0)], 20, metal,
                                 center=(px, py, z), axis="Z"))


def facade_details(bounds, height, neon):
    x0, x1, y0, y1 = bounds
    for normal, face in FACES:
        n = Vector(normal)
        right = Vector((0, 0, 1)).cross(n)
        width = (y1 - y0) if face.startswith("x") else (x1 - x0)
        # Window air conditioners on the lower floors.
        for _ in range(int(rng.integers(0, 7))):
            p = face_point(bounds, face, rng.uniform(0.1, 0.9), 3.2 * rng.integers(1, max(int(height / 6), 2)))
            corner_a, corner_b = p - right * 0.55, p + right * 0.55 + n * 0.45
            add_box(metal, min(corner_a.x, corner_b.x), max(corner_a.x, corner_b.x), min(corner_a.y, corner_b.y),
                    max(corner_a.y, corner_b.y), p.z, p.z + 0.6, bottom=True)
        # Shop front: glowing strip over the ground floor.
        if rng.random() < 0.6:
            a, b = face_point(bounds, face, 0.06, 3.4), face_point(bounds, face, 0.94, 3.4) + n * 0.25
            add_box(NEON[NEON_NAMES[rng.integers(4)]], min(a.x, b.x), max(a.x, b.x), min(a.y, b.y), max(a.y, b.y),
                    3.4, 3.62, bottom=True)
        # Vertical blade sign sticking out of the facade.
        if rng.random() < 0.28 and height > 16:
            word = SIGN_WORDS[rng.integers(len(SIGN_WORDS))]
            sign_height = len(word) * 1.55 + 0.8
            z = rng.uniform(5.0, max(min(height - sign_height - 2, 22.0), 6.0))
            root = face_point(bounds, face, rng.choice([0.12, 0.88]), z)
            a, b = root - right * 0.12, root + right * 0.12 + n * 2.0
            add_box(roof, min(a.x, b.x), max(a.x, b.x), min(a.y, b.y), max(a.y, b.y), z, z + sign_height, bottom=True)
            color = NEON[NEON_NAMES[rng.integers(4)]]
            centre = root + n * 1.0 + Vector((0, 0, sign_height / 2))
            for side in (right, -right):
                add_text("\n".join(word), 1.35, centre + side * 0.13, side, color)
                for edge in (-0.93, 0.93):
                    p = centre + side * 0.14 + n * edge
                    add_face(color, [p - n * 0.04 - Vector((0, 0, sign_height / 2 - 0.1)),
                                     p + n * 0.04 - Vector((0, 0, sign_height / 2 - 0.1)),
                                     p + n * 0.04 + Vector((0, 0, sign_height / 2 - 0.1)),
                                     p - n * 0.04 + Vector((0, 0, sign_height / 2 - 0.1))])
        # Horizontal shop sign.
        if rng.random() < 0.3 and width > 7:
            centre = face_point(bounds, face, 0.5, 4.7)
            add_text(SIGN_WORDS[rng.integers(len(SIGN_WORDS))], 1.5, centre, n, NEON[NEON_NAMES[rng.integers(4)]])
    if neon:  # light strips running up two corners
        for cx, cy in ((x0, y0), (x1, y1)):
            add_box(NEON[neon], cx - 0.14, cx + 0.14, cy - 0.14, cy + 0.14, 4.0, height - 0.5)


def add_billboard(bounds, face, z, width, height, index):
    normal = Vector(dict((f, n) for n, f in FACES)[face])
    right = Vector((0, 0, 1)).cross(normal)
    centre = face_point(bounds, face, 0.5, z) + normal * 0.35
    corners = [centre - right * width / 2 - Vector((0, 0, height / 2)), centre + right * width / 2 - Vector((0, 0, height / 2)),
               centre + right * width / 2 + Vector((0, 0, height / 2)), centre - right * width / 2 + Vector((0, 0, height / 2))]
    add_face(billboards[index], corners, [(0, 0), (1, 0), (1, 1), (0, 1)])
    frame = corners + [corners[0]]
    statics.append(c.tube(frame, 0.18, metal, sides=6))


def building(x0, x1, y0, y1, height):
    style = list(FACADES)[rng.choice(4, p=[0.3, 0.3, 0.22, 0.18])]
    material = facade_materials[style]
    offset = (rng.integers(8) / 8.0, rng.integers(8) / 8.0)
    tiers = 1 if height < 24 else int(rng.integers(2, 4))
    z, inset_bounds = 0.0, (x0, x1, y0, y1)
    for tier in range(tiers):
        top = height * (tier + 1) / tiers if tier < tiers - 1 else height
        bx0, bx1, by0, by1 = inset_bounds
        add_box(material, bx0, bx1, by0, by1, z, top, top_material=roof, uv_offset=offset)
        add_box(metal, bx0 - 0.3, bx1 + 0.3, by0 - 0.3, by1 + 0.3, top - 0.25, top + 0.15, bottom=True)  # ledge
        if tier == 0:
            facade_details(inset_bounds, top, NEON_NAMES[rng.integers(4)] if rng.random() < 0.3 else None)
        z = top
        shrink_x, shrink_y = (bx1 - bx0) * rng.uniform(0.08, 0.18), (by1 - by0) * rng.uniform(0.08, 0.18)
        if tier < tiers - 1:
            inset_bounds = (bx0 + shrink_x, bx1 - shrink_x, by0 + shrink_y, by1 - shrink_y)
    rooftop_props(*inset_bounds, height)
    return (x0, x1, y0, y1), height


# --- City layout ----------------------------------------------------------------------------

LANDMARK_BLOCK = (0, 0)
towers = []
for i in range(-3, 3):
    for j in range(-3, 3):
        bx0, by0 = i * CELL + STREET / 2, j * CELL + STREET / 2
        bx1, by1 = bx0 + CELL - STREET, by0 + CELL - STREET
        add_box(concrete, bx0, bx1, by0, by1, 0.0, 0.22, bottom=False)
        if (i, j) == LANDMARK_BLOCK:
            continue
        distance = math.hypot(bx0 + 13, by0 + 13)
        core = math.exp(-(distance / 70.0) ** 2)
        layout = rng.integers(3)
        inner = (bx0 + 2.0, bx1 - 2.0, by0 + 2.0, by1 - 2.0)
        lx0, lx1, ly0, ly1 = inner
        mid_x, mid_y = (lx0 + lx1) / 2, (ly0 + ly1) / 2
        if layout == 0:
            lots = [(lx0, lx1, ly0, ly1)]
        elif layout == 1:
            lots = [(lx0, mid_x - 1, ly0, ly1), (mid_x + 1, lx1, ly0, ly1)]
        else:
            lots = [(lx0, mid_x - 1, ly0, mid_y - 1), (mid_x + 1, lx1, ly0, mid_y - 1),
                    (lx0, mid_x - 1, mid_y + 1, ly1), (mid_x + 1, lx1, mid_y + 1, ly1)]
        for lot in lots:
            height = rng.uniform(12, 34) + core * rng.uniform(15, 55)
            towers.append(building(*lot, height))

# Giant billboards on the tallest facades facing the main avenue (x = 0).
facing = sorted([t for t in towers if min(abs(t[0][0]), abs(t[0][1])) < 9.0], key=lambda t: -t[1])
for k, (bounds, height) in enumerate(facing[:8]):
    face = "x0" if bounds[0] > 0 else "x1"
    width = min((bounds[3] - bounds[2]) * 0.7, 9.0)
    add_billboard(bounds, face, min(height - width, 24.0), width, width * 1.5, k % 4)

# Landmark: a round tower with glowing rings and a spire.
centre = (18.0, 18.0)
profile = [(11.5, 0.0), (11.5, 14.0), (8.6, 15.0), (8.2, 70.0), (6.2, 72.0), (5.6, 108.0), (3.4, 112.0), (2.6, 126.0),
           (0.4, 132.0), (0.15, 152.0), (0.001, 152.0)]
glass_tower = facade_materials["glass"]
statics.append(c.revolve(profile, 40, glass_tower, center=(centre[0], centre[1], 0.0), axis="Z",
                         uv=lambda v: ((math.atan2(v.y - centre[1], v.x - centre[0]) / (2 * math.pi)) * 4, v.z / 25.6)))
# Fix the UV seam where the angle wraps around.
tower_mesh = statics[-1].data
for polygon in tower_mesh.polygons:
    loops = [tower_mesh.uv_layers[0].data[i] for i in polygon.loop_indices]
    if max(l.uv.x for l in loops) - min(l.uv.x for l in loops) > 2.0:
        for loop in loops:
            if loop.uv.x < 0:
                loop.uv.x += 4.0
for z, radius, color in ((14.5, 11.7, "cyan"), (30, 8.6, "magenta"), (50, 8.5, "cyan"), (71, 8.4, "yellow"),
                         (90, 6.0, "magenta"), (110, 5.8, "cyan"), (126, 2.8, "white")):
    statics.append(c.revolve([(radius, -0.25), (radius + 0.35, 0.0), (radius, 0.25)], 48, NEON[color],
                             center=(centre[0], centre[1], z), axis="Z"))
for k in range(8):
    angle = 2 * math.pi * k / 8
    px, py = centre[0] + 8.6 * math.cos(angle), centre[1] + 8.6 * math.sin(angle)
    add_box(NEON["violet" if k % 2 else "cyan"], px - 0.12, px + 0.12, py - 0.12, py + 0.12, 16, 68)
add_box(NEON["red"], centre[0] - 0.4, centre[0] + 0.4, centre[1] - 0.4, centre[1] + 0.4, 152, 153, bottom=True)

# Street level: ground, lamps and parked cars.
extent = 3 * CELL + 6
add_face(road, [(-extent, -extent, 0), (extent, -extent, 0), (extent, extent, 0), (-extent, extent, 0)],
         [(-extent / CELL, -extent / CELL), (extent / CELL, -extent / CELL), (extent / CELL, extent / CELL),
          (-extent / CELL, extent / CELL)])
for i in range(-3, 4):
    x = i * CELL
    for y in np.arange(-3 * CELL + 14, 3 * CELL, 18):
        if abs((y % CELL) - 0) < 7 or abs((y % CELL) - CELL) < 7:
            continue
        side = 1 if int(y // 18) % 2 else -1
        base_x = x + side * 4.9
        add_box(metal, base_x - 0.09, base_x + 0.09, y - 0.09, y + 0.09, 0, 6.2)
        add_box(metal, min(base_x, base_x - side * 1.4), max(base_x, base_x - side * 1.4), y - 0.07, y + 0.07, 6.1, 6.24, bottom=True)
        head = base_x - side * 1.4
        add_box(NEON["white" if abs(i) % 2 else "cyan"], head - 0.35, head + 0.35, y - 0.18, y + 0.18, 5.96, 6.1, bottom=True)

# Sky bridges between neighbouring towers, away from the flight path streets.
for x_street, y, z in ((-36, -52, 21), (-36, 20, 33), (-72, -18, 26), (-36, 58, 24)):
    add_box(metal, x_street - 8, x_street + 8, y - 1.6, y + 1.6, z, z + 3.0, bottom=True)
    for offset in (-1.62, 1.62):
        add_box(NEON["cyan"], x_street - 7.5, x_street + 7.5, y + offset - 0.02, y + offset + 0.02, z + 1.2, z + 1.55)

# Elevated monorail along the street y = -72.
TRACK_Y, TRACK_Z = -72.0, 11.0
add_box(metal, -extent, extent, TRACK_Y - 1.0, TRACK_Y + 1.0, TRACK_Z - 0.8, TRACK_Z, bottom=True)
for offset in (-1.05, 1.05):
    add_box(NEON["violet"], -extent, extent, TRACK_Y + offset - 0.05, TRACK_Y + offset + 0.05, TRACK_Z - 0.45, TRACK_Z - 0.3)
for x in np.arange(-extent + 8, extent, 24):
    add_box(metal, x - 0.6, x + 0.6, TRACK_Y - 0.6, TRACK_Y + 0.6, 0, TRACK_Z - 0.8)

statics.extend(flush_batches())
c.join_by_material(statics, "city")


# --- Animated vehicles (shared meshes keep the draw calls and the file small) ----------------

def hull(length, width, height, sharpness):
    """Smooth vehicle body lofted from superellipse sections."""
    rings = []
    for k in range(17):
        t = k / 16
        x = (t - 0.5) * length
        scale = math.sin(math.pi * min(max(t * 0.86 + 0.07, 0), 1)) ** 0.55
        ring = []
        for s in range(20):
            a = 2 * math.pi * s / 20
            cy, cz = math.cos(a), math.sin(a)
            ring.append(Vector((x, width / 2 * scale * math.copysign(abs(cy) ** sharpness, cy),
                                height / 2 * scale * math.copysign(abs(cz) ** sharpness, cz))))
        rings.append(ring)
    return c.loft(rings)


def vehicle_mesh(paint, glow):
    vertices, faces = hull(5.6, 2.4, 1.0, 0.6)
    parts = [use_swatch(c.add_mesh("hull", vertices, faces, vehicle_material), paint)]
    cabin_v, cabin_f = hull(2.6, 1.6, 0.9, 0.75)
    cabin_v = [v + Vector((0.2, 0, 0.45)) for v in cabin_v]
    parts.append(use_swatch(c.add_mesh("cabin", cabin_v, cabin_f, vehicle_material), SWATCH_GLASS))
    for part in parts:
        c.fix_normals(part)
    for side in (-1, 1):
        parts.append(use_swatch(c.tube([(-2.5, side * 1.05, -0.1), (0.9, side * 1.17, -0.1)], 0.1, vehicle_material,
                                       sides=6), SWATCH_NEON + glow))
        parts.append(use_swatch(c.box((2.55, side * 0.55, 0.0), (0.12, 0.45, 0.14), vehicle_material), SWATCH_WHITE))
        parts.append(use_swatch(c.box((-2.55, side * 0.6, 0.05), (0.14, 0.55, 0.18), vehicle_material), SWATCH_RED))
        parts.append(use_swatch(c.box((-1.4, side * 1.35, -0.15), (1.4, 0.35, 0.3), vehicle_material, bevel=0.1),
                                SWATCH_METAL))
    return merge_parts(parts)


def animate(obj, pose, step=3):
    """Keyframes location and heading from pose(t) -> (position, yaw, roll)."""
    obj.rotation_mode = "QUATERNION"
    previous = None
    for frame in range(0, FRAMES + 1, step):
        position, yaw, roll = pose(frame / FRAMES)
        rotation = (Matrix.Rotation(yaw, 4, "Z") @ Matrix.Rotation(roll, 4, "X")).to_quaternion()
        if previous is not None:
            rotation.make_compatible(previous)
        previous = rotation
        obj.location, obj.rotation_quaternion = position, rotation
        obj.keyframe_insert("location", frame=frame)
        obj.keyframe_insert("rotation_quaternion", frame=frame)


def instance(name, mesh, pose):
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    animate(obj, pose)
    return obj


fleet = [vehicle_mesh(k, k) for k in range(4)]


def lane_pose(axis, offset, altitude, direction, phase, half_length=150.0):
    """Straight traffic lane; vehicles re-enter at the far end outside the city."""
    def pose(t):
        travel = ((t * direction + phase) % 1.0) * 2 * half_length - half_length
        bob = 0.5 * math.sin(2 * math.pi * (3 * t + phase))
        if axis == "x":
            return (travel, offset, altitude + bob), 0.0 if direction > 0 else math.pi, 0.0
        return (offset, travel, altitude + bob), math.pi / 2 * direction, 0.0
    return pose


lanes = [("x", -36 - 1.8, 44, 1), ("x", -36 + 1.8, 48, -1), ("y", 72 - 1.8, 56, 1), ("y", 72 + 1.8, 60, -1),
         ("y", -72, 38, 1), ("x", 72, 66, -1), ("x", 108, 30, 1), ("y", -108, 74, -1)]
number = 0
for axis, offset, altitude, direction in lanes:
    for k in range(3):
        instance(f"flyer_{number:02d}", fleet[number % 4], lane_pose(axis, offset, altitude, direction, k / 3 + rng.uniform(0, 0.2)))
        number += 1


def circle_pose(radius, altitude, turns, phase):
    def pose(t):
        angle = 2 * math.pi * (turns * t + phase)
        direction = 1 if turns > 0 else -1
        return ((18 + radius * math.cos(angle), 18 + radius * math.sin(angle), altitude),
                angle + direction * math.pi / 2, -0.25 * direction)
    return pose


for k in range(4):
    instance(f"patrol_{k}", fleet[k], circle_pose(24 + 4 * k, 88 + 7 * k, 1 if k % 2 else -1, k / 4))

# Ground traffic on the main avenue.
for k in range(6):
    lane, direction = (2.3, 1) if k % 2 else (-2.3, -1)
    mesh = fleet[(k + 1) % 4]
    def pose(t, lane=lane, direction=direction, phase=k / 6):
        travel = ((t * direction + phase) % 1.0) * 2 * extent - extent
        return (lane, travel, 0.75), math.pi / 2 * direction, 0.0
    instance(f"car_{k}", mesh, pose)


def train_car():
    parts = [use_swatch(c.box((0, 0, 0), (7.6, 2.4, 2.3), vehicle_material, bevel=0.7), 3)]
    for side in (-1.21, 1.21):
        parts.append(use_swatch(c.box((0, side, 0.3), (6.4, 0.04, 0.8), vehicle_material), SWATCH_WHITE))
        parts.append(use_swatch(c.box((0, side, -0.6), (7.2, 0.05, 0.14), vehicle_material), SWATCH_NEON + 1))
    return merge_parts(parts)


car_mesh = train_car()
for k in range(5):
    def pose(t, offset=(k - 2) * 8.1):
        return (70.0 * math.sin(2 * math.pi * t) + offset, TRACK_Y, TRACK_Z + 1.2), 0.0, 0.0
    instance(f"train_{k}", car_mesh, pose)

# Rotating holographic ring around the landmark.
ring_parts = [c.revolve([(15.0, -0.12), (15.5, 0.0), (15.0, 0.12)], 96, NEON["cyan"], axis="Z")]
for k in range(48):
    angle = 2 * math.pi * k / 48
    if k % 4 == 3:
        continue
    ring_parts.append(c.box((17.0 * math.cos(angle), 17.0 * math.sin(angle), 0), (0.08, 1.7, 1.4 if k % 4 == 0 else 0.5),
                            NEON["magenta" if k % 4 == 0 else "cyan"], rotation=(0, 0, angle)))
for k, word in enumerate(("NOVA CORP", "未来都市", "NOVA CORP", "未来都市")):
    angle = math.pi / 2 * k
    normal = Vector((math.cos(angle), math.sin(angle), 0))
    add_text(word, 2.6, normal * 17.4, normal, NEON["white"])
ring_parts.extend(flush_batches())
bpy.context.view_layer.update()
for part in ring_parts:
    part.data.transform(part.matrix_world)
    part.matrix_world = Matrix.Identity(4)
ring = c.join_by_material(ring_parts, "ring")
for part in ring:
    part.location = (centre[0], centre[1], 40.0)
    animate(part, lambda t: ((centre[0], centre[1], 40.0 + 1.5 * math.sin(2 * math.pi * t)), 2 * math.pi * t, 0.0), step=5)


# --- Cameras -----------------------------------------------------------------------------

def rounded_route(corners, radius):
    """Closed route along the streets with circular turns, as a dense point list."""
    points = []
    count = len(corners)
    for i in range(count):
        previous, corner, following = (Vector((*corners[(i + k) % count], 0)) for k in (-1, 0, 1))
        enter = corner + (previous - corner).normalized() * radius
        leave = corner + (following - corner).normalized() * radius
        for s in range(13):
            t = s / 12
            points.append(enter.lerp(corner, t).lerp(corner.lerp(leave, t), t))
        next_enter = following + (corner - following).normalized() * radius
        length = (next_enter - leave).length
        for s in range(1, max(int(length), 1)):
            points.append(leave.lerp(next_enter, s / max(int(length), 1)))
    return points


route = rounded_route([(0, -108), (0, 72), (72, 72), (72, -36), (36, -36), (36, -108)], 7.0)
distances = np.cumsum([0.0] + [(route[(i + 1) % len(route)] - route[i]).length for i in range(len(route))])


def along_route(t):
    d = (t % 1.0) * distances[-1]
    i = int(min(np.searchsorted(distances, d, side="right") - 1, len(route) - 1))
    a, b = route[i], route[(i + 1) % len(route)]
    f = (d - distances[i]) / max(distances[i + 1] - distances[i], 1e-6)
    p = a.lerp(b, f)
    return Vector((p.x, p.y, 17.0 + 7.0 * math.sin(2 * math.pi * 3 * (t % 1.0))))


def flythrough(t):
    position = along_route(t)
    ahead = sum((along_route(t + k * 0.006) for k in range(3, 10)), Vector()) / 7
    return position, ahead + Vector((0, 0, 1.0))


def aerial(t):
    angle = 2 * math.pi * t - math.pi / 3
    return (175 * math.cos(angle), 175 * math.sin(angle), 105 + 20 * math.sin(2 * math.pi * t)), (6, 6, 28)


def street(t):
    swing = 0.5 - 0.5 * math.cos(2 * math.pi * t)
    y = -102.0 + 75.0 * swing
    return (-1.6 + 0.8 * math.sin(4 * math.pi * t), y, 2.3 + 2.0 * swing), (2.0 + 6.0 * swing, y + 40.0, 9.0 + 16.0 * swing)


c.add_camera("Camera_Flythrough", 22, flythrough, FRAMES, step=2, clip=(0.3, 1500))
c.add_camera("Camera_Aerial", 40, aerial, FRAMES, clip=(1.0, 1500))
c.add_camera("Camera_Street", 24, street, FRAMES, clip=(0.3, 1500))

c.export_glb(os.path.abspath(OUTPUT))
print("exported", os.path.abspath(OUTPUT))
