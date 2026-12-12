# CS2 custom glove shader RE (albedo)

Source: CS2 shaders decompiled from VPK with Source2Viewer-CLI (VRF 20.1, spirv-cross). Static only.

## Q1. Which shader bakes the glove albedo

**In game the albedo is baked by `csgo_customglove.vfx`** ("Multilayer textile compositing shader for gloves"), not by the preview shader.

- Kit composite `gloves/paints/volatile_02/<kit>.vcompmat_c` has container `paint` = the kit vmat
  (`items/assets/paintkits/volatile_02/<kit>.vmat`, shader `csgo_customglove_preview.vfx`) and container
  `paint_compositor` = `workshop/paintkits/templates/glove_compositor.vmat` (shader **`csgo_customglove.vfx`**,
  `F_BACKWARDS_COMPATIBILITY 1`, `F_ANISOTROPIC_GLOSS 1`, `F_CLOTH_SHADING 1`).
- It runs `COMP_MAT_PROPERTY_MUTATOR_GENERATE_TEXTURE` for `g_tColor`, `g_tMetalness`, `g_tNormal`,
  `g_tAmbientOcclusion`, `g_tAnisoGloss` at 2048x2048, each starting from `paint_compositor`, setting `F_OUTPUT_MODE`
  (0 = Albedo for `g_tColor`), copying `F_PATTERN / F_PATTERN_PAINT / F_PUFFY_PAINT / F_TINT_ID` from the paint
  (forced to 0 when the paint does not have them = 1), then `COPY_MATCHING_KEYS` from `paint` (so every
  `g_v*/g_f*/g_b*/g_t*` of the kit vmat is used verbatim), `g_flWearAmount -> g_fWearProgress`, and `g_bFlipFixup`
  for the left hand.
- So the preview shader is just the editor/preview of the same parameter set; the bake is a full-screen UV-space pass of
  `csgo_customglove.vfx` (VS passes the mesh UV as `input_0.xy`).

Files (`game/csgo/shaders_vulkan_dir.vpk`, NOT pak01): `shaders/vfx/csgo_customglove_vulkan_50_{features,vs,ps}.vcs`,
`shaders/vfx/csgo_customglove_preview_vulkan_50_{features,vs,ps,psrs}.vcs`.

PS static combos: `S_BACKWARDS_COMPATIBILITY` (x1), `S_ANISOTROPIC_GLOSS` (x2), `S_TINT_ID` (x4); existing ids
0,1,2,3,5,7 -> bytecode 0,1,2,1,3,3. **The in-game bake for F_TINT_ID kits is combo 7 (bytecode 3, 92156-byte SPIR-V)**;
F_PATTERN, F_PATTERN_PAINT, F_PUFFY_PAINT, F_OUTPUT_MODE are *not* static combos, they are uniforms
(`g_bPattern`, `g_bPatternPaintLayer`, `g_bPatternPaintEmboss`, `g_nOutputMode`). Combo 5 = same code without aniso.

How it was decompiled (VRF CLI `-d` only emits combo 0, the Source1-layout one, useless here):
- the static-combo blobs in the .vcs are zstd frames using Valve's 64 KiB dictionary (copied out of
  Source2Viewer-CLI.exe at the `37 A4 30 EC 62 F3 5D 25` magic), decompressed with Python 3.14 `compression.zstd`;
  SPIR-V starts at byte 8 of each frame;
- decompiled with the shipped `spirv-cross.dll` (C API, GLSL 460, `EMIT_UNIFORM_BUFFER_AS_PLAIN_UNIFORMS`);
- names restored from `m_staticComboData[i].m_allVars.m_indexAndRegisterOffsetArray`
  (`v>>16 & 0xfff` = variable index, `v & 0xffff` = cbuffer offset in floats / texture binding-30 / sampler binding-14),
  checked against VRF's own named output for combo 0 (identical).
- Scratch: `.../15709c9c-.../scratchpad/glove_re/v7.glsl` (named combo-7 code), helpers `vcs_spv.py`, `spvc.py`, `rename.py`.

## Q2. Tint ids and textile colour

All maths in **linear** space: `g_tSurfaceN`/`g_tSubstrateN`/`g_tGrimeN`/`g_tPattern` rgb are `SrgbRead(true)`,
`g_vIdNColor` has `Expression(SrgbGammaToLinear(this))` (so the vmat rgb is sRGB gamma, linearised before use; the
4th component goes through the same call but alpha is normally untouched by it), `g_tTintId` / `g_tLayerId` are linear.
The final albedo is written linear and the target texture is sRGB (see the end of this section).

### 2a. Tint id lookup (exact)

```glsl
// 3x3 point-sampled neighbourhood, _1555 = offsets (-1..1, -1..1) in texels
vec4 t = texture(sampler2D(g_tTintId, g_sPoint), uv + _1555[k] * texel);
int id = int(ceil(t.x * 7.0));          // 0..7  -> CS2 id 1..8
```
So **id = ceil(R * 7) + 1** with R in 0..1 (R = 0 -> id 1, 0 < R <= 1/7 -> id 2, ... ). The 9 one-hot samples are filtered
per id: if centre == up == down or centre == left == right the weight is the centre one-hot, else
`0.5*centre + 0.09375*(edge neighbours) + 0.03125*(corners)` (anti-aliasing at id borders). Weights `w[id]` (`_5271`).
(`port_cs2_gloves.py` uses `rint(R*7/255)+1`; identical for the authored values 0,36,73,...,255, `ceil` differs only for
in-between values.)

### 2b. Id colour (exact)

```glsl
vec4 sum = Σ_i vec4(g_vIdiColor.rgb * g_vIdiColor.a, g_vIdiColor.a) * w[i];   // premultiplied by .a
tint = sum.a > 0 ? vec4(sum.rgb / sum.a, sum.a) : vec4(1,1,1, 0);
```
=> per id: **tint.rgb = linear(g_vIdNColor.rgb), tint strength T = g_vIdNColor.a** (0 = untouched textile).

### 2c. Layer weights

`g_tLayerId` rgb -> 4 layers: `L = (r, g, b, max(0, 1-(r+g+b))) / (r+g+b + max(0,1-(r+g+b)))`
(red = layer 1, green = 2, blue = 3, black = 4). Every per-layer texture and constant is the L-weighted sum
(textures sampled at layer UV `uv * g_vUvScaleN + g_vUvOffsetN`).

### 2d. How the tint is applied to the textile (exact; this is NOT multiply/overlay)

For the surface (S = Σ L_n * g_tSurfaceN(uvN), rgba; `.a` = surface **tint mask**), M_surf = Σ L_n * g_mSurfaceColorAdjustN,
P = Σ L_n * g_tSurfacePropertiesN (P.y = metalness):

```glsl
vec3  A   = (vec4(S.rgb,1) * M_surf).xyz;                         // colour-corrected textile (see 2e)
float Lt  = dot(tint.rgb, vec3(0.2125, 0.7154, 0.0721));           // tint luminance (Rec.709)
float sat = max3(tint.rgb)==0 ? 0 : (max3 - min3) / max3;          // HSV saturation of the tint
float Y   = max(dot(A, vec3(0.30, 0.59, 0.11)), 0.001);            // textile luma
vec3 tinted = A;
if (Lt > 0) {
    vec3 d   = normalize(tint.rgb) - 0.577;                        // direction away from grey
    vec3 hue = clamp(normalize(d) * 2.0 + 1.0, 0, 1);              // fully saturated hue of the tint
    float k  = min(max(1.0 + 4.0*(Lt - 0.5), mix(0.03,0.134,P.y)/Y), mix(0.90,0.98,P.y)/Y);
    vec3 lumPart = A * mix(1.0, k, T);                              // brightness: textile scaled toward tint luma
    vec3 huePart = hue * (Lt / dot(hue, vec3(0.2125,0.7154,0.0721)));// pure hue at the tint's luminance
    float h  = clamp(sat * pow(abs(dot(d, vec3(0.577))), 0.2), 0, 1) * T;
    tinted = mix(lumPart, huePart, h);
}
mask   = g_fPatternPaintRespectsTintMask ? S.a : max(S.a, patternCoverage);   // patternCoverage = 0 without pattern, see Q3
albedoSurface = mix(S.rgb, tinted, mask);       // NB: outside the tint mask the RAW texture is used (no colour adjust)
```
Decompiled (combo 7, no-pattern branch):
```glsl
float _12835 = dot(_21709.xyz, vec3(0.2125, 0.7154, 0.0721));
float _23052 = max(dot(_11580.xyz, vec3(0.30, 0.59, 0.11)), 0.001);
vec3 _22572 = normalize(_21709.xyz).xyz - vec3(0.577);
vec3 _7057 = clamp((normalize(_22572) * 2.0) + vec3(1.0), vec3(0.0), vec3(1.0)).xyz;
_16611 = mix((_18226 * mix(1.0, min(max(1.0 + (4.0 * (_12835 - 0.5)), mix(0.03, 0.134, _16973) / _23052),
              mix(0.9, 0.98, _16973) / _23052), _21709.w)).xyz,
             _7057 * (_12835 / dot(_7057, lum709)), vec3(clamp(_20940 * pow(abs(dot(_22572, vec3(0.577))), 0.2), 0.0, 1.0) * _21709.w));
_19312 = mix(_6616.xyz, _16611, vec3(_21710));      // _21710 = respectsTintMask ? S.a : max(S.a, 0)
```
Reading: the tint is a *recolour*. Luminance: the textile is scaled by `1 + 4(Lt-0.5)` (Lt = 0.5 -> unchanged,
Lt = 0.25 -> x0 i.e. clamped to luma 0.03, Lt = 0.75 -> x2), clamped so the textile luma stays inside
[0.03, 0.90] (dielectric). Chroma: blended toward the tint's pure hue at the tint's luminance by
`sat * |cos(angle to grey) - 0.999|^0.2` (about 0.84*sat for primary colours, 0 for greys). Grey tints therefore
only change brightness and keep the textile's own colour.

**Substrate** (exposed under damage/height blend): identical function with `Sub = Σ L_n g_tSubstrateN`,
`M_sub = g_mSubstrateColorAdjustN`, strength `T * Σ L_n g_fSubstrateCompositeColorTranslucencyN`, metalness `Σ g_tSubstratePropertiesN.y`,
mask `respects ? Sub.a : max(Sub.a, patternCoverage)`. With a pattern, the substrate tint uses the pattern sampled with
mip bias `g_fSubstratePatternMipBias` (blurred). Damage-bevel colour uses `g_mDamageColorAdjustN` with the same function
and the surface tint (`_6651` is the substrate strength, `_14615` the surface strength).

### 2e. Colour-adjust matrices

`g_mSurfaceColorAdjustN = MatrixColorTint2(g_vSurfaceColorTintN, 1) * MatrixColorCorrect2(float3(g_fSurfaceColorContrastN,
g_fSurfaceColorSaturationN, g_fSurfaceColorBrightnessN), TextureAverageColor(g_tSurfaceN))` (CPU-side material expression;
same pattern for Substrate / Damage / Burnishing with their own tint+CSB and the texture average of g_tSurfaceN or g_tSubstrateN).
Applied as row-vector `vec4(rgb,1) * M`. Exact matrix contents: see 2f.

### 2f. MatrixColorCorrect2 / MatrixColorTint2 (measured by calling the real functions)

Both live in `game/bin/win64/materialsystem2.dll` (expression-VM table in .rdata: `{name, argc, fn}`;
MatrixColorCorrect2 VM op `0x18009c090` -> helper `0x180081260(mat4* out, float contrast, float saturation,
float brightness, float4* avg)`; MatrixColorTint2 op `0x18009c3c0` -> helper `0x1800818d0(mat4* out, float3* tint,
float amount, float 2.0)`; image base 0x180000000). The DLL loads fine in a 64-bit Python with
`os.add_dll_directory(<game/bin/win64>)` + `LoadLibraryExW(..., 0x1100)`, and the helpers can be called with ctypes
(script: `.../15709c9c-.../scratchpad/callms.py`). Matrices are affine; output channel j = dot((r,g,b,1), row_j)
(rows as printed below), which is what the shader's `vec4(rgb,1) * mat4` does.

**MatrixColorCorrect2(float3(contrast, saturation, brightness), avg)** (exact, fits every probe):
```
x  = contrast * (c - avg) + avg              // contrast pivots on the texture's average colour (per channel)
x  = saturation * x + (1 - saturation) * dot(x, W),   W = (0.0803, 0.9104, 0.0092)   // measured luma weights
c' = brightness * x                           // brightness is a plain multiplier (1 = identity, 0 = black,
                                              // negative values -> black after the final saturate)
```
Probes: (2,1,1, avg .5) -> rows (2,0,0,-0.5)...; (2,0,2, avg .5) -> every row (0.3213, 3.6417, 0.0370, -1.0).

**MatrixColorTint2(tint, 1)**: identity for white AND for any neutral grey (0.5,0.5,0.5); otherwise an affine
hue-shift that is *not* a per-channel multiply and has a constant term, e.g.
```
tint (1,.5,.25):  rows (0.2651,0.1707,0.0017,0.6492) (0.0151,0.4207,0.0017,0.2742) (0.0151,0.1707,0.2517,0.0867)
tint (2,1,.5):    same 3x3, offset doubled (1.2983, 0.5483, 0.1733)
tint (.867,.729,.584) (burnish tint 1 of wave_blue): (0.6919,0.2000,0.0020,0.1200) (0.0176,0.8742,0.0020,0.0753) (0.0176,0.2000,0.6762,0.0280)
```
Closed form not derived (it normalises the tint, builds a rotation and uses a pow); for an exact port call the DLL
helper (it only needs CS2 installed, which the port script already requires) or skip it when the tint is white/grey,
which is the case for every `g_vSurfaceColorTintN` / `g_vSubstrateColorTintN` in wave_blue.
Final per-layer adjust: `M = MatrixMultiply(Tint2(tint,1), CC2(csb, TextureAverageColor(tex)))` — assumed to apply
CC2 first, then the tint (column-vector order; only matters when both are non-identity). `TextureAverageColor` =
average texel of the compiled texture (presumably in the linear/sRGB-decoded space the shader samples in; not verified).

### 2g. Output

`F_OUTPUT_MODE 0`: albedo written as linear rgb into the `g_tColor` render target (the generated texture is sRGB, i.e.
the stored texel = linear->sRGB of the result). For a CS:GO `$basetexture` (gamma) port convert the final linear colour
with the standard sRGB OETF.

## Q3. Pattern UV transform and pattern compositing

### 3a. UV transform (exact, VS of csgo_customglove combo S_BACKWARDS_COMPATIBILITY=1)

Material expressions (CPU side, from the .vcs):
```
v0 = g_fPatternTexCoordRotation*3.1415927/180;  v1 = cos(v0);  v2 = sin(v0);
g_vPatternTexCoordXform0 = float4(v1*Scale.x, -v2*Scale.y, 0, Center.x+Offset.x + v2*Center.y - v1*Center.x)
g_vPatternTexCoordXform1 = float4(v2*Scale.x,  v1*Scale.y, 0, Center.y+Offset.y - (v2*Center.x + v1*Center.y))
```
VS (decompiled, named):
```glsl
uv = TEXCOORD0;  if (g_bFlipFixup != 0) uv.x = -uv.x;            // left hand mirror (set by the vcompmat)
patUV = vec2(dot(uv, X0.xy) + X0.w, dot(uv, X1.xy) + X1.w);
patDistort = vec2(g_fPatternNormalDistortion*0.1) * g_vPatternTexCoordScale;   // Expression(this*.1)
```
In closed form (s = Scale, c = Center, o = Offset, theta = rotation in **degrees**; the standard 2D rotation matrix
is applied to the *sampling* coordinates (u,v), so the pattern image itself appears rotated by -theta in UV space):
```
q      = (u*s.x, v*s.y)                       // scale about the UV origin (NOT about the centre)
patUV  = R(theta) * (q - c) + c + o,   R = [[cos,-sin],[sin,cos]]
```
i.e. `patUV.x = cos*s.x*u - sin*s.y*v + (c.x + o.x) - cos*c.x + sin*c.y`,
     `patUV.y = sin*s.x*u + cos*s.y*v + (c.y + o.y) - sin*c.x - cos*c.y`.
With rotation 0: `patUV = uv*Scale + Offset` (Center cancels). Sampler is wrap (`g_sTrilinearWrap`). The PS then samples
`g_tPattern` at `patUV - patDistort * surfaceNormal.xy` (small normal-based wobble: 0.0214*3 = 0.064 * normal.xy for
wave_blue; a flat port can ignore it). Mesh UV convention is D3D (v down), same as CS:GO.

### 3b. Pattern coverage (exact)

```glsl
float patMask  = Σ_i w[i] * float(g_bIdiPattern != 0);      // _13155, which tint ids receive the pattern
vec4  pat      = texture(g_tPattern, patUV);                 // rgb sRGB->linear, a = translucency (linear)
float cover    = patMask * pat.a;                            // _14946
```
(`F_PUFFY_PAINT` only: `pat.a = smoothstep(thr, thr+0.04, a)` with `g_fPatternTranslucencyThreshold`.)

### 3c. F_PATTERN without F_PATTERN_PAINT (e.g. glove_specialist_wave_blue): pattern = tint colour (exact)

```glsl
// _21709 = id tint (rgb, a = strength T) from Q2b
float f      = tint.a > 0 ? clamp(pat.a / tint.a, 0, 1) : 1.0;
vec3  tintRgb = mix(tint.rgb, pat.rgb, f * cover);            // _19715
float tintT   = max(tint.a, pat.a * cover);                   // _14615
mask          = g_fPatternPaintRespectsTintMask ? S.a : max(S.a, cover);
albedoSurface = mix(S.rgb, Recolour(A, tintRgb, tintT, metalness), mask);   // Recolour = Q2d
```
Decompiled:
```glsl
float _14946 = _13155 * _24878.w;
_19629 = (_21709.w > 0.0) ? clamp(_24878.w / _21709.w, 0.0, 1.0) : float(_21709.w == 0.0);
vec3 _19715 = mix(_21709.xyz, _24878.xyz, vec3(_19629 * _14946));
float _14615 = max(_21709.w, _24878.w * _14946);
_21712 = G.g_fPatternPaintRespectsTintMask != 0 ? _6617.w : max(_6617.w, _14946);
vec3 _19314 = mix(_6617.xyz, _16614 /*Recolour*/, vec3(_21712));
```
So: **the pattern rgb is used as the tint colour** (it replaces the id colour where the pattern is opaque, on ids with
`g_bIdNPattern`), and goes through the same luminance+hue recolour of the textile as an id colour — it is not pasted
as-is. Pattern alpha = how much it replaces the id colour (and raises the tint strength to at least alpha).
For an opaque pattern on an id with strength 1: `tintRgb = pat.rgb`, `T = 1`.
`g_fPatternPaintRespectsTintMask = 0` (the usual case): inside pattern coverage the tint is applied even where the
textile's own tint mask (`g_tSurfaceN.a`) is 0; `= 1`: the pattern only tints where the textile tint mask allows.
Substrate gets the same with a mip-biased (blurred) pattern sample (`g_fSubstratePatternMipBias`) and strength
`max(tint.a, patBlur.a*cover) * g_fSubstrateCompositeColorTranslucencyN`, blend factor `max(tint.a==0, patBlur.a)*cover`.
`g_vPatternRoughnessContrastBrightness` only changes roughness.

### 3d. F_PATTERN_PAINT kits (pattern painted on top)

`g_bPatternPaintLayer` (F_PATTERN_PAINT = 1) uses the other branch: the id-tinted textile (Q2d with the plain id tint)
is computed first, then
```glsl
float paint = patMask * pat.a * (g_fPatternPaintRespectsTintMask ? mask : 1.0);   // _8186
albedoSurface = mix(albedoSurface, pat.rgb, paint);                               // direct paint, pattern rgb as colour
```
plus `g_tPatternProperties` metalness/roughness, `g_fPatternCloth`, and F_PUFFY_PAINT emboss. Here the pattern colour IS
pasted as-is.

## Q4. Other albedo-relevant terms (grime, burnishing, substrate)

Final albedo (`g_nOutputMode == 0`, decompiled, names from the layer-4 accumulators):
```glsl
// hb   = _17421 surface(1)/substrate(0) height blend, edge = _10874 damage-bevel edge, b = _22419
// t    = _8519  burnish amount, grime = _13440
vec3 sub   = mix(subTinted /*_17355*/, subBurnished /*_17356*/, smoothstep(SubstrateBurnishingMinMax, t));   // _9818
vec3 surfB = smoothstep(SurfaceBurnishingMinMax, t);                                                          // _12925
_6805 = vec4(mix(mix(sub,
                     mix(mix(surfTinted /*_13150*/, surfBurnished /*_16322*/, surfB),
                         mix(mix(damageTinted, damageBurnished, surfB), sub, vec3(DamageBevelBlendToSubstrate * (1.0 - b))),
                         vec3(edge)),
                     vec3(hb)),
                 grimeRgb /*Σ L_n g_tGrimeN(uv*g_fGrimeUvScaleN)*/, vec3(grime)), 1.0);
```
with (objProps = `g_tObjectProperties`: x AO, y curvature, z high-touch mask; wear = `g_fWearProgress` = econ wear float):
```
D      = 2 - mix(DamageMinMax.x, DamageMinMax.y, wear) - damageTex - curvature - substrateHeight
hb     = smoothstep(-soft, soft, D*(surfH-subH)/soft),   soft = g_fDamageHeightBlendSoftness
t      = clamp(wear - 1 + highTouch, 0, 1) * (max(min(surfH, clamp(D,0,1)), subH) + wear)
g      = max(min(surfH,clamp(D)),subH) * AO * ... * 2*wear                     // grime driver (_11266)
grime  = mix(smoothstep(SubstrateGrimeMinMax, g), smoothstep(SurfaceGrimeMinMax, g), mix(hb, 1-edge, BlendToSubstrate))
         * (1 - min(roughness.x, roughness.y))                                  // smoother surfaces take more grime
grime  = mix(grime, max(grime, g_fBurnishingGrimeN), clamp(t,0,1)) * g_fGrimeTranslucencyN
```
(All per-layer constants are the `g_tLayerId`-weighted sums.) `g_tObjectProperties` AO is NOT multiplied into the
albedo (it goes to the AO output).

What matters for a flat-colour port:
- **Substrate**: at low/normal wear `hb` is ~1 almost everywhere (D ~ 2 - 0.14 - damage - curvature - subH > 0), so the
  albedo is the *surface* textile; substrate only shows in worn/damaged spots. Ignore it.
- **Burnishing**: `t = 0` unless `wear > 1 - highTouch`; with highTouch <= 1 and typical wear <= 0.8 only high-touch spots
  (knuckles/palm) burnish, and only with wear. Note burnishing CSB brightness like -0.031 means burnished = black (brightness
  is a multiplier, Q2f). Ignore for a flat port, or apply on high-wear skins only.
- **Grime**: at wear 0 the driver `g = 0`, so `smoothstep(min,max,0)` is 0 for normal ranges but **1 when the artist
  reversed min > max** (e.g. wave_blue `g_vSurfaceGrimeMinMax3 = (1.544, 1.009)`, `g_vSubstrateGrimeMinMax2 = (0.965, 0.937)`):
  that layer is permanently grimed by `g_fGrimeTranslucencyN * (1 - roughness)` toward the grime texture colour
  (`grime_yellow_color`, a yellow-brown). For wave_blue layer 3 (plastic, blue in the layer mask): 0.5 * (1 - rough).
  A flat port can approximate: `col = mix(col, avg(grimeN), GrimeTranslucencyN * (1 - avgRoughness))` for layers whose
  SurfaceGrimeMinMax has x > y.
- **Colour-adjust of the textile itself** (Q2e/2f): `g_fSurfaceColorBrightnessN` IS a straight multiplier of the textile
  colour inside the tint mask (wave_blue layer 3 = x5, i.e. the plastic is 5x brighter before the recolour clamps luma
  to <= 0.9). `port_cs2_gloves.py` currently ignores it; it should apply `CC2` (and Tint2 when the tint is not
  white/grey) to the average textile colour before the recolour.
- Textile textures are mostly near-grey detail maps; their tint mask (`g_tSurfaceN.a`, or the constant
  `TextureSurfaceTintMaskN` in the vmat, e.g. `[1 1 1 0]` = 1) decides whether the recolour applies at all. Where the mask
  is 0 and no pattern covers it, the *raw* textile colour is used (no CSB, no tint).
