"""Procedural 427-style roadster: original geometry, no third-party assets or logos.

Usage: blender --background --factory-startup --python tools/blender/cobra_roadster.py
"""
import math
import os
import sys

sys.path.append(os.path.dirname(__file__))
import bpy
import numpy as np
from mathutils import Vector

import common as c

FRAMES = 600  # 20 s at 30 fps; divides the editor's default 60 s section
OUTPUT = os.path.join(os.path.dirname(__file__), "..", "..", "assets", "models", "CobraRoadster",
                      "CobraRoadster.glb")

c.reset_scene(FRAMES)
rng = np.random.default_rng(427)


# --- Materials ------------------------------------------------------------------

def paint_texture():
    """Deep blue paint with twin white racing stripes, projected from above."""
    width, height = 2048, 1024
    u = (np.arange(width) + 0.5) / width
    v = 1.0 - (np.arange(height) + 0.5) / height
    y = v * 2.2 - 1.1
    yy = np.repeat(y[:, None], width, axis=1)
    rgb = np.empty((height, width, 3), np.float32)
    rgb[:] = (0.035, 0.09, 0.36)
    rgb += rng.normal(0.0, 0.012, (height, width, 1)).astype(np.float32) * (0.4, 0.6, 1.0)  # metal flakes
    stripe = (np.abs(yy) > 0.055) & (np.abs(yy) < 0.175)
    pinstripe = (np.abs(yy) > 0.195) & (np.abs(yy) < 0.212)
    rgb[stripe | pinstripe] = (0.90, 0.90, 0.88)
    return rgb


paint = c.make_material("paint", metallic=0.55, roughness=0.18, base_image=c.make_image("paint", paint_texture()))
chrome = c.make_material("chrome", color=(0.82, 0.82, 0.84), metallic=1.0, roughness=0.08)
alloy = c.make_material("alloy", color=(0.55, 0.56, 0.58), metallic=1.0, roughness=0.28)
steel = c.make_material("brake_steel", color=(0.12, 0.12, 0.13), metallic=1.0, roughness=0.45)
caliper = c.make_material("caliper_red", color=(0.45, 0.01, 0.01), metallic=0.2, roughness=0.35)
rubber = c.make_material("rubber", color=(0.012, 0.012, 0.013), roughness=0.82)
matte = c.make_material("matte_black", color=(0.008, 0.008, 0.009), roughness=0.7)
leather = c.make_material("leather", color=(0.11, 0.035, 0.012), roughness=0.55)
glass = c.make_material("glass", color=(0.75, 0.85, 0.9), roughness=0.02, transmission=0.88)
headlight = c.make_material("headlight_lens", color=(0.75, 0.75, 0.7), roughness=0.05, emission=(0.28, 0.25, 0.18))
tail = c.make_material("tail_lens", color=(0.4, 0.0, 0.0), roughness=0.1, emission=(0.35, 0.0, 0.0))
amber = c.make_material("amber_lens", color=(0.6, 0.25, 0.0), roughness=0.1, emission=(0.3, 0.12, 0.0))
white = c.make_material("decal_white", color=(0.8, 0.8, 0.78), roughness=0.35)
black_decal = c.make_material("decal_black", color=(0.01, 0.01, 0.01), roughness=0.3)
dial = c.make_material("dial", color=(0.02, 0.02, 0.02), roughness=0.2, emission=(0.02, 0.09, 0.07))


def paint_uv(v):
    return ((v.x + 2.2) / 4.4, (v.y + 1.1) / 2.2)


# --- Body shell (lofted cross sections) -------------------------------------------

# x, half width, belt height, fender crest, fender valley, hood/deck centre, floor
STATIONS = [
    (-2.00, 0.47, 0.44, 0.55, 0.55, 0.56, 0.27),
    (-1.90, 0.64, 0.49, 0.66, 0.63, 0.65, 0.22),
    (-1.65, 0.79, 0.54, 0.77, 0.71, 0.75, 0.18),
    (-1.40, 0.87, 0.55, 0.86, 0.75, 0.79, 0.16),
    (-1.13, 0.90, 0.56, 0.89, 0.76, 0.80, 0.16),
    (-0.80, 0.81, 0.54, 0.80, 0.77, 0.81, 0.15),
    (-0.50, 0.74, 0.52, 0.73, 0.75, 0.80, 0.15),
    (-0.10, 0.73, 0.51, 0.71, 0.74, 0.78, 0.15),
    (0.35, 0.73, 0.52, 0.73, 0.76, 0.82, 0.15),
    (0.75, 0.76, 0.52, 0.75, 0.73, 0.81, 0.16),
    (1.15, 0.86, 0.53, 0.83, 0.70, 0.77, 0.17),
    (1.50, 0.77, 0.51, 0.75, 0.66, 0.71, 0.18),
    (1.80, 0.62, 0.47, 0.63, 0.61, 0.64, 0.21),
    (1.94, 0.50, 0.43, 0.54, 0.54, 0.56, 0.24),
    (2.00, 0.40, 0.41, 0.49, 0.50, 0.51, 0.28),
]
COLUMNS = list(zip(*STATIONS))


def station(x):
    return [c.pchip(COLUMNS[0], COLUMNS[k], x) for k in range(1, 7)]


def cross_section(x, shrink=1.0, center_z=None):
    w, zm, zf, zv, zh, zb = station(x)
    half = [(0.0, zb), (0.45 * w, zb), (0.80 * w, zb + 0.005), (0.95 * w, zb + 0.07), (0.995 * w, zm - 0.10),
            (w, zm + 0.02), (0.95 * w, zm + 0.55 * (zf - zm)), (0.80 * w, zf), (0.62 * w, 0.5 * (zf + zv) + 0.008),
            (0.42 * w, zv + 0.004), (0.2 * w, 0.5 * (zv + zh) + 0.01), (0.0, zh)]
    mirrored_start = [(-half[1][0], half[1][1])]
    mirrored_end = [(-half[-2][0], half[-2][1])]
    control = [Vector((y, z, 0)) for y, z in mirrored_start + half + mirrored_end]
    curve = c.catmull_rom(control, 6)[6:6 * len(half) + 1]
    ring = [Vector((x, p.x, p.y)) for p in curve]
    ring += [Vector((x, -p.x, p.y)) for p in reversed(curve[1:-1])]
    if shrink != 1.0:
        ring = [Vector((v.x, v.y * shrink, center_z + (v.z - center_z) * shrink)) for v in ring]
    return ring


xs = np.concatenate([np.linspace(-2.0, -1.6, 14)[:-1], np.linspace(-1.6, 1.6, 150)[:-1], np.linspace(1.6, 2.0, 18)])
rings = [cross_section(float(x)) for x in xs]
# Rounded end caps.
for offset, shrink in ((0.012, 0.93), (0.022, 0.78), (0.028, 0.5), (0.03, 0.2)):
    front = cross_section(2.0, shrink, 0.40)
    rings.append([Vector((2.0 + offset, v.y, v.z)) for v in front])
    back = cross_section(-2.0, shrink, 0.42)
    rings.insert(0, [Vector((-2.0 - offset, v.y, v.z)) for v in back])

vertices, faces = c.loft(rings)
body = c.add_mesh("body", vertices, faces, paint, uv=paint_uv, smooth_angle=50)
c.fix_normals(body)
uncut = body.copy()
uncut.data = body.data.copy()
bpy.context.scene.collection.objects.link(uncut)
tree = c.surface_tree(uncut)


def side_point(x, z, side, lift=0.0):
    hit, normal, _, _ = tree.ray_cast(Vector((x, side * 3.0, z)), Vector((0, -side, 0)))
    if hit is None:
        return Vector((x, side * station(x)[0], z))
    return hit + normal * lift


def top_point(x, y, lift=0.0):
    hit, normal, _, _ = tree.ray_cast(Vector((x, y, 3.0)), Vector((0, 0, -1)))
    return hit + normal * lift if hit else Vector((x, y, station(x)[4]))


def front_point(y, z, lift=0.0, direction=1):
    hit, normal, _, _ = tree.ray_cast(Vector((direction * 4.0, y, z)), Vector((-direction, 0, 0)))
    return hit + normal * lift if hit else Vector((direction * 2.0, y, z))


# --- Openings: wheel wells, grille mouth and cockpit -----------------------------

AXLES = {"front": (1.15, 0.34, 0.73, 0.23), "rear": (-1.13, 0.34, 0.75, 0.29)}  # x, radius, track, width
cutters = []
for name, (axle_x, radius, track, width) in AXLES.items():
    for side in (-1, 1):
        cutters.append(c.revolve([(0.001, -0.36), (0.425, -0.36), (0.425, 0.36), (0.001, 0.36)], 64, matte,
                                 center=(axle_x, side * 0.82, radius), axis="Y", name="well"))

mouth = c.revolve([(0.001, -0.3), (1.0, -0.3), (1.0, 0.3), (0.001, 0.3)], 64, matte, axis="X", name="mouth")
mouth.data.transform(__import__("mathutils").Matrix.Diagonal((1.0, 0.30, 0.115, 1.0)))
mouth.location = (2.0, 0.0, 0.37)
cutters.append(mouth)


def rounded_rectangle(x0, x1, half_y, radius, segments=10):
    points = []
    for cx, cy, start in ((x1 - radius, half_y - radius, 0), (x0 + radius, half_y - radius, 90),
                          (x0 + radius, -half_y + radius, 180), (x1 - radius, -half_y + radius, 270)):
        for s in range(segments + 1):
            angle = math.radians(start + 90 * s / segments)
            points.append((cx + radius * math.cos(angle), cy + radius * math.sin(angle)))
    return points


outline = rounded_rectangle(-0.70, 0.18, 0.57, 0.2)
prism_vertices, prism_faces = c.loft([[Vector((x, y, z)) for x, y in outline] for z in (0.33, 1.4)])
cockpit = c.add_mesh("cockpit_cutter", prism_vertices, prism_faces, leather)
c.fix_normals(cockpit)
cutters.append(cockpit)
c.boolean_difference(body, cutters)

statics = [body]

# Leather wrapped coaming around the cockpit.
coaming = [top_point(x, y, 0.004) for x, y in outline]
statics.append(c.tube(coaming, 0.022, leather, sides=10, closed=True))


# --- Grille ------------------------------------------------------------------------

rim = []
for k in range(64):
    angle = 2 * math.pi * k / 64
    rim.append(front_point(0.312 * math.cos(angle), 0.37 + 0.125 * math.sin(angle), 0.006))
statics.append(c.tube(rim, 0.016, chrome, sides=12, closed=True))
statics.append(c.box((1.80, 0, 0.37), (0.02, 0.62, 0.24), matte))
for k in range(-9, 10):
    statics.append(c.tube([(1.91, k * 0.031, 0.25), (1.93, k * 0.031, 0.37), (1.91, k * 0.031, 0.49)],
                          0.0035, alloy, sides=6))
for z in (0.32, 0.37, 0.42):
    statics.append(c.tube([(1.91, -0.29, z), (1.925, 0.0, z), (1.91, 0.29, z)], 0.0045, chrome, sides=6))


# --- Fender lips, door seams, vents and hood details -------------------------------

for axle_x, radius, _, _ in AXLES.values():
    for side in (-1, 1):
        lip = []
        for k in range(33):
            angle = math.pi * (k / 32 * 1.08 - 0.04)
            x, z = axle_x + 0.437 * math.cos(angle), radius + 0.437 * math.sin(angle)
            lip.append(side_point(x, max(z, 0.2), side, 0.002))
        statics.append(c.tube(lip, 0.017, paint, sides=8, uv=paint_uv))

for side in (-1, 1):
    door = [(0.30, 0.66), (0.31, 0.45), (0.27, 0.27), (0.10, 0.235), (-0.45, 0.235), (-0.62, 0.30),
            (-0.66, 0.50), (-0.64, 0.66)]
    seam = [side_point(p.x, p.y, side, 0.001) for p in c.catmull_rom([(x, z, 0) for x, z in door], 8)]
    statics.append(c.tube(seam, 0.0045, matte, sides=6))
    statics.append(c.tube([side_point(-0.47, 0.60, side, 0.012), side_point(-0.34, 0.60, side, 0.012)],
                          0.011, chrome, sides=10))
    for k in range(3):  # engine bay vents behind the front wheel
        x = 0.62 - k * 0.07
        slot = [side_point(x - 0.045 * t, 0.43 + 0.19 * t, side, 0.004) for t in np.linspace(0, 1, 8)]
        statics.append(c.tube(slot, 0.011, matte, sides=8))
        statics.append(c.tube([p + Vector((0.016, side * 0.002, 0)) for p in slot], 0.0045, chrome, sides=6))

# Hood scoop with an open mouth.
scoop_rings = []
for k in range(17):
    t = k / 16
    x = 0.55 + 0.50 * t
    height = 0.085 * math.sin(min(t * 1.25, 1.0) * math.pi / 2)
    half_width = 0.10 + 0.09 * t
    ring = []
    for s in range(17):
        angle = math.pi * s / 16
        y = half_width * math.cos(angle)
        ring.append(Vector((x, y, top_point(x, y).z - 0.008 + height * math.sin(angle) ** 0.55)))
    for s in range(1, 16):
        y = -half_width + 2 * half_width * s / 16
        ring.append(Vector((x, y, top_point(x, y).z - 0.03)))
    scoop_rings.append(ring)
scoop_vertices, scoop_faces = c.loft(scoop_rings)
scoop = c.add_mesh("scoop", scoop_vertices, scoop_faces, paint, uv=paint_uv)
c.fix_normals(scoop)
statics.append(scoop)
scoop_front = [Vector((1.0515, v.y * 0.86, v.z - 0.006)) for v in scoop_rings[-1][:17]]
statics.append(c.add_mesh("scoop_mouth", scoop_front, [tuple(range(17))], matte))

# Hood shut line and fuel cap.
hood = [(1.72, 0.0), (1.70, 0.22), (1.55, 0.34), (0.48, 0.40), (0.40, 0.30), (0.40, 0.0)]
half_hood = c.catmull_rom([(x, y, 0) for x, y in hood], 8)
loop = [top_point(p.x, p.y, 0.001) for p in half_hood]
loop += [top_point(p.x, -p.y, 0.001) for p in reversed(half_hood[1:-1])]
statics.append(c.tube(loop, 0.004, matte, sides=6, closed=True))
cap = top_point(-1.42, 0.45)
statics.append(c.revolve([(0.001, 0.0), (0.055, 0.0), (0.07, 0.012), (0.06, 0.026), (0.03, 0.028), (0.001, 0.034)],
                         40, chrome, center=cap, axis="Z"))


# --- Lights ------------------------------------------------------------------------

def lamp(position, direction, radius, lens, bezel=0.014):
    """Chrome bezel with a domed lens facing +X (direction 1) or -X (direction -1)."""
    px, py, pz = position
    housing = [(0.001, -0.12), (radius * 0.8, -0.10), (radius * 1.08, -0.01), (radius * 1.02, 0.016),
               (radius, 0.02)]
    statics.append(c.revolve([(r, h * direction) for r, h in housing], 40, paint, center=position, axis="X",
                             uv=paint_uv))
    statics.append(c.revolve([(radius + bezel * math.cos(a), direction * (0.02 + bezel * math.sin(a)))
                              for a in np.linspace(0, 2 * math.pi, 13)], 48, chrome, center=position, axis="X"))
    dome = [(radius * math.cos(a), direction * (0.018 + radius * 0.34 * math.sin(a)))
            for a in np.linspace(0, math.pi / 2, 9)]
    dome[-1] = (0.001, dome[-1][1])
    statics.append(c.revolve(dome, 40, lens, center=position, axis="X"))


for side in (-1, 1):
    head = front_point(side * 0.50, 0.565)
    lamp((head.x + 0.005, head.y, head.z), 1, 0.095, headlight)
    indicator = front_point(side * 0.44, 0.34)
    lamp((indicator.x - 0.005, indicator.y, indicator.z), 1, 0.038, amber, bezel=0.008)
    rear = front_point(side * 0.55, 0.57, direction=-1)
    lamp((rear.x - 0.004, rear.y, rear.z), -1, 0.05, tail, bezel=0.01)

# Front and rear "nerf bar" bumpers with overriders, and a number plate.
for direction, z in ((1, 0.27), (-1, 0.33)):
    bar = [(direction * 1.96, -0.50, z), (direction * 2.09, -0.34, z), (direction * 2.11, 0.0, z),
           (direction * 2.09, 0.34, z), (direction * 1.96, 0.50, z)]
    statics.append(c.tube(c.catmull_rom(bar, 8), 0.026, chrome, sides=12))
    for side in (-0.24, 0.24):
        statics.append(c.tube([(direction * 2.11, side, z - 0.06), (direction * 2.125, side, z + 0.09)],
                              0.022, chrome, sides=10))
        statics.append(c.tube([(direction * 1.88, side, z), (direction * 2.09, side, z)], 0.015, matte, sides=8))
statics.append(c.box((-2.05, 0, 0.52), (0.012, 0.36, 0.11), white, bevel=0.004))


# --- Side pipes and headers ----------------------------------------------------------

for side in (-1, 1):
    y = side * 0.87
    for k in range(4):
        start_x = 0.74 - k * 0.055
        path = [(start_x, side * 0.66, 0.56 - k * 0.012), (start_x - 0.01, side * 0.80, 0.53 - k * 0.012),
                (start_x - 0.06, side * 0.875, 0.43), (start_x - 0.14, y + side * (k - 1.5) * 0.012, 0.30),
                (start_x - 0.26, y, 0.235)]
        statics.append(c.tube(c.catmull_rom(path, 10), 0.027, chrome, sides=12))
    statics.append(c.tube([(0.50, y, 0.235), (0.25, y, 0.23), (-0.55, y, 0.23), (-0.68, y, 0.23)],
                          [0.052, 0.068, 0.068, 0.045], chrome, sides=24))
    statics.append(c.revolve([(0.045, -0.09), (0.047, 0.07), (0.056, 0.09), (0.05, 0.10), (0.04, 0.09),
                              (0.038, -0.05)], 32, chrome, center=(-0.76, y, 0.23), axis="X"))
    statics.append(c.revolve([(0.001, -0.04), (0.038, -0.04)], 24, matte, center=(-0.74, y, 0.23), axis="X"))
    for k in range(9):  # heat shield straps
        statics.append(c.revolve([(0.076 + 0.004 * math.sin(a), 0.011 * math.cos(a))
                                  for a in np.linspace(0, 2 * math.pi, 9)], 32, matte,
                                 center=(0.14 - k * 0.07, y, 0.23), axis="X"))


# --- Windshield, mirrors, roll bar ------------------------------------------------------

def windshield_point(y, s):
    curve = (y / 0.66) ** 2
    return Vector((0.30 - 0.11 * curve - 0.17 * s, y * (1.0 - 0.04 * s), 0.795 + (0.31 - 0.02 * curve) * s))


columns, rows = 32, 8
glass_vertices = [windshield_point(-0.64 + 1.28 * i / columns, j / rows)
                  for j in range(rows + 1) for i in range(columns + 1)]
glass_faces = [(j * (columns + 1) + i, j * (columns + 1) + i + 1, (j + 1) * (columns + 1) + i + 1,
                (j + 1) * (columns + 1) + i) for j in range(rows) for i in range(columns)]
statics.append(c.add_mesh("windshield", glass_vertices, glass_faces, glass))
frame = [windshield_point(-0.65 + 1.3 * i / 40, 0.0) for i in range(41)]
frame += [windshield_point(0.65, j / 10) for j in range(1, 11)]
frame += [windshield_point(0.65 - 1.3 * i / 40, 1.0) for i in range(1, 41)]
frame += [windshield_point(-0.65, 1.0 - j / 10) for j in range(1, 10)]
statics.append(c.tube(frame, 0.017, chrome, sides=12, closed=True))
for side in (-1, 1):
    statics.append(c.tube([(0.22, side * 0.66, 0.77), (0.13, side * 0.67, 0.93), (0.05, side * 0.655, 1.03)],
                          0.014, chrome, sides=8))
# Bullet mirror on the driver's side (left, +Y).
mirror = side_point(0.52, 0.70, 1)
statics.append(c.tube([mirror, mirror + Vector((0.0, 0.05, 0.11))], 0.012, chrome, sides=8))
statics.append(c.revolve([(0.001, -0.055), (0.035, -0.045), (0.058, -0.01), (0.062, 0.03), (0.055, 0.036),
                          (0.001, 0.036)], 32, chrome, center=mirror + Vector((0.0, 0.055, 0.14)), axis="X"))

hoop = [(-0.78, 0.04, 0.76), (-0.79, 0.05, 1.02), (-0.80, 0.11, 1.14), (-0.80, 0.29, 1.17), (-0.80, 0.47, 1.14),
        (-0.79, 0.53, 1.02), (-0.78, 0.54, 0.76)]
statics.append(c.tube(c.catmull_rom(hoop, 8), 0.028, chrome, sides=16))
statics.append(c.tube([(-0.80, 0.29, 1.16), (-1.25, 0.34, 0.80)], 0.022, chrome, sides=12))


# --- Interior ------------------------------------------------------------------------

statics.append(c.box((-0.26, 0, 0.34), (0.90, 1.14, 0.03), matte))
statics.append(c.box((-0.26, 0, 0.43), (0.88, 0.16, 0.18), leather, bevel=0.05))  # transmission tunnel
for side in (-1, 1):
    y = side * 0.31
    statics.append(c.box((-0.33, y, 0.45), (0.46, 0.36, 0.11), leather, bevel=0.05))
    statics.append(c.box((-0.60, y, 0.66), (0.13, 0.36, 0.50), leather, bevel=0.06,
                         rotation=(0, math.radians(-13), 0)))
    statics.append(c.box((-0.68, y, 0.91), (0.09, 0.19, 0.12), leather, bevel=0.035,
                         rotation=(0, math.radians(-10), 0)))
    for offset in (-0.17, 0.17):  # side bolsters
        statics.append(c.tube(c.catmull_rom([(-0.15, y + offset, 0.52), (-0.50, y + offset, 0.53),
                                             (-0.58, y + offset, 0.66), (-0.63, y + offset, 0.86)], 8),
                              0.035, leather, sides=12))
    for k in (-0.07, 0.0, 0.07):  # pleats
        statics.append(c.tube([(-0.14, y + k, 0.508), (-0.46, y + k, 0.508), (-0.545, y + k, 0.66),
                               (-0.60, y + k, 0.86)], 0.004, matte, sides=6))

statics.append(c.box((0.11, 0, 0.70), (0.12, 1.10, 0.15), matte, bevel=0.03))
for y, radius in ((0.36, 0.055), (0.22, 0.055), (0.05, 0.036), (-0.04, 0.036), (-0.13, 0.036)):
    statics.append(c.revolve([(0.001, -0.012), (radius, -0.012)], 24, dial, center=(0.055, y, 0.71), axis="X"))
    statics.append(c.revolve([(radius + 0.007 * math.cos(a), -0.012 + 0.007 * math.sin(a))
                              for a in np.linspace(0, 2 * math.pi, 9)], 24, chrome, center=(0.055, y, 0.71), axis="X"))

hub = Vector((-0.09, 0.31, 0.75))
tilt = math.radians(22)
wheel_axes = (Vector((0, 1, 0)), Vector((math.sin(tilt), 0, math.cos(tilt))))


def steering_point(angle, radius):
    return hub + wheel_axes[0] * radius * math.cos(angle) + wheel_axes[1] * radius * math.sin(angle)


statics.append(c.tube([steering_point(2 * math.pi * k / 48, 0.17) for k in range(48)], 0.017, matte,
                      sides=10, closed=True))
for angle in (math.radians(0), math.radians(180), math.radians(270)):
    statics.append(c.tube([hub, steering_point(angle, 0.165)], 0.008, chrome, sides=8))
statics.append(c.tube([hub, hub + Vector((0.2, 0, -0.07))], 0.018, chrome, sides=10))
statics.append(c.tube([(-0.12, 0.0, 0.50), (-0.14, 0.0, 0.63)], 0.012, chrome, sides=8))  # gear lever
statics.append(c.revolve([(0.001, -0.028), (0.022, -0.018), (0.028, 0.0), (0.022, 0.018), (0.001, 0.028)],
                         20, matte, center=(-0.14, 0.0, 0.65), axis="Z"))


# --- Door roundels with a racing number ------------------------------------------------

def project_on_side(obj_vertices, side, lift):
    return [side_point(v.x, v.z, side, lift) for v in obj_vertices]


def number_vertices(text, size=0.19):
    curve = bpy.data.curves.new("number", "FONT")
    curve.body, curve.size, curve.align_x, curve.align_y = text, size, "CENTER", "CENTER"
    curve.offset = size * 0.02
    obj = bpy.data.objects.new("number", curve)
    bpy.context.scene.collection.objects.link(obj)
    mesh = bpy.data.meshes.new_from_object(obj.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    bpy.data.objects.remove(obj)
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bmesh.ops.subdivide_edges(bm, edges=bm.edges, cuts=2, use_grid_fill=True)
    bm.to_mesh(mesh)
    bm.free()
    points = [v.co.copy() for v in mesh.vertices]
    polygons = [list(p.vertices) for p in mesh.polygons]
    bpy.data.meshes.remove(mesh)
    return points, polygons


for side in (-1, 1):
    cx, cz = -0.17, 0.485
    disk, disk_faces = [], []
    rings_count, segments = 8, 48
    for r in range(rings_count + 1):
        for s in range(segments):
            radius = 0.165 * r / rings_count
            angle = 2 * math.pi * s / segments
            disk.append(Vector((cx + radius * math.cos(angle), 0, cz + radius * math.sin(angle))))
    for r in range(rings_count):
        for s in range(segments):
            a, b = r * segments + s, r * segments + (s + 1) % segments
            face = (a, b, b + segments, a + segments)
            disk_faces.append(face if side > 0 else tuple(reversed(face)))
    statics.append(c.add_mesh("roundel", project_on_side(disk, side, 0.006), disk_faces, white))
    points, polygons = number_vertices("98")
    placed = [Vector((cx - side * p.x, 0, cz + p.y)) for p in points]
    number = c.add_mesh("number", project_on_side(placed, side, 0.010), polygons, black_decal)
    statics.append(number)

# Rear number plate lettering (facing backwards).
points, polygons = number_vertices("PHX 427", 0.085)
statics.append(c.add_mesh("plate_text", [Vector((-2.058, -p.x, 0.52 + p.y)) for p in points], polygons, black_decal))


# --- Wheels ----------------------------------------------------------------------

def build_wheel(x, z, track, width, side):
    center = (x, side * track, z)
    half = width / 2
    parts = []
    # Tyre with four circumferential grooves and shoulder sipes.
    profile = [(0.232, -half * 0.80), (0.262, -half * 0.96), (0.300, -half * 1.04), (0.325, -half * 0.98),
               (0.338, -half * 0.88)]
    for k in range(4):
        h = -half * 0.62 + k * half * 0.41
        profile += [(0.343, h - 0.011), (0.343, h - 0.006), (0.330, h - 0.004), (0.330, h + 0.004),
                    (0.343, h + 0.006), (0.343, h + 0.011)]
    profile += [(0.338, half * 0.88), (0.325, half * 0.98), (0.300, half * 1.04), (0.262, half * 0.96),
                (0.232, half * 0.80)]
    last = len(profile) - 1

    def sipes(angle, index, radius):
        shoulder = index in (3, 4) or index in (last - 3, last - 4)
        return radius - 0.006 if shoulder and int(angle / (2 * math.pi) * 216) % 4 == 0 else radius

    parts.append(c.revolve(profile, 216, rubber, center=center, axis="Y", radius_modulation=sipes,
                           smooth_angle=30, name="tyre"))
    for offset in (-half * 1.035, half * 1.035):  # raised sidewall ring
        parts.append(c.tube([(x + 0.288 * math.cos(a), side * track + offset, z + 0.288 * math.sin(a))
                             for a in np.linspace(0, 2 * math.pi, 73)[:-1]], 0.0045, rubber, sides=6, closed=True))
    face = side * half  # outer face of the wheel
    barrel = [(0.243, face * 0.92), (0.252, face * 0.86), (0.238, face * 0.80), (0.228, face * 0.55),
              (0.215, face * 0.20), (0.220, -face * 0.70), (0.240, -face * 0.82)]
    parts.append(c.revolve(barrel, 96, chrome, center=center, axis="Y", name="barrel"))
    # Two layers of laced wire spokes.
    for layer, (hub_offset, lead) in enumerate(((0.55, 0.55), (-0.15, -0.55))):
        for k in range(28):
            start = 2 * math.pi * (k + 0.5 * layer) / 28
            end = start + lead * (1 if k % 2 == 0 else -1)
            a = Vector((x + 0.072 * math.cos(start), side * track + face * hub_offset, z + 0.072 * math.sin(start)))
            b = Vector((x + 0.228 * math.cos(end), side * track + face * 0.45, z + 0.228 * math.sin(end)))
            parts.append(c.tube([a, b], 0.0048, chrome, sides=6, cap=False))
    hub_profile = [(0.001, face * 0.95), (0.030, face * 0.93), (0.052, face * 0.80), (0.078, face * 0.60),
                   (0.085, face * 0.45), (0.078, -face * 0.20), (0.001, -face * 0.20)]
    parts.append(c.revolve(hub_profile, 48, chrome, center=center, axis="Y", name="hub"))
    for k in range(3):  # knock-off spinner ears
        angle = 2 * math.pi * k / 3 + 0.4
        points = [Vector((x + r * math.cos(angle), side * track + face * 0.98, z + r * math.sin(angle)))
                  for r in (0.01, 0.055, 0.105)]
        parts.append(c.tube(points, [0.022, 0.016, 0.009], chrome, sides=10))
    # Vented brake disc and caliper.
    for offset in (-0.35, -0.55):
        parts.append(c.revolve([(0.07, face * offset - 0.008), (0.185, face * offset - 0.008),
                                (0.185, face * offset + 0.008), (0.07, face * offset + 0.008)], 72, steel,
                               center=center, axis="Y", name="disc"))
    arc = [(x - 0.16 * math.cos(a), side * track - face * 0.42, z + 0.16 * math.sin(a))
           for a in np.linspace(-0.55, 0.55, 14)]
    parts.append(c.tube(arc, 0.036, caliper, sides=12))
    return parts


for name, (axle_x, radius, track, width) in AXLES.items():
    for side in (-1, 1):
        statics.extend(build_wheel(axle_x, radius, track + (0.015 if name == "rear" else 0.01), width, side))
    statics.append(c.tube([(axle_x, -track, radius), (axle_x, track, radius)], 0.035, steel, sides=10))
statics.append(c.box((0, 0, 0.19), (2.6, 0.9, 0.07), matte, bevel=0.02))  # chassis under-tray

bpy.data.objects.remove(uncut)


# --- Studio floor with a baked contact shadow -------------------------------------

def floor_texture():
    size_x, size_y = 1024, 768
    x = (np.arange(size_x) + 0.5) / size_x * 5.8 - 2.9
    y = 2.0 - (np.arange(size_y) + 0.5) / size_y * 4.0
    xx, yy = np.meshgrid(x, y)
    radius = np.sqrt((xx / 2.9) ** 2 + (yy / 2.0) ** 2)
    shade = 0.30 - 0.19 * np.clip(radius, 0, 1) ** 1.6
    ring = np.exp(-((radius - 0.86) / 0.006) ** 2) * 0.12
    # Soft shadow of the body plus darker spots under the tyres.
    dx = np.maximum(np.abs(xx) - 1.75, 0.0)
    dy = np.maximum(np.abs(yy) - 0.70, 0.0)
    shadow = 0.78 * np.exp(-(dx ** 2 + dy ** 2) / 0.07)
    for axle_x, _, track, _ in AXLES.values():
        for side in (-1, 1):
            d = ((xx - axle_x) / 0.28) ** 2 + ((yy - side * track) / 0.17) ** 2
            shadow = 1 - (1 - shadow) * (1 - 0.85 * np.exp(-d))
    value = (shade + ring) * (1 - shadow) + rng.normal(0, 0.006, xx.shape)
    return np.stack([value * 0.96, value * 0.98, value * 1.05], axis=-1).astype(np.float32)


floor = c.make_material("studio_floor", roughness=0.35, base_image=c.make_image("studio_floor", floor_texture()))
segments = 128
disc = [Vector((0, 0, -0.002))] + [Vector((2.9 * math.cos(2 * math.pi * k / segments),
                                          2.0 * math.sin(2 * math.pi * k / segments), -0.002))
                                  for k in range(segments)]
statics.append(c.add_mesh("floor", disc, [(0, 1 + k, 1 + (k + 1) % segments) for k in range(segments)], floor,
                          uv=lambda v: ((v.x + 2.9) / 5.8, (v.y + 2.0) / 4.0)))

c.join_by_material(statics, "cobra")


# --- Animated cameras ---------------------------------------------------------------

def orbit(t):
    angle = 2 * math.pi * t + math.radians(35)
    return (5.9 * math.cos(angle), 5.9 * math.sin(angle), 1.55 + 0.35 * math.sin(2 * math.pi * t)), (0, 0, 0.45)


def hero(t):
    swing = math.sin(2 * math.pi * t)
    angle = math.radians(38) + 0.45 * swing
    distance = 4.7 - 0.5 * math.cos(2 * math.pi * t)
    height = 0.55 + 0.4 * (0.5 - 0.5 * math.cos(2 * math.pi * t))
    return (distance * math.cos(angle), distance * math.sin(angle), height), (0.15, 0.0, 0.48)


DETAIL = [((3.1, 1.9, 0.55), (1.4, 0.35, 0.45)), ((1.1, 2.3, 0.65), (0.4, 0.75, 0.33)),
          ((-1.5, 2.3, 0.95), (-0.85, 0.6, 0.45)), ((-2.4, 0.6, 1.9), (-0.4, 0.15, 0.7)),
          ((-0.6, -0.9, 2.1), (0.0, 0.15, 0.7)), ((2.2, -1.9, 1.0), (1.0, -0.3, 0.55))]
detail_positions = c.catmull_rom([p for p, _ in DETAIL], 100, closed=True)
detail_targets = c.catmull_rom([q for _, q in DETAIL], 100, closed=True)


def detail(t):
    index = int(round(t * len(detail_positions))) % len(detail_positions)
    return detail_positions[index], detail_targets[index]


c.add_camera("Camera_Hero", 50, hero, FRAMES, clip=(0.05, 100))
c.add_camera("Camera_Orbit", 50, orbit, FRAMES, clip=(0.05, 100))
c.add_camera("Camera_Detail", 58, detail, FRAMES, clip=(0.05, 100))

c.export_glb(os.path.abspath(OUTPUT))
print("exported", os.path.abspath(OUTPUT))
