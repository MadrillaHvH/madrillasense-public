"""Ports every CS2 glove paint kit CS:GO lacks to the CS:GO glove overlay.

For each kit in CS2's items_game.txt that CS:GO's items_game.txt does not have: reads its material
(items/assets/paintkits/.../<kit>.vmat_c) and textures with Source2Viewer-CLI and bakes the kit's albedo in
the glove's UV layout the way CS2's csgo_customglove shader does (docs/cs2_glove_shader_re.md): tint ids,
four colour-corrected textile layers, the pattern, the hue-preserving recolour. CS2's gloves share CS:GO's
UV layouts, so the bake is shown 1:1 over the whole glove (the "keep detail" whole mask from
whole_glove_masks.py, which must have been run). Writes into <CS:GO>/csgo/materials/madrillasense/presets/:
    <kit>_albedo.png   the baked albedo (sRGB)
    <kit>_cs2*         for kits whose pattern placement CS2 rolls per glove (paint seed, the kit's vcompmat):
                       what the DLL needs to re-apply the pattern where the menu puts it (write_runtime_inputs)
and the catalogue <CS:GO>/madrillasense_cs2_gloves.json that glove_color.lua lists under "CS2 skin".
Not modelled: grime/burnishing/substrate (wear), Tint2's exact matrix (approximated by a multiply).

    python port_cs2_gloves.py <Source2Viewer-CLI.exe>
"""
import json
import os
import re
import struct
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image

from port_cs2_glove import write_vtf_bgra
from whole_glove_masks import CSGO, vpk_files

CS2_VPK = os.path.join(CSGO, "game", "csgo", "pak01_dir.vpk")
# CS2 kit name prefix -> CS:GO glove folder, the mask whose surface detail the port keeps, and a plain
# CS:GO skin of that glove (detail textures matching that mask) whose detail/AO/grunge settings replace the
# equipped skin's, so a port looks the same whichever skin it is applied over.
GLOVES = {
    "glove_driver_": ("glove_slick", "material_mask2", "slick_red"),
    "glove_sport_": ("glove_sporty", "material_mask", "sporty_red"),
    "glove_specialist_": ("glove_specialist", "glove_specialist_01_id", "specialist_fbi"),
}
# Template keys the port sets itself (or that belong to the template's own look).
NOT_COPIED = re.compile(r"^\$(materialmask|palettecolor\d|pattern.*|custompaintjob|alloverpaintjob)$")


def template_params(vmt):
    """'$key\\tvalue\\n...' of a CS:GO customcharacter VMT, minus NOT_COPIED keys."""
    out = []
    for line in vmt.splitlines():
        line = line.split("//")[0].strip()
        m = re.match(r'"?(\$[\w]+)"?\s+"?([^"]*?)"?\s*$', line)
        if m and not NOT_COPIED.match(m.group(1).lower()):
            out.append(f"{m.group(1).lower()}\t{m.group(2).strip()}")
    return "\n".join(out)


def text_file(read):
    raw = read()
    return raw.decode("utf-16") if raw[:2] in (b"\xff\xfe", b"\xfe\xff") else raw.decode("utf-8", "replace")


def decompile(vrf, path, data, work):
    """Source2Viewer-CLI dump of one compiled resource: the .vmat text, or the texture's .png path."""
    source = os.path.join(work, path.replace("/", os.sep))
    os.makedirs(os.path.dirname(source), exist_ok=True)
    with open(source, "wb") as f:
        f.write(data)
    subprocess.run([vrf, "-i", source, "-d", "-o", work], capture_output=True, check=False)
    dumped = source[:-2]  # drops "_c"
    if path.endswith(".vtex_c"):
        return dumped[: -len(".vtex")] + ".png"
    with open(dumped, encoding="utf-8", errors="replace") as f:
        return f.read()


def vec(text, key):
    m = re.search(rf'"{key}"\s+"\[([^\]]+)\]"', text)
    return [float(v) for v in m.group(1).split()] if m else None


def num(text, key, default=0.0):
    m = re.search(rf'"{key}"\s+"([-\d.]+)"', text)
    return float(m.group(1)) if m else default


SIZE = 2048  # baked albedo resolution (the in-game composite with HD gloves)
LUM709 = np.array([0.2125, 0.7154, 0.0721])


def linear(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def srgb(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - 0.055)


_ms2 = None


def colour_matrix(contrast, saturation, brightness, average, tint):
    """CS2's own textile colour transform: Tint2(tint) x CC2(contrast, saturation, brightness, average), a 4x4
    acting on [r, g, b, 1], from materialsystem2.dll's helpers (docs/cs2_glove_shader_re.md Q2, RVAs from
    the shader agent's probe)."""
    global _ms2
    import ctypes
    if _ms2 is None:
        bin64 = os.path.join(CSGO, "game", "bin", "win64")
        os.add_dll_directory(bin64)
        kernel = ctypes.WinDLL("kernel32", use_last_error=True)
        kernel.LoadLibraryExW.restype = ctypes.c_void_p
        kernel.LoadLibraryExW.argtypes = [ctypes.c_wchar_p, ctypes.c_void_p, ctypes.c_uint32]
        base = kernel.LoadLibraryExW(os.path.join(bin64, "materialsystem2.dll"), None, 0x100 | 0x1000)
        rva = lambda va: base + (va - 0x180000000)
        cc2 = ctypes.CFUNCTYPE(None, ctypes.c_void_p, ctypes.c_float, ctypes.c_float, ctypes.c_float, ctypes.c_void_p)(rva(0x180081260))
        t2 = ctypes.CFUNCTYPE(None, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_float, ctypes.c_float)(rva(0x1800818D0))
        constant = struct.unpack("<f", ctypes.string_at(rva(0x180130CB8), 4))[0]
        _ms2 = (cc2, t2, constant, ctypes)
    cc2, t2, constant, ctypes = _ms2
    m1, m2 = (ctypes.c_float * 16)(), (ctypes.c_float * 16)()
    cc2(ctypes.addressof(m1), contrast, saturation, brightness, ctypes.addressof((ctypes.c_float * 4)(*average[:3], 0)))
    t2(ctypes.addressof(m2), ctypes.addressof((ctypes.c_float * 4)(*tint[:3], 0)), 1.0, constant)
    return np.array(m2[:]).reshape(4, 4) @ np.array(m1[:]).reshape(4, 4)


OFFSET_SIGN = float(os.environ.get("CS2_OFFSET_SIGN", "1"))
ROTATION_SIGN = float(os.environ.get("CS2_ROTATION_SIGN", "1"))
PATTERN_V_FLIP = os.environ.get("CS2_PATTERN_V_FLIP", "0") == "1"  # tested: flipping moved Red Racer off the back


def pattern_v(v):
    """The pattern's v coordinate from the texture row position: CS2 mesh texcoords run v upward relative
    to the textures' rows (the pattern is the only thing sampled from texcoord maths, not texture space)."""
    return 1 - v if PATTERN_V_FLIP else v


def sample(img, u, v):
    """Nearest, wrapping texture lookup of an (h, w, c) array at uv arrays."""
    h, w = img.shape[:2]
    return img[(np.floor(v * h).astype(int)) % h, (np.floor(u * w).astype(int)) % w]


def recolour(a, tint, t):
    """csgo_customglove's tint: hue-preserving recolour of textile `a` toward `tint` by strength `t`
    (docs/cs2_glove_shader_re.md Q2, metalness 0). Arrays (..., 3), t (..., 1); all linear."""
    lt = (tint @ LUM709)[..., None]
    mx, mn = tint.max(-1, keepdims=True), tint.min(-1, keepdims=True)
    sat = np.where(mx > 0, (mx - mn) / np.maximum(mx, 1e-6), 0)
    y = np.maximum(a @ np.array([0.3, 0.59, 0.11]), 0.001)[..., None]
    k = np.minimum(np.maximum(1 + 4 * (lt - 0.5), 0.03 / y), 0.9 / y)
    n = tint / np.maximum(np.linalg.norm(tint, axis=-1, keepdims=True), 1e-6)
    d = n - 0.577
    dn = d / np.maximum(np.linalg.norm(d, axis=-1, keepdims=True), 1e-6)
    hue = np.clip(dn * 2 + 1, 0, 1)
    coloured = hue * lt / np.maximum((hue @ LUM709)[..., None], 1e-6)
    amount = np.clip(sat * np.abs((d * 0.577).sum(-1, keepdims=True)) ** 0.2, 0, 1) * t
    out = (1 - amount) * (a * (1 + (k - 1) * t)) + amount * coloured
    return np.where(lt > 0, out, a)


def pattern_uv(vmat, u, v, offset=None, rotation=None):
    """Pattern texture coordinates of texture uv (csgo_customglove's g_vPatternTexCoordXform0/1).
    offset/rotation: the seed-rolled placement (default: the vmat's)."""
    sx, sy = (vec(vmat, "g_vPatternTexCoordScale") or [1, 1])[:2]
    cx, cy = (vec(vmat, "g_vPatternTexCoordCenter") or [0.5, 0.5])[:2]
    ox, oy = offset if offset is not None else (vec(vmat, "g_vPatternTexCoordOffset") or [0, 0])[:2]
    ox, oy = ox * OFFSET_SIGN, oy * OFFSET_SIGN
    r = np.radians(rotation if rotation is not None else num(vmat, "g_fPatternTexCoordRotation")) * ROTATION_SIGN
    qx, qy = u * sx - cx, pattern_v(v) * sy - cy
    return np.cos(r) * qx - np.sin(r) * qy + cx + ox, np.sin(r) * qx + np.cos(r) * qy + cy + oy


def bake_layers(vmat, tintid, layerid, surfaces):
    """Everything of the albedo the pattern does not touch (SIZE x SIZE): raw and colour-corrected textile
    (linear rgb), the textile tint mask, and the tint id (1..8) per texel."""
    v, u = (np.mgrid[0:SIZE, 0:SIZE] + 0.5) / SIZE
    ids = np.clip(np.ceil(sample(tintid, u, v)[..., 0] * 7).astype(int) + 1, 1, 8)

    # Textile: layers weighted by g_tLayerId (r, g, b, rest), each colour corrected and tinted.
    if layerid is not None:
        l = sample(layerid, u, v)[..., :3]
        weights = np.concatenate([l, np.maximum(0, 1 - l.sum(-1, keepdims=True))], -1)
    else:
        weights = np.zeros((SIZE, SIZE, 4)); weights[..., 0] = 1
    weights /= np.maximum(weights.sum(-1, keepdims=True), 1e-6)
    raw = np.zeros((SIZE, SIZE, 3)); corrected = np.zeros((SIZE, SIZE, 3)); tint_mask = np.zeros((SIZE, SIZE, 1))
    for n, surface in enumerate(surfaces, 1):
        if surface is None:
            continue
        scale = (vec(vmat, f"g_vUvScale{n}") or [1, 1])[:2]
        offset = (vec(vmat, f"g_vUvOffset{n}") or [0, 0])[:2]
        s = sample(surface, u * scale[0] + offset[0], v * scale[1] + offset[1])
        rgb, alpha = linear(s[..., :3]), s[..., 3:]
        avg = linear(surface[..., :3]).reshape(-1, 3).mean(0)
        m = colour_matrix(num(vmat, f"g_fSurfaceColorContrast{n}", 1.0), num(vmat, f"g_fSurfaceColorSaturation{n}", 1.0),
                          num(vmat, f"g_fSurfaceColorBrightness{n}", 1.0), avg,
                          (vec(vmat, f"g_vSurfaceColorTint{n}") or [1, 1, 1])[:3])
        c = rgb @ m[:3, :3].T + m[:3, 3]
        w = weights[..., n - 1:n]
        raw += w * rgb; corrected += w * c; tint_mask += w * alpha
    return raw, corrected, tint_mask, ids


def id_table(vmat):
    """Per tint id 1..8: sRGB colour + strength, and whether the pattern covers it (g_bIdNPattern)."""
    table = np.array([((vec(vmat, f"g_vId{i}Color") or [1, 1, 1, 0]) + [1])[:4] for i in range(1, 9)])
    flags = np.array([num(vmat, f"g_bId{i}Pattern") == 1 for i in range(1, 9)], float)
    return table, flags


def apply_pattern(vmat, layers, pattern, offset=None, rotation=None):
    """The albedo (sRGB 0..1) from bake_layers' output and the pattern at a placement: the pattern as tint
    input over its ids, the recolour, then paint. glove_tint.cpp's Cs2Bake does the same at runtime."""
    raw, corrected, tint_mask, ids = layers
    table, flags = id_table(vmat)
    tint = linear(table[ids - 1, :3]); strength = table[ids - 1, 3:4]
    cover = np.zeros(raw.shape[:2] + (1,)); paint = num(vmat, "F_PATTERN_PAINT") == 1; prgb = None
    if pattern is not None and num(vmat, "F_PATTERN") == 1:
        v, u = (np.mgrid[0:SIZE, 0:SIZE] + 0.5) / SIZE
        p = sample(pattern, *pattern_uv(vmat, u, v, offset, rotation))
        prgb, pa = linear(p[..., :3]), p[..., 3:]
        cover = flags[ids - 1][..., None] * pa
        if not paint:
            f = np.where(strength > 0, np.clip(pa / np.maximum(strength, 1e-6), 0, 1), 1)
            tint = tint + (prgb - tint) * (f * cover)
            strength = np.maximum(strength, pa * cover)
    out = recolour(corrected, tint, strength)
    respects = num(vmat, "g_fPatternPaintRespectsTintMask") == 1
    mask = tint_mask if respects or paint else np.maximum(tint_mask, cover)
    albedo = raw + (out - raw) * mask
    if paint and prgb is not None:
        amount = cover * (tint_mask if respects else 1)
        albedo = albedo + (prgb - albedo) * amount
    return srgb(albedo)


def bake(vmat, tintid, layerid, surfaces, pattern):
    """The kit's albedo in the glove's UV layout (SIZE x SIZE, sRGB 0..1), per csgo_customglove.vfx
    (docs/cs2_glove_shader_re.md): tint ids, 4 textile layers with colour correction, pattern, recolour."""
    return apply_pattern(vmat, bake_layers(vmat, tintid, layerid, surfaces), pattern)


def octa(a, b):
    """CS2's normal encoding (csgo_customglove): two channels -> u = a + b - 1.0039, v = a - b."""
    return a + b - 1.00392162799835, a - b


def to_csgo(u, v, z):
    """CS2 (u, v, z) tangent normal -> CS:GO's: CS2's frame is CS:GO's turned 45 degrees and mirrored
    (stock sport glove normals: CS:GO x ~ u + v, y ~ v - u)."""
    n = np.stack([(u + v) / np.sqrt(2), (v - u) / np.sqrt(2), z], -1)
    return n / np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-6)


EMBOSS_SLOPE = 24.0  # texel slope -> tangent slope for the pattern emboss (CS2 uses screen derivatives)


def pattern_alpha(vmat, tintid, pattern, u, v, offset=None, rotation=None):
    """(cover, alpha) of the kit's pattern at uv: alpha = the pattern's alpha (its height for emboss), cover =
    alpha on the ids it is set for (g_bIdNPattern)."""
    ids = np.clip(np.ceil(sample(tintid, u, v)[..., 0] * 7).astype(int) + 1, 1, 8)
    pu, pv = pattern_uv(vmat, u, v, offset, rotation)
    alpha = sample(pattern, pu, pv)[..., 3]
    flags = np.array([num(vmat, f"g_bId{i}Pattern") == 1 for i in range(1, 9)], float)
    return flags[ids - 1] * alpha, alpha


def bake_normal(vmat, layerid, base, surfaces, tintid=None, pattern=None, offset=None, rotation=None):
    """Tangent-space normal in the glove's UV layout (SIZE x SIZE, 0..1 encoded, CS:GO's frame), as
    csgo_customglove computes it at wear 0: the kit's g_tNormal (the glove's base normal, or e.g. the
    quilting; octahedral R/G) plus the layer-weighted, tiled textile normals g_tSurfaceNormalN (octahedral
    A/G, summed before decoding). glove_tint.cpp puts it in the composite's $bumpmap, which replaces the
    glove's own normal map (docs/glove_detail_normals_re.md)."""
    v, u = (np.mgrid[0:SIZE, 0:SIZE] + 0.5) / SIZE
    # Base: g_tNormal.xy (octahedral); flat if missing.
    if base is not None:
        b = sample(base, u, v)
        bu, bv = octa(b[..., 0], b[..., 1])
    else:
        bu = bv = np.zeros((SIZE, SIZE))
    bn = np.stack([bu, bv, 1 - np.abs(bu) - np.abs(bv)], -1)
    bn /= np.maximum(np.linalg.norm(bn, axis=-1, keepdims=True), 1e-6)
    # Textiles: layer-weighted sum of each g_tSurfaceNormalN.wy, decoded once (as the shader does).
    if layerid is not None:
        l = sample(layerid, u, v)[..., :3]
        weights = np.concatenate([l, np.maximum(0, 1 - l.sum(-1, keepdims=True))], -1)
    else:
        weights = np.zeros((SIZE, SIZE, 4)); weights[..., 0] = 1
    weights /= np.maximum(weights.sum(-1, keepdims=True), 1e-6)
    wy = np.zeros((SIZE, SIZE, 2))
    for k, surface in enumerate(surfaces, 1):
        w = weights[..., k - 1:k]
        if surface is not None:
            scale = (vec(vmat, f"g_vUvScale{k}") or [1, 1])[:2]
            offset = (vec(vmat, f"g_vUvOffset{k}") or [0, 0])[:2]
            s = sample(surface, u * scale[0] + offset[0], v * scale[1] + offset[1])
            wy += w * s[..., [3, 1]]
        else:
            wy += w * 0.50196  # flat
    du, dv = octa(wy[..., 0], wy[..., 1])
    x, y, z = bn[..., 0] + du, bn[..., 1] + dv, bn[..., 2]
    # Paint emboss (g_bPatternPaintEmboss): the pattern's alpha as a height field, its slope bent into the
    # normal by g_fPatternEmboss x cover. CS2 takes the slope from screen derivatives; here from texels.
    emboss = num(vmat, "g_fPatternEmboss")
    if pattern is not None and tintid is not None and num(vmat, "F_PATTERN") == 1 and emboss > 0:
        cover, height = pattern_alpha(vmat, tintid, pattern, u, v, offset, rotation)
        hy, hx = np.gradient(height)
        weight = np.clip(emboss * cover, 0, 1)
        x, y = x - hx * EMBOSS_SLOPE * weight, y - hy * EMBOSS_SLOPE * weight
    # Final (wear 0): normalize(base.xy + textile.xy, base.z), in CS2's frame -> CS:GO's.
    return to_csgo(x, y, z) * 0.5 + 0.5


SHINE = False  # CS2 shine via CS:GO masks/phong: in game it looked further from CS2 than without (Big Swell A/B)
SPEC_SIZE = 1024  # the glove composite is 512 (1024 with HD gloves)
FILTERED = 0x100 | 0x200  # NOMIP | NOLOD, filtered, linear
WARP_N_REF = 64.0  # gloss lobe normalisation: an exponent-64 lobe peaks at 1


def bake_specular(vmat, tintid, layerid, surface_normals, properties, pattern, pattern_properties):
    """CS2 shine at wear 0 (docs/glove_specular_re.md Q3), mapped onto CS:GO's glove inputs (Q4):
      mask4  -> masks composite $materialmask: roughness rho = sqrt(rx*ry), metal, gloss, encoded x3
      ao2    -> normal composite $ao: G = sqrt(spec occlusion)
      masks2 -> glove material $masks2: B = 1 - env amount, A = 1 - sheen
    Arrays are (SPEC_SIZE, SPEC_SIZE, 4) in 0..1."""
    n = SPEC_SIZE
    v, u = (np.mgrid[0:n, 0:n] + 0.5) / n
    if layerid is not None:
        l = sample(layerid, u, v)[..., :3]
        weights = np.concatenate([l, np.maximum(0, 1 - l.sum(-1, keepdims=True))], -1)
    else:
        weights = np.zeros((n, n, 4)); weights[..., 0] = 1
    weights /= np.maximum(weights.sum(-1, keepdims=True), 1e-6)
    sn = np.zeros((n, n, 4)); props = np.zeros((n, n, 4)); grime_t = np.zeros((n, n)); grime_b = np.zeros((n, n))
    for k in range(4):
        w = weights[..., k]
        scale = (vec(vmat, f"g_vUvScale{k + 1}") or [1, 1])[:2]
        offset = (vec(vmat, f"g_vUvOffset{k + 1}") or [0, 0])[:2]
        uu, vv = u * scale[0] + offset[0], v * scale[1] + offset[1]
        sn += w[..., None] * (sample(surface_normals[k], uu, vv) if surface_normals[k] is not None else np.array([0.5, 0.5, 0.5, 0.5]))
        props += w[..., None] * (sample(properties[k], uu, vv) if properties[k] is not None else np.array([1, 0, 0, 0.5]))
        lo, hi = ((vec(vmat, f"g_vSurfaceGrimeMinMax{k + 1}") or [0, 1]) + [0, 1])[:2]
        if lo > hi:  # reversed min/max: grime shows even at wear 0
            grime_t += w * num(vmat, f"g_fGrimeTranslucency{k + 1}", 0.0)
            grime_b += w * num(vmat, f"g_fGrimeRoughnessBrightness{k + 1}", 1.0)
    rx, ry = sn[..., 0], sn[..., 2]
    ao, metal, cloth = props[..., 0], props[..., 1], props[..., 2] * (1 - props[..., 1])
    if pattern is not None and num(vmat, "F_PATTERN") == 1:
        ids = np.clip(np.ceil(sample(tintid, u, v)[..., 0] * 7).astype(int) + 1, 1, 8)
        pu, pv = pattern_uv(vmat, u, v)
        flags = np.array([num(vmat, f"g_bId{i}Pattern") == 1 for i in range(1, 9)], float)
        cover = flags[ids - 1] * sample(pattern, pu, pv)[..., 3]
        if num(vmat, "F_PATTERN_PAINT") == 1:
            pp = sample(pattern_properties, pu, pv) if pattern_properties is not None else np.zeros((n, n, 4))
            metal = metal + (pp[..., 0] - metal) * cover
            rx = rx + (pp[..., 1] - rx) * cover
            ry = ry + (pp[..., 1] - ry) * cover
            cloth = cloth + (num(vmat, "g_fPatternCloth") - cloth) * cover
        else:
            con, bri = ((vec(vmat, "g_vPatternRoughnessContrastBrightness") or [1, 0]) + [1, 0])[:2]
            rx = rx + (np.clip((rx - 0.5 + bri) * con + 0.5, 0, 1) - rx) * cover
            ry = ry + (np.clip((ry - 0.5 + bri) * con + 0.5, 0, 1) - ry) * cover
    grime = np.clip(grime_t * (1 - np.minimum(rx, ry)), 0, 1)
    rx = rx + (rx * grime_b - rx) * grime
    ry = ry + (ry * grime_b - ry) * grime
    metal = metal * (1 - grime)
    cloth = np.clip(cloth * (1 - metal) * num(vmat, "g_flSheenScale", 1.0), 0, 1)
    rho = np.clip(np.sqrt(np.clip(rx, 0, 1) * np.clip(ry, 0, 1)), 0, 1)
    env = (1 - rho) ** 2 * (0.15 + 0.85 * metal)
    # x3 encoding through the masks pass's per-surface constants (Q4): T = metal, M = 1 - metal, W = rho.
    b = rho / 3
    g = ((1 - metal) / 3) / np.maximum(1 - b, 1e-6)
    r = (metal / 3) / np.maximum((1 - g) * (1 - b), 1e-6)
    one = np.ones((n, n))
    images = {"mask4": np.stack([np.clip(r, 0, 1), np.clip(g, 0, 1), np.clip(b, 0, 1), one * 16 / 255], -1),
            "ao2": np.stack([one, np.sqrt(np.clip(ao, 0, 1)), one, one], -1),
            "masks2": np.stack([0 * one, 0 * one, 1 - env, 1 - cloth], -1)}
    return images, (float(metal.mean()), float(rho.mean()))


def write_neutral_detail(path):
    """A $detail that changes nothing: CS:GO's customcharacter reads $detail as a 4-slice volume (one slice
    per surface); R = 255, G = 255 (no colour change), B = 0, A = 255 (full phong mask)
    (docs/glove_detail_normals_re.md). Replaces the template skin's woven/leather detail on CS2 ports."""
    size, depth = 4, 4
    header = bytearray(80)
    header[0:4] = b"VTF\0"
    struct.pack_into("<IIIHHI", header, 4, 7, 2, 80, size, size, 0x100 | 0x200)  # NOMIP NOLOD
    struct.pack_into("<H", header, 24, 1)
    struct.pack_into("<f", header, 48, 1.0)
    struct.pack_into("<I", header, 52, 12)  # BGRA8888
    header[56] = 1
    struct.pack_into("<I", header, 57, 0xFFFFFFFF)
    struct.pack_into("<H", header, 63, depth)
    with open(path, "wb") as f:
        f.write(bytes(header) + bytes([0, 255, 255, 255]) * (size * size * depth))  # B G R A


def specular_luts():
    """Shared lookup tables for the glove material: $phongwarptexture (u = N.H, v = roughness row) and
    $fresnelrangestexture (u = N.V, v = roughness row), docs/glove_specular_re.md Q4."""
    x = (np.arange(256) + 0.5) / 256
    rho = np.arange(256)[:, None] / 255
    a = np.maximum(rho ** 2, 0.02)
    exponent = 2 / a ** 2 - 2
    warp = np.clip(x[None, :] ** exponent * (exponent + 2) / (WARP_N_REF + 2), 0, 1)
    f0 = 0.5
    fresnel = f0 + (np.maximum(1 - rho, f0) - f0) * (1 - x[None, :]) ** 5
    as_rgba = lambda m: np.stack([m, m, m, np.ones_like(m)], -1)
    return as_rgba(warp), as_rgba(fresnel)


def specular_keys(kit, metal, rho):
    """Per-pass KeyValues for the hook: '<pass>\\t$key\\tvalue' lines; pass 0/2/4 = composite mode,
    m = the glove's cs_custom_material (docs/glove_specular_re.md Q4). The masks pass gets the kit's average
    metalness/roughness on all four surfaces and full diffuse ($detailmetalness 1): CS:GO picks a surface per
    mask texel instead of blending, so the x3 per-pixel encoding fell to surface 0 (no diffuse: a black glove).
    Per-pixel shine comes from $masks2 and the normal pass's $ao."""
    t = f"madrillasense/presets/{kit}_"
    m, r = f"{metal:.3f}", f"{rho:.3f}"
    return "\n".join([
        f"4\t$detailphongalbedotint\t[{m} {m} {m} {m}]", "4\t$detailmetalness\t[1 1 1 1]",
        f"4\t$detailwarpindex\t[{r} {r} {r} {r}]",
        f"2\t$ao\t{t}ao2", "2\t$detailphongboost\t[1000 1000 1000 1000]",
        "m\t$phongwarptexture\tmadrillasense/presets/cs2_specwarp", "m\t$fresnelrangestexture\tmadrillasense/presets/cs2_fresnel",
        f"m\t$masks2\t{t}masks2", "m\t$warpindex\t0", "m\t$phongboost\t2", "m\t$phongalbedoboost\t8", "m\t$metalness\t1",
        "m\t$envmaplightscale\t1", "m\t$envmaplightscaleminmax\t[1000 1]", "m\t$envmaptint\t[.3 .3 .3]"])


# Pattern placement (offset x, y, rotation) each seed-rolled kit's CS2 inventory icon shows, found by rendering
# the back of the hand at every placement in the kit's ranges, warped onto the icon, and keeping the best match
# (2026-10-22). The defaults the port ships with, so a kit looks like its icon until the menu's sliders move it.
ICON_PLACEMENT = {
    "glove_specialist_wave_blue": (-0.6172, 0.55, 0.0),
    "glove_specialist_graffiti_black": (-0.5990, -0.9323, 0.0),
    "glove_specialist_dragon_blue": (-0.9922, -0.3255, 0.0),
    "glove_specialist_abstract_green": (-0.1510, -0.0156, 180.0),
    "glove_specialist_sunburst_red": (0.04, -0.12, 150.0),
    "glove_sport_camo_winter": (-0.6458, -0.2344, 159.0),
    "glove_sport_velvet_red": (-0.2, -0.2344, 0.0),
    "glove_sport_tech_gradient_bright": (0.0, -0.0495, 0.0),
    "glove_sport_beadwork_diamonds_purple": (-0.25, -0.3932, 121.0),
    "glove_driver_silk_dragon_white": (-0.5833, 0.02, 0.0),
    "glove_driver_scallop_metallic_blue": (-0.4167, -0.6823, 0.0),
}


def placement_ranges(vcompmat):
    """[[x min, max], [y min, max], [rotation min, max]] the vcompmat rolls the pattern placement within
    (instance variables g_vPatternTexCoordOffset / g_fPatternTexCoordRotation, rolled from the paint seed)."""
    def bounds(var, axes):
        m = re.search(r'm_strName = "%s"(.*?)\n\t*\},' % var, vcompmat, re.S)
        values = dict(re.findall(r"m_flValueFloat(\w+) = ([-\d.]+)", m.group(1))) if m else {}
        return [[float(values.get(a + "_Min", 0)), float(values.get(a + "_Max", 0))] for a in axes]
    return bounds("g_vPatternTexCoordOffset", "XY") + bounds("g_fPatternTexCoordRotation", "X")


def write_runtime_inputs(prefix, vmat, layers, pattern, normal):
    """What glove_tint.cpp's Cs2Bake needs to apply the pattern at any placement (apply_pattern at runtime):
      <prefix>raw.png   raw textile (sRGB), A = textile tint mask
      <prefix>corr.png  colour-corrected textile (sRGB), A = (tint id - 1) * 32 + 16
      <prefix>pat.png   the CS2 pattern
      <prefix>nrm.png   the normal map before the pattern's emboss (only when the kit embosses)
      <prefix>.txt      sx sy cx cy paint respects emboss / per tint id: r g b strength pattern (sRGB)"""
    raw, corrected, tint_mask, ids = layers
    as_png = lambda a: Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8))
    as_png(np.concatenate([srgb(raw), tint_mask], -1)).save(prefix + "raw.png")
    as_png(np.concatenate([srgb(corrected), ((ids[..., None] - 1) * 32 + 16) / 255], -1)).save(prefix + "corr.png")
    as_png(pattern).save(prefix + "pat.png")
    if normal is not None:
        as_png(normal).save(prefix + "nrm.png")
    table, flags = id_table(vmat)
    sx, sy = (vec(vmat, "g_vPatternTexCoordScale") or [1, 1])[:2]
    cx, cy = (vec(vmat, "g_vPatternTexCoordCenter") or [0.5, 0.5])[:2]
    with open(prefix + ".txt", "w") as f:
        f.write(f"{sx} {sy} {cx} {cy} {int(num(vmat, 'F_PATTERN_PAINT') == 1)} "
                f"{int(num(vmat, 'g_fPatternPaintRespectsTintMask') == 1)} {num(vmat, 'g_fPatternEmboss')}\n")
        for (r, g, b, strength), flag in zip(table, flags):
            f.write(f"{r} {g} {b} {strength} {int(flag)}\n")


def main():
    vrf = sys.argv[1]
    cs2 = {}
    for path, read in vpk_files(CS2_VPK):
        if path in ("scripts/items/items_game.txt", "resource/csgo_english.txt") or "/paintkits/" in path and path.endswith(".vmat_c")                 or path.startswith("gloves/paints/") and path.endswith(".vcompmat_c"):
            cs2[path] = read
    items = text_file(cs2["scripts/items/items_game.txt"])
    names = dict(re.findall(r'"([^"]+)"\s+"([^"]*)"', text_file(cs2["resource/csgo_english.txt"])))
    with open(os.path.join(CSGO, "csgo", "scripts", "items", "items_game.txt"), encoding="utf-8", errors="replace") as f:
        csgo_kits = set(re.findall(r'"name"\s+"([^"]+)"', f.read()))
    kits = re.findall(r'"name"\s+"(glove_[a-z0-9_]+)"\s+"description_string"[^}]*?"description_tag"\s+"#([^"]+)"', items)
    kits = [(kit, names.get(tag, kit)) for kit, tag in kits if kit not in csgo_kits]
    only = os.environ.get("CS2_KITS")  # comma-separated kit names: bake just these (catalogue untouched)
    if only:
        kits = [k for k in kits if k[0] in only.split(",")]

    vmats = {os.path.basename(p)[: -len(".vmat_c")]: p for p in cs2 if p.endswith(".vmat_c")}
    vcompmats = {os.path.basename(p)[: -len(".vcompmat_c")]: p for p in cs2 if p.endswith(".vcompmat_c")}
    out_root = os.path.join(CSGO, "csgo", "materials", "madrillasense", "presets")
    os.makedirs(out_root, exist_ok=True)
    work = tempfile.mkdtemp(prefix="cs2_gloves_")
    plans, textures = [], set()
    for kit, title in kits:
        glove = next((g for prefix, g in GLOVES.items() if kit.startswith(prefix)), None)
        if glove is None or kit not in vmats:
            print("skipped (no glove type / material):", kit)
            continue
        vmat = decompile(vrf, vmats[kit], cs2[vmats[kit]](), work)
        tint = re.search(r'"g_tTintId"\s+"([^"]+)"', vmat)
        pattern = re.search(r'"g_tPattern"\s+"([^"]+)"', vmat) if num(vmat, "F_PATTERN") == 1 else None
        if tint is None:
            print("skipped (no tint id texture):", kit)
            continue
        layers = re.search(r'"g_tLayerId"\s+"([^"]+)"', vmat)
        surfaces = [re.search(rf'"g_tSurface{n}"\s+"([^"]+)"', vmat) for n in range(1, 5)]
        normals = [re.search(r'"g_tNormal"\s+"([^"]+)"', vmat)] + \
                  [re.search(rf'"g_tSurfaceNormal{n}"\s+"([^"]+)"', vmat) for n in range(1, 5)]
        properties = [re.search(rf'"g_tSurfaceProperties{n}"\s+"([^"]+)"', vmat) for n in range(1, 5)] + \
                     [re.search(r'"g_tPatternProperties"\s+"([^"]+)"', vmat)]
        extra = [layers.group(1) + "_c" if layers else None] + [s.group(1) + "_c" if s else None for s in surfaces] + \
                [s.group(1) + "_c" if s else None for s in normals] + [s.group(1) + "_c" if s else None for s in properties]
        rolls = placement_ranges(decompile(vrf, vcompmats[kit], cs2[vcompmats[kit]](), work)) if kit in vcompmats else None
        plans.append((kit, title, glove, vmat, rolls, tint.group(1) + "_c", pattern.group(1) + "_c" if pattern else None, extra))
        textures.update(t for t in [plans[-1][5], plans[-1][6]] + extra if t)

    tex = {p: r for p, r in vpk_files(CS2_VPK) if p in textures}
    templates = {}
    for path, read in vpk_files(os.path.join(CSGO, "csgo", "pak01_dir.vpk")):
        name = os.path.basename(path)[: -len(".vmt")]
        if path.startswith("materials/models/weapons/customization/paints_gloves/") and \
                any(name == t for _, _, t in GLOVES.values()):
            templates[name] = template_params(text_file(read))
    catalogue = []
    for kit, title, (folder, mask, template), vmat, rolls, tint_path, pattern_path, extra in plans:
        layer_path, surface_paths, normal_paths, property_paths = extra[0], extra[1:5], extra[5:10], extra[10:15]
        load = lambda path: np.array(Image.open(decompile(vrf, path, tex[path](), work)).convert("RGBA")).astype(float) / 255
        layer = load(layer_path) if layer_path else None
        pattern = load(pattern_path) if pattern_path else None
        layers = bake_layers(vmat, load(tint_path), layer, [load(p) if p else None for p in surface_paths])
        # The vmat's placement is one sample; CS2 keeps every glove's within the vcompmat's ranges (e.g. Occult's
        # x is always -0.2, its vmat says 0.341), so the shipped bake uses the vmat's clamped into them.
        offset = (vec(vmat, "g_vPatternTexCoordOffset") or [0, 0])[:2]
        rotation = num(vmat, "g_fPatternTexCoordRotation")
        if rolls:
            offset = [min(max(o, lo), hi) for o, (lo, hi) in zip(offset, rolls)]
            rotation = min(max(rotation, rolls[2][0]), rolls[2][1])
        if kit in ICON_PLACEMENT:
            *offset, rotation = ICON_PLACEMENT[kit]
        albedo = apply_pattern(vmat, layers, pattern, offset, rotation)
        Image.fromarray((albedo * 255 + 0.5).astype(np.uint8)).save(os.path.join(out_root, kit + "_albedo.png"))
        # CS2 rolls the pattern's placement per glove (paint seed) within the vcompmat's ranges; when it
        # does, glove_tint.cpp re-applies the pattern at the placement the menu picks (Cs2Bake).
        movable = pattern is not None and num(vmat, "F_PATTERN") == 1 and rolls and any(lo != hi for lo, hi in rolls)
        if movable:
            write_runtime_inputs(os.path.join(out_root, kit + "_cs2"), vmat, layers, pattern,
                                 bake_normal(vmat, layer, load(normal_paths[0]) if normal_paths[0] else None,
                                             [load(p) if p else None for p in normal_paths[1:]])
                                 if num(vmat, "g_fPatternEmboss") > 0 else None)
        normal = bake_normal(vmat, layer, load(normal_paths[0]) if normal_paths[0] else None,
                             [load(p) if p else None for p in normal_paths[1:]], load(tint_path),
                             pattern, offset, rotation)
        Image.fromarray((normal * 255 + 0.5).astype(np.uint8)).save(os.path.join(out_root, kit + "_normal.png"))
        specular, (metal_avg, rho_avg) = bake_specular(vmat, load(tint_path), layer, [load(p) if p else None for p in normal_paths[1:]],
                                 [load(p) if p else None for p in property_paths[:4]],
                                 load(pattern_path) if pattern_path else None,
                                 load(property_paths[4]) if property_paths[4] else None)
        for suffix, image in specular.items():
            write_vtf_bgra(os.path.join(out_root, f"{kit}_{suffix}.vtf"), (image * 255 + 0.5).astype(np.uint8), FILTERED)
        # Shown 1:1 over the whole glove: every pixel region 1 of the glove's "keep detail" whole mask
        # (whole_glove_masks.py), with the template skin's detail/AO/grunge instead of the equipped skin's.
        catalogue.append({"name": title, "kit": kit, "folder": folder, "colors": [[255, 255, 255]] * 8,
                          "mask": f"madrillasense/glove_detail/{folder}/{mask}",
                          "base": templates.get(template, "") + "\n$detail\tmadrillasense/presets/neutral_detail",
                          "normal": f"csgo\\materials\\madrillasense\\presets\\{kit}_normal.png",
                          "pattern": {"path": f"csgo\\materials\\madrillasense\\presets\\{kit}_albedo.png",
                                      "repeats": 1, "repeats_y": 1, "rotation": 0, "offset_x": 0, "offset_y": 0}})
        if movable:
            catalogue[-1]["cs2"] = {"prefix": f"csgo\\materials\\madrillasense\\presets\\{kit}_cs2",
                                    "offset": offset, "rotation": rotation, "range": rolls}
        if SHINE:
            catalogue[-1]["passes"] = specular_keys(kit, metal_avg, rho_avg)
        print(f"{title:24s} {kit:42s} {folder}")

    write_neutral_detail(os.path.join(out_root, "neutral_detail.vtf"))
    warp, fresnel = specular_luts()
    write_vtf_bgra(os.path.join(out_root, "cs2_specwarp.vtf"), (warp * 255 + 0.5).astype(np.uint8), FILTERED)
    write_vtf_bgra(os.path.join(out_root, "cs2_fresnel.vtf"), (fresnel * 255 + 0.5).astype(np.uint8), FILTERED)
    if only:
        print(len(catalogue), "kits baked (catalogue left as is)")
        return
    catalogue.sort(key=lambda e: (e["folder"], e["name"]))
    with open(os.path.join(CSGO, "madrillasense_cs2_gloves.json"), "w") as f:
        json.dump(catalogue, f, indent=1)
    print(len(catalogue), "kits ported ->", os.path.join(CSGO, "madrillasense_cs2_gloves.json"))


if __name__ == "__main__":
    main()
