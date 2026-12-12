"""Prepares migi\\csgo\\migi_addons for lua\\model_changer.lua (FamilyHook's MIGI picker, ported).

skeet's Lua has no file API beyond readfile/writefile and can't call Windows, so the file work FamilyHook's script did
at runtime happens here, once:
  - every addon .mdl gets a renamed copy under models\\<token>\\ (its internal name and material folders swapped for a
    same-length token, as FamilyHook's copy_model/copy_materials), so a pick shows without a map reload;
  - every addon becomes one pack migi_vpk\\<addon>_dir.vpk (stock-named sounds/textures beat pak01 only from a pack);
  - migi_manifest.lua (CS:GO root, next to the scripts) lists per addon: copies, pack, sound scripts, texture reload.
Re-run after adding or editing addons. Usage: python -I migi_prep.py [game_dir]
"""
import os, re, struct, sys, zlib

STEAM = r"C:\Program Files (x86)\Steam\steamapps\common\Counter-Strike Global Offensive"
GAME = sys.argv[1] if len(sys.argv) > 1 else STEAM + r"\migi\csgo"
ROOT = GAME + r"\migi_addons"
# sleeves, gloves and the watch stay with the game / skeet / the Sleeves changer / migi golex sleeves: never taken from a mod
def is_sleeve(path):
    n = os.path.basename(path).lower()
    return "v_sleeve_" in n or "glove" in n or "watch" in n


SIBLINGS = [".vvd", ".dx90.vtx", ".dx80.vtx", ".sw.vtx", ".xbox.vtx", ".phy", ".ani"]


def i32(d, o):
    return struct.unpack_from("<i", d, o)[0]


def cstr(d, o):
    return d[o:d.index(b"\0", o)].decode("latin1")


def read(p):
    try:
        with open(p, "rb") as f:
            return f.read()
    except OSError:
        return None


def write(p, data):
    if read(p) == data:
        return True
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, "wb") as f:
        f.write(data)
    return True


def mdl_name(d):
    if not d or len(d) < 408:
        return None, None
    h2 = i32(d, 400)
    h2n = i32(d, h2 + 20) if h2 > 0 and h2 + 24 <= len(d) else 0
    at = h2 + h2n if h2n > 0 else 12
    return d[at:at + 260].split(b"\0")[0].decode("latin1"), at


def retoken_path(p, token):
    seg = re.match(r"[^/\\]+", p)
    seg = seg and seg.group(0)
    if not seg or len(seg) < 5 or len(seg) > len(token) or len(seg) == len(p):
        return None
    return token[:len(seg)] + p[len(seg):]


tex_reload = set()


def copy_materials(addon, d, token):
    mats = ROOT + "\\" + addon + "\\materials\\"
    names = []
    for i in range(i32(d, 204)):
        t = i32(d, 208) + i * 64
        names.append(cstr(d, t + i32(d, t)).replace("/", "\\"))
    if not names:
        return d
    for i in range(i32(d, 212)):
        at = i32(d, i32(d, 216) + i * 4)
        dir_ = cstr(d, at)
        new = retoken_path(dir_, token)
        src = dir_.replace("/", "\\")
        if new and all(os.path.exists(mats + src + n + ".vmt") for n in names):
            d = d[:at] + new.encode("latin1") + d[at + len(dir_):]
            for n in names:
                def sub(m):
                    q = m.group(0).replace("/", "\\")
                    nq = retoken_path(q, token)
                    if nq and os.path.exists(mats + q + ".vtf"):
                        write(GAME + "\\materials\\" + nq + ".vtf", read(mats + q + ".vtf"))
                        return nq
                    return m.group(0)
                vmt = re.sub(r"[\w\-./\\]+", sub, read(mats + src + n + ".vmt").decode("latin1"))
                write(GAME + "\\materials\\" + new.replace("/", "\\") + n + ".vmt", vmt.encode("latin1"))
        elif addon not in tex_reload:
            folder = mats + src.rstrip("\\")
            if os.path.isdir(folder) and any(f.lower().endswith(".vtf") for f in os.listdir(folder)):
                tex_reload.add(addon)
    return d


def copy_model(addon, path):
    d = read(path)
    name, name_at = mdl_name(d)
    if not name:
        return None
    seg = re.match(r"[^/\\]+", name)
    seg = seg and seg.group(0)
    if not seg or len(seg) < 5:
        return None
    d = copy_materials(addon, d, "m%08x" % zlib.crc32(addon.encode()))
    # the name also hashes the content, so an edited model gets a fresh name (the game caches loaded ones)
    token = ("m%08x" % zlib.crc32(d, zlib.crc32(addon.encode())))[:len(seg)]
    tb = token.encode()

    def retoken(at):
        nonlocal d
        d = d[:at] + tb + d[at + len(seg):]

    retoken(name_at)
    if name_at != 12 and d[12:12 + len(seg)].decode("latin1").lower() == seg.lower():
        retoken(12)
    src_base = path[:-4]
    if read(src_base + ".vvd") is None:  # some packs keep .vvd/.vtx/.ani under the internal name
        alt = ROOT + "\\" + addon + "\\models\\" + name.replace("/", "\\")[:-4]
        if read(alt + ".vvd") is not None:
            src_base = alt
    if os.path.exists(src_base + ".ani"):
        stem = re.escape(name[len(seg) + 1:-4]).replace(r"\\", r"[\\/]").replace("/", r"[\\/]")
        for m in list(re.finditer((r"models[\\/]" + re.escape(seg) + r"[\\/]" + stem + r"\.ani").encode(), d)):
            retoken(m.start() + 7)
    new_name = (token + name[len(seg):]).replace("\\", "/")
    dst_base = GAME + "\\models\\" + new_name.replace("/", "\\")[:-4]
    write(dst_base + ".mdl", d)
    for ext in SIBLINGS:
        s = read(src_base + ext)
        if s is not None:
            write(dst_base + ext, s)
    return "models/" + new_name


def copies_for(addon):
    out = {}
    base = ROOT + "\\" + addon + "\\models"
    for dirpath, _, files in os.walk(base):
        for f in files:
            if f.lower().endswith(".mdl") and not is_sleeve(f):
                p = os.path.join(dirpath, f)
                new = copy_model(addon, p)
                if new:
                    out[("models" + p[len(base):]).replace("\\", "/").lower()] = new
                else:
                    print("  could not copy", p)
    return out


def build_vpk(addon):
    tree, files, offset = {}, [], 0
    top = ROOT + "\\" + addon
    for dirpath, _, names in os.walk(top):
        rel = os.path.relpath(dirpath, top).replace("\\", "/")
        if rel == ".":
            continue  # addon.json, preview.png
        if rel.lower().split("/")[0] == "models":
            continue  # models show through the renamed copies; a stock-named .mdl in the pack meets the stock .vvd already cached (checksum errors)
        for n in sorted(names):
            m = re.match(r"^(.+)\.([^.]+)$", n.lower())
            if not m or is_sleeve(n):
                continue
            data = read(os.path.join(dirpath, n))
            tree.setdefault(m.group(2), {}).setdefault(rel.lower(), []).append((m.group(1), offset, data))
            files.append(data)
            offset += len(data)
    if not files:
        return None
    parts = []
    for ext, dirs in tree.items():
        parts.append(ext.encode() + b"\0")
        for d, entries in dirs.items():
            parts.append(d.encode() + b"\0")
            for stem, off, data in entries:
                parts.append(stem.encode() + b"\0" + struct.pack("<IHHIIH", zlib.crc32(data), 0, 0x7FFF, off, len(data), 0xFFFF))
            parts.append(b"\0")
        parts.append(b"\0")
    parts.append(b"\0")
    tree_data = b"".join(parts)
    # the name carries a hash of the contents: a changed pack gets a new file, never overwriting one the game has open
    # ponytail: superseded packs stay on disk; delete migi_vpk\ with the game closed to clean up
    out = GAME + "\\migi_vpk\\" + re.sub(r"[^\w\-]", "_", addon.lower()) + "_%08x_dir.vpk" % zlib.crc32(tree_data)
    os.makedirs(os.path.dirname(out), exist_ok=True)
    blob = struct.pack("<7I", 0x55AA1234, 2, len(tree_data), offset, 0, 0, 0) + tree_data + b"".join(files)
    write(out, blob)
    return out


def lua_str(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def main():
    addons = sorted(a for a in os.listdir(ROOT) if a.startswith("p_") and os.path.isdir(ROOT + "\\" + a))
    lines = ["-- generated by tools/migi_prep.py, do not edit", "return {"]
    for i, a in enumerate(addons, 1):
        print(f"[{i}/{len(addons)}] {a}", flush=True)
        copies = copies_for(a)
        vpk = build_vpk(a)
        scripts = ROOT + "\\" + a + "\\scripts"
        sounds = [f for f in (os.listdir(scripts) if os.path.isdir(scripts) else [])
                  if re.match(r"^game_sounds.*\.txt$", f.lower())]
        lines.append(f"  [{lua_str(a)}] = {{")
        lines.append("    copies = {" + ", ".join(f"[{lua_str(k)}] = {lua_str(v)}" for k, v in sorted(copies.items())) + "},")
        lines.append(f"    vpk = {lua_str(vpk) if vpk else 'nil'},")
        lines.append("    sounds = {" + ", ".join(lua_str("scripts/" + s) for s in sounds) + "},")
        lines.append(f"    tex = {'true' if a in tex_reload else 'false'},")
        lines.append("  },")
    lines.append("}")
    with open(STEAM + "\\migi_manifest.lua", "w", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    # snd_updateaudiocache would save the addons' wavs into the sound index and garble stock sounds in sessions
    # without the script (FamilyHook toggled this at runtime; skeet's Lua can't)
    cache = GAME + r"\maps\soundcache\_master.cache"
    if os.path.exists(cache):
        os.chmod(cache, 0o444)
    print("done:", len(addons), "addons")


if __name__ == "__main__":
    main()
