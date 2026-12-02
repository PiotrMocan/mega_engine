"""Register portrait pigmentation and scan relief to the Character Studio head UVs.

Run with Python, NumPy, Pillow and SciPy. Pass the directory containing the two
MakeHuman CC0 skin ZIPs, system.zip, and Infinite's scan GLB and JPEGs. See LICENSES.
The Studio distributes the fitted geometry and compact maps. Raw scans stay offline.
"""
import argparse
import io
import json
import struct
from pathlib import Path
from zipfile import ZipFile

import numpy as np
from PIL import Image
from scipy.interpolate import LinearNDInterpolator, RBFInterpolator
from scipy.spatial import cKDTree
from scipy.ndimage import gaussian_filter, map_coordinates


def ease(x):
    t = np.clip(x, 0, 1)
    return t * t * (3 - 2 * t)


# Correspondences in upright MH head space (600 x 300) and Infinite UV space
# (500 x 500). Canthi, lip corners, alar wings and ears constrain the warp.
LANDMARKS = [
    (278, 15, 249, 47), (278, 51, 249, 89), (278, 91, 249, 133),
    (235, 84, 214, 128), (319, 84, 285, 128),
    (218, 105, 194, 151), (254, 105, 229, 150),
    (302, 105, 271, 150), (339, 105, 305, 151),
    (277, 128, 249, 174), (260, 154, 232, 203), (294, 154, 267, 203),
    (278, 155, 249, 198), (277, 171, 249, 219),
    (253, 190, 223, 233), (278, 183, 249, 226), (303, 190, 277, 233),
    (278, 197, 249, 242), (278, 227, 249, 281), (278, 254, 249, 310),
    (205, 162, 198, 211), (350, 162, 300, 211),
    (171, 208, 175, 244), (379, 208, 323, 244),
    (112, 112, 130, 183), (112, 140, 130, 205), (108, 91, 128, 160),
    (450, 112, 376, 183), (448, 140, 373, 205), (452, 91, 376, 160),
    (80, 35, 90, 87), (477, 35, 407, 87), (145, 273, 158, 340),
    (416, 273, 341, 340), (5, 2, 18, 32), (595, 2, 483, 32),
    (5, 294, 16, 400), (595, 294, 484, 400),
]


def register_scan(image, width, height, warp, with_frame=False):
    image = np.asarray(image, dtype=np.float32) / 255
    y, x = np.mgrid[:height, :width].astype(np.float32)
    # Rotate the vertical head UV island clockwise into registration space.
    mh = np.stack(((1 - (y + .5) / height) * 600, (x + .5) / width * 300), axis=-1)
    # Smooth registration varies slowly; interpolate coordinates from a 256-row grid.
    grid = np.stack(np.meshgrid(np.linspace(0, 600, 257), np.linspace(0, 300, 129)), axis=-1)
    source = warp(grid.reshape(-1, 2)).reshape(129, 257, 2)
    q = [mh[:, :, 1] * 128 / 300, mh[:, :, 0] * 256 / 600]
    xy = [map_coordinates(source[:, :, axis], q, order=1) / 500 for axis in (1, 0)]
    coords = [xy[0] * (image.shape[0] - 1), xy[1] * (image.shape[1] - 1)]
    if image.ndim == 2:
        data = map_coordinates(image, coords, order=1, mode="nearest")
    else:
        data = np.stack([map_coordinates(c, coords, order=1, mode="nearest") for c in image.transpose(2, 0, 1)], -1)
    if with_frame:
        # Normal maps use right/up texture space; the Studio tangent frame follows
        # image U and V. Transport directions through the registration Jacobian.
        src_y, src_x = xy
        def axis(direction):
            dx = np.gradient(src_x, axis=direction)
            dy = -np.gradient(src_y, axis=direction)
            length = np.maximum(1e-10, np.hypot(dx, dy))
            return (dx / length, dy / length)
        return data, axis(1), axis(0)
    return data, mh[:, :, 0], mh[:, :, 1]


def portrait_mask(x, y):
    # The skin material must meet its unmodified neck and scalp at unit gain.
    return ease((1 - ((x - 279) / 218)**2 - ((y - 144) / 146)**2) * 4)


def save_map(directory, name, array):
    image = Image.fromarray(np.uint8(np.round(np.clip(array, 0, 1) * 255)))
    image.save(directory / (name + ".png"), compress_level=7)
    metadata = dict(schema="vcr.asset", version=1, kind="texture", name=name, source=name + ".png",
                    usage="unspecified", color_space="linear", decode="deferred", width=image.width, height=image.height)
    (directory / (name + ".vcrtexture.json")).write_text(json.dumps(metadata, indent=2) + "\n", encoding="utf-8")


def make_portrait_fits(inputs, output, warp):
    """Transfer measured facial form to the rigged topology, leaving openings free."""
    glb = (inputs / "LeePerrySmith.glb").read_bytes()
    json_size = struct.unpack_from("<I", glb, 12)[0]
    doc = json.loads(glb[20:20 + json_size])
    data = glb[28 + json_size:]
    attributes = doc["meshes"][0]["primitives"][0]["attributes"]

    def attribute(name, columns):
        acc = doc["accessors"][attributes[name]]
        view = doc["bufferViews"][acc["bufferView"]]
        return np.ndarray((acc["count"], columns), "<f4", buffer=data,
                          offset=view.get("byteOffset", 0) + acc.get("byteOffset", 0),
                          strides=(view.get("byteStride", columns * 4), 4))

    uv = attribute("TEXCOORD_0", 2).copy()
    uv[:, 1] = 1 - uv[:, 1]
    scan = LinearNDInterpolator(uv * 500, attribute("POSITION", 3))
    corner_type = np.dtype([("vertex", "<u2"), ("region", "u1"), ("flag", "u1"), ("uv", "<2f4")])
    for gender in ("female", "male"):
        source = (output / f"human_{gender}.vcrcharbase").read_bytes()
        _, _, sex, nv = struct.unpack_from("<8sIII", source)
        base = np.frombuffer(source, "<f4", nv * 3, 48).reshape(nv, 3)
        offset = 48 + 36 * nv
        for _ in range(50):
            offset += 16 + 2 * struct.unpack_from("<I", source, offset + 12)[0]
        for _ in range(18):
            offset += 4 + 16 * struct.unpack_from("<I", source, offset)[0]
        nc, ni = struct.unpack_from("<II", source, offset)
        corners = np.frombuffer(source, corner_type, nc, offset + 8)
        tris = corners["vertex"][np.frombuffer(source, "<u4", ni, offset + 8 + nc * 12)].reshape(-1, 3)
        head = corners[(corners["region"] == 1) & (corners["uv"][:, 0] > .75)]
        head = head[np.unique(head["vertex"], return_index=True)[1]]
        ids = head["vertex"].astype(int)
        x = (1 - (head["uv"][:, 1] - .25) * 2) * 600
        y = (head["uv"][:, 0] - .75) * 1200
        coords = np.stack((x, y), -1)
        scanned = scan(warp(coords))
        # These fixed landmarks align scale and orientation per base without
        # flattening the scan's brow, alar cartilage, philtrum or chin.
        anchors = cKDTree(coords).query([(214, 90), (340, 90), (278, 155), (278, 190),
                                         (278, 234), (177, 166), (380, 166),
                                         (278, 60), (110, 112), (450, 112)])[1]
        confidence = portrait_mask(x, y)
        for cx, cy, rx, ry in ((236,105,27,9), (320,105,27,9), (278,189,34,11)):
            confidence *= ease((((x-cx)/rx)**2 + ((y-cy)/ry)**2 - .85) / 1.85)
        confidence[np.any(~np.isfinite(scanned), axis=1)] = 0
        shapes = np.frombuffer((output / f"human_{gender}.vcrshapes").read_bytes(), "<i2",
                               3*nv*3, 20).reshape(3, nv, 3) * .00001
        local_ids = np.full(nv, -1, dtype=int)
        local_ids[ids] = np.arange(len(ids))
        edge = local_ids[tris[:, [0, 1, 1, 2, 2, 0]].reshape(-1, 2)]
        edge = np.unique(np.sort(edge[np.all(edge >= 0, axis=1)], axis=1), axis=0)
        a_idx, b_idx = np.concatenate((edge, edge[:, ::-1])).T
        degree = np.maximum(1, np.bincount(a_idx, minlength=len(ids)))[:, None]
        deltas = []
        for model in range(4):
            positions = base if model == 0 else base + shapes[model - 1]
            a, b = scanned[anchors], positions[ids[anchors]]
            a0, b0 = a - a.mean(axis=0), b - b.mean(axis=0)
            u, singular, vt = np.linalg.svd(a0.T @ b0)
            rotation = u @ vt
            assert np.linalg.det(rotation) > 0, "Face registration changed handedness"
            fit = (scanned - a.mean(axis=0)) @ rotation * (sum(singular) / np.sum(a0**2)) + b.mean(axis=0)
            residual = np.nan_to_num(fit - positions[ids])
            normals = np.zeros_like(positions)
            area = np.cross(positions[tris[:, 1]] - positions[tris[:, 0]],
                            positions[tris[:, 2]] - positions[tris[:, 0]])
            for column in tris.T:
                np.add.at(normals, column, area)
            normals = normals[ids]
            normals /= np.maximum(1e-8, np.linalg.norm(normals, axis=1, keepdims=True))
            depth = np.sum(residual * normals, axis=1, keepdims=True)
            residual = normals * depth + .24 * (residual - normals * depth)
            # A softly limited offset preserves each identity and keeps adjacent
            # control loops and the cavity meshes in register as the face animates.
            residual *= np.minimum(1, .008 / np.maximum(1e-8, np.linalg.norm(residual, axis=1, keepdims=True)))
            # Adjacent anatomical loops must move together, especially at the alae
            # and the eye sockets where the UV chart has very narrow triangles.
            for _ in range(5):
                total = np.zeros_like(residual)
                np.add.at(total, a_idx, residual[b_idx])
                residual = .4 * residual + .6 * total / degree
            strength = .65 if gender == "male" and model == 3 else .40 if gender == "male" else .30
            deltas.append(np.round(residual * confidence[:, None] * strength * 100000).astype("<i2"))
        rows = np.stack(deltas, axis=1)
        used = np.any(rows != 0, axis=(1, 2))
        packed = bytearray(struct.pack("<8sIII", b"VCRFIT01", sex, nv, int(used.sum())))
        for index, delta in zip(ids[used], rows[used]):
            packed.extend(struct.pack("<H", index))
            packed.extend(delta.tobytes())
        (output / f"human_{gender}.vcrfit").write_bytes(packed)


def make_low_complexion(output):
    """Paint broad skin colour zones in native head UVs, independent of the scan."""
    row, col = np.mgrid[:256, :128]
    x, y = (1 - (row + .5)/256) * 600, (col+.5)/128 * 300
    def zone(cx, cy, rx, ry):
        return np.exp(-(((x-cx)/rx)**2 + ((y-cy)/ry)**2))
    tiles = []
    for male in (False, True):
        cheek = zone(214,146,38,28) + zone(342,146,38,28)
        warm = .5*cheek + .55*zone(278,151,19,23) + .7*(zone(110,115,20,42) + zone(450,115,20,42))
        lips = zone(278,190,24,7)
        shadow = zone(278,208,57,29) * (.65 if male else .2)
        sockets = zone(236,101,26,13) + zone(319,101,26,13)
        gain = np.ones((256,128,3)) + warm[:,:,None] * [ .12,-.09,-.12]
        gain -= sockets[:,:,None] * [.09,.14,.15] + shadow[:,:,None] * [.10,.05,.02]
        gain += zone(279,59,70,31)[:,:,None] * [.045,.025,-.015]
        pigment = np.dstack((gain*(128/255), lips))
        broad_height = cheek*.30 + zone(278,150,13,12)*.35 + lips*.12
        dy, dx = np.gradient(broad_height)
        response = np.stack((.5-dx*.60, .5+dy*.60, .5 + .10*warm - .08*shadow,
                             np.minimum(1, sockets*.32)), axis=-1)
        tiles.extend([pigment, response])
    save_map(output, "low_complexion", np.concatenate(tiles, axis=1))


def make_oral_mesh(inputs, output):
    # Each proxy vertex stays attached to the morphed teeth or tongue cage.
    # Pack the OBJ's UV corners and fan-triangulate the source quads once.
    payload, indices = bytearray(), []
    with ZipFile(inputs / "system.zip") as archive:
        atlas = Image.new("RGB", (512, 512))
        for name, texture, top, height in (
            ("teeth/teeth_base/teeth_base", "teeth.png", 0, 384),
            ("tongue/tongue01/tongue01", "tongue01_diffuse.png", 384, 128),
        ):
            text = archive.read(name + ".mhclo").decode().split("verts 0")[1]
            bindings = [row.split() for row in text.splitlines() if row.strip()]
            material = Image.open(io.BytesIO(archive.read(name.rsplit("/", 1)[0] + "/" + texture))).convert("RGB")
            atlas.paste(material.resize((512, height), Image.Resampling.LANCZOS), (0, top))
            uvs, corners = [], {}
            for row in archive.read(name + ".obj").decode().splitlines():
                values = row.split()
                if not values:
                    continue
                if values[0] == "vt":
                    uvs.append((float(values[1]), float(values[2])))
                if values[0] != "f":
                    continue
                face = []
                for pair in values[1:]:
                    vertex, uv = (int(v) - 1 for v in pair.split("/")[:2])
                    if (vertex, uv) not in corners:
                        binding = bindings[vertex]
                        if len(binding) == 1:
                            binding = binding * 3 + ["1", "0", "0", "0", "0", "0"]
                        u, v = uvs[uv]
                        corners[vertex, uv] = len(payload) // 38
                        payload.extend(struct.pack("<3H8f", *map(int, binding[:3]), *map(float, binding[3:6]),
                                                   *(float(n) * .1 for n in binding[6:]),
                                                   (.5 + 511*u) / 512, (top + .5 + (height-1)*(1-v)) / 512))
                    face.append(corners[vertex, uv])
                for i in range(1, len(face)-1):
                    indices.extend((face[0], face[i], face[i+1]))
        save_map(output, "oral_color", np.asarray(atlas, dtype=float) / 255)
    header = struct.pack("<8sII", b"VCRORAL1", len(payload)//38, len(indices))
    (output / "human.vcrmouth").write_bytes(header + payload + np.asarray(indices, dtype="<u2").tobytes())


def make_materials(inputs, output):
    points = np.asarray(LANDMARKS, dtype=float)
    warp = RBFInterpolator(points[:, :2], points[:, 2:], smoothing=3, kernel="thin_plate_spline")
    make_low_complexion(output)
    make_oral_mesh(inputs, output)
    make_portrait_fits(inputs, output, warp)
    h, x, y = register_scan(Image.open(inputs / "Infinite-Level_02_Disp_NoSmoothUV-4096.jpg").convert("L"),
                            1024, 2048, warp)
    mask = portrait_mask(x, y)
    for cx, cy, rx, ry in ((237,105,22,7), (319,105,22,7), (278,189,30,8)):
        mask *= ease((((x-cx)/rx)**2 + ((y-cy)/ry)**2 - 0.8) / 1.6)
    # Separate the medium-scale sculpt from the finer skin relief. Tangent Y
    # follows the engine's flipped mesh V coordinate.
    smooth = gaussian_filter(h, 4)
    medium = (smooth - gaussian_filter(h, 29)) * mask
    fine = (h - smooth) * mask
    dy, dx = np.gradient(fine)
    normal, tangent_u, tangent_v = register_scan(
        Image.open(inputs / "Infinite-Level_02_Tangent_SmoothUV.jpg").convert("RGB"), 1024, 2048, warp, True)
    nx, ny, nz = (normal * 2 - 1).transpose(2, 0, 1)
    slope_x, slope_y = nx / np.maximum(.45, nz), ny / np.maximum(.45, nz)
    normal_u = (slope_x*tangent_u[0] + slope_y*tangent_u[1]) * mask
    normal_v = (slope_x*tangent_v[0] + slope_y*tangent_v[1]) * mask
    packed = np.stack((.5 + normal_u*.78 - dx*2.4, .5 + normal_v*.78 + dy*2.4,
                       .5 - fine*1.5, .5 + medium*2.8), -1)
    save_map(output, "portrait_relief", packed)

    colour, x, y = register_scan(Image.open(inputs / "Map-COL.jpg").convert("RGB"), 512, 1024, warp)
    mask = portrait_mask(x, y)
    for gender, pack, filenames in [
        ("male", "skins02.zip", ("young_lightskinned_male_diffuse_Freckles.png", "old_eurasian_male_diffuse.png")),
        ("female", "skins01.zip", ("indian_skin2e.png", "old_eurasian_female_diffuse.png")),
    ]:
        tiles = []
        with ZipFile(inputs / pack) as archive:
            for filename in filenames:
                name = next(n for n in archive.namelist() if n.endswith("/" + filename))
                image = Image.open(io.BytesIO(archive.read(name))).convert("RGB")
                w, h = image.size
                skin = np.asarray(image.crop((w*3//4, h//4, w, 3*h//4)).resize((512,1024), Image.Resampling.LANCZOS), dtype=float) / 255
                cheek = ((x-223)/14)**2 + ((y-149)/17)**2 < 1
                gain = (skin / np.maximum(.03, np.median(skin[cheek],axis=0)))**1.8
                if gender == "male" and filename.startswith("old"):
                    # The scan contributes individual pigmentation around the
                    # nose, forehead and cheeks. Keep the template lip and lid contours.
                    scan_gain = (colour / np.median(colour[cheek],axis=0))**1.9
                    blend = np.full(mask.shape, .64)
                    for cx, cy, rx, ry in ((236,100,28,13), (320,100,28,13), (278,191,30,9)):
                        blend *= ease((((x-cx)/rx)**2 + ((y-cy)/ry)**2 - .7) / 1.3)
                    gain += (scan_gain - gain) * blend[:,:,None]
                # Preserve local pigmentation through the diffuse skin response.
                log_gain = np.log(np.maximum(gain, .06))
                gain *= np.exp(.65 * (log_gain - gaussian_filter(log_gain, (3, 3, 0))))
                # Groomed 3D brow hairs provide the eyebrow silhouette. Suppress
                # the overlapping photographic hair while preserving its follicles.
                for cx in (236, 319):
                    dx = (x - cx) / 23
                    cy = 79 + 5 * dx**2
                    brow = np.exp(-dx**4 - ((y - cy) / 5)**4)
                    above = np.roll(gain, 20, axis=1)
                    gain += .76 * brow[:,:,None] * (above - gain)
                gain = 1 + (np.clip(gain, .09, 2.2) - 1) * mask[:,:,None]
                tiles.append(gain * (128/255))
        save_map(output, gender + "_portrait", np.concatenate(tiles, axis=1))


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("inputs", type=Path)
    args = parser.parse_args()
    make_materials(args.inputs, Path(__file__).resolve().parents[1] / "assets" / "character_templates")
