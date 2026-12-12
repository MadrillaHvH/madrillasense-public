"""Writes the "whole glove" material masks the glove image overlay uses (glove_tint.cpp, cover whole glove).

A glove mask's alpha picks the palette region of each pixel (alpha 16, 48, ... 240 -> region 1..8); its
RGB picks the surface detail (each with its own detail texture, grime and brightness). Two sets of copies
put every pixel in region 1, so an overlay on region 1 covers the whole glove:
  glove_whole/   one surface (black) everywhere: the overlay looks even;
  glove_detail/  each part keeps its surface: wraps, straps, stitching and leather/fabric still show.
The masks are DXT5: a block's first 8 bytes are its alpha, the last 8 its colour.

    python whole_glove_masks.py          (finds CS:GO through Steam; CSGO_DIR=<CS:GO folder> overrides)

Output: <CS:GO>/csgo/materials/madrillasense/glove_whole|glove_detail/<glove folder>/<mask>.vtf
"""
import os
import re
import struct
import winreg


def find_csgo(steam=None):
    """The CS:GO folder: CSGO_DIR, else the Steam library that has it (registry + libraryfolders.vdf)."""
    if override := os.environ.get("CSGO_DIR"):
        if not os.path.isdir(override):
            raise SystemExit(f"CSGO_DIR is not a folder: {override}")
        return override
    if steam is None:
        try:
            with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r"Software\Valve\Steam") as key:
                steam = os.path.normpath(winreg.QueryValueEx(key, "SteamPath")[0])
        except OSError:
            raise SystemExit("Steam not found in the registry; set CSGO_DIR to the CS:GO folder")
    libraries = [steam]
    try:
        with open(os.path.join(steam, "steamapps", "libraryfolders.vdf"), encoding="utf-8") as f:
            libraries += [p.replace("\\\\", "\\") for p in re.findall(r'"path"\s+"([^"]+)"', f.read())]
    except OSError:
        pass  # only the main library
    for library in libraries:
        game = os.path.join(library, "steamapps", "common", "Counter-Strike Global Offensive")
        if os.path.isfile(os.path.join(game, "csgo", "pak01_dir.vpk")):
            return game
    raise SystemExit("CS:GO not found in: " + ", ".join(libraries) + "; set CSGO_DIR to its folder")


# The CS:GO folder (the tools in this folder import it); set CSGO_DIR to override.
CSGO = find_csgo()
MASK = re.compile(r"^materials/models/weapons/customization/(glove_[^/]+)/((?:material_mask|glove_\w+_id)\w*)\.vtf$")
DXT5 = 15
# Alpha 16/16 (region 1), every index 0; colour endpoints 0/0 (black: one surface detail everywhere).
REGION_1_ALPHA = bytes([16, 16] + [0] * 6)
BLACK_COLOR = bytes(8)


def vpk_files(directory):
    """Yields (path, read()) for every file in a VPK v1/v2 directory."""
    f = open(directory, "rb")
    _, version, tree = struct.unpack("<III", f.read(12))
    if version == 2:
        f.read(16)
    data_start = f.tell() + tree

    def text():
        out = b""
        while (c := f.read(1)) != b"\0":
            out += c
        return out.decode("latin1")

    while ext := text():
        while path := text():
            while name := text():
                _, preload, archive, offset, length, _ = struct.unpack("<IHHIIH", f.read(18))
                pre = f.read(preload)

                def read(archive=archive, offset=offset, length=length, pre=pre):
                    source = directory if archive == 0x7FFF else directory.replace("_dir.vpk", "_%03d.vpk" % archive)
                    with open(source, "rb") as g:
                        g.seek(data_start + offset if archive == 0x7FFF else offset)
                        return pre + g.read(length)

                yield f"{path}/{name}.{ext}".lower(), read


def whole(vtf, keep_detail):
    """The mask with every pixel in region 1 (and one surface unless keep_detail), or None if it is not a
    plain DXT5 VTF."""
    data = bytearray(vtf)
    width, height = struct.unpack_from("<HH", data, 16)
    image_format, mips = struct.unpack_from("<I", data, 52)[0], data[56]
    if image_format != DXT5:
        return None
    version = struct.unpack_from("<I", data, 8)[0]
    if version >= 3:  # 7.3+: resource dictionary, high-res image tag 0x30
        count = struct.unpack_from("<I", data, 68)[0]
        start = next(o for i in range(count)
                     for tag, _, o in [struct.unpack_from("<3sBI", data, 80 + i * 8)] if tag == b"\x30\x00\x00")
    else:
        low_w, low_h = data[61], data[62]
        start = struct.unpack_from("<I", data, 12)[0] + max(1, (low_w + 3) // 4) * max(1, (low_h + 3) // 4) * 8
    blocks = sum(max(1, ((width >> m) + 3) // 4) * max(1, ((height >> m) + 3) // 4) for m in range(mips))
    for b in range(blocks):  # every mip, one frame, one face
        at = start + b * 16
        data[at:at + 8] = REGION_1_ALPHA
        if not keep_detail:
            data[at + 8:at + 16] = BLACK_COLOR
    return bytes(data)


def main():
    materials = os.path.join(CSGO, "csgo", "materials", "madrillasense")
    written = 0
    for path, read in vpk_files(os.path.join(CSGO, "csgo", "pak01_dir.vpk")):
        match = MASK.match(path)
        if not match:
            continue
        source = read()
        for folder, keep_detail in (("glove_whole", False), ("glove_detail", True)):
            mask = whole(source, keep_detail)
            if mask is None:
                print("skipped (not DXT5):", path)
                break
            out = os.path.join(materials, folder, match[1], match[2] + ".vtf")
            os.makedirs(os.path.dirname(out), exist_ok=True)
            open(out, "wb").write(mask)
            written += 1
            print(out)
    print(written, "masks written")


if __name__ == "__main__":
    main()
