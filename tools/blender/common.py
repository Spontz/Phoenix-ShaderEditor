"""Shared helpers for the procedural model scripts (run inside Blender 5.x)."""
import math

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

FPS = 30


def reset_scene(frames):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.fps = FPS
    scene.render.resolution_x, scene.render.resolution_y = 1920, 1080
    scene.frame_start, scene.frame_end = 0, frames
    return scene


# --- Textures and materials -------------------------------------------------

def make_image(name, rgb, non_color=False):
    """Packs a float array (height, width, 3) with row 0 at the top as a PNG image."""
    height, width = rgb.shape[:2]
    rgba = np.ones((height, width, 4), dtype=np.float32)
    rgba[..., :3] = np.clip(rgb, 0.0, 1.0)
    image = bpy.data.images.new(name, width, height, alpha=True)
    if non_color:
        image.colorspace_settings.name = "Non-Color"
    image.pixels.foreach_set(np.flipud(rgba).ravel())
    image.file_format = "PNG"
    image.pack()
    return image


def make_material(name, color=(0.8, 0.8, 0.8), metallic=0.0, roughness=0.5, emission=None,
                  transmission=0.0, base_image=None, orm_image=None, emission_image=None):
    """Principled material; colors are linear, matching glTF factors."""
    material = bpy.data.materials.new(name)
    material.use_nodes = True
    tree = material.node_tree
    bsdf = tree.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = (*color, 1.0)
    bsdf.inputs["Metallic"].default_value = metallic
    bsdf.inputs["Roughness"].default_value = roughness
    bsdf.inputs["Transmission Weight"].default_value = transmission

    def texture(image):
        node = tree.nodes.new("ShaderNodeTexImage")
        node.image = image
        return node

    if base_image is not None:
        tree.links.new(texture(base_image).outputs["Color"], bsdf.inputs["Base Color"])
    if orm_image is not None:  # glTF packing: G = roughness, B = metallic
        split = tree.nodes.new("ShaderNodeSeparateColor")
        tree.links.new(texture(orm_image).outputs["Color"], split.inputs["Color"])
        tree.links.new(split.outputs["Green"], bsdf.inputs["Roughness"])
        tree.links.new(split.outputs["Blue"], bsdf.inputs["Metallic"])
    if emission_image is not None:
        tree.links.new(texture(emission_image).outputs["Color"], bsdf.inputs["Emission Color"])
        bsdf.inputs["Emission Strength"].default_value = 1.0
    elif emission is not None:
        bsdf.inputs["Emission Color"].default_value = (*emission, 1.0)
        bsdf.inputs["Emission Strength"].default_value = 1.0
    return material


# --- Mesh construction -------------------------------------------------------

def set_smooth(mesh, angle):
    mesh.shade_smooth()
    mesh.set_sharp_from_angle(angle=math.radians(angle))


def add_mesh(name, vertices, faces, material, uv=None, smooth_angle=40.0, collection=None):
    """Creates an object; `uv` is a function mapping a vertex position to (u, v), or a list of
    per-face corner UVs."""
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata([tuple(v) for v in vertices], [], [tuple(f) for f in faces])
    mesh.materials.append(material)
    if uv is not None:
        layer = mesh.uv_layers.new(name="UVMap")
        for polygon in mesh.polygons:
            for corner, loop_index in enumerate(polygon.loop_indices):
                if callable(uv):
                    layer.data[loop_index].uv = uv(mesh.vertices[mesh.loops[loop_index].vertex_index].co)
                else:
                    layer.data[loop_index].uv = uv[polygon.index][corner]
    mesh.update()
    set_smooth(mesh, smooth_angle)
    obj = bpy.data.objects.new(name, mesh)
    (collection or bpy.context.scene.collection).objects.link(obj)
    return obj


def fix_normals(obj):
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(obj.data)
    bm.free()


def catmull_rom(points, samples_per_segment, closed=False):
    """Smooth curve through the control points."""
    pts = [Vector(p) for p in points]
    count = len(pts)
    result = []
    for i in range(count if closed else count - 1):
        p0 = pts[(i - 1) % count] if closed or i > 0 else 2 * pts[0] - pts[1]
        p1 = pts[i]
        p2 = pts[(i + 1) % count]
        p3 = pts[(i + 2) % count] if closed or i + 2 < count else 2 * pts[-1] - pts[-2]
        for s in range(samples_per_segment):
            t = s / samples_per_segment
            t2, t3 = t * t, t * t * t
            result.append(0.5 * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2
                                 + (-p0 + 3 * p1 - 3 * p2 + p3) * t3))
    if not closed:
        result.append(pts[-1])
    return result


def pchip(xs, ys, x):
    """Monotone cubic interpolation (no overshoot between keys)."""
    xs, ys = np.asarray(xs, float), np.asarray(ys, float)
    d = np.diff(ys) / np.diff(xs)
    m = np.zeros_like(ys)
    m[0], m[-1] = d[0], d[-1]
    for k in range(1, len(ys) - 1):
        m[k] = 0.0 if d[k - 1] * d[k] <= 0 else 2.0 / (1.0 / d[k - 1] + 1.0 / d[k])
    i = int(np.clip(np.searchsorted(xs, x) - 1, 0, len(xs) - 2))
    h = xs[i + 1] - xs[i]
    t = (x - xs[i]) / h
    return float((2 * t**3 - 3 * t**2 + 1) * ys[i] + (t**3 - 2 * t**2 + t) * h * m[i]
                 + (-2 * t**3 + 3 * t**2) * ys[i + 1] + (t**3 - t**2) * h * m[i + 1])


def loft(rings, cap_ends=True):
    """Connects closed rings of equal length into a surface."""
    n = len(rings[0])
    vertices = [Vector(v) for ring in rings for v in ring]
    faces = []
    for r in range(len(rings) - 1):
        a, b = r * n, (r + 1) * n
        for i in range(n):
            j = (i + 1) % n
            faces.append((a + i, a + j, b + j, b + i))
    if cap_ends:
        for ring_index, flip in ((0, True), (len(rings) - 1, False)):
            base = ring_index * n
            c = len(vertices)
            vertices.append(sum(vertices[base:base + n], Vector()) / n)
            for i in range(n):
                j = (i + 1) % n
                faces.append((c, base + j, base + i) if flip else (c, base + i, base + j))
    return vertices, faces


def tube(points, radius, material, sides=10, closed=False, name="tube", uv=None, cap=True, collection=None):
    """Sweeps a circle along a polyline using parallel transport frames."""
    pts = [Vector(p) for p in points]
    count = len(pts)
    tangents = []
    for i in range(count):
        a = pts[(i - 1) % count] if closed or i > 0 else pts[i]
        b = pts[(i + 1) % count] if closed or i < count - 1 else pts[i]
        tangents.append((b - a).normalized())
    reference = Vector((0, 0, 1)) if abs(tangents[0].z) < 0.9 else Vector((1, 0, 0))
    normal = tangents[0].cross(reference).normalized()
    radii = radius if isinstance(radius, (list, tuple)) else [radius] * count
    rings = []
    for i in range(count):
        if i > 0:
            axis = tangents[i - 1].cross(tangents[i])
            if axis.length > 1e-9:
                normal = Matrix.Rotation(tangents[i - 1].angle(tangents[i]), 3, axis) @ normal
        normal = (normal - tangents[i] * normal.dot(tangents[i])).normalized()
        binormal = tangents[i].cross(normal)
        rings.append([pts[i] + (normal * math.cos(2 * math.pi * k / sides)
                                + binormal * math.sin(2 * math.pi * k / sides)) * radii[i]
                      for k in range(sides)])
    if closed:
        rings.append(rings[0])
    vertices, faces = loft(rings, cap_ends=cap and not closed)
    obj = add_mesh(name, vertices, faces, material, uv=uv, smooth_angle=60, collection=collection)
    fix_normals(obj)
    return obj


def revolve(profile, segments, material, center=(0, 0, 0), axis="Y", name="revolved",
            radius_modulation=None, uv=None, closed_profile=False, smooth_angle=35, collection=None):
    """Rotates a (radius, axial offset) profile around an axis through `center`."""
    cx, cy, cz = center
    vertices = []
    for s in range(segments):
        angle = 2 * math.pi * s / segments
        for index, (r, h) in enumerate(profile):
            if radius_modulation:
                r = radius_modulation(angle, index, r)
            if axis == "Y":
                vertices.append((cx + r * math.cos(angle), cy + h, cz + r * math.sin(angle)))
            elif axis == "Z":
                vertices.append((cx + r * math.cos(angle), cy + r * math.sin(angle), cz + h))
            else:
                vertices.append((cx + h, cy + r * math.cos(angle), cz + r * math.sin(angle)))
    n = len(profile)
    faces = []
    for s in range(segments):
        a, b = s * n, ((s + 1) % segments) * n
        for i in range(n if closed_profile else n - 1):
            j = (i + 1) % n
            faces.append((a + i, b + i, b + j, a + j))
    obj = add_mesh(name, vertices, faces, material, uv=uv, smooth_angle=smooth_angle, collection=collection)
    fix_normals(obj)
    return obj


def box(center, size, material, name="box", bevel=0.0, rotation=(0, 0, 0), uv_scale=None, collection=None):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, vec=size, verts=bm.verts)
    if bevel > 0:
        bmesh.ops.bevel(bm, geom=bm.edges[:], offset=bevel, segments=3, profile=0.5,
                        affect="EDGES", clamp_overlap=True)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    mesh.materials.append(material)
    if uv_scale is not None:
        layer = mesh.uv_layers.new(name="UVMap")
        for polygon in mesh.polygons:
            n = polygon.normal
            for loop_index in polygon.loop_indices:
                v = mesh.vertices[mesh.loops[loop_index].vertex_index].co
                if abs(n.z) > 0.5:
                    layer.data[loop_index].uv = (v.x / uv_scale[0], v.y / uv_scale[0])
                elif abs(n.x) > 0.5:
                    layer.data[loop_index].uv = ((v.y + center[1]) / uv_scale[0], (v.z + center[2]) / uv_scale[1])
                else:
                    layer.data[loop_index].uv = ((v.x + center[0]) / uv_scale[0], (v.z + center[2]) / uv_scale[1])
    set_smooth(mesh, 35)
    obj = bpy.data.objects.new(name, mesh)
    obj.location = center
    obj.rotation_euler = rotation
    (collection or bpy.context.scene.collection).objects.link(obj)
    return obj


def boolean_difference(target, cutters):
    """Subtracts cutter objects (their materials are kept on the cut faces)."""
    for cutter in cutters:
        modifier = target.modifiers.new("cut", "BOOLEAN")
        modifier.operation = "DIFFERENCE"
        modifier.solver = "EXACT"
        modifier.material_mode = "TRANSFER"
        modifier.object = cutter
    depsgraph = bpy.context.evaluated_depsgraph_get()
    mesh = bpy.data.meshes.new_from_object(target.evaluated_get(depsgraph))
    target.modifiers.clear()
    old = target.data
    target.data = mesh
    bpy.data.meshes.remove(old)
    for cutter in cutters:
        bpy.data.objects.remove(cutter)
    set_smooth(target.data, 40)


def surface_tree(obj):
    bpy.context.view_layer.update()
    return BVHTree.FromObject(obj, bpy.context.evaluated_depsgraph_get())


def join_by_material(objects, name, collection=None):
    """Merges static objects into one object per material to minimize draw calls."""
    bpy.context.view_layer.update()
    depsgraph = bpy.context.evaluated_depsgraph_get()
    groups = {}
    for obj in objects:
        evaluated = obj.evaluated_get(depsgraph)
        mesh = evaluated.to_mesh()
        matrix = obj.matrix_world
        flip = matrix.determinant() < 0
        uv_layer = mesh.uv_layers.active
        shared = {}
        for polygon in mesh.polygons:
            # The evaluated mesh references temporary material copies; keep the originals.
            material = mesh.materials[polygon.material_index].original
            data = groups.setdefault(material.name, {"material": material, "v": [], "f": [], "uv": []})
            loops = list(polygon.loop_indices)
            if flip:
                loops.reverse()
            face, corner_uv = [], []
            for loop_index in loops:
                vertex_index = mesh.loops[loop_index].vertex_index
                key = (material.name, vertex_index)
                if key not in shared:
                    shared[key] = len(data["v"])
                    data["v"].append(matrix @ mesh.vertices[vertex_index].co)
                face.append(shared[key])
                corner_uv.append(tuple(uv_layer.data[loop_index].uv) if uv_layer else (0.0, 0.0))
            data["f"].append(face)
            data["uv"].append(corner_uv)
        evaluated.to_mesh_clear()
    for obj in objects:
        bpy.data.objects.remove(obj)
    return [add_mesh(f"{name}_{material_name}", data["v"], data["f"], data["material"], uv=data["uv"],
                     collection=collection)
            for material_name, data in groups.items()]


# --- Animation and export ------------------------------------------------------

def add_camera(name, lens, path, frames, step=3, clip=(0.05, 500.0)):
    """Keyframes a camera; `path(t)` with t in [0, 1] returns (position, target)."""
    data = bpy.data.cameras.new(name)
    data.lens = lens
    data.clip_start, data.clip_end = clip
    camera = bpy.data.objects.new(name, data)
    bpy.context.scene.collection.objects.link(camera)
    camera.rotation_mode = "QUATERNION"
    previous = None
    for frame in range(0, frames + 1, step):
        position, target = path(frame / frames)
        rotation = (Vector(target) - Vector(position)).to_track_quat("-Z", "Y")
        if previous is not None:
            rotation.make_compatible(previous)
        previous = rotation
        camera.location = position
        camera.rotation_quaternion = rotation
        camera.keyframe_insert("location", frame=frame)
        camera.keyframe_insert("rotation_quaternion", frame=frame)
    return camera


def export_glb(path):
    bpy.ops.export_scene.gltf(
        filepath=path,
        export_format="GLB",
        export_yup=True,
        export_apply=True,
        export_cameras=True,
        export_animations=True,
        export_animation_mode="SCENE",
        export_anim_scene_split_object=False,
        export_frame_range=True,
        export_force_sampling=True,
        export_image_format="AUTO",
        export_tangents=False,
    )
