"""Import authored MakeHuman clothing into the Studio library using headless Blender.

Run blender -b -noaudio -P import_wardrobe_models.py -- ARCHIVE_DIR OUTPUT_DIR.
Use the original archives named in MODELS; individual catalog downloads use
the numeric asset ID as zip filename. Mesh connectivity and UVs come from OBJ.
"""

import argparse
from collections import defaultdict
from pathlib import Path
import re
import struct
import sys
from tempfile import TemporaryDirectory
from zipfile import ZipFile

import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

# Components are ranked by vertex count in the source OBJ, largest first.
MODELS = [
    ("leggings", "suits02", "matcreator_mc-bodysuit-2021", None),
    ("armor_liner", "suits02", "matcreator_mc-bodysuit-2021", None),
    ("undershirt", "shirts01", "toigo_basic_tucked_t-shirt", None),
    ("tunic", "suits02", "rehmanpolanski_viking_tunic", None),
    ("jacket", "makehuman_system_assets", "male_casualsuit05", [0, 2, 3]),
    ("coat", "1815", "mens_trench_coat_elv1", None),
    ("cuirass", "suits02", "matcreator_mc-scifi-armor_jupiter7", [0]),
    ("hoodie", "shirts02", "elvs_hooded_sweat_jacket1", None),
    ("jeans", "makehuman_system_assets", "male_casualsuit05", [1]),
    ("cargo", "pants01", "cortu_cargo_pants", None),
    ("leg_armor", "suits02", "matcreator_mc-scifi-armor_jupiter7", [4, 5, 8, 9, 12, 13]),
    ("skirt", "skirts01", "toigo_tiered_skirt", None),
    ("shorts", "pants01", "cortu_jeans_shorts", None),
    ("boots", "suits02", "rehmanpolanski_viking_boots", None),
    ("combat_boots", "shoes01", "culturalibre_male_boots", None),
    ("greave_boots", "suits02", "matcreator_mc-scifi-armor_guardian", [0, 1]),
    ("sneakers", "438", "sneakers", None),
    ("bra", "underwear01", "wolgade_female_top_01", None),
    ("briefs", "underwear01", "wolgade_female_panties_01", None),
    ("boxers", "3461", "Boxer_Breifs_-_CausalUnderwear", None),
    ("hood", "suits02", "donitz_monk_robe_hood", None),
    ("cape", "2128", "hero_cape_1", None),
    ("belt", "1656", "belt4-male-cjeans", [0, 2]),
    ("buckle", "1656", "belt4-male-cjeans", [1, 3]),
    ("gloves", "gloves01", "toigo_gloves_short", None),
    ("pauldrons", "suits02", "matcreator_mc-scifi-armor_jupiter7", [10, 11]),
]


def load_body(path):
    data = path.read_bytes()
    _, _, _, nv, nm, _, _, nb, _, _, _ = struct.unpack_from("<8s10I", data)
    pos = np.frombuffer(data, "<f4", nv * 3, 48).reshape(-1, 3)
    offset = 48 + nv * 36
    for _ in range(nb):
        offset += 16 + 2 * struct.unpack_from("<I", data, offset + 12)[0]
    for _ in range(nm):
        offset += 4 + 16 * struct.unpack_from("<I", data, offset)[0]
    nc, ni = struct.unpack_from("<II", data, offset)
    corners = np.ndarray((nc,), "<u2", data, offset + 8, (12,))
    faces = corners[np.frombuffer(data, "<u4", ni, offset + 8 + 12 * nc)].reshape(-1, 3)
    mesh = bpy.data.meshes.new("Reference body")
    mesh.from_pydata(pos.tolist(), [], faces.tolist())
    mesh.update()
    normals = np.array([v.normal[:] for v in mesh.vertices])
    bpy.data.meshes.remove(mesh)
    skin = np.frombuffer(
        data, dtype=[("joints", "<u2", 4), ("weights", "<f4", 4)], count=nv, offset=48 + 12 * nv
    )
    tree = BVHTree.FromPolygons(pos.tolist(), faces.tolist(), all_triangles=True)
    return pos, normals, faces, skin, tree


def read_bindings(content, count):
    rows = []
    scales = {}
    for line in content.splitlines():
        t = line.split()
        if not t:
            continue
        if t[0] in ("x_scale", "y_scale", "z_scale"):
            scales[t[0][0]] = (int(t[1]), int(t[2]), float(t[3]))
        if t[0].isdigit() and len(rows) < count:
            if len(t) == 1:
                rows.append(([int(t[0])] * 3, [1.0, 0.0, 0.0], [0.0] * 3))
            elif len(t) == 9:
                rows.append(
                    (list(map(int, t[:3])), list(map(float, t[3:6])), list(map(float, t[6:])))
                )
    if len(rows) != count:
        raise ValueError(f"Expected {count} bindings, got {len(rows)}")
    return (
        np.array([a for a, _, _ in rows]),
        np.array([w for _, w, _ in rows]),
        np.array([o for _, _, o in rows]),
        [scales.get(k, (0, 0, 1.0)) for k in "xyz"],
    )


def read_image(archive, members, name, size, tmp):
    if not name:
        return None
    member = members.get(Path(name.replace("\\", "/")).name.lower())
    if not member:
        return None
    path = tmp / Path(member).name
    path.write_bytes(archive.read(member))
    img = bpy.data.images.load(str(path), check_existing=False)
    img.colorspace_settings.name = "Non-Color"
    img.scale(size, size)
    pixels = np.empty(size * size * 4, np.float32)
    img.pixels.foreach_get(pixels)
    bpy.data.images.remove(img)
    return pixels.reshape(size, size, 4)


def convert(args, bodies, job, tmp):
    name, pack, source, components = job
    with ZipFile(args.archives / (pack + ".zip")) as z:
        proxy = next(p for p in z.namelist() if Path(p).name == source + ".mhclo")
        members = {
            Path(p).name.lower(): p for p in z.namelist() if Path(p).parent == Path(proxy).parent
        }
        proxy_text = z.read(proxy).decode("utf8", "replace")
        props = dict(re.findall(r"^(\w+)[ \t]+([^\r\n]+)", proxy_text, re.M))
        obj_path = members[Path(props["obj_file"].strip()).name.lower()]
        mat_text = z.read(members[Path(props["material"].strip()).name.lower()]).decode(
            "utf8", "replace"
        )
        mat = dict(re.findall(r"^(\w+)[ \t]+([^\r\n]+)", mat_text, re.M))
        points, uv, polys, texfaces = [], [], [], []
        for line in z.read(obj_path).decode("utf8", "replace").splitlines():
            t = line.split()
            if not t:
                continue
            if t[0] == "v":
                points.append(tuple(map(float, t[1:4])))
            elif t[0] == "vt":
                uv.append(tuple(map(float, t[1:3])))
            elif t[0] == "f":
                f = [s.split("/") for s in t[1:] if not s.startswith("#")]
                polys.append([int(s[0]) - 1 for s in f])
                texfaces.append([int(s[1]) - 1 if len(s) > 1 and s[1] else 0 for s in f])
        mesh = bpy.data.meshes.new(name)
        mesh.from_pydata(points, [], polys)
        mesh.update()
        chosen = set(range(len(points)))
        if components is not None:
            neighbors = defaultdict(list)
            for e in mesh.edges:
                a, b = e.vertices
                neighbors[a].append(b)
                neighbors[b].append(a)
            groups = []
            while chosen:
                stack = [min(chosen)]
                chosen.remove(stack[0])
                group = []
                while stack:
                    a = stack.pop()
                    group.append(a)
                    for b in neighbors[a]:
                        if b in chosen:
                            chosen.remove(b)
                            stack.append(b)
                groups.append(group)
            groups.sort(key=len, reverse=True)
            chosen = {v for i in components for v in groups[i]}
        mesh.calc_loop_triangles()
        coords = [v for f in texfaces for v in f]
        keys, inds = {}, []
        for tri in mesh.loop_triangles:
            # Both armor underlayers use complementary original polygons from
            # the matching Jupiter7 bodysuit. Select whole authored quads.
            if name in ("leggings", "armor_liner"):
                center = mesh.polygons[tri.polygon_index].center
                if abs(center.x) > .54 or center.y < .1:
                    continue
                if (name == "armor_liner") != (center.y >= .91):
                    continue
            if tri.vertices[0] not in chosen:
                continue
            for vid, loop in zip(tri.vertices, tri.loops):
                key = (vid, coords[loop])
                inds.append(keys.setdefault(key, len(keys)))
        bpy.data.meshes.remove(mesh)
        ids, weights, offsets, scales = read_bindings(proxy_text, len(points))
        if name == "undershirt":
            body = bodies[0][0]
            scale = np.array(
                [
                    abs(body[a, k] - body[b, k]) / d if a != b else 0.1
                    for k, (a, b, d) in enumerate(scales)
                ]
            )
            fitted = (body[ids] * weights[:, :, None]).sum(axis=1) + scale * offsets
            height = fitted[:, 1]
            hem = np.clip(1 - (height - height.min()) / 0.11, 0, 1)
            offsets[:, 1] -= (0.045 / scale[1]) * hem
        v = np.array([k[0] for k in keys])
        tex = np.array([uv[k[1]] if uv else (0.5, 0.5) for k in keys])
        # Isolate a separated component's UV space, including a texel gutter.
        size = 512 if len(v) > 600 else 256
        low = np.floor(tex.min(axis=0) * size - 2) / size
        high = np.ceil(tex.max(axis=0) * size + 2) / size
        span = np.maximum(high - low, 0.001)
        tex = (tex - low) / span
        diffuse = read_image(z, members, mat.get("diffuseTexture", "").strip(), size * 2, tmp)
        normal = read_image(z, members, mat.get("normalmapTexture", "").strip(), size * 2, tmp)
        occ = read_image(z, members, mat.get("aomapTexture", "").strip(), size * 2, tmp)

        def crop_pixels(img):
            x, y = [
                np.clip(
                    ((low[k] + (np.arange(size) + 0.5) / size * span[k]) * size * 2).astype(int),
                    0,
                    size * 2 - 1,
                )
                for k in range(2)
            ]
            return img[y[:, None], x[None, :], :3]

        luma = (
            crop_pixels(diffuse) @ [0.2126, 0.7152, 0.0722]
            if diffuse is not None
            else np.ones((size, size)) * 0.65
        )
        # Preserve the artist's relative shading and seam contrast when dyeing.
        uv_tri = tex[np.array(inds).reshape(-1, 3)]
        edges = uv_tri[:, 1:] - uv_tri[:, :1]
        areas = np.abs(edges[:, 0, 0] * edges[:, 1, 1] - edges[:, 0, 1] * edges[:, 1, 0])
        centers = np.clip((uv_tri.mean(axis=1) * size).astype(int), 0, size - 1)
        values = luma[centers[:, 1], centers[:, 0]]
        order = np.argsort(values)
        mid = values[order[np.searchsorted(np.cumsum(areas[order]), 0.55 * areas.sum())]]
        shade = np.clip((luma + 0.025) / (mid + 0.025), 0.22, 1.85)
        if normal is not None:
            xy = crop_pixels(normal)[:, :, :2]
        else:
            dy, dx = np.gradient(luma)
            xy = np.clip(0.5 - np.stack((dx, dy), axis=-1) * 0.42, 0.30, 0.70)
        ao = crop_pixels(occ)[:, :, 0] if occ is not None else 0.7 + 0.3 * np.minimum(shade, 1.0)
        maps = np.clip(np.dstack((shade / 2, xy, ao)) * 255 + 0.5, 0, 255).astype("u1")
        form = np.zeros(
            (len(v),),
            dtype=[
                ("ids", "<u2", 3),
                ("weld", "<u2"),
                ("weight", "<f4", 3),
                ("offset", "<f4", 3),
                ("uv", "<f4", 2),
            ],
        )
        form["ids"], form["weight"], form["offset"], form["uv"], form["weld"] = (
            ids[v],
            weights[v],
            offsets[v],
            tex,
            v,
        )
        triangles = np.array(inds, dtype="<u4").reshape(-1, 3)
        masks = []
        skins = []
        for body, normals, body_faces, body_skin, body_tree in bodies:
            scale = np.array(
                [
                    abs(body[a, k] - body[b, k]) / d if a != b else 0.1
                    for k, (a, b, d) in enumerate(scales)
                ]
            )
            fitted = (body[ids] * weights[:, :, None]).sum(axis=1) + scale * offsets
            # Transfer joint influences from the visible body in the fitted rest
            # pose. MakeClothes helper cages also contain non-anatomical weights.
            skin = np.zeros(len(v), dtype=body_skin.dtype)
            cache = {}
            for j, vi in enumerate(v):
                if vi not in cache:
                    loc, _, face, _ = body_tree.find_nearest(Vector(fitted[vi]))
                    anchors = body_faces[face]
                    a, b, c = body[anchors]
                    e0, e1, q = b - a, c - a, np.array(loc) - a
                    d00, d01, d11 = e0 @ e0, e0 @ e1, e1 @ e1
                    det = max(1.0e-18, d00 * d11 - d01 * d01)
                    t = np.clip((d11 * (q @ e0) - d01 * (q @ e1)) / det, 0, 1)
                    u = np.clip((d00 * (q @ e1) - d01 * (q @ e0)) / det, 0, 1)
                    weights_by_joint = defaultdict(float)
                    for anchor, wgt in zip(anchors, [max(0, 1 - t - u), t, u]):
                        for joint, weight in zip(
                            body_skin[anchor]["joints"], body_skin[anchor]["weights"]
                        ):
                            weights_by_joint[joint] += weight * wgt
                    best = sorted(weights_by_joint.items(), key=lambda item: -item[1])[:4]
                    total = sum(weight for _, weight in best)
                    sk = np.zeros(1, dtype=body_skin.dtype)
                    for k, (joint, weight) in enumerate(best):
                        sk["joints"][0, k] = joint
                        sk["weights"][0, k] = weight / total
                    cache[vi] = sk[0]
                skin[j] = cache[vi]
            skins.append(skin)
            tree = BVHTree.FromPolygons(fitted[v].tolist(), triangles.tolist(), all_triangles=True)
            mask = []
            for i in np.nonzero(np.linalg.norm(normals, axis=1) > 0.5)[0]:
                n = Vector(normals[i])
                hit, normal_hit, _, _ = tree.ray_cast(Vector(body[i]) - n * 0.012, n, 0.105)
                if hit is not None and normal_hit.dot(n) > 0.32:
                    mask.append(i)
            masks.append(np.array(mask, dtype="<u2"))
        data = struct.pack(
            "<8s5I", b"VCRGAR02", len(v), len(inds), size, len(masks[0]), len(masks[1])
        )
        data += b"".join(struct.pack("<HHf", a, b, d) for a, b, d in scales)
        data += (
            form.tobytes()
            + skins[0].tobytes()
            + skins[1].tobytes()
            + triangles.tobytes()
            + masks[0].tobytes()
            + masks[1].tobytes()
            + maps.tobytes()
        )
        (args.output / (name + ".vcrgarment")).write_bytes(data)
        print(name, len(v), len(inds) // 3, "triangles", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("archives", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--only", nargs="+", choices=[job[0] for job in MODELS])
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1 :])
    args.output.mkdir(exist_ok=True, parents=True)
    bodies = [
        load_body(args.output.parent / ("human_" + g + ".vcrcharbase")) for g in ("male", "female")
    ]
    with TemporaryDirectory() as work:
        for job in MODELS:
            if not args.only or job[0] in args.only:
                convert(args, bodies, job, Path(work))
