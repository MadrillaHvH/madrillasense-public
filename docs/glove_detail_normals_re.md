# Glove composite: detail normals / grunge RE (customcharacter)

## Q1. How the customcharacter composite uses $detail / $detailnormal

Answered. Source: `customcharacter_ps30.vcs` from `platform/platform_pak01_dir.vpk` (shaders are in the
*platform* VPK, not csgo/pak01). VCS v6, 640 static combos / 1 dynamic, 60 unique LZMA blobs. Bytecode
disassembled with `d3dcompiler_47!D3DDisassemble`; **the CTAB is not stripped**, so constant/sampler names
are real. Scripts: scratchpad `vpk.py` (VPK reader), `vcs.py` (blob + ps_3_0 extractor), `dis.py`,
`vtf.py` (VTF decoder); output in scratchpad `ps/ps_NNNN.asm`.

### Combos
PS static combos (stdshader_dx9 strings): `GENERATEBASETEXTURE`, `GENERATENORMAL`, `GENERATEMASKS1`,
`CHEAPFILTERING`, `USEPATTERN` (`bPattern + bHasCustomPaint + 2*bHasAlloverPaint`). The low 3 bits of
the combo index are exactly `$compositemode` = 1 base / 2 normal / 4 masks1 (matches the client's
SCompositeTextureInfo param ids 0/2/4 -> modes 1/2/4). Simplest variants: combo 1 = `ps/ps_0001.asm`
(basetexture), combo 2 = `ps/ps_0002.asm` (normal), combo 4 = `ps/ps_0003.asm` (masks1).

### Samplers / textures (normal pass, combo 2)
| reg | name | VMT param | type |
|---|---|---|---|
| s0 | NormalMapSampler | `$bumpmap` (glove model normal, see Q2) | 2D |
| s9 | MaterialMaskSampler | `$materialmask` | 2D |
| s10 | AOSampler | `$ao` | 2D |
| s11 | GrungeSampler | `$grunge` | **volume, 4 slices** |
| s12 | DetailSampler | `$detail` | **volume, 4 slices** |
| s13 | DetailNormalSampler | `$detailnormal` | **volume, 4 slices** |

Every `$detail*`, `$detailnormal`, `$grunge` VTF is 512x512 **depth 4** (VTF 7.5, header word @63 = 4).
One slice per surface: sampled at z = 0, 0.375, 0.625, 1.0 (slices 0..3).

### Surface selection (all passes)
`m = tex2D($materialmask, uv)`; every per-surface vec4 param `P` and every slice sample `S` is blended
`lerp(lerp(lerp(P.x, P.y, m.r), P.z, m.g), P.w, m.b)` -> surface 0 = default (mask RGB black),
surface 1 = mask R, surface 2 = mask G, surface 3 = mask B. Slice k is tiled with `uv * $detailscale[k]`
(c108; same scale for $detail and $detailnormal). Mask alpha is the palette index (base pass only).

### $detailnormal packing (BGRA8888 or DXT5, 4 slices)
Two independent 2-channel tangent-space XY perturbations, no Z:
- **RG** = detail normal XY for the undamaged surface
- **BA** = detail normal XY for the damaged/worn surface
both decoded `*2-1`. Measured: sporty/slick detailnormal R,G,B,A all mean 127-128 (neutral = 128).

### Normal pass math (combo 2, `$compositemode 2`)
```
N    = tex2D($bumpmap, uv).xyz*2-1                 // the glove model's own normal
d    = lerp(DN.rg, DN.ba, wear)*2-1                // DN = blended detailnormal slices
N.xy += d * DetailNormalDepth[surface]             // c39 = $detailnormaldepth
N.xy += wear * edgeGrad * DamageNormalEdgeDepth    // c40, grunge-gradient loop
out.rgb = normalize(N)*0.5+0.5                     // N.z only from $bumpmap
out.a  = spec mask: (detail.a*$detailphongboost, detail.r*$damagedetailphongboost,
         $weardetailphongboost, $damageedgephongboost, $detailgrungefactor) * ao.g^2
wear = smoothstep(lo, hi, sat(pow(ao.r, curvpow)*ao.a*grunge.a + pow(ao.r,curvpow)*curvboost) * $wearprogress)
       lo/hi = $damagelevels{surface}.xy
```
So **the model's own normal map IS combined inside the composite** (detail is added onto `$bumpmap`'s XY,
Z kept); the glove's model material then just uses the composited `$bumpmap` as a normal map.

### $detail packing (DXT5, 4 slices)
- G: albedo detail of the undamaged surface; base pass `col = d*x + 2*d*x^2*(1-d)` -> **G = 255 is identity**
- R: albedo detail of the damaged surface (same formula, chosen by wear)
- B: damage-shape threshold (only active when wear > 0); also multiplies damage-edge spec in the normal pass
- A: spec (phong) mask for the normal pass alpha (`* $detailphongboost`)
Masks1 pass (combo 4) ignores detail entirely: `out.r = $masks1.r`, `out.g/b/a` = per-surface
`$detailphongalbedotint` / `$detailmetalness` / `$detailwarpindex`.


## Q2. Injecting a full UV-space tangent-space normal map

Answered. **Use `$bumpmap`, not `$detailnormal`.**

Evidence:
- stdshader_dx9 `CustomCharacter` draw (`sub_1002A5B0` in a headless IDB of a copy, scratchpad `ss/`):
  sampler bindings `s0=$BUMPMAP, s1=$MASKS1, s9=$MATERIALMASK, s10=$AO, s11=$GRUNGE, s12=$DETAIL,
  s13=$DETAILNORMAL, s14=$PATTERN, s15=$NOISE` (param-info structs, 24 bytes, index dword at +20).
- client `CCSClothingVisualsDataProcessor` KV builder `sub_104075F0(this, compositeMode)` (scratchpad `cl2/`,
  copy of the earlier client IDB): for mode 2 it writes `$bumpmap` = the glove model material's `$bumpmap`
  path (stored at processor+98); for every mode it writes `$wearprogress` = item wear (+1400) and `$flipfixup`.
  `CreateCustomClothingMaterials` only adds the mode-2 composite when the model material has `$bumpmap`.
- Normal pass (Q1): `out = normalize(bump.xy + depth*detail.xy + wear*edge, bump.z)`. With depth 0 and
  wear 0 the output is exactly `normalize($bumpmap)` sampled at the composite UV (`v0` = mesh UV 0..1).

### KeyValues (on the compositing_material_N KV, in the CreateMaterial hook, i.e. after the client wrote it)
```
"$bumpmap"            "madrillasense/<glove>_normal"   // our 2D UV-space normal map (path w/o .vtf)
"$detailnormaldepth"  "[0 0 0 0]"                      // kills the tiled detail normal (all 4 surfaces)
"$damagenormaledgedepth" "[0 0 0 0]"                   // kills the wear-edge bevel (also 0 via wear=0)
"$wearprogress"       "0"                              // see Q3; makes wear=0 so DN.ba / edges never apply
```
`$bumpmap` is only sampled by the normal pass (base and masks1 passes have no s0), so it can be set on all
three composite KVs unconditionally. `$detailnormal` / `$detailscale` can stay as they are (unused at depth 0).
Our map REPLACES the glove's own normal entirely, so bake the model's own normal detail into it.

### Our VTF
- 2D, depth 1, 1 frame, 2048x2048 (any size; sampled bilinear at UV). Format BGRA8888 (what
  `glove_tint.cpp WriteVtf` already writes) or DXT1/DXT5. **Linear, no SRGB flag** (shader decodes `*2-1`).
- Channels: **R = X, G = Y, B = Z** of the unit tangent-space normal, `c = n*0.5+0.5` (flat = 128,128,255).
  Alpha unused by this path (composite alpha = spec mask from `$detail.a`, `$ao.g`, phong-boost params).
- Same tangent convention as the stock glove `$bumpmap` (Source = DirectX-style, green = -Y). If lighting
  looks inverted vertically, flip G.
- Z must be present (the pass keeps N.z from `$bumpmap`; it does not reconstruct Z).
- Mips: composite is rendered to `_rt_CustomMaterialN` at the composite size (512 in-game by default, see
  glove_composite_size_re.md), so a 2048 source is minified; NOMIP is fine but a mip chain avoids aliasing.

### $detail neutral values (only if you also want its albedo/spec texture gone)
`$detail` must be a 4-slice volume (sampler3D). Neutral per channel: **R=255, G=255, B=0, A=any**
(G=255 is identity in the base pass; R only used with wear; B only with wear; A = spec mask, keep or
set 0 with `$detailphongboost "[0 0 0 0]"`). Simpler: leave `$detail` alone — at wear 0 only G (albedo
darkening pattern) and A (spec) show; to drop the G pattern without a new texture there is no scalar knob.

### Alternative (not recommended): via $detailnormal
Needs a 4-slice volume VTF with RG = BA = our normal XY in each slice, `$detailscale "[1 1 1 1]"`,
`$detailnormaldepth "[1 1 1 1]"`. It only ADDS XY onto the stock `$bumpmap` (Z from the stock map), so it
cannot replace the base normal; the `$bumpmap` route is strictly simpler.


## Q3. Params to neutralize for a clean factory-new look

Answered. Register -> VMT param map from the CustomCharacter draw (`SetPixelShaderConstant(reg, param)`
calls in `sub_1002A5B0`), checked against the CTAB names:

| reg | CTAB name | VMT param |
|---|---|---|
| c39 | g_vDetailNormalDepth | `$detailnormaldepth` |
| c40 | g_vDamageNormalEdgeDepth | `$damagenormaledgedepth` |
| c41/c42 | g_vDamageLevels0_1 / 2_3 | `$damagelevels1..4` (xy each) |
| c46.x | g_vWearProgress_PatternParams.x | `pow($wearprogress, $wearexponent)` (InitParams defaults 0 and 1) |
| c55 | g_vWearBleaching | `$grime` |
| c60 / c61 | g_vCurvatureWearBoost / Power | `$curvaturewearboost` / `$curvaturewearpower` |
| c62 | g_vDamageDetailSaturation | `$damagedetailsaturation` |
| c63 | g_vDamageBleaching | `$damagegrunge` |
| c90 | g_vDetailGrungeFactor | `$detailgrunge` |
| c92 | g_vDamageBrightness | `$damagedetailbrightnessadjustment` |
| c93 | g_vGrungeMax | `$grungemax` |
| c94 / c95 | g_vGrimeSaturation / Brightness | `$grimesaturation` / `$grimebrightnessadjustment` |
| c32,c100,c56,c58 | spec boosts | `$detailphongboost`, `$damagedetailphongboost`, `$weardetailphongboost`, `$damageedgephongboost` |

`$weargrunge` and `$detailgrungefactor` are **not shader params** (ignored; the VMTs' `$detailgrungefactor`
is dead, the live one is `$detailgrunge`).

What each dirt term needs to vanish (base pass `ps_0001`, normal pass `ps_0002`), `wp = c46.x`:
- **Wear/damage** `wear = smoothstep over sat((w*wp - lo)/(hi-lo))`: 0 when `wp = 0` (needs hi > lo; never set a
  `$damagelevelsN` to equal values -> divide by 0). Drives damage albedo (detail R), damage saturation/brightness,
  detail-B damage shapes, edge bevel normals, wear/damage spec boosts.
- **Grunge tint** `col += $detailgrunge*(1+wp*$detailgrunge)*(4*grunge.rgb*col - col)`: needs `$detailgrunge 0`.
  This is the one that is **active even at wear 0** (sporty uses `[0 .05 .1 .1]`). Also greys the normal-pass
  spec alpha by grunge luminance with factor `sat($detailgrunge + wp)`.
- **Grime/bleach** `col += lerp(ao.b*wp*$grime, $damagegrunge, damage)*(grimeColor*detail.g - col)`: 0 at wp=0;
  zero `$grime` and `$damagegrunge` anyway.
- **Grunge max (cavity dirt)** `$grungemax * smoothstep(((1-ao.g^2*ao.r)*wp - 0.45)*3.33)`: 0 at wp=0.
- **Curvature wear**: only enters through `w*wp`.
- `$grimesaturation` / `$grimebrightnessadjustment` only shape grimeColor; neutral = 0 (brightness is `1+x`).
- Not dirt (inherent, keep): `$ao` darkening `lerp(col^2, col, ao.g)`-style term and the `$noise` blend.

### KeyValues (set in the CreateMaterial hook; the client writes `$wearprogress` = item wear before it)
```
"$wearprogress"        "0"
"$wearexponent"        "1"              // pow(0,0)=1 would mean full wear if it were 0
"$detailgrunge"        "[0 0 0 0]"      // the always-on grunge tint
"$grime"               "[0 0 0 0]"
"$damagegrunge"        "[0 0 0 0]"
"$grungemax"           "[0 0 0 0]"
"$curvaturewearboost"  "[0 0 0 0]"
"$damagenormaledgedepth" "[0 0 0 0]"
"$grimesaturation"     "[0 0 0 0]"
"$grimebrightnessadjustment" "[0 0 0 0]"
```
Leave `$damagelevels1..4`, `$curvaturewearpower` and `$grunge` as they are (inert at wp=0; equal damage
levels would divide by zero). With `$wearprogress 0` + `$detailgrunge 0` the composite is exactly
"palette/pattern * detail.G albedo * AO", normal = `$bumpmap` (+ detail normals unless depth 0).

