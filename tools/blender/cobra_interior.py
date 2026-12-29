"""Cockpit of the procedural roadster: dashboard, instruments, seats, controls and trim.

Coordinates follow cobra_roadster.py: +X forward, +Y left (the driver's side), +Z up. Every printed
or lit detail samples one texture atlas, so instruments and labels cost a single draw call.
"""
import math

import bpy
import numpy as np
from mathutils import Vector

import common as c

# --- Texture atlas ----------------------------------------------------------------

ATLAS = 1024
SUPERSAMPLE = 3
# Regions in pixels (x, y, width, height), origin at the top left.
TACH = (0, 0, 384, 384)
SPEEDO = (384, 0, 384, 384)
SHIFT = (768, 0, 256, 256)
SMALL = [(192 * k, 384, 192, 192) for k in range(5)]
LABELS = {name: (160 * k, 576, 160, 48) for k, name in enumerate(("LIGHTS", "WIPER", "FAN", "PANEL", "IGN", "START"))}
HORN = (0, 640, 192, 192)
PLAQUE = (256, 640, 384, 112)
SWATCHES = {"red": (0.80, 0.04, 0.02), "green": (0.08, 0.70, 0.20), "amber": (0.95, 0.55, 0.02),
            "blue": (0.10, 0.30, 0.95)}
SWATCH_SIZE = 64

FACE = (0.012, 0.012, 0.014)
INK = (0.90, 0.89, 0.84)


def text_mask(text, cap_height):
    """Anti-aliased coverage of `text` in Blender's built-in font; `cap_height` is in pixels."""
    curve = bpy.data.curves.new("atlas_text", "FONT")
    curve.body = text
    obj = bpy.data.objects.new("atlas_text", curve)
    bpy.context.scene.collection.objects.link(obj)
    mesh = bpy.data.meshes.new_from_object(obj.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    mesh.calc_loop_triangles()
    points = np.array([v.co[:2] for v in mesh.vertices]) * (cap_height * SUPERSAMPLE / 0.73)
    points -= points.min(axis=0)
    width, height = (np.ceil(points.max(axis=0) / SUPERSAMPLE).astype(int) + 1) * SUPERSAMPLE
    canvas = np.zeros((height, width), bool)
    for triangle in mesh.loop_triangles:
        a, b, d = points[list(triangle.vertices)]
        x0, y0 = np.floor(np.min((a, b, d), axis=0)).astype(int)
        x1, y1 = np.ceil(np.max((a, b, d), axis=0)).astype(int)
        yy, xx = np.mgrid[y0:y1, x0:x1] + 0.5
        edges = [(q[0] - p[0]) * (yy - p[1]) - (q[1] - p[1]) * (xx - p[0]) for p, q in ((a, b), (b, d), (d, a))]
        canvas[y0:y1, x0:x1] |= np.all([e >= 0 for e in edges], axis=0) | np.all([e <= 0 for e in edges], axis=0)
    bpy.data.objects.remove(obj)
    bpy.data.meshes.remove(mesh)
    coverage = canvas.reshape(height // SUPERSAMPLE, SUPERSAMPLE, width // SUPERSAMPLE, SUPERSAMPLE)
    return coverage.mean(axis=(1, 3))[::-1]


def blend(region, mask, color):
    region += mask[..., None] * (np.asarray(color, np.float32) - region)


def write(region, text, cx, cy, cap_height, color=INK):
    mask = text_mask(text, cap_height)
    height, width = mask.shape
    x, y = int(round(cx - width / 2)), int(round(cy - height / 2))
    blend(region[y:y + height, x:x + width], mask, color)


def dial_angle(fraction):
    """Scales sweep 270 degrees clockwise, starting at the lower left."""
    return math.radians(225 - 270 * fraction)


def paint_dial(canvas, rect, marks, title, unit="", minor=5, cap=0.11, redline=None):
    x, y, width, height = rect
    region = canvas[y:y + height, x:x + width]
    r = width / 2
    yy, xx = np.mgrid[0:height, 0:width] + 0.5
    dx, dy = xx - r, r - yy
    rho = np.hypot(dx, dy) / r
    fraction = ((225 - np.degrees(np.arctan2(dy, dx))) % 360) / 270
    region[:] = FACE
    blend(region, ((rho > 0.93) & (rho < 0.95)).astype(float), (0.35, 0.35, 0.36))
    if redline is not None:
        blend(region, ((rho > 0.80) & (rho < 0.90) & (fraction >= redline) & (fraction <= 1.0)).astype(float),
              SWATCHES["red"])
    count = (len(marks) - 1) * minor
    for k in range(count + 1):
        angle = dial_angle(k / count)
        major = k % minor == 0
        along = (dx * math.cos(angle) + dy * math.sin(angle)) / r
        across = np.abs(dy * math.cos(angle) - dx * math.sin(angle))
        mask = np.clip(r * (0.018 if major else 0.008) - across + 0.5, 0, 1)
        blend(region, mask * ((along > (0.74 if major else 0.82)) & (along < 0.90)), INK)
    for k, mark in enumerate(marks):
        angle = dial_angle(k / (len(marks) - 1))
        write(region, mark, r + 0.56 * r * math.cos(angle), r - 0.56 * r * math.sin(angle), r * cap)
    write(region, title, r, r * 1.55, r * cap * 0.9)
    if unit:
        write(region, unit, r, r * 0.70, r * cap * 0.7, (0.62, 0.62, 0.60))


def atlas_texture():
    canvas = np.zeros((ATLAS, ATLAS, 3), np.float32)
    paint_dial(canvas, TACH, [str(k) for k in range(9)], "RPM", "x1000", cap=0.11, redline=0.8125)
    paint_dial(canvas, SPEEDO, [str(20 * k) for k in range(10)], "MPH", "PHX", minor=4, cap=0.085)
    for rect, marks, title in zip(
            SMALL,
            (["E", "1/2", "F"], ["0", "50", "100"], ["100", "170", "240"], ["60", "100", "140"], ["-30", "0", "30"]),
            ("FUEL", "OIL PSI", "WATER", "OIL \u00b0F", "AMPS")):
        paint_dial(canvas, rect, marks, title, cap=0.15)

    for name, (x, y, width, height) in LABELS.items():
        write(canvas[y:y + height, x:x + width], name, width / 2, height / 2, 26)

    x, y, width, height = SHIFT  # four-speed gate with reverse
    region = canvas[y:y + height, x:x + width]
    region[:] = FACE
    for column in (72, 128, 184):
        region[80:176, column - 4:column + 4] = INK
    region[124:132, 68:188] = INK
    for text, cx, cy in (("1", 72, 56), ("2", 72, 204), ("3", 128, 44), ("4", 128, 216), ("R", 184, 204)):
        write(region, text, cx, cy, 30)

    x, y, width, height = HORN
    region = canvas[y:y + height, x:x + width]
    yy, xx = np.mgrid[0:height, 0:width] + 0.5
    rho = np.hypot(xx - width / 2, yy - height / 2) / (width / 2)
    region[:] = (0.03, 0.08, 0.30)
    blend(region, ((rho > 0.80) & (rho < 0.88)).astype(float), INK)
    write(region, "427", width / 2, height / 2, 48)

    x, y, width, height = PLAQUE  # brushed aluminium
    region = canvas[y:y + height, x:x + width]
    region[:] = 0.66
    region += np.random.default_rng(98).normal(0.0, 0.035, (height, 1, 1)).astype(np.float32)
    write(region, "PHX 427 S/C", width / 2, 38, 34, FACE)
    write(region, "CHASSIS  CSX-0098", width / 2, 86, 20, FACE)

    for k, color in enumerate(SWATCHES.values()):
        canvas[ATLAS - SWATCH_SIZE:, k * SWATCH_SIZE:(k + 1) * SWATCH_SIZE] = color
    return canvas


def atlas_uv(px, py):
    return (px / ATLAS, 1.0 - py / ATLAS)


def swatch(name):
    """UV function that paints a whole mesh with one flat atlas colour."""
    uv = atlas_uv((list(SWATCHES).index(name) + 0.5) * SWATCH_SIZE, ATLAS - SWATCH_SIZE / 2)
    return lambda _: uv


# --- Geometry helpers -------------------------------------------------------------

def decal_disc(center, right, up, radius, rect, material, segments=48):
    """Printed disc seen from the side where `right` x `up` points."""
    center, right, up = Vector(center), Vector(right), Vector(up)
    x, y, width, height = rect
    angles = [2 * math.pi * k / segments for k in range(segments)]
    vertices = [center] + [center + (right * math.cos(a) + up * math.sin(a)) * radius for a in angles]
    corners = [atlas_uv(x + width / 2, y + height / 2)]
    corners += [atlas_uv(x + width / 2 * (1 + math.cos(a)), y + height / 2 * (1 - math.sin(a))) for a in angles]
    faces = [(0, 1 + k, 1 + (k + 1) % segments) for k in range(segments)]
    return c.add_mesh("decal", vertices, faces, material, uv=[[corners[i] for i in face] for face in faces])


def decal_quad(center, right, up, width, height, rect, material):
    center, right, up = Vector(center), Vector(right) * width / 2, Vector(up) * height / 2
    x, y, w, h = rect
    vertices = [center - right - up, center + right - up, center + right + up, center - right + up]
    uvs = [[atlas_uv(x, y + h), atlas_uv(x + w, y + h), atlas_uv(x + w, y), atlas_uv(x, y)]]
    return c.add_mesh("decal", vertices, [(0, 1, 2, 3)], material, uv=uvs)


def ribbon(points, side, width, thickness, material, uv=None):
    """Flat strap or plate following `points`; `side` is the direction across it."""
    points = [Vector(p) for p in points]
    side = Vector(side).normalized()
    rings = []
    for i, point in enumerate(points):
        tangent = (points[min(i + 1, len(points) - 1)] - points[max(i - 1, 0)]).normalized()
        normal = tangent.cross(side).normalized() * thickness / 2
        across = side * width / 2
        rings.append([point - across - normal, point + across - normal, point + across + normal,
                      point - across + normal])
    vertices, faces = c.loft(rings)
    obj = c.add_mesh("strap", vertices, faces, material, uv=uv, smooth_angle=35)
    c.fix_normals(obj)
    return obj


def stitches(points, material, step=0.017, length=0.009, radius=0.0017):
    """Dashed thread along a polyline."""
    points = [Vector(p) for p in points]
    lengths = [0.0]
    for a, b in zip(points, points[1:]):
        lengths.append(lengths[-1] + (b - a).length)

    def at(distance):
        i = min(max(int(np.searchsorted(lengths, distance)), 1), len(points) - 1)
        span = lengths[i] - lengths[i - 1]
        return points[i - 1].lerp(points[i], (distance - lengths[i - 1]) / span if span > 1e-9 else 0.0)

    return [c.tube([at(d), at(d + length)], radius, material, sides=4, cap=False, name="stitch")
            for d in np.arange(0.0, lengths[-1] - length, step)]


def ring_x(center, radius, thickness, material, segments=36):
    """Torus facing the X axis, used for instrument bezels."""
    profile = [(radius + thickness * math.cos(a), thickness * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 9)]
    return c.revolve(profile, segments, material, center=center, axis="X")


def knob(center, direction, radius, depth, material, segments=16, uv=None):
    """Domed button or lamp protruding from `center` along X (`direction` is -1 or 1)."""
    profile = [(radius, 0.0), (radius * 0.96, depth * 0.55), (radius * 0.70, depth * 0.90), (0.001, depth)]
    return c.revolve([(r, h * direction) for r, h in profile], segments, material, center=center, axis="X", uv=uv)


# --- Cockpit ----------------------------------------------------------------------

def build(materials, top_point):
    """Returns the cockpit objects. `materials` provides the car's shared materials and
    `top_point(x, y)` the height of the body, which the dashboard must stay under."""
    chrome, alloy, matte, leather, rubber = (materials[n] for n in ("chrome", "alloy", "matte", "leather", "rubber"))
    carpet = c.make_material("carpet", color=(0.016, 0.014, 0.013), roughness=0.97)
    wood = c.make_material("wood_rim", color=(0.20, 0.075, 0.018), roughness=0.2)
    thread = c.make_material("stitch_thread", color=(0.52, 0.36, 0.18), roughness=0.6)
    webbing = c.make_material("harness_red", color=(0.30, 0.008, 0.008), roughness=0.75)
    texture = atlas_texture()
    cockpit = c.make_material("cockpit_atlas", roughness=0.28, base_image=c.make_image("cockpit_atlas", texture),
                              emission_image=c.make_image("cockpit_glow", texture * 0.32))
    parts = []
    add = parts.append

    # --- Floor, tunnel and footwells ----------------------------------------------
    add(c.box((-0.26, 0, 0.34), (0.90, 1.14, 0.03), carpet))
    tunnel_rings = []
    for x in np.linspace(-0.70, 0.17, 30):
        half = float(np.interp(x, [-0.70, -0.20, 0.17], [0.080, 0.090, 0.110]))
        profile = [(-1.0, 0.350), (-1.0, 0.470), (-0.92, 0.500), (-0.75, 0.515), (-0.40, 0.522), (0.0, 0.524),
                   (0.40, 0.522), (0.75, 0.515), (0.92, 0.500), (1.0, 0.470), (1.0, 0.350)]
        tunnel_rings.append([Vector((x, a * half, z)) for a, z in profile])
    vertices, faces = c.loft(tunnel_rings)
    tunnel = c.add_mesh("tunnel", vertices, faces, leather)
    c.fix_normals(tunnel)
    add(tunnel)
    for side in (-1, 1):
        parts += stitches([(r[0].x, side * abs(r[0].y) * 0.78, 0.516) for r in tunnel_rings], thread)

    for y in (-0.33, 0.33):  # ribbed rubber mats
        add(c.box((0.02, y, 0.357), (0.20, 0.26, 0.005), rubber, bevel=0.002))
        for k in range(8):
            offset = y - 0.105 + 0.03 * k
            add(c.tube([(-0.065, offset, 0.362), (0.105, offset, 0.362)], 0.005, rubber, sides=6))

    for y, width, height in ((0.44, 0.062, 0.070), (0.335, 0.062, 0.070), (0.225, 0.045, 0.105)):  # pedals
        add(c.tube([(0.165, y, 0.355), (0.115, y, 0.43)], 0.008, alloy, sides=8))
        lean = math.radians(28)
        center = Vector((0.105, y, 0.44))
        add(c.box(center, (0.012, width, height), alloy, bevel=0.005, rotation=(0, lean, 0)))
        up = Vector((math.sin(lean), 0, math.cos(lean)))
        normal = Vector((-math.cos(lean), 0, math.sin(lean)))
        for row in (-0.3, 0.0, 0.3):
            for column in (-0.27, 0.27):
                point = center + up * row * height + Vector((0, column * width, 0))
                add(c.tube([point + normal * 0.004, point + normal * 0.0075], 0.0055, matte, sides=8))

    # Fire extinguisher strapped in the passenger footwell.
    add(c.tube([(-0.075, -0.50, 0.392), (-0.065, -0.50, 0.392), (0.075, -0.50, 0.392), (0.09, -0.50, 0.392)],
               [0.022, 0.033, 0.033, 0.014], cockpit, sides=20, uv=swatch("red")))
    add(c.tube([(0.09, -0.50, 0.392), (0.12, -0.50, 0.392)], 0.011, chrome, sides=10))
    add(c.tube([(0.105, -0.50, 0.392), (0.085, -0.50, 0.428)], 0.004, matte, sides=6))
    for x in (-0.035, 0.045):
        add(ring_x((x, -0.50, 0.392), 0.034, 0.004, chrome, segments=24))

    # --- Dashboard ------------------------------------------------------------------
    def dash_top(y):
        return min(0.775, top_point(0.05, y).z - 0.012, top_point(0.17, y).z - 0.012)

    spans = np.linspace(-0.55, 0.55, 45)
    rings = [[Vector((x, y, z)) for x, z in ((0.05, 0.60), (0.17, 0.60), (0.17, dash_top(y)), (0.05, dash_top(y)))]
             for y in spans]
    vertices, faces = c.loft(rings)
    dash = c.add_mesh("dashboard", vertices, faces, matte)
    c.fix_normals(dash)
    add(dash)
    add(c.tube([(0.052, y, dash_top(y) - 0.006) for y in spans], 0.012, leather, sides=12))  # padded roll
    parts += stitches([(0.040, y, dash_top(y) - 0.004) for y in spans], thread)
    add(c.tube([(0.048, -0.545, 0.603), (0.048, 0.545, 0.603)], 0.004, chrome, sides=8))

    right, up = (0, -1, 0), (0, 0, 1)

    def gauge(y, z, radius, rect, reading):
        add(c.revolve([(radius + 0.007, 0.008), (radius + 0.006, -0.002), (radius, -0.004)], 36, chrome,
                      center=(0.047, y, z), axis="X"))
        add(decal_disc((0.0445, y, z), right, up, radius, rect, cockpit, segments=36))
        add(ring_x((0.043, y, z), radius + 0.003, 0.0045, chrome))
        angle = dial_angle(reading)
        along = Vector((0, -math.cos(angle), math.sin(angle)))
        across = Vector((0, along.z, -along.y))
        hub = Vector((0.041, y, z))
        needle = [hub - along * radius * 0.2 + across * radius * 0.05, hub + along * radius * 0.82,
                  hub - along * radius * 0.2 - across * radius * 0.05]
        pointer = c.add_mesh("needle", needle, [(0, 1, 2)], cockpit, uv=swatch("red"))
        if pointer.data.polygons[0].normal.x > 0:
            pointer.data.flip_normals()
        add(pointer)
        add(knob((0.0415, y, z), -1, radius * 0.13, 0.006, chrome))

    gauge(0.376, 0.680, 0.052, TACH, 0.11)     # idling at 900 rpm
    gauge(0.243, 0.680, 0.052, SPEEDO, 0.0)
    for k, reading in enumerate((0.72, 0.55, 0.45, 0.42, 0.56)):
        gauge(0.140 - 0.072 * k, 0.703, 0.028, SMALL[k], reading)

    for y, z, color in ((0.31, 0.728, "green"), (0.31, 0.632, "amber"), (0.452, 0.628, "red"),
                        (-0.222, 0.712, "blue")):
        add(ring_x((0.048, y, z), 0.0085, 0.0028, chrome, segments=20))
        add(knob((0.049, y, z), -1, 0.0075, 0.007, cockpit, uv=swatch(color)))

    for k, name in enumerate(LABELS):
        y = 0.142 - 0.055 * k
        add(decal_quad((0.0488, y, 0.617), right, up, 0.040, 0.012, LABELS[name], cockpit))
        add(c.revolve([(0.009, 0.004), (0.009, -0.004), (0.006, -0.006)], 6 if k < 4 else 20, chrome,
                      center=(0.048, y, 0.652), axis="X", smooth_angle=20))
        if k < 4:  # toggle switches, the first one switched on
            tip = Vector((0.022, y, 0.665 if k == 0 else 0.640))
            add(c.tube([(0.046, y, 0.652), tip], [0.0030, 0.0042], chrome, sides=8))
            add(knob(tip, -1, 0.0042, 0.004, chrome, segments=8))
        elif name == "IGN":  # key in the lock
            add(knob((0.044, y, 0.652), -1, 0.006, 0.003, matte))
            add(c.tube([(0.042, y, 0.652), (0.026, y, 0.652)], 0.0026, alloy, sides=8))
            add(ring_x((0.022, y, 0.644), 0.008, 0.0018, alloy, segments=16))
            add(c.box((0.022, y, 0.654), (0.004, 0.014, 0.014), matte, bevel=0.0015))
        else:  # starter push button
            add(knob((0.044, y, 0.652), -1, 0.0068, 0.008, cockpit, uv=swatch("red")))

    for y in (-0.172, -0.222):  # choke and heater pull knobs
        add(c.tube([(0.05, y, 0.660), (0.024, y, 0.660)], 0.003, chrome, sides=8))
        add(c.tube([(0.028, y, 0.660), (0.016, y, 0.660)], [0.008, 0.012], matte, sides=16))
        add(knob((0.016, y, 0.660), -1, 0.012, 0.004, matte))

    # Passenger side: grab handle, glovebox and chassis plate.
    handle = [(0.050, -0.285, 0.700), (0.010, -0.295, 0.700), (0.006, -0.37, 0.700), (0.010, -0.445, 0.700),
              (0.050, -0.455, 0.700)]
    add(c.tube(c.catmull_rom(handle, 10), 0.009, chrome, sides=12))
    for y in (-0.285, -0.455):
        add(ring_x((0.048, y, 0.700), 0.011, 0.004, chrome, segments=20))
    lid = [(0.049, -0.27, 0.615), (0.049, -0.47, 0.615), (0.049, -0.47, 0.672), (0.049, -0.27, 0.672)]
    add(c.tube(lid, 0.0024, alloy, sides=6, closed=True))
    add(decal_quad((0.0487, -0.352, 0.643), right, up, 0.110, 0.032, PLAQUE, cockpit))
    add(knob((0.050, -0.445, 0.643), -1, 0.008, 0.008, chrome))

    # Rear view mirror on the scuttle.
    foot = top_point(0.243, 0.0)
    add(c.tube([foot - Vector((0, 0, 0.01)), (0.228, 0.0, 0.865)], 0.006, chrome, sides=8))
    add(c.box((0.222, 0.0, 0.888), (0.028, 0.165, 0.052), chrome, bevel=0.012))
    add(c.box((0.2075, 0.0, 0.888), (0.002, 0.145, 0.036), alloy, bevel=0.0008))

    # --- Steering wheel ---------------------------------------------------------------
    hub = Vector((-0.09, 0.31, 0.695))  # low enough to read the big dials over the spokes
    tilt = math.radians(22)
    across = Vector((0, 1, 0))
    rise = Vector((math.sin(tilt), 0, math.cos(tilt)))
    face = Vector((-math.cos(tilt), 0, math.sin(tilt)))  # towards the driver

    def on_wheel(angle, radius, depth=0.0):
        return hub + across * radius * math.cos(angle) + rise * radius * math.sin(angle) + face * depth

    add(c.tube([on_wheel(2 * math.pi * k / 64, 0.17) for k in range(64)], 0.016, wood, sides=12, closed=True))
    add(c.tube([on_wheel(2 * math.pi * k / 64, 0.155) for k in range(64)], 0.004, alloy, sides=6, closed=True))
    for k in range(18):  # rivets
        angle = 2 * math.pi * (k + 0.5) / 18
        add(c.tube([on_wheel(angle, 0.170, 0.013), on_wheel(angle, 0.170, 0.0178)], 0.0034, chrome, sides=6))
    for degrees in (0, 180, 270):  # drilled spokes
        angle = math.radians(degrees)
        sideways = across * -math.sin(angle) + rise * math.cos(angle)
        add(ribbon([on_wheel(angle, r) for r in np.linspace(0.03, 0.158, 5)], sideways, 0.034, 0.006, alloy))
        for radius, hole in ((0.068, 0.0105), (0.098, 0.0085), (0.124, 0.0065)):
            add(c.tube([on_wheel(angle, radius, 0.0022), on_wheel(angle, radius, 0.0036)], hole, matte, sides=14))
    boss = c.revolve([(0.050, 0.012), (0.048, -0.012), (0.038, -0.020), (0.030, -0.021)], 40, chrome, axis="X")
    boss.location, boss.rotation_euler = hub, (0, tilt, 0)
    add(boss)
    add(decal_disc(hub + face * 0.022, right, rise, 0.031, HORN, cockpit))
    for degrees in (30, 90, 150, 210, 270, 330):
        angle = math.radians(degrees)
        add(c.tube([on_wheel(angle, 0.042, 0.012), on_wheel(angle, 0.042, 0.0185)], 0.003, matte, sides=8))
    column_end = hub + Vector((0.20, 0, -0.07))
    add(c.tube([hub - face * 0.01, column_end], 0.016, chrome, sides=12))
    add(c.tube([hub.lerp(column_end, 0.3), column_end], 0.028, matte, sides=20))
    stalk = hub.lerp(column_end, 0.4)
    add(c.tube([stalk, stalk + Vector((-0.02, 0.095, 0.012))], 0.0055, chrome, sides=8))
    add(c.tube([stalk + Vector((-0.02, 0.095, 0.012)), stalk + Vector((-0.024, 0.122, 0.016))], 0.009, matte,
               sides=12))

    # --- Gear shifter and hand brake ----------------------------------------------------
    base = Vector((-0.11, 0.0, 0.522))
    add(c.revolve([(0.040, 0.004), (0.056, 0.008), (0.066, 0.006), (0.068, -0.002)], 48, chrome,
                  center=base, axis="Z"))
    for k in range(6):
        angle = 2 * math.pi * k / 6
        point = base + Vector((0.060 * math.cos(angle), 0.060 * math.sin(angle), 0.006))
        add(c.tube([point, point + Vector((0, 0, 0.004))], 0.0036, alloy, sides=8))
    boot = [(0.052, 0.006), (0.047, 0.016), (0.051, 0.021), (0.039, 0.032), (0.043, 0.038), (0.030, 0.050),
            (0.033, 0.055), (0.021, 0.068), (0.014, 0.078)]
    add(c.revolve(boot, 40, leather, center=base, axis="Z", smooth_angle=55,
                  radius_modulation=lambda angle, i, r: r * (1.0 + 0.05 * math.cos(4 * angle))))
    parts += stitches([base + Vector((0.0545 * math.cos(a), 0.0545 * math.sin(a), 0.010))
                       for a in np.linspace(0, 2 * math.pi, 40)], thread)
    add(c.tube([base + Vector((0, 0, 0.07)), (-0.137, 0.0, 0.675)], 0.008, chrome, sides=12))
    add(c.revolve([(0.009, -0.012), (0.017, -0.006), (0.017, 0.002), (0.009, 0.006)], 24, chrome,
                  center=(-0.135, 0.0, 0.655), axis="Z"))  # reverse lock-out collar
    top = Vector((-0.14, 0.0, 0.700))
    add(c.revolve([(0.001, -0.030), (0.018, -0.027), (0.030, -0.012), (0.033, 0.004), (0.029, 0.016),
                   (0.022, 0.021), (0.001, 0.021)], 32, matte, center=top, axis="Z"))
    add(decal_disc(top + Vector((0, 0, 0.0218)), right, (1, 0, 0), 0.022, SHIFT, cockpit, segments=32))
    add(c.tube([top + Vector((0.0232 * math.cos(a), 0.0232 * math.sin(a), 0.0215))
                for a in np.linspace(0, 2 * math.pi, 33)[:-1]], 0.0022, chrome, sides=8, closed=True))

    pivot, grip = Vector((-0.25, 0.052, 0.522)), Vector((-0.43, 0.052, 0.605))
    add(c.box(pivot, (0.085, 0.030, 0.022), matte, bevel=0.007))
    add(c.tube([pivot, pivot.lerp(grip, 0.65)], 0.0085, chrome, sides=10))
    add(c.tube([pivot.lerp(grip, 0.58), grip], 0.0145, rubber, sides=14))
    for k in range(5):
        a = pivot.lerp(grip, 0.66 + 0.065 * k)
        add(c.tube([a, a + (grip - pivot).normalized() * 0.005], 0.0158, rubber, sides=14))
    add(c.tube([grip, grip + (grip - pivot).normalized() * 0.014], 0.0065, chrome, sides=10))

    # --- Bucket seats and harnesses -----------------------------------------------------
    spine = c.catmull_rom([(x, 0.0, z) for x, z in (
        (-0.10, 0.425), (-0.17, 0.445), (-0.34, 0.420), (-0.50, 0.420), (-0.575, 0.470), (-0.615, 0.615),
        (-0.645, 0.760), (-0.680, 0.870))], 8)
    lengths = [0.0]
    for a, b in zip(spine, spine[1:]):
        lengths.append(lengths[-1] + (b - a).length)
    params = [value / lengths[-1] for value in lengths]
    normals = []
    for i in range(len(spine)):
        tangent = (spine[min(i + 1, len(spine) - 1)] - spine[max(i - 1, 0)]).normalized()
        normals.append(Vector((tangent.z, 0.0, -tangent.x)))  # towards the occupant

    def padding(s, y):
        """Seat depth above the spine: ribbed centre insert between two raised side bolsters."""
        bolster = float(c.pchip([0.0, 0.2, 0.5, 0.68, 0.86, 1.0], [0.014, 0.036, 0.030, 0.060, 0.062, 0.016], s))
        offset = abs(y)
        if offset < 0.11:
            depth = 0.042 + 0.009 * abs(math.sin(math.pi * (y + 0.11) / 0.044)) ** 0.45
        else:
            depth = float(np.interp(offset, [0.11, 0.128, 0.150, 0.170, 0.182],
                                    [0.042, 0.042 + 0.7 * bolster, 0.046 + bolster, 0.038 + 0.7 * bolster, 0.016]))
        rounding = min(1.0, s / 0.05, (1.0 - s) / 0.045)
        return depth * (0.35 + 0.65 * math.sqrt(max(rounding, 0.0)))

    def seat_point(center_y, index, y, lift=0.0):
        point = spine[index] + normals[index] * (padding(params[index], y) + lift)
        return Vector((point.x, center_y + y, point.z))

    lap = min(range(len(spine) // 2), key=lambda i: abs(spine[i].x + 0.43))
    crest = 0.150
    for seat_y in (-0.31, 0.31):
        rings = []
        for i in range(len(spine)):
            top_side = [seat_point(seat_y, i, float(y)) for y in np.linspace(-0.182, 0.182, 51)]
            under = [Vector((spine[i].x, seat_y + float(y), spine[i].z)) for y in np.linspace(0.165, -0.165, 5)]
            rings.append(top_side + under)
        vertices, faces = c.loft(rings)
        shell = c.add_mesh("seat", vertices, faces, leather, smooth_angle=50)
        c.fix_normals(shell)
        add(shell)
        for side in (-1, 1):
            add(c.tube([seat_point(seat_y, i, side * crest, 0.001) for i in range(2, len(spine) - 2)],
                       0.0036, thread, sides=6))  # piping
            parts += stitches([seat_point(seat_y, i, side * 0.110, 0.001) for i in range(2, len(spine) - 2)], thread)
            parts += stitches([seat_point(seat_y, i, side * 0.124, 0.001) for i in range(2, len(spine) - 2)], thread)
        for x in (-0.19, -0.46):  # seat runners
            add(c.box((x, seat_y, 0.383), (0.035, 0.30, 0.062), matte, bevel=0.006))

        add(c.box((-0.668, seat_y, 0.935), (0.072, 0.19, 0.105), leather, bevel=0.033,
                  rotation=(0, math.radians(-8), 0)))
        outline = [(-0.630, seat_y + y, 0.935 + z) for y, z in
                   ((-0.062, -0.026), (0.062, -0.026), (0.068, -0.018), (0.068, 0.020), (0.062, 0.028),
                    (-0.062, 0.028), (-0.068, 0.020), (-0.068, -0.018))]
        add(c.tube(outline, 0.003, thread, sides=8, closed=True))
        for offset in (-0.05, 0.05):
            add(c.tube([(-0.672, seat_y + offset, 0.855), (-0.672, seat_y + offset, 0.895)], 0.007, chrome, sides=10))

        # Four point harness: shoulder straps anchored under the coaming and a lap belt, joined by the buckle.
        for side in (-1, 1):
            anchor_y = seat_y + side * 0.066
            strap = [top_point(-0.712, anchor_y), Vector((-0.708, anchor_y, 0.884))]
            for i in range(len(spine) - 2, lap, -3):
                closing = min(1.0, (i - lap) / (len(spine) * 0.30))
                strap.append(seat_point(seat_y, i, side * (0.016 + 0.050 * closing), 0.006))
            strap.append(seat_point(seat_y, lap, side * 0.016, 0.008))
            add(ribbon(strap, (0, 1, 0), 0.036, 0.005, webbing))
            add(c.box(strap[len(strap) // 2], (0.014, 0.046, 0.030), chrome, bevel=0.004))  # adjuster
            belt = [seat_point(seat_y, lap, side * float(y), 0.007) for y in np.linspace(0.015, 0.182, 24)]
            belt.append(Vector((spine[lap].x - 0.01, seat_y + side * 0.198, 0.375)))
            add(ribbon(belt, spine[lap + 1] - spine[lap - 1], 0.040, 0.005, webbing))
        normal = normals[lap]
        center = seat_point(seat_y, lap, 0.0, 0.014)
        buckle = c.revolve([(0.001, -0.008), (0.033, -0.008), (0.036, 0.0), (0.030, 0.007), (0.016, 0.008)], 32,
                           chrome, axis="Z")
        buckle.location, buckle.rotation_euler = center, (0, math.atan2(normal.x, normal.z), 0)
        add(buckle)
        button = c.revolve([(0.016, 0.006), (0.014, 0.012), (0.001, 0.014)], 24, cockpit, axis="Z",
                           uv=swatch("red"))
        button.location, button.rotation_euler = center, buckle.rotation_euler
        add(button)

    # --- Door trim --------------------------------------------------------------------
    for side in (-1, 1):
        add(c.box((-0.25, side * 0.566, 0.495), (0.47, 0.014, 0.21), leather, bevel=0.005))
        panel = [(x, side * 0.557, z) for x, z in ((-0.465, 0.412), (-0.035, 0.412), (-0.035, 0.580),
                                                   (-0.465, 0.580))]
        add(c.tube(panel, 0.0032, thread, sides=8, closed=True))
        add(c.box((-0.29, side * 0.549, 0.448), (0.26, 0.022, 0.082), leather, bevel=0.009))  # map pocket
        add(c.tube([(-0.415, side * 0.536, 0.490), (-0.29, side * 0.533, 0.493), (-0.165, side * 0.536, 0.490)],
                   0.005, matte, sides=8))
        parts += stitches([(-0.41, side * 0.537, 0.474), (-0.17, side * 0.537, 0.474)], thread)
        add(c.tube([(-0.14, side * 0.557, 0.545), (-0.13, side * 0.535, 0.545), (-0.06, side * 0.535, 0.545)],
                   0.0065, chrome, sides=10))  # door release
        add(knob((-0.45, side * 0.557, 0.545), 1, 0.008, 0.008, chrome))
    return parts
