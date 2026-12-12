# Glove specular ("shine") port: CS2 csgo_customglove -> CS:GO customcharacter

Static RE. Sources: cs2_glove_shader_re.md, glove_detail_normals_re.md, v7.glsl, ps/ disassembly.

## Q1. CS:GO composite masks/exponent pass (output 3, $masks1)

Answered. Sources: `customcharacter_ps30.vcs` all 60 blobs disassembled (scratchpad `cc_all/`), combo index from
stdshader_dx9 `sub_1002A5B0`: `base + 2*normal + 4*masks1 + 8*cheapfilter + 16*BASEALPHAPHONGMASK + 32*BASEALPHAENVMASK
+ 64*BUMPALPHAENVMASK + 128*USEPATTERN`. Client KV builder `sub_104075F0` / model-material reader `sub_10407120` (scratchpad `cl2/dump.txt`).

### The masks1 pass (only one unique blob, `cc_all/ps_0003.asm`; pattern combos do not change it)
```
m          = tex2D($materialmask, uv)
sel(P)     = lerp(lerp(lerp(P.x, P.y, m.r), P.z, m.g), P.w, m.b)     // surface 0..3 blend
out.r = tex2D($masks1, uv).r          // rim-light mask, straight copy of the model's masks1 R
out.g = sel($detailphongalbedotint)   // phong-albedo-tint mask      (c36)
out.b = sel($detailmetalness)         // metalness                   (c38)
out.a = sel($detailwarpindex)         // phong-warp / fresnel row    (c37)
```
No $detailphongboost / $detailenvboost / AO / detail / wear in this pass. The client fills `$masks1` of the mode-4 KV with the
glove model material's `$masks1` path (processor+358, `sub_104075F0` case 4), exactly like `$bumpmap` for mode 2.
Values are written to an 8-bit RT: everything saturates to 0..1.

### Where the phong and env masks really come from (not masks1!)
- **Phong mask = alpha of the composited normal map** (normal pass, BUMPALPHAENVMASK=0, `ps_0002`), at wear 0:
  `a = sat(detail.a * $detailphongboost[s]) * ao.g^2` (`$detail` volume slice alpha, `$ao` = composite AO texture).
- **Env mask = alpha of the composited base texture** (gloves have `$basealphaenvmask 1`, the client copies it into the base
  KV -> BASEALPHAENVMASK combo, `ps_0008/0009`): `a = sat(detail.a * $detailenvboost[s]) * aoTerm` (same structure:
  damage/wear/edge env boosts collapse at wear 0; `$detailgrunge` greys it by grunge luminance unless 0).
  Without that flag the base alpha is the constant 1.

### Injection points (all on the compositing KVs in the CreateMaterial hook)
1. **masks1 R (rim mask)**: `$masks1` on the mode-4 KV = our UV texture (only R read). Direct, 1:1.
2. **masks1 G/B/A (albedo tint / metalness / warp index)**: there is no texture input; only `$materialmask`, which is
   per KV. Give the **mode-4 KV only** its own `$materialmask` (UV space) and use the surface-blend as a decoder:
   weights `w1 = r(1-g)(1-b)`, `w2 = g(1-b)`, `w3 = b` (w0 = rest), and set
   ```
   "$detailphongalbedotint" "[0 3 0 0]"   -> G = 3*w1
   "$detailmetalness"       "[0 0 3 0]"   -> B = 3*w2
   "$detailwarpindex"       "[0 0 0 3]"   -> A = 3*w3
   ```
   Encode targets T, M, W (0..1) as `b = W/3`, `g = (M/3)/(1-b)`, `r = (T/3)/((1-g)(1-b))` (always solvable since
   (T+M+W)/3 <= 1). Cost: 85 effective levels per channel. If T is constant, use `[0 0 0 1]`/`[0 0 1 0]` for W/M
   (`b = W`, `g = M/(1-W)`, needs M+W <= 1) and a constant `$detailphongalbedotint "[t t t t]"`.
   The other passes keep the skin's `$materialmask` (our all-region-1 albedo mask), so this must only be written to the KV
   whose composite mode is 4 (the one the client gave `$masks1`; it is the only one carrying that key).
3. **Phong mask (normal alpha)**: on the mode-2 KV set `$ao` = our UV texture with **G = sqrt(phongMask)**, R = 1, A any,
   B any (R/A/B only feed wear terms, inert at wearprogress 0; keep R = 1 so `pow(ao.r, curvpow)` never sees 0),
   and make `sat(detail.a*$detailphongboost)` = 1: `$detailphongboost "[1000 1000 1000 1000]"` works wherever the
   detail alpha is non-zero; to be exact also give the mode-2 KV a `$detail` = 4-slice volume VTF with A = 255
   (`$detailscale` irrelevant). Note the base pass uses `$ao` too (darkening), so never put this `$ao` on the mode-1 KV.
4. **Env mask (base alpha)**: same trick is not available (the base pass also uses `$ao`/`$detail` for colour). Use
   `$detailenvboost "[k k k k]"` (scalar; keeps the stock detail alpha pattern) or `[0 0 0 0]` to kill env entirely.

### Params to neutralise (beyond the wear set already written by glove_tint.cpp)
`$detailgrunge [0 0 0 0]` (else phong/env masks are greyed by grunge), `$wearprogress 0` (kills `$weardetail*boost`,
`$damagedetail*boost`, `$damageedge*boost`). `$detailphongboost`/`$detailenvboost` as above.
Value ranges: all outputs 0..1 (8-bit). Meaning of the masks1 channels in the glove's `character` shader: Q2.


## Q2. CS:GO glove model material: masks1 -> highlight, gloss params

Answered (one gap marked). Sources: glove VMTs from csgo/pak01 (`.../arms/glove_*/glove_*_right.vmt`), `character_ps30.vcs`
(7393 LZMA blobs; full-feature combo disassembled: scratchpad `chr/s00107.asm`, phong-mask-from-base-alpha variant
`chr3/s00827.asm`), stdshader_dx9 Character draw `0x100237D0` (headless copy `chs/ch.i64`, `chs/out.txt`, param names
resolved from the 24-byte param-info structs in `chs/names.txt`), materialsystem `CCustomMaterial` (`msc/`).

### The glove model material
Shader **`character`** (not VertexLitGeneric). Stock right-hand VMTs (sporty / slick / specialist):
`$bumpmap`, `$masks1`, `$phongwarptexture models/weapons/customization/materials/material_specwarp`,
`$fresnelrangestexture .../glove_sporty_fresnelrange` (slick has its own), `$basealphaenvmask 1`, `$rimlightboost 1`,
`$rimlightexponent 4`, `$ambientreflectionboost 0.4`, `$phongboost 2` (specialist 1), slick `$phongalbedoboost 20`,
`$envmap env_cubemap`, `$envmaplightscale 0.5` (slick .99). No `$phongexponent`, no `$masks2`, no `$envmaptint`.

### Where the hook can change it
`CCustomMaterial` (materialsystem `sub_10049D10` -> `sub_10049FD0`) copies the model material's KeyValues, sets
`$basetexture/$bumpmap/$masks1` = the three composite textures, and calls **the same `IMaterialSystem::CreateMaterial`
(vtable +0x14C, slot 83) we already hook**, with name **`cs_custom_material_%i`** (or `$custommaterialnameoverride`).
So: in `CreateMaterialHook` also handle `name` starting with `cs_custom_material_`, recognise a glove by its KV
(`$fresnelrangestexture`/`$bumpmap` path containing `arms/glove_` or `customization/glove_`; weapons use other paths),
and set any of the params below with `SetString(FindOrAddChild(kv, ...))` before calling the original. That KV is
created after the composites are queued, so the textures we name are loaded with the material. Alternative after
creation: `IMaterial::FindVar("$phongboost")->SetFloatValue` on that material (needs the IMaterial; the KV route is simpler).

### Per-pixel lighting (character_ps30, full combo; one light shown, the loop repeats per light)
Inputs: `base` = $basetexture (composite base), `nrm` = $bumpmap (composite normal, **alpha = phong mask**),
`m1` = $masks1 (composite), `m2` = $masks2 (unset on gloves -> standard texture #31, presumably white/neutral),
`warpIdx = max($warpindex, m1.a)` (c105.w).
```
NV   = sat(N.V);  NL = sat(N.L);  NH = sat(N.H)
F    = tex2D($fresnelrangestexture, (NV, warpIdx)).g          // fresnel; overridden to 1 where m2.a < 1
spec = tex2D($phongwarptexture, (NH, warpIdx)).rgb            // the lobe; NO exponent anywhere
spec = lerp(spec, 5*sat(V.L)*NV^4, 1-m2.a)                    // m2.a<1: retro-reflective "sheen" lobe
spec = spec * sqrt(NL) * lightColor * nrm.a                   // + ambient sheen (1-m2.a)*NV^4*5*ambient
boost= lerp($phongboost, $phongalbedoboost, m1.g)             // c10.xy
env  = texCUBE($envmap, R) * lightscale                       // then $envmapsaturation (c103.w), lightscale mask
env  = lerp(env, env*sat((ambient - $envmaplightscaleminmax.x)*...y), m2.b*$envmaplightscale)
env  = lerp(env, env*env, $envmapcontrast) * $envmaptint      // [*base.a when $basealphaenvmask, see gap]
specOut = (spec*boost + env) * lerp(F, 1, 1-m2.a) * lerp(1, base.rgb, m1.g)   // m1.g = phong albedo tint
diffuse = base.rgb * (m1.b * $metalness) * (ambient + halfLambert*light, shadow-tinted)
rim     = m1.r * $rimlightboost * (1 + v.w*$shadowrimboost) * NL*NH*(1-NV)^$rimlightexponent * sqrt(NL) * light
          * lerp($rimlighttint, base*m1.g*$rimlightalbedo, sat(m1.g*$rimlightalbedo))
out = diffuse + specOut + rim
```
Constant map (`0x100237D0`): c10 = ($phongboost, $phongalbedoboost, $phongexponent, $anisotropyamount),
c11 = ($phongtint.rgb, $shadowrimboost), c12 = ($fresnelranges.xyz, $hueshiftamount*2pi),
c101 = ($envmaplightscale, $shadowsaturation, $metalness, $rimlightalbedo),
c103 = ($envmaplightscaleminmax.xy, $envmapcontrast, $envmapsaturation), c104 = $envmaptint,
c105 = ($rimlightexponent, $rimlightboost, $selfillumboost, $warpindex), c106 = ($rimlighttint, $rimhaloboost*boost),
c107 = ($fakerimtint*$fakerimboost, 1-$shadowcontrast).

### masks1 channel meaning (character shader)
| ch | meaning | composite source (Q1) |
|---|---|---|
| R | rim-light mask | `$masks1` texture R |
| G | phong albedo tint: lerps the boost $phongboost -> $phongalbedoboost AND tints spec+env by the albedo ("metal-looking" highlight) | `$detailphongalbedotint` |
| B | **diffuse scale** (x $metalness). Stock skins use 1 (dielectric) and 0.4 for metal-ish parts; it is NOT "metal = 1" | `$detailmetalness` |
| A | warp index: picks the row of `$phongwarptexture` (the lobe shape) and of `$fresnelrangestexture` | `$detailwarpindex` |

Gloss is therefore **not** an exponent: `$phongexponent` (c10.z) is unused in the warp combos. The lobe comes from
`material_specwarp.vtf` (256x256 BGR888, bands of 4 rows = 1/64 in y), measured (half-max of the row vs N.H):
| y (warp index) | lobe |
|---|---|
| 0.00-0.016 | ~ NH^17 |
| 0.016-0.031 | linear in NH (very broad, "cloth") |
| 0.031-0.047 | ~ NH^19 (peak .9) |
| 0.047-0.063 | ~ NH^176 (very sharp) |
| 0.063-0.078 | ~ NH^22, slightly blue-tinted |
| 0.078-0.094 | ~ NH^19 |
| 0.094-0.109 | ~ NH^22, green-tinted |
| 0.109-0.125 | ~ NH^44 |
| 0.125-0.141 | ~ NH^17 |
| 0.141-0.156 | ~ NH^88 |
| >= 0.156 | black (no spec) |
Glove fresnel-ranges textures (512x128) only use G and are the same for every row: G ~ 0 at NV=0, 0.4 at 0.75, 0.8
(sporty) / 0.53 (slick) at NV=1, i.e. the highlight fades toward silhouettes.

### Params that set the overall gloss / strength (all on the `cs_custom_material_N` KV)
- `$phongboost` (spec strength where m1.g = 0) and `$phongalbedoboost` (where m1.g = 1).
- `$phongwarptexture`: **replace with our own** 2D texture -> full control of lobe shape per warp-index row
  (and colour). `$warpindex` = floor for the row index.
- `$fresnelrangestexture`: our own (x = N.V, y = same row index, only G used) -> fresnel curve per row.
- `$envmaptint` (default when unset: not checked; slick's VMT has it commented out), `$envmaplightscale`,
  `$envmapcontrast`, `$envmapsaturation`, `$envmaplightscaleminmax`.
- `$masks2` (unset on gloves): our own UV texture: A = 1 - sheen (A < 1 turns on the retro-reflective cloth lobe and
  disables the fresnel texture), B = envmap light-scale mask, R = hue-shift mask (x `$hueshiftamount`), G = unused here.
- `$metalness` (scales m1.b diffuse), `$rimlightboost/exponent/tint/albedo`.
- `$phongexponent`, `$phongfresnelranges` (VLG name): ignored by this combo.

Gap: the env-mask path. With `$basealphaenvmask 1` env should be multiplied by base alpha (composite base pass writes
`sat(detail.a*$detailenvboost)*AO` there, Q1), but the exact combo was not located among the scanned variants
(only the BASEALPHAPHONGMASK variant, where base alpha masks the phong term instead). Treat "base alpha = env mask" as
likely, unverified.


## Q3. CS2 csgo_customglove: roughness / metalness / sheen per pixel (wear 0)

Answered. Source: `glove_re/v7.glsl` (combo 7). NB: the uniform the renamer called `g_lightBinnerGpuSet` is really
`g_nOutputMode` (it selects the output exactly like F_OUTPUT_MODE in the vcompmat).

### Which texture channel is what
All per-layer inputs are blended with the layer weights `L1..L4` from `g_tLayerId` (cs2_glove_shader_re.md Q2c) and
sampled at the layer UV `uv*g_vUvScaleN + g_vUvOffsetN` (same as the albedo bake). Linear (no sRGB decode).
| texture | x | y | z | w |
|---|---|---|---|---|
| `g_tSurfaceNormalN` / `g_tSubstrateNormalN` | **roughness X** | normal (oct) | **roughness Y** | normal (oct) |
| `g_tSurfacePropertiesN` / `g_tSubstratePropertiesN` | AO | **metalness** | **cloth (sheen)** | height |
| `g_tPatternProperties` (F_PATTERN_PAINT only) | metalness | roughness | - | - |
Normal = octahedral from (w, y): `a = w + y - 1.0039, b = w - y, n = normalize(a, b, 1-|a|-|b|)`.
**Roughness is not in the Properties textures: it is the x/z of the Normal textures.** Two values = anisotropic
(X along tangent, Y along bitangent); `g_vSurface...`/`F_ANISOTROPIC_GLOSS` keep both.

### Outputs (render targets)
- mode 1 `g_tNormal`: rgb = (oct.x, oct.y, roughX), a = roughY
- mode 2 `g_tMetalness`: rgb = (0, metalness, cloth)
- mode 3 `g_tAmbientOcclusion`: AO
- mode 4 `g_tAnisoGloss`: rg = (roughX, roughY)
(each value goes through sRGB->linear before being written to an sRGB target, i.e. the stored texel is the value itself.)

### Formulas (exact; `S = Σ L_n g_tSurfacePropertiesN`, `Sn = Σ L_n g_tSurfaceNormalN`, `B = Σ L_n g_tSubstrate...`)
```
rS      = Sn.xz                                    // surface roughness (X, Y)
# F_PATTERN (pattern = tint, no paint): roughness contrast/brightness inside pattern coverage
cover   = Σ_i w[i]*g_bIdiPattern * pat.a                         // Q3b of cs2_glove_shader_re.md
mask    = g_fPatternPaintRespectsTintMask ? S_surfTex.a : max(S_surfTex.a, cover)   // _21712 (g_tSurfaceN.a = tint mask)
rS      = mix(rS, clamp((rS - 0.5 + PRCB.y) * PRCB.x + 0.5, 0, 1), cover * mask)   // PRCB = g_vPatternRoughnessContrastBrightness (contrast, brightness)
# F_PATTERN_PAINT: paint = patMask*pat.a*(respects ? mask : 1)
metalS  = mix(S.y, g_tPatternProperties.x, paint);  clothS = mix(S.z*(1-S.y), g_fPatternCloth, paint)
rS      = mix(rS, g_tPatternProperties.y, paint)
# otherwise
metalS  = S.y;   clothS = S.z * (1 - S.y)

# wear blend (Q4 of the albedo doc): hb = surface/substrate blend, edge = damage bevel, t = burnish, grime
rough   = mix(B_n.xz, mix(rS, rS.x*... bevel, edge), hb) * (1 + burnish*(mix(SubBurnRB, SurfBurnRB, b) - 1))
          # bevel rough = (rS.x, mix(rS.x, rS.y, DamageBevelAnisotropy)) * DamageBevelRoughnessBrightness
          # burnish factor = mix(1, mix(Σ g_fSubstrateBurnishingRoughnessBrightnessN, Σ g_fSurfaceBurnishingRoughnessBrightnessN, b), clamp(t))
grime   = (mix(smoothstep(SubGrimeMinMax,g), smoothstep(SurfGrimeMinMax,g), ...) * (1 - min(rough.x, rough.y)))
          -> mix(grime, max(grime, BurnishingGrime), clamp(t)) * Σ g_fGrimeTranslucencyN
rough   = mix(rough, rough.xx * Σ g_fGrimeRoughnessBrightnessN, grime)
metal   = mix(mix(B.y, mix(metalS, Σ DamageBevelMetalness, edge), hb), Σ BurnishingMetalness, clamp(t)) * (1 - grime)
cloth   = mix(mix(B.z*(1-B.y), mix(clothS, Σ DamageBevelCloth, edge), hb), Σ BurnishingCloth, clamp(t)) * (1 - metal)
```
### At wear 0 (what to bake)
`t = clamp(wear - 1 + highTouch)*... = 0` (no burnishing, the burnishing roughness/metal/cloth terms drop out),
`edge = 0`, `hb ~ 1` (substrate hidden), grime `g = 0` -> grime = 0 except layers whose `g_vSurfaceGrimeMinMaxN` has
x > y (reversed; then `grime = GrimeTranslucencyN * (1 - min(rough))`, see albedo doc Q4). So per pixel:
```python
# Ln: (H,W) layer weights; tex sampled at layer UVs, values 0..1 (linear)
Sn  = sum(L[n] * surface_normal[n]  for n)       # RGBA
S   = sum(L[n] * surface_props[n]   for n)
rx, ry = Sn[...,0], Sn[...,2]
if F_PATTERN and not F_PATTERN_PAINT:
    k = cover * mask
    rx = lerp(rx, clip((rx - .5 + brightness) * contrast + .5, 0, 1), k); ry likewise
metal = S[...,1]
cloth = S[...,2] * (1 - S[...,1])
if F_PATTERN_PAINT: metal = lerp(metal, PP[...,0], paint); cloth = lerp(cloth, PatternCloth, paint); rx = ry = lerp(rx, PP[...,1], paint)
grime = sum(L[n] * GrimeTranslucency[n] * (SurfGrimeMinMax[n].x > SurfGrimeMinMax[n].y) for n) * (1 - min(rx, ry))
rx, ry = lerp(rx, rx * sum(L[n]*GrimeRoughnessBrightness[n]), grime), lerp(ry, rx * sum(...), grime)
metal *= 1 - grime
cloth *= 1 - metal
```
`g_flSheenScale`, `g_fBurnishingCloth`, `g_fDamageBevelCloth`: the last two only matter with wear (burnish / bevel);
`g_flSheenScale` is **not a uniform of csgo_customglove** (not in combo 7) - it belongs to the final render material
(the kit vmat / glove render shader), scaling how strongly the `cloth` mask produces sheen at render time. Read it
from the kit vmat if present and multiply it into the baked cloth (default 1).


## Q4. Recommended CS2 -> CS:GO mapping and limits

Answered (design; not tested in game). Inputs per texel from Q3 at wear 0: `rx, ry, metal, cloth` (CS2 linear 0..1),
`rho = sqrt(rx*ry)` (or 0.5*(rx+ry); CS:GO has no anisotropy), CS2 AO `ao2 = S.x` if wanted.

### Textures we bake (glove UV layout, 1:1 with the composite, like the albedo / normal)
| texture | where it goes | content |
|---|---|---|
| `<kit>_m1mask` | mode-4 composite KV `$materialmask` | r,g,b encoding (T, M, W) per Q1: `b = W/3, g = (M/3)/(1-b), r = (T/3)/((1-g)(1-b))` with **T = metal** (albedo tint), **M = 1 - metal** (diffuse), **W = rho_row** (warp row, below) |
| `<kit>_specao` | mode-2 composite KV `$ao` | R = 255, G = 255*sqrt(specOcc) (specOcc = 1, or ao2), B = 0, A = 255 -> phong mask = specOcc |
| `<kit>_masks2` | `cs_custom_material_N` KV `$masks2` | R = 0 (no hue shift), G = 0, B = 255*(1 - envAmount), A = 255*(1 - sheen) |
| `madrillasense/glove_warp` (shared) | `cs_custom_material_N` `$phongwarptexture` | 256x256 RGB, row y = roughness index, x = N.H (below) |
| `madrillasense/glove_fresnel` (shared) | `cs_custom_material_N` `$fresnelrangestexture` | 256x256, x = N.V, y = same row index, G = fresnel |

### KeyValues
Mode-4 composite KV only (the KV that has `$masks1`):
```
"$materialmask"          "madrillasense/<kit>_m1mask"
"$detailphongalbedotint" "[0 3 0 0]"
"$detailmetalness"       "[0 0 3 0]"
"$detailwarpindex"       "[0 0 0 3]"
```
Mode-2 composite KV only (the KV that has `$bumpmap`; it already gets our normal map):
```
"$ao"                "madrillasense/<kit>_specao"
"$detailphongboost"  "[1000 1000 1000 1000]"    // sat(detail.a*boost) = 1 wherever detail.a > 0
"$detailgrunge"      "[0 0 0 0]"                // already set by clean_gloves
```
(For an exact 1 also set `$detail` on this KV to a 4-slice volume VTF with A = 255; optional.)
Mode-1 (base) KV: `$detailenvboost "[e e e e]"` (env strength through the base alpha, if the env-mask path holds, Q2 gap).
`cs_custom_material_N` (glove) KV:
```
"$phongwarptexture"       "madrillasense/glove_warp"
"$fresnelrangestexture"   "madrillasense/glove_fresnel"
"$masks2"                 "madrillasense/<kit>_masks2"
"$warpindex"              "0"
"$phongboost"             "<Kd>"     // dielectric highlight strength, start ~2 (stock sporty value)
"$phongalbedoboost"       "<Km>"     // metal highlight strength (tinted by albedo), start ~6-10
"$metalness"              "1"        // m1.b * 1 = diffuse = 1 - metal
"$envmaplightscale"       "1"
"$envmaplightscaleminmax" "[1000 1]" // light factor -> 0, so env = env * (1 - masks2.b)
"$envmaptint"             "[t t t]"  // global env level, start .3
```
Leave `$rimlight*`, `$bumpmap/$basetexture/$masks1` (composites) as they are.

### Warp texture (gloss)
Row index `y = (row+0.5)/256`, roughness of that row `rho_row = row/255`; composite writes `masks1.a = W` in 8 bit,
so put `W = rho` (quantised to 1/85 by the x3 encoding: row step 3). Lobe per row (Blinn-Phong matched to GGX):
```python
a  = max(rho, 0.03)**2;  n = 2/a**2 - 2              # Blinn exponent
row(NH) = clip(NH**n * (n+2)/(n_ref+2), 0, 1)        # n_ref = exponent at rho 0.25; peak clipped to 8 bit
```
Energy is normalised to rho 0.25 (sharper rows saturate at 1, rougher rows get dimmer). The x3 decoder means the
highest representable W is 1 (`b = 1/3`), so rows 0..255 are all reachable. Bilinear row blending is fine (rows vary smoothly).
### Fresnel texture
`G(NV, rho) = F0r + (max(1-rho, F0r) - F0r) * (1-NV)**5` with a relative `F0r = 0.5` (absolute level lives in
$phongboost / $phongalbedoboost; 8-bit cannot hold 0.04..1 with useful precision). Metals do not need a separate F0:
`m1.g` already switches to `$phongalbedoboost` and albedo-tinted spec+env. Note the fresnel texture also scales env.
### masks2
- `sheen = clip(cloth * g_flSheenScale, 0, 1)`; A = 1 - sheen. CS:GO's "sheen" is `5*sat(V.L)*NV^4` (back-scatter,
  brightest facing the camera with the light behind it) blended into the phong lobe, and it switches the fresnel to 1;
  CS2's cloth sheen is a grazing-angle lobe. Use a reduced amount (e.g. `0.5*cloth`) and judge in game.
- `envAmount = (1-rho)**2 * lerp(0.15, 1, metal)` (cubemap is never blurred, so fade it with roughness); B = 1 - envAmount.

### Limits
- Composite RT is 8-bit and 512 px by default (glove_composite_size_re.md); masks1 G/B/A get 85 levels via the x3 encoding.
- One Blinn-Phong-ish lobe per light from a LUT; no GGX tail, no anisotropy (rx/ry collapsed), no multi-scatter.
- Env reflection is an un-blurred cubemap; roughness only fades it (masks2.b), cannot blur it.
- Fresnel is per roughness row, not per metalness; metal F0 colour comes only from the albedo tint (`m1.g`).
- Sheen shape differs (back-scatter vs grazing); masks2.a < 1 also disables the fresnel curve for that texel.
- Env mask through base alpha (`$basealphaenvmask`) is unverified (Q2 gap); the masks2.b route does not depend on it.
- The `cs_custom_material_` KV is shared per glove material; identify gloves by `arms/glove_` / `customization/glove_`
  paths in its `$bumpmap`/`$fresnelrangestexture` so weapons are untouched. `$masks2`, `$phongwarptexture`,
  `$fresnelrangestexture` must be 2D VTFs (BGRA8888/BGR888, no sRGB flag, clamp addressing recommended for the LUTs).

