"""Writes the projection maps the "cover whole glove" image overlay uses (glove_tint.cpp).

A glove's texture is cut into islands that wrap around the hand, so an image laid over the texture comes
out sliced. For every texel of the glove texture this finds the point of the (right hand's) glove mesh it
covers and projects it onto a plane over the hand: fingers to wrist is the image's vertical (fingers up), across the knuckles the horizontal, back of the hand to palm the projection
direction (all from the right hand's bones). glove_tint.cpp samples the image through this map, so the
picture lies straight and readable over the back of the hand (and mirrored over the palm).

    python glove_projection_maps.py      (finds CS:GO through Steam; CSGO_DIR=<CS:GO folder> overrides)

Output: <CS:GO>/csgo/materials/madrillasense/glove_whole/<glove folder>.proj
    "GPR2", uint16 width, uint16 height, then width*height (uint16 s, uint16 t) pairs, row-major from the
    texture's top-left; value v means s/t = -1 + 3 * v / 65534 (0..1 = the image square over the hand, the
    same place and size on every glove), 65535 = texel not on the glove.
"""
import os
import struct

import numpy as np

from whole_glove_masks import CSGO, vpk_files

SIZE = 2048  # map resolution: the largest glove composite; glove_tint.cpp samples it down to the real size
NONE = 65535
HAND_SPAN = 1.9  # image side, in wrist-to-fingertip-bone lengths (covers fingertips to cuff)
HAND_SHIFT = 0.05  # image centre moved toward the fingers (the finger bones stop short of the tips)
ST_MIN, ST_RANGE = -1.0, 3.0  # stored s/t span -1..2: parts past the image square (cuffs, forearm) keep tiling
# Glove folder (the skins' mask folder) -> its viewmodel.
MODELS = {
    "glove_bloodhound": "glove_bloodhound/v_glove_bloodhound",
    "glove_handwrap_leathery": "glove_handwrap_leathery/v_glove_handwrap_leathery",
    "glove_motorcycle": "glove_motorcycle/v_glove_motorcycle",
    "glove_slick": "glove_slick/v_glove_slick",
    "glove_specialist": "glove_specialist/v_glove_specialist",
    "glove_sporty": "glove_sporty/v_glove_sporty",
}


def cstring(data, at):
    return data[at:data.index(b"\0", at)].decode("latin1")


def vvd_vertices(vvd):
    """LOD 0 positions (n, 3) and uvs (n, 2), fixups applied."""
    num_lods, = struct.unpack_from("<i", vvd, 12)
    lod_vertices = struct.unpack_from("<8i", vvd, 16)
    num_fixups, fixup_start, vertex_start = struct.unpack_from("<3i", vvd, 48)
    count = lod_vertices[0]
    raw = np.frombuffer(vvd, np.uint8, count * 48, vertex_start).reshape(count, 48)
    if num_fixups:
        order = []
        for i in range(num_fixups):
            lod, source, n = struct.unpack_from("<3i", vvd, fixup_start + i * 12)
            if lod >= 0:
                order.extend(range(source, source + n))
        raw = raw[order]
    floats = raw[:, 16:48].copy().view("<f4")  # pos 3, normal 3, uv 2
    return floats[:, 0:3].astype(float), floats[:, 6:8].astype(float)


def mdl_meshes(mdl):
    """[(material name, model vertex start, mesh vertex offset)] in body part / model / mesh order."""
    num_textures, texture_index = struct.unpack_from("<2i", mdl, 204)
    textures = [cstring(mdl, texture_index + i * 64 + struct.unpack_from("<i", mdl, texture_index + i * 64)[0])
                for i in range(num_textures)]
    num_parts, part_index = struct.unpack_from("<2i", mdl, 232)
    meshes = []
    for p in range(num_parts):
        part = part_index + p * 16
        num_models, _, model_index = struct.unpack_from("<3i", mdl, part + 4)
        for m in range(num_models):
            model = part + model_index + m * 148
            num_meshes, mesh_index, _, vertex_index = struct.unpack_from("<4i", mdl, model + 72)
            for k in range(num_meshes):
                mesh = model + mesh_index + k * 116
                material, _, _, vertex_offset = struct.unpack_from("<4i", mdl, mesh)
                meshes.append((textures[material].lower(), vertex_index // 48, vertex_offset))
    return meshes


def hand_frame(mdl):
    """(fingers, normal, centre, length) of the right hand from its bind-pose bones: fingers = unit hand bone
    (wrist) to the mean fingertip; normal = out of the back of the hand (away from the thumb tip, which sits
    palm-side); centre = halfway wrist to fingertips; length = wrist to fingertips. Every glove model shares
    this skeleton, so maps built on it put an image at the same place and size on every glove."""
    num_bones, bone_index = struct.unpack_from("<2i", mdl, 156)
    bones = {}
    for i in range(num_bones):
        bone = bone_index + i * 216  # mstudiobone_t
        name = cstring(mdl, bone + struct.unpack_from("<i", mdl, bone)[0]).lower()
        pose_to_bone = np.array(struct.unpack_from("<12f", mdl, bone + 0x60)).reshape(3, 4)
        bones[name.rsplit(".", 1)[-1]] = -pose_to_bone[:, :3].T @ pose_to_bone[:, 3]
    hand = bones["bip01_r_hand"]
    tips = np.mean([bones[f"bip01_r_finger{n}2"] for n in range(1, 5)], 0)
    fingers = tips - hand
    length = np.linalg.norm(fingers)
    fingers /= length
    across = bones["bip01_r_finger4"] - bones["bip01_r_finger1"]  # index -> pinky knuckle
    normal = np.cross(fingers, across)
    normal /= np.linalg.norm(normal)
    if normal @ (bones["bip01_r_finger02"] - hand) > 0:  # pointing at the thumb: palm side
        normal = -normal
    return fingers, normal, (hand + tips) / 2, length


def vtx_triangles(vtx):
    """Per mesh (same order as mdl_meshes): list of (a, b, c) mesh-local vertex ids, LOD 0."""
    num_parts, part_offset = struct.unpack_from("<2i", vtx, 28)
    out = []
    for p in range(num_parts):
        part = part_offset + p * 8
        num_models, model_offset = struct.unpack_from("<2i", vtx, part)
        for m in range(num_models):
            model = part + model_offset + m * 8
            _, lod_offset = struct.unpack_from("<2i", vtx, model)
            lod = model + lod_offset  # LOD 0
            num_meshes, mesh_offset = struct.unpack_from("<2i", vtx, lod)
            for k in range(num_meshes):
                mesh = lod + mesh_offset + k * 9
                num_groups, group_offset = struct.unpack_from("<2i", vtx, mesh)
                tris = []
                for g in range(num_groups):
                    group = mesh + group_offset + g * 33  # CS:GO strip groups carry 2 extra ints
                    num_verts, vert_offset, num_indices, index_offset = struct.unpack_from("<4i", vtx, group)
                    ids = [struct.unpack_from("<H", vtx, group + vert_offset + v * 9 + 4)[0] for v in range(num_verts)]
                    idx = struct.unpack_from("<%dH" % num_indices, vtx, group + index_offset)
                    tris.extend((ids[idx[i]], ids[idx[i + 1]], ids[idx[i + 2]]) for i in range(0, num_indices - 2, 3))
                out.append(tris)
    return out


def projection_map(mdl, vvd, vtx):
    positions, uvs = vvd_vertices(vvd)
    right_tris, left_tris = [], []  # global vertex ids of each glove's triangles
    for (material, model_start, vertex_offset), tris in zip(mdl_meshes(mdl), vtx_triangles(vtx)):
        if "glove" in material:
            base = model_start + vertex_offset
            (left_tris if "left" in material else right_tris).extend((base + a, base + b, base + c) for a, b, c in tris)

    # Seen from the back of the hand with the fingers up: image right = fingers x normal, image down = -fingers.
    # The image square (0..1) is HAND_SPAN x the wrist-to-fingertip length, centred on the hand.
    fingers, normal, center, length = hand_frame(mdl)
    right = np.cross(fingers, normal)

    def plane(points):
        rel = points - (center + fingers * HAND_SHIFT * length)
        return np.stack([rel @ right, -(rel @ fingers)], 1) / (HAND_SPAN * length) + 0.5

    # The left hand mirrors the right across x = 0; some models (Specialist) give it pieces the right lacks,
    # so its triangles, mirrored onto the right hand, fill the texels the right hand leaves empty.
    st = plane(positions)
    st_left = plane(positions * np.array([-1.0, 1.0, 1.0]))
    out = np.full((SIZE, SIZE, 2), NONE, np.uint16)
    for tris, values in ((right_tris, st), (left_tris, st_left)):
        rasterise(out, np.array(tris), uvs, values, fill_only=values is st_left)
    return out


def rasterise(out, triangles, uvs, st, fill_only):
    """Writes each triangle's interpolated s/t into the texels it covers in texture space (fill_only: only
    texels still empty)."""
    for tri in triangles:
        uv = uvs[tri]
        uv = uv - np.floor(uv.min(0))  # one hand's UVs are mirrored into -1..0; the texture wraps
        p = uv * SIZE - 0.5  # texel centres
        x0, y0 = np.floor(p.min(0)).astype(int)
        x1, y1 = np.ceil(p.max(0)).astype(int)
        x0, y0, x1, y1 = max(x0, 0), max(y0, 0), min(x1, SIZE - 1), min(y1, SIZE - 1)
        if x1 < x0 or y1 < y0:
            continue
        xs, ys = np.meshgrid(np.arange(x0, x1 + 1), np.arange(y0, y1 + 1))
        (ax, ay), (bx, by), (cx, cy) = p
        den = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
        if abs(den) < 1e-12:
            continue
        w0 = ((by - cy) * (xs - cx) + (cx - bx) * (ys - cy)) / den
        w1 = ((cy - ay) * (xs - cx) + (ax - cx) * (ys - cy)) / den
        w2 = 1 - w0 - w1
        inside = (w0 >= -1e-4) & (w1 >= -1e-4) & (w2 >= -1e-4)
        if fill_only:
            inside &= out[ys, xs, 0] == NONE
        if not inside.any():
            continue
        value = w0[..., None] * st[tri[0]] + w1[..., None] * st[tri[1]] + w2[..., None] * st[tri[2]]
        value = np.clip((value - ST_MIN) / ST_RANGE * 65534, 0, 65534).astype(np.uint16)
        out[ys[inside], xs[inside]] = value[inside]


def main():
    files = {}
    wanted = {f"models/weapons/v_models/arms/{m}.{ext}" for m in MODELS.values() for ext in ("mdl", "vvd", "dx90.vtx")}
    for path, read in vpk_files(os.path.join(CSGO, "csgo", "pak01_dir.vpk")):
        if path in wanted:
            files[path] = read()
    out_root = os.path.join(CSGO, "csgo", "materials", "madrillasense", "glove_whole")
    os.makedirs(out_root, exist_ok=True)
    for folder, model in MODELS.items():
        base = f"models/weapons/v_models/arms/{model}"
        mapping = projection_map(files[base + ".mdl"], files[base + ".vvd"], files[base + ".dx90.vtx"])
        out = os.path.join(out_root, folder + ".proj")
        with open(out, "wb") as f:
            f.write(b"GPR2" + struct.pack("<HH", SIZE, SIZE) + mapping.tobytes())
        covered = (mapping[..., 0] != NONE).mean()
        print(f"{out}  ({covered:.0%} of the texture on the glove)")


if __name__ == "__main__":
    main()
