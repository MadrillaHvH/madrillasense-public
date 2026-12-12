# Runtime bake (skeet/cs2_glove_bake.hpp via harness.exe, build.bat) vs the Python apply_pattern, on the same
# 8-bit inputs port_cs2_gloves.py wrote:  python check.py <kit> <offset x> <offset y> <rotation>
import os, subprocess, sys
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import port_cs2_gloves as P

D = os.path.dirname(os.path.abspath(__file__))
kit = sys.argv[1]
ox, oy, rot = (float(x) for x in sys.argv[2:5])
prefix = os.path.join(P.CSGO, "csgo", "materials", "madrillasense", "presets", kit + "_cs2")
rgba = lambda path: np.array(Image.open(path).convert("RGBA"))
raw, corr, pat = rgba(prefix + "raw.png"), rgba(prefix + "corr.png"), rgba(prefix + "pat.png")
bgra = lambda a: a[..., [2, 1, 0, 3]].tobytes()
for name, a in (("raw", raw), ("corr", corr), ("pat", pat)):
    open(os.path.join(D, name + ".bin"), "wb").write(bgra(a))
nrm_path = os.path.join(D, "nrm.bin")
if os.path.exists(prefix + "nrm.png"):
    open(nrm_path, "wb").write(bgra(rgba(prefix + "nrm.png")))
elif os.path.exists(nrm_path):
    os.remove(nrm_path)
open(os.path.join(D, "dims.txt"), "w").write(f"{raw.shape[0]} {pat.shape[1]} {pat.shape[0]}")
subprocess.run([os.path.join(D, "harness.exe"), D, prefix + ".txt", str(ox), str(oy), str(rot)], check=True)
got = np.frombuffer(open(os.path.join(D, "albedo.bin"), "rb").read(), np.uint8).reshape(raw.shape)[..., [2, 1, 0]]

# Python on the same quantized layers: a vmat stand-in carrying the .txt's parameters.
vals = open(prefix + ".txt").read().split()
sx, sy, cx, cy, paint, respects, emboss = vals[:7]
rows = [vals[7 + 5 * i: 12 + 5 * i] for i in range(8)]
vmat = "\n".join([f'"g_vPatternTexCoordScale" "[{sx} {sy}]"', f'"g_vPatternTexCoordCenter" "[{cx} {cy}]"',
                  '"F_PATTERN" "1"', f'"F_PATTERN_PAINT" "{paint}"', f'"g_fPatternPaintRespectsTintMask" "{respects}"']
                 + [f'"g_vId{i + 1}Color" "[{r[0]} {r[1]} {r[2]} {r[3]}]"\n"g_bId{i + 1}Pattern" "{r[4]}"' for i, r in enumerate(rows)])
f = lambda a: a.astype(float) / 255
layers = (P.linear(f(raw[..., :3])), P.linear(f(corr[..., :3])), f(raw[..., 3:]), corr[..., 3] // 32 + 1)
P.SIZE = raw.shape[0]
want = (P.apply_pattern(vmat, layers, f(pat), (ox, oy), rot) * 255 + 0.5).astype(np.uint8)
diff = np.abs(got.astype(int) - want.astype(int))
print(kit, "max diff", diff.max(), "texels off by >1:", int((diff > 1).any(-1).sum()))
Image.fromarray(np.concatenate([got, want], 1)).resize((1024, 512)).save(os.path.join(D, kit + "_check.png"))
assert diff.max() <= 1, "runtime bake differs from the Python bake"
