#!/usr/bin/env python3
"""Patch the legacy CELT voice-codec version check.

Windows x86:
    cmp eax, 4 ; jge fail -> jae fail
    signature 83 F8 04 0F 8D, patch the 0x8D -> 0x83

macOS/Linux x86/x64:
    cmp reg, 3 ; jle continue -> jbe continue
    signatures 83 FE 03 7E (esi) / 83 F8 03 7E (eax), patch 0x7E -> 0x76

Usage:
    python patch_celt.py <file>
    python patch_celt.py --in-place <file>
"""
import hashlib
import os
import re
import shutil
import sys

# original sha256 -> (build name, patched sha256)
KNOWN = {
    "4a31eb40f40813df41fd49095483af1e600a4815cb32a47db4e1266780a3fff1":
        ("windows-x86", "5be16806ca4994a144345baab08e4c610b69a7fa9ca99e8e555cb616f299a474"),
    "b6da293a4b10b661e628e32116fcab588f8ecd5133821726f0a5b45671264a3e":
        ("linux-x64", "6e1b2f4518d9b648ae3591d728705c18cdf16e27bab574ad486d6f28d083bada"),
    "d654507f5e9f0ba277998383742cbdec8fb1ba952a4e909fd34545da601508e3":
        ("macos-x64", "09d418b6ef7e0fa474e157097118568b08d2143aa3a320ec732a7c1d0599b7d4"),
}
PATCHED = {v[1] for v in KNOWN.values()}

# (name, signature bytes, index of byte to patch, expected old byte, new byte)
SIGS = [
    ("windows-x86", bytes.fromhex("83f8040f8d"), 4, 0x8D, 0x83),
    ("gcc-x64", bytes.fromhex("83fe037e"), 3, 0x7E, 0x76),
    ("gcc-x86", bytes.fromhex("83f8037e"), 3, 0x7E, 0x76),
]


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def scan(data: bytes):
    found = []
    for name, sig, idx, old, new in SIGS:
        for m in re.finditer(re.escape(sig), data):
            p = m.start()
            if data[p + idx] != old:
                continue
            if name == "windows-x86":
                # after signature (5) + rel32 (4) comes mov [esi+0x10], eax; lea eax, [eax+eax*2]
                if data[p + 9:p + 15] != bytes.fromhex("8946108d0440"):
                    continue
            else:
                # must be the codec library
                if b"celt_mode_create" not in data:
                    continue
            found.append((name, p + idx, old, new))
    return found


def main() -> int:
    in_place = "--in-place" in sys.argv[1:]
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if len(args) != 1:
        print(__doc__)
        return 2
    path = args[0]
    if not os.path.isfile(path):
        print(f"missing: {path}")
        return 2
    data = bytearray(open(path, "rb").read())
    digest = sha256(data)
    if digest in PATCHED:
        print("already patched")
        return 0

    build = KNOWN.get(digest)
    hits = scan(bytes(data))
    if len(hits) != 1:
        print(f"signature matches: {len(hits)}; refusing")
        for h in hits:
            print(f"  {h[0]} at 0x{h[1]:X}")
        return 3
    name, idx, old, new = hits[0]
    if data[idx] != old:
        print(f"byte check failed at 0x{idx:X}")
        return 3
    print(f"signature: {name}")
    print(f"patch site: 0x{idx:X}: 0x{old:02X} -> 0x{new:02X}")
    data[idx] = new
    new_digest = sha256(data)
    if build is not None and new_digest != build[1]:
        print(f"patched hash mismatch: {new_digest} != {build[1]}")
        return 4

    root, ext = os.path.splitext(path)
    if ext.lower() not in (".dll", ".so", ".dylib"):
        ext = ""
        root = path
    if in_place:
        backup = path + ".orig"
        if not os.path.exists(backup):
            shutil.copy2(path, backup)
            print(f"backup: {backup}")
        open(path, "wb").write(data)
        out = path
    else:
        out = root + ".patched" + ext
        open(out, "wb").write(data)
    print(f"output: {out}")
    print(f"sha256: {new_digest}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
