"""Ports a CS2 glove paint kit to the CS:GO glove overlay (glove_color.lua presets, glove_tint.cpp).

CS2 glove kits keep their colour regions in a "tint id" texture (red channel: 8 steps -> ids 1..8) and paint
a full-colour pattern over some of those ids. CS2's gloves share CS:GO's UV layouts, so this writes:
  - a CS:GO material mask: alpha = the CS2 id (16, 48 .. 240 -> region 1..8), with every patterned id
    merged into region 1 (CS:GO patterns a single region), RGB = the CS:GO mask's own surface detail;
  - the pattern as a PNG for the overlay.
Decode the CS2 .vtex_c files to PNG first with Source2Viewer-CLI (ValveResourceFormat).

    python port_cs2_glove.py <name> <glove folder> <csgo mask> <cs2 tintid.png> <cs2 pattern.png> <patterned ids>
    e.g. python port_cs2_glove.py big_swell glove_specialist glove_specialist_01_id tintid.png wave_color.png 1,2

Output: <CS:GO>/csgo/materials/madrillasense/presets/<name>_mask.vtf and <name>_pattern.png
"""
import os
import struct
import sys

import numpy as np
from PIL import Image

from whole_glove_masks import CSGO, vpk_files

DXT5 = 15


def decode_dxt5(vtf):
    """Mip 0 of a DXT5 VTF 7.3+ as an (h, w, 4) uint8 array."""
    w, h = struct.unpack_from("<HH", vtf, 16)
    if struct.unpack_from("<I", vtf, 52)[0] != DXT5:
        raise ValueError("not DXT5")
    mips = vtf[56]
    count = struct.unpack_from("<I", vtf, 68)[0]
    off = next(o for i in range(count) for t, _, o in [struct.unpack_from("<3sBI", vtf, 80 + i * 8)] if t == b"\x30\x00\x00")
    s = lambda x: max(1, (x + 3) // 4)
    off += sum(s(w >> i) * s(h >> i) * 16 for i in range(1, mips))  # smallest mip first
    bw, bh = s(w), s(h)
    d = np.frombuffer(vtf, np.uint8, bw * bh * 16, off).reshape(-1, 16)
    a0, a1 = d[:, 0].astype(int), d[:, 1].astype(int)
    abits = np.zeros(len(d), np.uint64)
    for i in range(6):
        abits |= d[:, 2 + i].astype(np.uint64) << np.uint64(8 * i)
    ap = np.zeros((len(d), 8), int)
    ap[:, 0], ap[:, 1] = a0, a1
    big = a0 > a1
    for i in range(1, 7):
        ap[:, 1 + i] = np.where(big, ((7 - i) * a0 + i * a1) // 7, 0)
    for i in range(1, 5):
        ap[:, 1 + i] = np.where(~big, ((5 - i) * a0 + i * a1) // 5, ap[:, 1 + i])
    ap[:, 6] = np.where(~big, 0, ap[:, 6])
    ap[:, 7] = np.where(~big, 255, ap[:, 7])
    c0 = d[:, 8].astype(int) | d[:, 9].astype(int) << 8
    c1 = d[:, 10].astype(int) | d[:, 11].astype(int) << 8
    cbits = d[:, 12].astype(np.uint32) | d[:, 13].astype(np.uint32) << 8 | d[:, 14].astype(np.uint32) << 16 | d[:, 15].astype(np.uint32) << 24
    rgb = lambda c: np.stack([((c >> 11) & 31) * 255 // 31, ((c >> 5) & 63) * 255 // 63, (c & 31) * 255 // 31], 1)
    p0, p1 = rgb(c0), rgb(c1)
    pal = np.stack([p0, p1, (2 * p0 + p1) // 3, (p0 + 2 * p1) // 3], 1)
    img = np.zeros((bh * 4, bw * 4, 4), np.uint8)
    idx = np.arange(len(d))
    for k in range(16):
        ci = (cbits >> (2 * k)) & 3
        ai = ((abits >> np.uint64(3 * k)) & np.uint64(7)).astype(int)
        img[(k // 4)::4, (k % 4)::4] = np.concatenate([pal[idx, ci], ap[idx, ai][:, None]], 1).reshape(bh, bw, 4)
    return img[:h, :w]


def write_vtf_bgra(path, rgba, flags=0x1 | 0x100 | 0x200 | 0x2000):
    """VTF 7.2, one BGRA8888 mip, point sampled (a mask: no blending between region values)."""
    h, w = rgba.shape[:2]
    header = bytearray(80)
    header[0:4] = b"VTF\0"
    struct.pack_into("<IIIHHI", header, 4, 7, 2, 80, w, h, flags)  # default POINTSAMPLE NOMIP NOLOD 8BITALPHA
    struct.pack_into("<H", header, 24, 1)
    struct.pack_into("<f", header, 48, 1.0)
    struct.pack_into("<I", header, 52, 12)  # IMAGE_FORMAT_BGRA8888
    header[56] = 1
    struct.pack_into("<I", header, 57, 0xFFFFFFFF)
    struct.pack_into("<H", header, 63, 1)
    with open(path, "wb") as f:
        f.write(header + rgba[..., [2, 1, 0, 3]].tobytes())


def main():
    name, folder, mask, tintid_png, pattern_png, patterned = sys.argv[1:7]
    patterned = {int(i) for i in patterned.split(",")}
    source = f"materials/models/weapons/customization/{folder}/{mask}.vtf"
    csgo_mask = next(read() for path, read in vpk_files(os.path.join(CSGO, "csgo", "pak01_dir.vpk")) if path == source)
    out = decode_dxt5(csgo_mask)

    tint = np.array(Image.open(tintid_png).convert("RGBA").resize(out.shape[1::-1], Image.NEAREST))[..., 0].astype(int)
    ids = np.rint(tint * 7 / 255).astype(int) + 1  # 0, 36 .. 255 -> 1..8
    regions = np.where(np.isin(ids, list(patterned)), 1, ids)
    out[..., 3] = (regions - 1) * 32 + 16

    root = os.path.join(CSGO, "csgo", "materials", "madrillasense", "presets")
    os.makedirs(root, exist_ok=True)
    write_vtf_bgra(os.path.join(root, name + "_mask.vtf"), out)
    Image.open(pattern_png).convert("RGBA").save(os.path.join(root, name + "_pattern.png"))
    print("regions used:", sorted(set(np.unique(regions))))
    print("wrote", os.path.join(root, name + "_mask.vtf"), "and", name + "_pattern.png")


if __name__ == "__main__":
    main()
