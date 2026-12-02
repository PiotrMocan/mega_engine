"""Bake fitted hair surfaces and editable Bezier flyaways with native Blender.

blender -b --factory-startup -noaudio -P bake_hair_styles.py -- PACK.zip TEMPLATE_DIR OUTPUT_DIR STYLE_LIBRARY.blend
The MakeHuman system hair pack is CC0. Y is up in the exported mesh's local space.
"""

import argparse
import math
import random
import struct
import sys
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile

import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

sys.path.insert(0, str(Path(__file__).resolve().parent))
from import_wardrobe_models import load_body, read_bindings

STYLES = {
    "bob": "bob01",
    "short_crop": "short01",
    "ponytail": "ponytail01",
    "spiky": "short01",
    "mohawk": "short04",
}
SIZE = 2048


def read_surface(pack, name, body, style):
    prefix = f"hair/{name}/{name}"
    uv, faces, corners = [], [], []
    count = 0
    for line in pack.read(prefix + ".obj").decode().splitlines():
        tokens = line.split()
        if not tokens:
            continue
        if tokens[0] == "v":
            count += 1
        elif tokens[0] == "vt":
            uv.append(tuple(map(float, tokens[1:3])))
        elif tokens[0] == "f":
            ids = [
                list(map(int, t.split("/")[:2]))
                for t in tokens[1:]
                if not t.startswith("#")
            ]
            faces.append([i - 1 for i, _ in ids])
            corners.extend(uv[j - 1] for _, j in ids)
    ids, weights, offsets, scales = read_bindings(
        pack.read(prefix + ".mhclo").decode(), count
    )
    scale = [
        abs(body[a, k] - body[b, k]) / d if a != b else 0.1
        for k, (a, b, d) in enumerate(scales)
    ]
    pos = (body[ids] * weights[:, :, None]).sum(1) + offsets * scale
    if style == "mohawk":
        top = pos[:, 1].max()
        crest = np.exp(-((pos[:, 0] / 0.044) ** 2)) * np.clip(
            1 - (top - pos[:, 1]) / 0.12, 0, 1
        )
        pos[:, 1] += 0.046 * crest
        pos[:, 0] *= 0.90 + 0.10 * (1 - crest)
        pos[:, 2] -= 0.018 * crest
    mesh = bpy.data.meshes.new(style + " | control surface")
    mesh.from_pydata(pos.tolist(), [], faces)
    mesh.update()
    tex = mesh.uv_layers.new(name="Fiber atlas")
    tex.data.foreach_set("uv", np.asarray(corners, dtype=np.float32).ravel())
    for face in mesh.polygons:
        face.use_smooth = True
    return mesh


def atlas(pack, name, tmp, out, style):
    filename = name + "_diffuse.png"
    path = tmp / filename
    path.write_bytes(pack.read(f"hair/{name}/{filename}"))
    img = bpy.data.images.load(str(path), check_existing=False)
    img.alpha_mode = "STRAIGHT"
    img.pack()
    # Keep an sRGB copy in the editable file. Read raw authored values for the pigment mask.
    raw = img.copy()
    raw.colorspace_settings.name = "Non-Color"
    raw.scale(SIZE * 7 // 8, SIZE)
    data = np.empty(SIZE * (SIZE * 7 // 8) * 4, np.float32)
    raw.pixels.foreach_get(data)
    rgba = data.reshape(SIZE, SIZE * 7 // 8, 4)[::-1]
    luma = rgba[:, :, :3] @ np.array([0.26, 0.65, 0.09], np.float32)
    covered = rgba[:, :, 3] > 0.6
    middle = max(0.025, np.median(luma[covered]))
    # Remove broad photographic highlights while preserving individual light and dark fibers.
    signal = np.clip((np.maximum(luma, 0.003) / middle) ** 0.57, 0.50, 1.65)
    maps = np.stack((signal * 124, rgba[:, :, 3] * 255), axis=-1).round().astype("u1")
    strips = fiber_strips()
    (out / (style + ".fibers")).write_bytes(
        np.concatenate((maps, strips), axis=1).tobytes()
    )
    # A sample on a pigment-bearing fiber for the very thin geometry at the silhouette.
    y, x = np.unravel_index(
        np.argmin(np.where(covered, abs(signal - 1.10), 10)), signal.shape
    )
    sample = ((x + 0.5) / SIZE, 1 - (y + 0.5) / SIZE)
    bpy.data.images.remove(raw)
    mat = bpy.data.materials.new(style + " | fibers")
    mat.use_nodes = True
    node = mat.node_tree.nodes.new("ShaderNodeTexImage")
    node.image = img
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    mat.node_tree.links.new(node.outputs["Color"], bsdf.inputs["Base Color"])
    mat.node_tree.links.new(node.outputs["Alpha"], bsdf.inputs["Alpha"])
    bsdf.inputs["Roughness"].default_value = 0.56
    fiber_mat = bpy.data.materials.new(style + " | tapered clusters")
    fiber_mat.use_nodes = True
    img_strip = bpy.data.images.new(
        style + " | silhouette alpha", width=strips.shape[1], height=SIZE, alpha=True
    )
    rgba_strip = np.empty((*strips.shape[:2], 4), np.float32)
    rgba_strip[:, :, :3] = (strips[:, :, :1] / 124) * np.array(
        [0.15, 0.084, 0.052], np.float32
    )
    rgba_strip[:, :, 3] = strips[:, :, 1] / 255
    img_strip.pixels.foreach_set(np.ascontiguousarray(rgba_strip[::-1]).ravel())
    img_strip.pack()
    strip_node = fiber_mat.node_tree.nodes.new("ShaderNodeTexImage")
    strip_node.image = img_strip
    strip_bsdf = fiber_mat.node_tree.nodes.get("Principled BSDF")
    fiber_mat.node_tree.links.new(
        strip_node.outputs["Color"], strip_bsdf.inputs["Base Color"]
    )
    fiber_mat.node_tree.links.new(
        strip_node.outputs["Alpha"], strip_bsdf.inputs["Alpha"]
    )
    return mat, sample, fiber_mat


def guides(obj, collection, seed):
    # Follow successive edges along coherent surface flow; Bezier handles round the traced rails.
    rng = random.Random(seed)
    mesh = obj.data
    links = [[] for _ in mesh.vertices]
    for edge in mesh.edges:
        a, b = edge.vertices
        links[a].append(b)
        links[b].append(a)
    order = list(range(len(links)))
    rng.shuffle(order)
    used = set()
    curve = bpy.data.curves.new(obj.name + " | Bezier groom", "CURVE")
    curve.dimensions = "3D"
    curve.resolution_u = 3
    curve.bevel_depth = 0.00023
    curve.bevel_resolution = 0
    curve.use_fill_caps = True
    for start in order:
        if len(curve.splines) >= 22:
            break
        pts = [start]
        p = mesh.vertices[start].co
        if start in used:
            continue
        flow = Vector((0.18 if p.x > 0 else -0.18, -0.84, -0.32))
        for _ in range(10):
            candidates = []
            for j in links[pts[-1]]:
                if j in pts:
                    continue
                delta = mesh.vertices[j].co - mesh.vertices[pts[-1]].co
                if 1e-5 < delta.length < 0.05:
                    candidates.append(
                        (delta.normalized().dot(flow), j, delta.normalized())
                    )
            if not candidates:
                break
            score, j, flow = max(candidates, key=lambda c: c[0])
            if score < 0.46:
                break
            pts.append(j)
        if len(pts) < 4:
            continue
        used.update(pts)
        nodes = pts[::2]
        if nodes[-1] != pts[-1]:
            nodes.append(pts[-1])
        spline = curve.splines.new("BEZIER")
        spline.bezier_points.add(len(nodes) - 1)
        lift = rng.uniform(0.0007, 0.0024)
        for i, (key, v) in enumerate(zip(spline.bezier_points, nodes)):
            t = i / (len(nodes) - 1)
            vert = mesh.vertices[v]
            key.co = vert.co + vert.normal * (lift * math.sin(math.pi * t) + 0.0004)
            key.handle_left_type = key.handle_right_type = "AUTO"
            key.radius = (
                0.18 + 0.95 * math.sin(math.pi * t) ** 0.65
                if i != len(nodes) - 1
                else 0.05
            )
    accent = bpy.data.objects.new(obj.name + " | silhouette guides", curve)
    collection.objects.link(accent)
    accent.rotation_euler = obj.rotation_euler
    accent.location = obj.location
    accent.data.materials.append(obj.data.materials[0])
    smooth = accent.modifiers.new("Relax fiber cross sections", "SMOOTH")
    smooth.factor = 0.15
    smooth.iterations = 1
    return accent


def ribbon_layer(surface, collection, style, seed):
    rng = random.Random(seed)
    mesh = surface.data
    tree = BVHTree.FromPolygons(
        [v.co for v in mesh.vertices], [p.vertices[:] for p in mesh.polygons]
    )
    top = max(v.co.y for v in mesh.vertices)
    high = [v.co for v in mesh.vertices if v.co.y > top - 0.065]
    center_z = 0.5 * (min(p.z for p in high) + max(p.z for p in high))
    keys = bpy.data.curves.new(style + " | styling paths", "CURVE")
    keys.dimensions = "3D"
    obj = bpy.data.objects.new(surface.name + " | editable locks", keys)
    collection.objects.link(obj)
    obj.location = surface.location
    obj.rotation_euler = surface.rotation_euler
    profiles = []

    def ribbon(points, side, width, tile):
        spline = keys.splines.new("BEZIER")
        spline.bezier_points.add(len(points) - 1)
        for i, (k, p) in enumerate(zip(spline.bezier_points, points)):
            before, after = points[max(0, i - 1)], points[min(len(points) - 1, i + 1)]
            tangent = (after - before).normalized()
            k.co = p
            k.handle_left_type = k.handle_right_type = "FREE"
            k.handle_left = p - tangent * ((p - before).length / 3)
            k.handle_right = p + tangent * ((after - p).length / 3)
        profiles.extend((*side, width, float(tile)))

    for i in range(40):
        theta = 2 * math.pi * (i + rng.uniform(-0.35, 0.35)) / 40
        direction = Vector((math.sin(theta), 0, math.cos(theta)))
        side = Vector((direction.z, 0, -direction.x))
        points = []
        begin = rng.uniform(0.015, 0.068)
        depth = 0.27 if style == "bob" else 0.15
        for y in np.arange(begin, depth, 0.016):
            # Trace the outer surface independently on each side of the part.
            angle = theta + 0.13 * y / depth
            ray = Vector((math.sin(angle), 0, math.cos(angle)))
            origin = Vector((0, top - y, center_z)) + ray * 0.27
            loc, _, _, distance = tree.ray_cast(origin, -ray, 0.24)
            if loc is None or distance > 0.235:
                break
            points.append(loc + ray * (0.0008 + 0.002 * y / depth))
        if len(points) < 4 or (direction.z > 0.55 and style != "bob"):
            continue
        points = points[-4:]
        # Stagger the outermost tips at the nape and temples.
        points.append(
            points[-1]
            + (points[-1] - points[-2]).normalized() * rng.uniform(0.002, 0.008)
        )
        ribbon(
            points[::2] + ([points[-1]] if len(points) % 2 == 0 else []),
            side,
            rng.uniform(0.0008, 0.0018),
            i % 4,
        )
    if style in ("spiky", "mohawk"):
        for i in range(175):
            x = (
                rng.uniform(-0.028, 0.028)
                if style == "mohawk"
                else rng.uniform(-0.078, 0.078)
            )
            z = center_z + rng.uniform(-0.082, 0.082)
            a, _, _, _ = tree.ray_cast(
                Vector((x, top + 0.06, z)), Vector((0, -1, 0)), 0.23
            )
            if a is None:
                continue
            height = (
                rng.uniform(0.042, 0.076)
                if style == "mohawk"
                else rng.uniform(0.012, 0.039)
            )
            lift = Vector(
                (
                    -0.48 * x if style == "mohawk" else 0.23 * x,
                    height,
                    rng.uniform(-0.039, -0.016),
                )
            )
            bend = Vector((rng.uniform(-0.012, 0.012), 0.007, 0.006))
            ribbon(
                [
                    a - Vector((0, 0.005, 0)),
                    a + 0.30 * lift + bend,
                    a + 0.71 * lift + 0.7 * bend,
                    a + lift,
                ],
                Vector((1, 0, rng.uniform(-0.6, 0.6))),
                rng.uniform(0.0038, 0.008),
                i % 4,
            )
    obj["ribbon_profiles"] = profiles
    geo = evaluate_ribbons(keys, profiles)
    result = bpy.data.objects.new(surface.name + " | flow layer", geo)
    collection.objects.link(result)
    result.rotation_euler = surface.rotation_euler
    result.location = surface.location
    return result


def evaluate_ribbons(keys, profiles):
    from mathutils.geometry import interpolate_bezier

    vertices, faces, uv = [], [], []
    for ordinal, spline in enumerate(keys.splines):
        if spline.type != "BEZIER" or len(spline.bezier_points) < 2:
            continue
        start = ordinal * 5
        values = profiles[start : start + 5]
        if len(values) != 5:
            values = [1.0, 0.0, 0.0, 0.002, float(ordinal % 4)]
        side, width, tile = Vector(values[:3]), values[3], int(values[4])
        smooth = []
        for i in range(len(spline.bezier_points) - 1):
            a, b = spline.bezier_points[i : i + 2]
            smooth.extend(
                interpolate_bezier(a.co, a.handle_right, b.handle_left, b.co, 4)[:-1]
            )
        smooth.append(spline.bezier_points[-1].co)
        start = len(vertices)
        for j, p in enumerate(smooth):
            t = j / (len(smooth) - 1)
            flow = (
                smooth[min(j + 1, len(smooth) - 1)] - smooth[max(0, j - 1)]
            ).normalized()
            lateral = (side - flow * flow.dot(side)).normalized()
            normal = flow.cross(lateral).normalized()
            w = width * (0.60 + 0.50 * math.sin(math.pi * t)) * (1 - 0.74 * t**2)
            for k in range(3):
                vertices.append(
                    p + lateral * (k - 1) * w + normal * (0.15 * w if k == 1 else 0)
                )
            if j:
                for k in range(2):
                    i = start + j * 3 + k
                    faces.append((i - 3, i - 2, i + 1, i))
                    for col, row in ((k, j - 1), (k + 1, j - 1), (k + 1, j), (k, j)):
                        uv.append(
                            (
                                (tile + 0.03 + 0.94 * col / 2) / 4,
                                1 - (0.003 + 0.994 * row / (len(smooth) - 1)),
                            )
                        )
    geo = bpy.data.meshes.new(keys.name + " | evaluated Bezier ribbons")
    geo.from_pydata(vertices, [], faces)
    geo.update()
    geo.uv_layers.new(name="Root to tip").data.foreach_set(
        "uv", np.asarray(uv, dtype=np.float32).ravel()
    )
    for poly in geo.polygons:
        poly.use_smooth = True
    return geo


def fiber_strips():
    # Four different clusters. Individual filaments follow curved paths, converge near
    # the follicle, and taper to staggered tips. Their detail survives texture filtering.
    rng = np.random.default_rng(48139)
    width = SIZE // 8
    opacity = np.zeros((SIZE, width), np.float32)
    pigment = np.zeros_like(opacity)
    y = np.arange(SIZE, dtype=np.float32) / SIZE
    for tile in range(4):
        w = width // 4
        for _ in range(30 + 6 * tile):
            spread = rng.uniform(-0.44, 0.44)
            root = rng.uniform(-0.08, 0.19)
            end = rng.uniform(0.65, 1.0)
            t = np.clip((y - root) / (end - root), 0, 1)
            x = w * (
                0.5
                + spread * (0.56 + 0.44 * np.sin(2.3 * t))
                + rng.uniform(-0.065, 0.065) * np.sin(math.pi * t)
                + 0.018 * np.sin(6 * t + rng.uniform(0, 7))
            )
            radius = (
                rng.uniform(0.42, 0.86)
                * np.minimum(1.0, (1.0 - t) * 15.0)
                * np.minimum(1.0, t * 14.0)
            )
            alpha = np.maximum(
                0,
                np.minimum(
                    1,
                    radius[:, None] + 0.5 - np.abs(np.arange(w)[None, :] - x[:, None]),
                ),
            )
            alpha[(y >= end) | (y <= root)] = 0
            coverage = opacity[:, tile * w : (tile + 1) * w]
            signal = pigment[:, tile * w : (tile + 1) * w]
            a = (1 - coverage) * alpha
            signal += a * rng.uniform(0.58, 1.60)
            coverage += a
    return (
        np.stack(
            (
                np.where(opacity > 0.01, pigment / np.maximum(opacity, 0.001), 1) * 124,
                opacity * 255,
            ),
            axis=-1,
        )
        .round()
        .astype("u1")
    )


def write_mesh(path, surface, volume, accents, body, faces, tree, sample):
    vertices, indices = [], []
    dg = bpy.context.evaluated_depsgraph_get()
    for obj in (surface, volume, accents):
        evaluated = obj.evaluated_get(dg)
        mesh = evaluated.to_mesh()
        mesh.calc_loop_triangles()
        uv = mesh.uv_layers.active
        if uv:
            mesh.calc_tangents(uvmap=uv.name)
        lookup = {}
        fitted = {}
        for tri in mesh.loop_triangles:
            for vi, li in zip(tri.vertices, tri.loops):
                loop = mesh.loops[li]
                if obj == surface:
                    u, v = uv.data[li].uv
                    coord = (u * 0.875, v)
                elif obj == volume:
                    u, v = uv.data[li].uv
                    coord = (0.875 + 0.125 * u, v)
                else:
                    coord = sample
                key = (vi, coord)
                if key not in lookup:
                    v = mesh.vertices[vi]
                    if vi not in fitted:
                        foot, _, fi, _ = tree.find_nearest(v.co)
                        ids = faces[fi]
                        a, b, c = body[ids].astype(np.float64)
                        u, w, d = b - a, c - a, np.array(foot) - a
                        uu, uw, ww = u @ u, u @ w, w @ w
                        det = uu * ww - uw * uw
                        s, t = (
                            (
                                (ww * (d @ u) - uw * (d @ w)) / det,
                                (uu * (d @ w) - uw * (d @ u)) / det,
                            )
                            if det > 1e-20
                            else (0.0, 0.0)
                        )
                        fitted[vi] = (
                            *ids,
                            float(s),
                            float(t),
                            *(np.array(v.co) - (a + s * u + t * w)),
                        )
                    n = v.normal.normalized()
                    # The along-V derivative follows most locks. Project gravity onto the
                    # surface as a guide for rotated atlas islands and degenerate UVs.
                    tangent = (
                        n.cross(loop.tangent) * loop.bitangent_sign
                        if uv
                        else Vector((0, -1, 0))
                    )
                    down = Vector((0, -1, -0.14))
                    down -= n * n.dot(down)
                    if tangent.length < 0.3 or (
                        down.length > 0.65
                        and abs(tangent.dot(down.normalized())) < 0.55
                    ):
                        tangent = down
                    if tangent.dot(down) < 0:
                        tangent.negate()
                    lookup[key] = len(vertices)
                    vertices.append(
                        struct.pack(
                            "<3I13f", *fitted[vi], *n, *tangent.normalized(), *coord
                        )
                    )
                indices.append(lookup[key])
        if obj == volume:
            primary = len(indices)
        evaluated.to_mesh_clear()
    with path.open("wb") as f:
        f.write(struct.pack("<8s3I", b"VCRHAIR1", len(vertices), len(indices), primary))
        f.writelines(vertices)
        f.write(np.asarray(indices, dtype="<u4").tobytes())
    print(
        path.name,
        "primary",
        primary // 3,
        "flyaways",
        (len(indices) - primary) // 3,
        flush=True,
    )


def main():
    p = argparse.ArgumentParser()
    for key in ("pack", "templates", "output", "blend"):
        p.add_argument(key, type=Path)
    p.add_argument(
        "--rebake",
        action="store_true",
        help="Evaluate edited guides and modifiers from BLEND",
    )
    args = p.parse_args(sys.argv[sys.argv.index("--") + 1 :])
    args.output.mkdir(parents=True, exist_ok=True)
    if args.rebake:
        bpy.ops.wm.open_mainfile(filepath=str(args.blend.resolve()))
    else:
        bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    bpy.context.preferences.filepaths.save_version = 0
    if not args.rebake:
        references = bpy.data.collections.new("Fit references")
        scene.collection.children.link(references)
        clay = bpy.data.materials.new("Neutral sculpt clay")
        clay.diffuse_color = (0.37, 0.25, 0.20, 1.0)
    with ZipFile(args.pack) as pack, TemporaryDirectory() as tmp:
        for sex in ("female", "male"):
            body, _, faces, _, _ = load_body(
                args.templates / f"human_{sex}.vcrcharbase"
            )
            # Helpers extend beyond the actual skin. Only bind to visible head triangles.
            faces = faces[body[faces, 1].min(1) > body[faces, 1].max() - 0.35]
            tree = BVHTree.FromPolygons(
                body.tolist(), faces.tolist(), all_triangles=True
            )
            if not args.rebake:
                used, remap = np.unique(faces, return_inverse=True)
                head = bpy.data.meshes.new(sex + " | neutral head")
                head.from_pydata(body[used].tolist(), [], remap.reshape(-1, 3).tolist())
                head.update()
                head.materials.append(clay)
                for face in head.polygons:
                    face.use_smooth = True
            for idx, (style, src) in enumerate(STYLES.items()):
                if args.rebake:
                    prefix = f"{sex} {style}"
                    surface = scene.objects[prefix]
                    controls = scene.objects[prefix + " | editable locks"]
                    volume = scene.objects[prefix + " | flow layer"]
                    volume.data = evaluate_ribbons(
                        controls.data, controls["ribbon_profiles"].to_list()
                    )
                    accents = scene.objects[prefix + " | silhouette guides"]
                    _, sample, _ = atlas(pack, src, Path(tmp), args.output, style)
                    bpy.context.view_layer.update()
                    write_mesh(
                        args.output / f"{style}-{sex}.vcrhair",
                        surface,
                        volume,
                        accents,
                        body,
                        faces,
                        tree,
                        sample,
                    )
                    continue
                coll = bpy.data.collections.new(f"{style} | {sex}")
                scene.collection.children.link(coll)
                surface = bpy.data.objects.new(
                    f"{sex} {style}", read_surface(pack, src, body, style)
                )
                coll.objects.link(surface)
                surface.rotation_euler.x = math.pi / 2
                surface.location = (idx * 0.36, 0, 0 if sex == "female" else -0.42)
                reference = bpy.data.objects.new(f"{sex} {style} | fit reference", head)
                references.objects.link(reference)
                reference.rotation_euler = surface.rotation_euler
                reference.location = surface.location
                reference.hide_select = True
                mat, sample, fiber_mat = atlas(pack, src, Path(tmp), args.output, style)
                surface.data.materials.append(mat)
                sub = surface.modifiers.new("Round crown, temple and ends", "SUBSURF")
                sub.levels = sub.render_levels = 1
                dec = surface.modifiers.new("Portrait polygon budget", "DECIMATE")
                dec.ratio = 0.46
                volume = ribbon_layer(surface, coll, style, 5932 + idx)
                volume.data.materials.append(fiber_mat)
                accents = guides(surface, coll, 572 + idx)
                bpy.context.view_layer.update()
                write_mesh(
                    args.output / f"{style}-{sex}.vcrhair",
                    surface,
                    volume,
                    accents,
                    body,
                    faces,
                    tree,
                    sample,
                )
    if args.rebake:
        return
    for area in bpy.context.screen.areas:
        if area.type == "VIEW_3D":
            space = area.spaces.active
            space.region_3d.view_location = (0.72, 0, 1.31)
            space.region_3d.view_rotation = Vector((0, 1, -0.06)).to_track_quat(
                "-Z", "Y"
            )
            space.region_3d.view_distance = 2.05
            space.region_3d.view_perspective = "ORTHO"
            space.overlay.show_overlays = False
            space.shading.type = "MATERIAL"
    bpy.ops.wm.save_as_mainfile(filepath=str(args.blend.resolve()), compress=True)


if __name__ == "__main__":
    main()
