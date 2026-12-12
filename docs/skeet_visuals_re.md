# skeet visuals / ESP: reverse-engineering notes

Static only (IDA on the skeet dump, raw x86, base `0x43310000`). Names below were applied in the IDB
(`rename` / comments only, nothing undefined or patched). Colors are ABGR (`0xAABBGGRR`) as in
`skeet_grenades_re.md`.

## Obstacles (visuals-specific)

- **Menu labels are not in the binary as strings.** Settings items are registered with 32-bit
  hashes (`item+8` = hash, `+0x0C` = type word, `+0x0E` = subtype byte, `sub_43385AE4` registers;
  `sub_434823C3(hash, default_color)` registers a color picker, `sub_43482470(hash, default)` a
  slider). Item stride is `0x14`, the value is at `item + 0x10`. Items are identified below by
  creation order + use in the draw code + default values. "Bounding box" etc. are therefore
  inferred, not decoded.
- **Stripped bytes.** Several static initializers have `0xCC` runs where instructions were removed
  in the dump (e.g. the flag table masks / colors, `0x434850A6`, `0x43485102`...). Those values are
  lost.
- The ESP paint routine (`0x43408EC9`) is not an IDA function (only code heads), so it was read
  from linear disassembly. Junk instructions at `0x434093FE`, `0x434098EF`, `0x4340A2D4`.

## Renderer additions

Renderer vtable `0x43472A80` (slot = byte offset / 4):

| slot | off | address | role (args) |
|---|---|---|---|
| 4 | `+0x10` | `0x433EB76A` | filled rect `(x, y, w, h, color)` |
| 8 | `+0x20` | `0x433B1863` | line `(x1, y1, x2, y2, color)` |
| 10 | `+0x28` | `0x433ADAF1` | filled triangle `(x1, y1, x2, y2, x3, y3, color)` |
| 15 | `+0x3C` | `0x433E4A54` | text `(x, y, color, 0, wstr, len)`, edx = flags |
| 16 / 17 | `+0x40` / `+0x44` | | measure text (ascii / wide), edx = flags |
| 18 | `+0x48` | `0x433B0530` | screen size `(&w, &h)` |
| 28 | `+0x70` | `0x433C12DA` | SetAlpha (xmm0) -> stored at `R+0x80`, command 0x0E |
| 31 | `+0x7C` | `0x4338A5FD` | set grayscale `(bool)` -> byte `R+0x68` |
| 34 | `+0x88` | `0x433ACF3B` | font height, edx = flags |
| 41 | `+0xA4` | `0x433C14DB` `render_rect_outline` | `(x, y, w, h, color)`, edx = thickness; 4 filled rects |

`render_apply_grayscale` (`0x433D0F44`), applied to every command color while `R+0x68` is set:
`g = (2*R + 3*G + B) / 6`, color = `A | g g g` (alpha kept). Used for dormant players.

`render_text_fmt` (`0x4334DBF5`): `(R, x, y, color, flags, 0, wfmt, ...)` = swprintf + slot 15.

## Fonts (recovered)

`fonts_init` (`0x4348F2B8`, `this` = font manager = `*(R+4)`): 7 descriptors of 24 bytes at
`this+0x00` (std::wstring name, `+0x10` size, `+0x14` flags). Decoded names (UTF-16, per-site
dword XOR):

| slot | desc | name | size | flags | GDI result | role |
|---|---|---|---|---|---|---|
| 0 | `+0x00` | `Verdana` (key `0x01EF7855`) | 9 | 2 | 400, ClearType natural | default text |
| 1 | `+0x18` | `Verdana` (key `0x1143C4B7`) | 9 | 3 | 700 bold, ClearType natural | bold text |
| 2 | `+0x30` | `Calibri` (key `0x2D6FB1F7`) | 24 | 3 | 700 bold, ClearType natural | big text |
| 3 | `+0x48` | `Segoe UI Symbol` (key `0x0BB35FE5`) | 12 | 2 | 400, ClearType natural | glyph fallback for 0, 1, 4 |
| 4 | `+0x60` | `Small Fonts` (key `0x7C94CE70`) | 7 | 4 | 400, NONANTIALIASED, +2 px outline | ESP small text |
| 5 | `+0x78` | `Segoe UI Symbol` (key `0x305C8682`) | 24 | 2 | 400, ClearType natural | glyph fallback for 2 |
| 6 | `+0x90` | `Malgun Gothic` (key `0x16E9672D`) | 10 | 2 | 400, ClearType natural | CJK fallback for 3 and 5 |

(The brief's "slot5 = Malgun Gothic 24/2" is off by one: Malgun Gothic is slot 6 (10/2); slot 5 is
Segoe UI Symbol 24/2. Slot 0 is Verdana 9/2.)

After the 7 unscaled fonts are created (loop at `0x4348F99D`, into `this+0x108 + i*0xC`), the init
**overwrites descriptor 4 with `Verdana` 7 / 2** (key `0x3B5494B4`) and **descriptor 6's size with
9**. These overwritten descriptors are used only by the DPI-scaled set: `render_begin_frame`
(`0x433C95C6`) recreates all 7 into `this+0x15C` when the scale (`this+0x100`) changed and is not
1.0, size = `(int)(size * scale + 0.5)`. So at DPI scale 1 the ESP font is Small Fonts 7 with an
outline; at other scales it is Verdana `round(7 * scale)`, ClearType, no outline.

`font_create_gdi` (`0x4334E194`, ecx = name, edx = size, push flags): `lfHeight = -size`,
`lfWeight = flags&1 ? 700 : 400`, `lfQuality = flags&2 ? 6 (CLEARTYPE_NATURAL) : 3
(NONANTIALIASED)`; flags&4 adds 2 to the cell width and height (outline). Glyph atlas size by
point size: <= 8 -> 256, <= 20 -> 512, <= 60 -> 1024, else 2048.

Font entry (12 bytes): `+0` font object, `+4` ?, `+8` next fallback entry. Links set in init:
0 -> 3, 1 -> 3, 4 -> 3, 3 -> 6, 2 -> 5, 5 -> 6 (both tables). `font_glyph_fallback`
(`0x43342F16`) walks the chain per character until a font has the glyph (font vfunc +4).

**Flag bits -> font** (`font_table_for_flags` `0x434172EC` + `font_for_flags` `0x4332AF73`):

```c
table = (!(flags & 0x100) && dpi_scale != 1.0f) ? this + 0x15C : this + 0x108;
entry = (flags & 2) ? 2 : (flags & 1) ? 1 : (flags & 4) ? 4 : 0;   // priority 2 > 1 > 4
font  = table + entry * 0xC;
```

Only slots 0, 1, 2, 4 are directly selectable; 3, 5, 6 are fallbacks. Other bits: `0x10`
horizontal center, `0x100` no DPI scaling. `0x08` is **probably vertical center** (uncertain:
the name is drawn at `y_top - (fontH + 2) / 2` with flags `0x18`, which only lands right above the
box if `0x08` centers vertically).

## ESP feature object

Ctor `esp_feature_ctor` (`0x43482632`): object `V`, vtables `V+0x00` `0x434725A0`, `V+0x08`
`0x43471E04` (slot 0 = `esp_paint`, `this = V+8`), `V+0x10` `0x43472670`, `V+0x18` `0x43472170`.
Settings (value offsets from `V`; type and default from the ctor; name inferred):

| value | type | default | use in `esp_paint` | name (inferred) |
|---|---|---|---|---|
| `0x44` / `0x58` | cb / color | `0xFFFF8296` | ? | ? |
| `0x88` | hotkey | | `byte_4346A65C` = key state; required for player ESP | activation key |
| `0xB0` / `0xC4` | cb / color | `0x82FFFFFF` | box | Bounding box |
| `0xD8` | cb | | health bar | Health bar |
| `0xEC` / `0x100` | cb / color | `0xC8FFFFFF` | name | Name |
| `0x114` | cb | | weapon name text | Weapon text |
| `0x128` / `0x13C` | cb / color | `0xC8FFFFFF` | weapon icon | Weapon icon |
| `0x150` | cb | | "%d FT" | Distance |
| `0x164` / `0x178` | cb / color | `0x99783CB4` (180, 60, 120, a153) | not in paint | Glow (likely) |
| `0x18C` | combo (type 4/3) | 0 | not in paint | ? (Hit marker / sounds?) |
| `0x1A0` / `0x1B4` | cb / color | `0xFF3F3FFA` (250, 63, 63) | not in paint | ? (Visualize aimbot?) |
| `0x1C8` | cb | | flags list | Flags |
| `0x1DC` / `0x1F0` | cb / color | `0xE6C88C50` (80, 140, 200, a230) | ammo bar | Ammo |
| `0x204` / `0x218` | cb / color | `0xFF0000FF` (red) | not in paint | ? |
| `0x22C` / `0x240` | cb / color | `0xFFAAFFFF` (255, 255, 170) | skeleton | Skeleton |
| `0x254` | cb | | draw teammates | Teammates |
| `0x268` | cb | | calls `sub_433C11EB(ent, 1)` | ? (Line of sight / sounds?) |
| `0x27C` | cb | | spectated-player branch, `sub_4334E581` | ? |
| `0x290` / `0x2A4` | multiselect / color | 0 / `0xC8FFFFFF` | dropped weapons (bit 1 icon, 2 text, 8 ammo, 0x10 distance) | Dropped weapons |
| `0x2B8` | cb | | OOF arrow | Out of FOV arrow |
| `0x2CC` | slider | 12 | arrow size (px) | |
| `0x2E0` | slider | 100 | arrow radius (% of available) | |
| `0x2F4` | color | `0xFFFFFFFF` | arrow color | |
| `0x308` / `0x31C` | cb / color | `0xC8FC9F38` | ? | |
| `0x330` / `0x344` | cb / color | `0xFF3CC896` (150, 200, 60) | C4 icon on screen (`g_tex_bomb_c4_svg`) | Bomb |
| `0x358` | cb | | slow dormant fade | Dormant |
| `0x36C` | cb | | ? | |
| `0x380` | cb | | grenades (gamerules state 6 path) | Grenades? |
| `0x394` / `0x3A8` | cb / color | `0xFF3CC896` | ? | |
| `0x3AC..0x5A0` | 9 more cb/color pairs, defaults `0xFF00E0FF`, `0xFF3CC896`, `0xFFF0138F`, `0xFFFFDC00`, `0xFF505050`, `0xFF0082FF`, `0xFF0000FF`, `0xFF3CC896`, `0xFF3B7FC8`, `0xFF00006E`, `0xFF3B7FC8`, `0xFFC8843B` | | | Other ESP / Effects (unmapped) |

Money is not a member: it is gated by the global byte `byte_4346907C`.

## `esp_paint` (`0x43408EC9`, recovered)

Called with `this = V+8`, edx = renderer. Order: dropped weapons / bomb / grenades (entity loop
over the whole list, nearest per class), then players `1..maxclients`.

### Per-player gate and alpha (`0x4340983F..0x43409CDE`)

Per-player record `P` (indexed by entity index; `P+0x1E8` last-seen tick, `P+0x1EC` alpha,
`P+0x1F0` bottom point, `P+0x208` abs origin, `P+0x214` top point, `P+0x230` weapon id word).

```c
if (!byte_4346A65C /*hotkey*/ || playerlist[i].disable_visuals /*byte_4347BE09[i*32]*/) continue;
ent = entlist->GetClientEntity(i); if (!ent || ent == local || !ent->IsPlayer() /*vf 0x278*/) continue;
dormant = ent->networkable()->IsDormant();               // vf 0x24 on ent+8
teammate = !is_enemy(local, ent);
if (!dormant) {
    if (alive) { esp_record_update_points(&P+0x1E8, ent, ent->GetAbsOrigin());
                 P.last_tick = (int)(curtime / interval + 0.5); }
    else P.alpha = 0;
    if (ent observer_mode == 10 && target_mode in {4,5}) { P.alpha = 0; ...; continue; }
}
if (teammate && !V[0x254]) continue;
if (dormant) {
    if (P.alpha == 0) continue;
    if (!sub_433DF22C()) {                                 // (true: no fade; uncertain meaning)
        P.alpha = clamp(P.alpha - frametime * (V[0x358] ? 0.25f : 4.0f), 0, 1);
        if (P.alpha == 0) continue;
    }
    R->SetGrayscale(1);
    R->SetAlpha(min(0.8f, P.alpha));
} else {
    P.alpha = clamp(P.alpha + frametime * 13.333333f, 0.1f, 1.0f);
    R->SetAlpha(P.alpha);
}
... draw ...
R->SetAlpha(1.0f); R->SetGrayscale(0);
```

So: fade in from 0.1 to 1 in 0.0675 s; dormant fade-out in 0.25 s (4 s with "Dormant"), drawn
grayscale and capped at 80 % alpha. Positions of a dormant player stay at the last update.

### Bounding box computation (`esp_get_bbox` 0x433404E2, `esp_record_update_points` 0x4341AF4A)

```c
// update (alive, non-dormant):
P.origin = abs_origin;
center   = abs_origin; center.z += (vf_0x130(ent)->z + vf_0x134(ent)->z) * 0.5f;  // likely OBB mins/maxs
P.top    = { o.x, o.y, o.z + 58 + 18 * pose[1] - 6 * pose[12] };
P.bottom = { o.x, o.y, center.z - vf_0x134(ent)->z * 0.6f };
// pose = float array at netvar 0x43467D78 (+4 and +0x30): most likely m_flPoseParameter,
// [1] = "stand" (1 standing, 0 crouched), [12] = body_pitch. => head height 76 standing,
// 58 crouched, lowered up to 6 u when looking down. (uncertain naming)

// bbox:
if (!w2s(P.top, &tx, &ty) || !w2s(P.bottom, &bx, &by)) return false;   // sub_433F44F5
h = abs(by - ty);  y = ty;  w = h / 2;  x = (bx + tx) / 2 - w / 2;      // integer math
```

### Layout (values in pixels; `x, y, w, h` = bbox; `fh4` = font-4 height, `fh0` = font-0 height)

Drawn in this order (box is drawn last, on top):

1. **Out-of-FOV arrow** (if `V[0x2B8]`, not dormant, not teammate) - see below.
2. **Health bar** (`V[0xD8]`, `0x4340A270`):
   - `hp = clamp(health, 0, 100)`; `fill = h * hp / 100`.
   - outline `render_rect_outline(x - 6, y - 1, 4, h + 2, 0xA0000000, 1)`;
     empty part `Rect(x - 6, y - 1, 4, h - fill, 0xA0000000)`;
     bar `Rect(x - 5, y + h - fill, 2, fill, color)`.
   - color: `t = (clamp(hp, 25, 75) - 25) / 50`; `R = 255 - 135 t`, `G = 50 + 175 t`, `B = 80`,
     A = 255 -> red-pink `(255, 50, 80)` at <= 25 hp to green `(120, 225, 80)` at >= 75 hp.
   - number: `"%d"` (raw health) at `(x - 7, y + h - fill + 1)`, color `0xF0FFFFFF`, flags `0x14`
     (Small Fonts, centered), drawn when `hp <= threshold` or health > 100. threshold = 92 by
     default; when the local weapon id word == 0x40 it is replaced by an estimated damage
     (`dmg * pow(range_mod, dist * 0.002)`, taser 31 special-cased, x1.25 helper `loc_433FC78E`).
     (uncertain: what the 0x40 id is and why 92.)
3. **Name** (`V[0xEC]`): `engine->GetPlayerInfo(idx)`, name converted with
   `MultiByteToWideChar(CP_UTF8)`; text at `(x + w/2, y - (fh0 + 2) / 2)`, color `V[0x100]`
   (default `0xC8FFFFFF`), flags `0x18` (font 0 Verdana 9, centered, vertical center).
4. **Right column** starts at `(x + w + 2, y)`, each line advances `fh4`:
   - **Money** (`byte_4346907C`, not dormant): `"$%d"` of `m_iAccount` (`0x43467A58`), color
     `0xD215C27B` (123, 194, 21, a210), flags 4.
   - **Flags** (`V[0x1C8]`): mask = `esp_player_flags_mask(ent)` (`0x43417468`); walks the
     18-entry table `0x43479120` (stride 0x18: `+0` mask, `+4` color, `+8` wstring) and draws each
     entry whose mask bit is set: `Text(x + w + 2, y_line, entry.color, flags 4)`. Then
     `sub_4336918D` (probably Lua `register_esp_flag` extras).
5. **Bottom stack** starts at `by = y + h`:
   - **Ammo** (`V[0x1DC]`, not dormant, clip `m_iClip1` != -1, max clip > 0):
     `frac = reloading ? reload_progress (sub_433CEFB3) : clip / max_clip`, clamped;
     `bw = (int)(w * frac)`; `Rect(x - 1, by + 2, w + 2, 4, (alpha(V[0x1F0]) * 160 / 255) << 24)`;
     `Rect(x, by + 3, bw, 2, V[0x1F0])`; if `frac < 0.25` and not reloading: `"%d"` clip at
     `(x + bw, by + 5)`, `0xC8FFFFFF`, flags `0x14`. `by += 5`.
   - **Distance** (`V[0x150]`): `"%d FT"`, feet = `((2 + (int)(dist / 12)) / 5) * 5` (nearest 5),
     dist = camera origin (`0x43479CCC`) to `P.origin`; at `(x + w/2, by + 6)`, `0xC8FFFFFF`,
     flags `0x14`. `by += fh4`.
   - **Weapon text** (`V[0x114]`, `esp_draw_weapon_text` 0x433F25A1): localized weapon name,
     uppercased (fallback: script name `"%s"` uppercased), at `(x + w/2 - 1, by + 6)`,
     `0xC8FFFFFF`, flags `0x14`. `by += fh4`.
   - **Weapon icon** (`V[0x128]`, not `byte_43468E58`, w > 1, `esp_draw_weapon_icon`
     0x43325681): at `(x + w/2, by + 5)`, color `V[0x13C]`; icon = panorama SVG
     `materials/panorama/images/icons/equipment/%s.svg` (string at `0x433C0A23`).
6. **Box** (`V[0xB0]`, `0x4340AB68`): three 1 px outlines
   `(x - 1, y - 1, w + 2, h + 2, 0x8C000000)`, `(x, y, w, h, V[0xC4])` (default `0x82FFFFFF`),
   `(x + 1, y + 1, w - 2, h - 2, 0x8C000000)`.
7. **Skeleton** (`V[0x22C]`, not dormant) - see below.

### Flags table

Strings decoded from the static init `0x434850A6..0x43485684` (each stored with `sub_433D2786`
into a wstring at `0x43479128 + i*0x18`); masks and colors were in stripped (`0xCC`) bytes, so
the mask column is inferred from `esp_player_flags_mask` (bit order matches the table order):

| # | text | bit | condition (`esp_player_flags_mask`) |
|---|---|---|---|
| 0 | `H` | 0x1 | helmet, no armor (skipped in gamerules mode 2) |
| 1 | `K` | 0x2 | armor > 0, no helmet |
| 2 | `HK` | 0x4 | helmet and armor (1 and 2 combine to 4) |
| 3 | `ZOOM` | 0x8 | scoped byte (`0x43468DA4`), not dormant |
| 4 | `BLIND` | 0x10 | float (`0x43467434`, flash) > 20.0 |
| 5 | `RELOAD` | 0x20 | weapon clip != -1 and reload progress != 1.0 |
| 6 | `C4` | 0x40 | entity index == player resource C4 carrier |
| 7 | `VIP` | 0x80 | byte `0x43467C38` |
| 8 | `DEFUSE` | 0x100 | int `0x434688B0` == 3 and byte `0x4346A7E0` |
| 9 | `FD` | 0x200 | `sub_433D1FFD(ent)` (fake duck detector) |
| 10 | `PIN` | 0x400 | weapon type == 9 (grenade) and pin pulled (`0x434670EC`) |
| 11 | `HIT` | 0x800 | `|P.hit_tick (+0x100) - now_tick| <= 16` |
| 12 | `O` | 0x1000? | entity == some tracked handle (`dword_4346DB1C`), local alive, `byte_4347CA30` (uncertain) |
| 13 | `X` | 0x2000? | from code after `0x434177A5` (not read) |
| 14 | `X` | 0x4000? | (not read) |
| 15-17 | (empty) | | zeroed by `memset(0x43479288, 0, 0x48)`; probably Lua flag slots |

Colors: unknown (stripped); the init loads `edi = 0xC8FFFFFF` just before, so most are likely
`0xC8FFFFFF` (uncertain).

### Out-of-FOV arrow (`0x43409D27..0x4340A18B`)

```c
R->GetScreenSize(&sw, &sh);
half_fov = 0.5f * 2 * atan(tan(90/2 deg) * (sw / sh * 0.75f));           // sub_433ED56D, deg
fwd  = angle_vectors(view_pitch 0x43479CD8, view_yaw 0x43479CDC);
if (half_fov >= angle_between(eye 0x43479CCC, fwd, P.origin)) skip;        // sub_433B4B55, acos
a = atan2(P.origin.y - eye.y, P.origin.x - eye.x) * 57.29578f - view_yaw;  // 0 if dx == dy == 0
a = normalize_180(a);                                                      // roundf(|a|/360)*360
if (a > 0) a = max(a, 90.0f); else if (a < 0) a = min(a, -90.0f);         // arrows only on the
                                                                           // sides / lower half
a *= DEG2RAD;  s = sin(a);  c = cos(a);
S  = V[0x2CC] (size, def 12);  cx = sw / 2;  cy = sh / 2;
r  = V[0x2E0] (def 100) * 0.01f * (cy - S);    rx = r * (cx / cy);         // ellipse to the screen
x1 = (int)(cx - s * rx + c * S / 2);  y1 = (int)(cy - c * r - s * S / 2);
x2 = (int)(x1 - c * S);               y2 = (int)(y1 + s * S);              // base, width S
x3 = (int)(cx - s * (rx + S));        y3 = (int)(cy - c * (r + S));        // tip, height S
color = V[0x2F4]; color.a = (int)(color.a / 255.0f * (cos(realtime * 5) * 117 + 137)); // pulse 20..254
R->Triangle(x1, y1, x2, y2, x3, y3, color);                                // slot 10, filled
```

`realtime` = float at `*dword_4346A334` (uncertain: curtime or realtime). The clamp to |a| >= 90
was checked at byte level (`maxss xmm0, xmm1` with `xmm0 = 90.0` at `0x43409FAA`).

### Skeleton (`0x4340AC27..0x4340AE16`)

```c
hdr = studio_hdr(ent);                                   // loc_433FD30D
if (bone counter != g_model_bone_counter) ent->renderable->SetupBones(nullptr, -1, 0x300, curtime);
n = min(hdr->numbones, bone_cache.count);
for (i = 0; i < n; i++) {
    if (!(hdr->bone(i)->flags & 0x100 /*BONE_USED_BY_HITBOX*/)) continue;
    if (!w2s(bone_cache[i].origin (m[0][3], m[1][3], m[2][3]), &scr[i])) continue;
    visited |= 1 << i;
    p = hdr->bone_parent[i];                             // int array at hdr wrapper +0x44
    if (p != -1 && (visited & (1 << p))) R->Line(scr[i], scr[p], V[0x240]);
}
```

## Chams materials (`chams_update_material` 0x433C6694)

Per material slot `M` (`M[0]` IMaterial, `M[1..11]` var tokens, `M[12]` type combo, `M[13]` color
item, `M[14]` last type, `M[15]` last color). Material created once:
`KeyValues("VertexLitGeneric")` (`sub_433B5895`), name `"m%I64u"` % rdtsc, via
`materialsystem->CreateMaterial` (vf 83). Var tokens (decoded): `M[1] $allowdiffusemodulation`,
`M[2] $envmap`, `M[3] $envmaptint`, `M[4] $envmapfresnel`, `M[5] $envmapcontrast`,
`M[6] $basemapalphaphongmask`, `M[7] $phong`, `M[8] $phongboost`, `M[9] $phongexponent`,
`M[10] $phongtint`, `M[11] $phongfresnelranges`.

Rebuilt when type or color changes. Type 1 returns a shared material (`this[414]`), type 6
returns 0 (handled elsewhere), type 0 = plain VertexLitGeneric. For the others,
`$allowdiffusemodulation = 1`, then (flags: `0x80` = `MATERIAL_VAR_ADDITIVE`,
`0x100000` = bit 20):

| type | flags | vars | likely name |
|---|---|---|---|
| 2 | additive off, bit20 on | `$basemapalphaphongmask 1`, `$phong 1`, `$phongboost 1.0`, `$phongexponent max(1, 255 - a)`, `$phongtint = rgb/255`, `$phongfresnelranges [1 0 0]` | glossy / shaded |
| 3 | additive off, bit20 on | `$basemapalphaphongmask 1`, `$phong 1`, `$phongfresnelranges` undef, `$phongtint` undef, `$phongboost 0`, `$envmap = tex this[426]` or `"env_cubemap"`, `$envmapcontrast 0`, `$envmaptint = rgb/255`, `$envmapfresnel = 1 - a/255` | metallic |
| 4 | additive off, bit20 on | `$phong 0`, `$envmap = tex this[431]` or `"env_cubemap"`, `$envmapcontrast 0.95`, `$envmapfresnel 1.0`, `$envmaptint = rgb/255` | glow-ish fresnel envmap |
| 5 | **additive on**, bit20 on | `$phong 0`, `$envmap "env_cubemap"`, `$envmapcontrast 0`, `$envmapfresnel 1.0`, `$envmaptint = rgb/255` | additive glow |

Then `M[15] = color`, material refresh (vf 53). The textures `this[426]` / `this[431]` are likely
`editor/cube_vertigo_blurred_hdr` and `models/effects/cube_white` (strings in the visuals ctor
`0x4348E6E0`, together with `vgui/white`, `_rt_Fullscreen`, `sky_csgo_night02`) - uncertain
mapping. XQZ (through walls) is not in this function.

### Chams materials as VMT (verified)

Chams object textures (ctor `0x4348E6E0`; 0x14-byte name structs, handle at `+0x10`):
`+0x684` `vgui/white` -> `this[421]` (set as shader param 6 = `$basetexture` on types 2-5),
`+0x698` `editor/cube_vertigo_blurred_hdr` -> `this[426]` (type 3 `$envmap`),
`+0x6AC` `models/effects/cube_white` -> `this[431]` (type 4 `$envmap`),
`+0x6C0` `_rt_Fullscreen` -> `this[436]` (not used here). Fallback `$envmap` when a handle is 0:
`"env_cubemap"` (decoded at 0x433C7093 / 0x433C74AD / 0x433C75B0). 8 material slots
(`+0x454` .. `+0x630`, 0x44 each); `this[414]` (`+0x678`) is the shared type 1 material, set at
runtime (not found statically). `$flags`: `0x80` = `$additive`, `0x100000` = `$basealphaenvmapmask`.
`R G B A` = the slot's second color (`a2[13]+16..19`), divided by 255. Rebuilt when type or that
color changes; then vf 53 (refresh).

```
// type 0: bare
"VertexLitGeneric" { }

// type 2: shaded (phong)
"VertexLitGeneric" {
  "$basetexture" "vgui/white"  "$allowdiffusemodulation" "1"  "$basealphaenvmapmask" "1"
  "$basemapalphaphongmask" "1"  "$phong" "1"  "$phongboost" "1"
  "$phongexponent" "max(1, 255 - A)"  "$phongtint" "[R G B]"  "$phongfresnelranges" "[1 0 0]"
}

// type 3: metallic (envmap, fresnel by alpha)
"VertexLitGeneric" {
  "$basetexture" "vgui/white"  "$allowdiffusemodulation" "1"  "$basealphaenvmapmask" "1"
  "$basemapalphaphongmask" "1"  "$phong" "1"  "$phongboost" "0"   // $phongtint, $phongfresnelranges undefined
  "$envmap" "editor/cube_vertigo_blurred_hdr"  "$envmapcontrast" "0"
  "$envmaptint" "[R G B]"  "$envmapfresnel" "1 - A"
}

// type 4: glow (fresnel envmap)
"VertexLitGeneric" {
  "$basetexture" "vgui/white"  "$allowdiffusemodulation" "1"  "$basealphaenvmapmask" "1"
  "$phong" "0"  "$envmap" "models/effects/cube_white"  "$envmapcontrast" "0.95"
  "$envmapfresnel" "1"  "$envmaptint" "[R G B]"
}

// type 5: additive glow
"VertexLitGeneric" {
  "$basetexture" "vgui/white"  "$allowdiffusemodulation" "1"  "$basealphaenvmapmask" "1"
  "$additive" "1"  "$phong" "0"  "$envmap" "env_cubemap"  "$envmapcontrast" "0"
  "$envmapfresnel" "1"  "$envmaptint" "[R G B]"
}
```

Type 1 returns the shared material `this[414]`; type 6 returns 0 (drawn by another path).
Not here: the XQZ pass (`$ignorez`) and the primary color (set at draw time via color/alpha
modulation, not in the material).

### Where the chams materials are used (verified)

Chams object vtable `0x4346F0E4` (ctor `0x4348E6E0`): slot 9 = `chams_draw_model` `0x433E655C`
(IStudioRender DrawModel hook), slot 10 = `chams_draw_player` `0x434061C3`. Override =
IStudioRender `ForcedMaterialOverride` (vf 33, `+0x84`); alpha = `SetAlphaModulation` (vf 28,
`+0x70`); material flags via `IMaterial::SetMaterialVarFlag` (vf 29, `+0x74`):
`0x8000` = `$ignorez`, `0x4000` = `$nofog`.

`chams_draw_model` picks a slot by model kind (`sub_4332CFC4`):
- kind 1 (likely viewmodel arms): slot `+0x5EC` when the model name hash (FNV-1a ^ `0x92CA5DF1`, `sub_43359C70`)
  is `0xF8DB8C52` or `0x9F05A637`, override type 3 (`OVERRIDE_SELECTIVE`-style, vf 33 with 3);
- kind 2 (likely viewmodel weapon): slot `+0x5A8`;
- kinds 5 / 7 (attached models; walks move-parents, gated by `this+0x3AC` / `+0x3AC`-style bytes): slot `+0x630`;
- players: builds a flag word (bit 0 local, 2 = visible pass, 3 = hidden pass, 4 = shadow) from
  the per-group settings (enemy `+0x454`, team `+0x498`, local `+0x4DC`) and calls slot 10.

`chams_draw_player` (per pass, in order):
1. **Shadow / backtrack** (`&0x10`, not local): walks the lag-record ring (`+0x5D8` count,
   `+0x5DC` records); picks the oldest record still inside the lag-compensation window
   (`max(latency - 0.2, lerp - 0.184375)`), interpolates its origin/angles, rebuilds bones
   (`sub_43388720`, mask `0xFFF00`) and draws with **`this[414]`** (`+0x678`, the shared type 1
   material) with `$ignorez` = setting byte `this+300`, color `this+1040`. The `0x824` draw flags
   are added.
2. **Hidden pass** (`&8`): slot material with `$ignorez 1` and `$nofog 1`; alpha = hidden-color
   alpha, or `1 - transparency%` when player transparency (`this+100`) is not 100.
3. Without a hidden pass but with transparency < 100: the model's own materials get `$ignorez`
   / `$nofog` set for one draw, then cleared.
4. **Visible pass** (`&4`): slot material with `$ignorez 0`, `$nofog 0`; alpha = visible-color
   alpha (`v15[7]`), clamped to the current alpha.

The shared type 1 material `this[414]` is never assigned by any instruction that names
`+0x678`; it is filled at runtime through an indirect path (the hash `0xF4A7A78A` beside it does
not match common material names under skeet's FNV-1a ^ `0x92CA5DF1`). Unresolved.

## Other leads (not finished)

- **Bullet tracer / impact sprite material**: ctor at `0x43486900..0x43486B99` stores
  `"$spriterendermode"`, `"particle/beam_taser"`, `"$basetexture"`, `"Sprite"` (object
  `+0x268..+0x298`); probably a custom Sprite material for beams. Draw code not located.
- **Aimbot log strings** (`0x43486D5D..`): `"spread"`, `"prediction error"`, `"death"`,
  `"unregistered shot"`; `"Hit %s in the %s for %d damage (%d health remaining)"` at `0x43481A2F`;
  `"Missed shot due to spread"` at `0x4347F7CC`.
- **Grenade names** for dropped / thrown grenade ESP: `FRAG`, `FLASH`, `SMOKE`, `DECOY`, `MOLLY`,
  `NADE`, `BOMB` (init `0x43483A9A..0x43483D57`).
- **Dropped weapons** (first part of `esp_paint`, `V[0x290]` bits): same ammo bar as players
  (`V[0x2A4]` color, alpha `V+0x2A7` * 160 / 255), `"%d FT"` text, icon / text helpers.
- Glow, hit marker, visualize aimbot, bullet tracers: not found yet. The settings at
  `V+0x164/0x178`, `V+0x18C`, `V+0x1A0/0x1B4`, `V+0x204/0x218` are not read by `esp_paint` and are
  the candidates; find their readers (look for `+0x15C` / `+0x170` relative to `V+8`, or the other
  vtables of `V`).

## Next

1. Map the remaining `V` settings by finding readers of `V+0x164..0x218` (glow / hit marker /
   visualize aimbot) and `V+0x3AC..0x5A0` (other ESP).
2. Locate the glow object manager loop and the DrawModelExecute chams path (XQZ / occluded pass,
   which material slot is used for visible vs. hidden).
3. Recover flag colors (if another copy of the table init exists without stripped bytes).
4. Decode `sub_433DF22C` (dormant no-fade condition) and the health-text threshold logic.

## Native quick-peek marker (recovered)

See [skeet_quickpeek_re.md](skeet_quickpeek_re.md) for the full address ledger,
constructor settings, origin lifetime and Divinity adaptation.

The marker is drawn by the alternate movement interface at object +0x10:
`0x43384B72 -> 0x4337DCA0 -> 0x43397246 -> renderer +0x34`.
It is a horizontal disc of radius 24 with sixteen triangles, configurable color
at the center and transparent rim. Default ABGR `0x4D0000FF` means red with
alpha 77. No outline, pulse or temporal fade was found. Its ground anchor is
initialized using a 200-unit downward player-hull sweep and retained until
release/reset. Drawing requires enabled, held key and valid anchor; there is
no separate grounded drawing gate.

The no-op callback on movement +8 is a different interface and must not be
used to conclude that this dump lacks the quick-peek circle. This corrects the
initial investigation's wrong-interface lead. Static recovery only; exact live
pixel comparison against Divinity remains unperformed.

## ESP hook points (for style overrides)

Player part of `esp_paint`, per player, after the alpha / grayscale is set (`0x43409CDE`). All
`[esp+N]` are relative to `esp` at the block start (no pushes outstanding there). A detour stub
does `pushad` (then every `[esp+N]` becomes `[esp+N+0x20]`), calls the C++ replacement, `popad`,
`jmp` to the resume address. Because `popad` restores everything, the registers the code after
expects are intact; only the listed locals matter.

### Common frame (valid from `0x4340A239` to the end of the player body)

| what | where | notes |
|---|---|---|
| `V` (feature object, settings base) | `esi` at every block start, also `[esp+0x30]` | `[esp+0x14]` = `V+8` (`this` of `esp_paint`) |
| renderer `R` | `edi` at every block start, also `[esp+0x1C]` | `dword_4347690C` holds the same pointer |
| bbox struct `{x, y, w, h}` (int) | `[esp+0x88]`, `[esp+0x8C]`, `[esp+0x90]`, `[esp+0x94]` | filled by `esp_get_bbox`, never modified |
| x / y / w copies | `[esp+0x2C]` x, `[esp+0x20]` y, `[esp+0x60]` w | `[esp+0x60]` is reused by ammo/skeleton later |
| entity `C_CSPlayer*` | `[esp+0x10]` | |
| entity index | `[esp+0x58]` (loop counter, 1..maxclients), `[esp+0x84]` (`ent->networkable->EntIndex()`) | |
| player record `P` | `[esp+0x44]` | `P+0x1EC` alpha, `P+0x208` origin, `P+0x230` weapon id word |
| dormant | byte `[esp+0x1B]` | |
| teammate | byte `[esp+0x43]` | |
| active weapon entity (or 0) | `[esp+0x34]` | set at `0x4340A1FF..0x4340A21D` |
| local / view player | `[esp+0x68]` local, `[esp+0x48]` `sub_43359AFA()` (overwritten by the ammo block with reload frac) | |
| float 0.0 | `[esp+0x54]` | read as a clamp bound by OOF and ammo |

Renderer slots used (thiscall, `ecx = R`): `+0x10` FilledRect(x, y, w, h, color);
`+0xA4` RectOutline(edx = thickness, x, y, w, h, color); `+0x3C` Text(edx = flags, x, y, color, 0,
wchar*, len); `+0x20` Line(x1, y1, x2, y2, color); `+0x28` Triangle(x1..y3, color);
`+0x88` FontHeight(edx = font) -> int; `+0x70` SetAlpha(xmm0); `+0x7C` SetGrayscale(edx).
`sub_4334DBF5` = cdecl `TextF(R, x, y, color, flags, 0, const wchar* fmt, ...)`.

### a) Bounding box (`V+0xB0`)

| | |
|---|---|
| enable check | `0x4340AB68 80 BE B0 00 00 00 00  cmp byte [esi+0B0h], 0` / `0x4340AB6F 0F 84 A7 00 00 00 jz 0x4340AC1C` |
| block | `0x4340AB75..0x4340AC1C` (next: dormant check before skeleton) |
| inputs | bbox `[esp+0x88..0x94]`, x `[esp+0x2C]`, y `[esp+0x20]`, color `[V+0xC4]`, `R` = `edi` / `[esp+0x1C]`, `V` = `esi` / `[esp+0x30]` |
| live at exit | `esi = V`, `edi = R` (skeleton/LoS read `esi`; `edx` is reloaded) |
| detour | `0x4340AB75 8B 8C 24 94 00 00 00  mov ecx, [esp+94h]` (7 bytes) -> stub, resume `0x4340AC1C` |

Native: three `RectOutline(edx = 1)` calls, outer `0x8C000000`, middle `V[0xC4]`, inner `0x8C000000`.
The box is the last of the bbox-relative elements, so skipping it does not affect anything after.

### b) Health bar + number (`V+0xD8`)

| | |
|---|---|
| enable check | `0x4340A25F 80 BE D8 00 00 00 00  cmp byte [esi+0D8h], 0` / `0x4340A26A 0F 84 54 03 00 00 jz 0x4340A5C4` |
| block | `0x4340A270..0x4340A5C4` (next: font heights + name, `0x4340A5C4 mov eax, [edi]`) |
| inputs | bbox `[esp+0x88..0x94]`, x `[esp+0x2C]`, y `[esp+0x20]`, ent `[esp+0x10]`, `R` = `edi`, `V` = `esi` |
| health | `sub_433C652F(ecx = ent)` -> raw health (`0x4340A284`); clamped 0..100 into `edi` / `[esp+0x3C]` |
| number threshold | `[esp+0x28]` = 92 or estimated damage when the view player's weapon id (`loc_43328CA6(ecx = [esp+0x48], edx = &out)`) == 0x40 |
| color | computed inline (no setting) and stored at `[esp+0x50]` |
| live at exit | `edi = R` (read immediately at `0x4340A5C4`); `esi` reloaded from `[esp+0x30]` at `0x4340A5E5`. Every local the block writes (`0x0C 0x24 0x28 0x38 0x3C 0x40 0x4C 0x50 0x174`) is rewritten before being read later, so skipping is safe. |
| detour | `0x4340A270 8B 84 24 94 00 00 00  mov eax, [esp+94h]` (7 bytes) -> stub, resume `0x4340A5C4` |

Native draws: `RectOutline(1, x-6, y-1, 4, h+2, 0xA0000000)`, `FilledRect(x-6, y-1, 4, h-fill, 0xA0000000)`,
`FilledRect(x-5, y+h-fill, 2, fill, color)`, `TextF(R, x-7, y+h-fill+1, 0xF0FFFFFF, 0x14, 0, L"%d", health)`.

Bottom-stack / text locals set at `0x4340A5C4..0x4340A61A` (before the name, valid for c..g):
`[esp+0x28]` = `fh4` (FontHeight(4)), `[esp+0x50]` = `fh0 + 2`, `[esp+0x24]` = `x + w/2`,
`[esp+0x6C]` = `y`, `[esp+0x3C]` = `by` = `y + h` (bottom-stack cursor, advanced by ammo / distance),
(`[esp+0x70]` = `x + w + 2` and `[esp+0x74]` = right-column `y` are stored later, after the name, at `0x4340A6A6..0x4340A6C4` - see "Layout offsets" below.)

### c) Name (`V+0xEC`)

| | |
|---|---|
| enable check | `0x4340A613 80 BE EC 00 00 00 00  cmp byte [esi+0ECh], 0` / `0x4340A61E 0F 84 82 00 00 00 jz 0x4340A6A6` |
| block | `0x4340A624..0x4340A6A6` (next: money, `0x4340A6A6 mov edx, [esp+60h]`) |
| inputs | entindex `[esp+0x84]`, cx `[esp+0x24]`, y `[esp+0x6C]`, `fh0 + 2` `[esp+0x50]`, color `[V+0x100]`, `R` = `edi`, `V` = `esi` |
| native | `engine(dword_4346A514)->vf 0x20 GetPlayerInfo(idx, &info [esp+0x5F8])`; UTF-8 name `info+0x10` -> `MultiByteToWideChar(CP_UTF8, 0, name, -1, buf [esp+0x750], 0x100)`; `R->Text(edx = 0x18, cx, y - (fh0+2)/2, V[0x100], 0, buf, len-1)` |
| live at exit | `esi = V`, `edi = R`; block writes no later-read locals |
| detour | `0x4340A624 8B 0D 14 A5 46 43  mov ecx, [dword_4346A514]` (6 bytes, absolute operand; the stub does not replay it) -> stub, resume `0x4340A6A6` |

### d) Ammo bar + low count (`V+0x1DC`)

Gates `0x4340A82F..0x4340A8A8`: weapon `[esp+0x34]` != 0, `V[0x1DC]`, not dormant, clip
(`m_iClip1`, decrypted netvar) != -1 -> `[esp+0x38]`, max clip (spoofed vcall) > 0 -> `ecx`.
Reload fraction prepared earlier at `0x4340A739..0x4340A78A`: `[esp+0x48]` = `1.0f` or
`sub_433CEFB3(ecx = ent)` (reload progress) when the weapon has a clip.

| | |
|---|---|
| hook block (after all gates) | `0x4340A8AE..0x4340A9F2` |
| inputs | `ecx` = max clip, `[esp+0x38]` = clip, float `[esp+0x48]` = reload frac (1.0 = not reloading), bbox, x `[esp+0x2C]`, `by` `[esp+0x3C]`, color `[V+0x1F0]` (alpha byte `V+0x1F3`), `R` = `edi`, `V` = `esi` |
| native | `frac = (reload != 1) ? reload : clip/max`, clamp 0..1; `bw = (int)(w*frac)`; `FilledRect(x-1, by+2, w+2, 4, (a*160/255)<<24)`; `FilledRect(x, by+3, bw, 2, V[0x1F0])`; if `frac < 0.25` (`xmmword_4346DD4C`) and not reloading: `TextF(R, x+bw, by+5, 0xC8FFFFFF, 0x14, 0, L"%d", clip)` |
| exit | resume `0x4340A9F2` does `[esp+0x3C] = by + 5; eax = by + 5` (keep the gap) or resume `0x4340A9FF` (`eax = [esp+0x3C]`, no gap). Both need `esi = V`, `edi = R`. |
| detour | `0x4340A8AE F3 0F 10 44 24 48  movss xmm0, [esp+48h]` (6 bytes) -> stub, resume `0x4340A9F2` |

The gates' early-out target is `0x4340A9FF` (no gap) - when the bar is not drawn, `by` is unchanged.

### e) Distance "%d FT" (`V+0x150`)

| | |
|---|---|
| enable check | `0x4340AA03 80 BE 50 01 00 00 00  cmp byte [esi+150h], 0` / `0x4340AA0A 0F 84 E8 00 00 00 jz 0x4340AAF8` |
| block | `0x4340AA10..0x4340AAF8` (next: weapon text check) |
| inputs | `eax` = `by` (= `[esp+0x3C]`), `P` `[esp+0x44]` (`P+0x208` origin), camera origin floats `0x43479CCC/D0/D4`, cx `[esp+0x24]`, `R` = `edi` |
| native | `d = |cam - P.origin|`; `ft = ((2 + (int)(d / 12.0f /*0x43471F7C*/)) / 5) * 5`; `TextF(R, cx, by+6, 0xC8FFFFFF, 0x14, 0, L"%d FT", ft)`; then `by += fh4` |
| exit | `eax = [esp+0x3C] = by + fh4`, `esi = V` (reloaded from `[esp+0x30]`), `edi = R` |
| detour | `0x4340AA10 8B 4C 24 44 / 8D 70 06  mov ecx, [esp+44h]; lea esi, [eax+6]` (7 bytes) -> stub, resume `0x4340AAF8`. Stub must leave `eax` = new `by` (write it into the pushad `eax` slot `[esp+0x1C]` before `popad`) and also store it to `[esp+0x3C]`. |

### f) Weapon text (`V+0x114`)

| | |
|---|---|
| enable check | `0x4340AAF8 80 BE 14 01 00 00 00  cmp byte [esi+114h], 0` / `0x4340AAFF 74 29 jz 0x4340AB2A` |
| block | `0x4340AB01..0x4340AB2A` (next: weapon icon check) |
| inputs | `eax` = `by`, weapon id word `P+0x230` (`P` = `[esp+0x44]`), cx `[esp+0x24]`, `R` = `edi` |
| native | `esp_draw_weapon_text(R, id, cx, by+6, 0xC8FFFFFF, 0)` then `eax = [esp+0x3C] + fh4` (**not** stored back to `[esp+0x3C]`; only the icon reads it, in `eax`) |
| exit | `eax` = new `by`, `esi = V`, `edi = R` |
| detour (call site) | `0x4340AB01 6A 00 / 68 FF FF FF C8  push 0; push 0C8FFFFFFh` (7 bytes) -> stub, resume `0x4340AB2A`; stub puts the new `by` into the pushad `eax` slot |

`esp_draw_weapon_text` `0x433F25A1`: `void __stdcall (R, u16 weapon_id, int x, int y, u32 color, int* out_size /*nullable*/)`, `retn 18h`.
Prologue `55 8B EC 83 E4 F8 81 EC 98 00 00 00` (`push ebp; mov ebp, esp; and esp, -8` = 6 bytes; function-level hook is the simpler option).
Item def from `weapon_id` (import thunk at `0x433F25CC` / vf 0x10 / vf 0x08), localized via `sub_43397087`:
- localized (wide): `wcscpy` (`0x433F26D4`) then **uppercase `0x433F26E0` `call 774FD180h`** (`_wcsupr_s(buf, 64)` likely), `R->Text(edx = 0x14, x - 1, y, color, 0, buf, wcslen)` at `0x433F2716`;
- fallback (no localization): copy the script name (`def + 13`, ASCII), **uppercase `0x433F2656` `call 774FBEC0h`** (`_strupr_s(buf, 64)` likely), `TextF(R, x - 1, y, color, 0x14, 0, L"%hs", buf)` at `0x433F2679`.
To keep the original case: both are 5-byte `E8` calls (+ a `90` left by the dumper) to **cdecl** CRT functions (caller cleans: `add esp, 10h` at `0x433F26E6`, epilogue for the other), so writing `90 90 90 90 90` over `0x433F26E0` (orig `E8 9B AA 10 34`) and `0x433F2656` (orig `E8 65 98 10 34`) is stack-neutral and keeps the case.

### g) Weapon icon (`V+0x128`)

| | |
|---|---|
| enable check | `0x4340AB2A 80 BE 28 01 00 00 00  cmp byte [esi+128h], 0` / `jz 0x4340AB68`; also `byte_43468E58 == 0` and `w ([esp+0x90]) > 1` (`0x4340AB33..0x4340AB44`) |
| block | `0x4340AB46..0x4340AB68` (next: box) |
| inputs | `eax` = `by`, weapon id `P+0x230`, cx `[esp+0x24]`, color `[V+0x13C]`, `R` = `edi` |
| native | `esp_draw_weapon_icon(R, id, cx, by+5, V[0x13C], 0)` |
| exit | `esi = V` (box check); `eax` dead |
| detour (call site) | `0x4340AB46 6A 00 / FF B6 3C 01 00 00  push 0; push [esi+13Ch]` (8 bytes) -> stub, resume `0x4340AB68` |

`esp_draw_weapon_icon` `0x43325681`: `int __stdcall (R, u16 weapon_id, int cx, int y, u32 color, int* out_w)`.
Prologue `55 8B EC 83 E4 F8` (6 bytes). Ids `500..525` (knives) map to icon 42; otherwise `1..64`, else return.
`icon_cache(off_43469090)->get(R, icon, id, 25 /*raster size*/, &tex, &w, &h = 12)` (`sub_433591C2`);
**size: scaled to a fixed height of 12 px**: `s = 12.0f (dword_4346F8AC) / h; h = 12; w = w * s` (truncated).
Draw twice with `R` slot `0x5C` (texture: `edx = tex, x, y, color, 0, 0, w, h, 1`): shadow at `(cx - w/2, y)` with
`0xFF000000` alpha `min(color.a, 180)`, then the icon at `(cx - w/2 - 1, y - 1)` with `color`. `dword_4346F8AC` = `12.0f` has 13 data xrefs (shared) - do not write it; hook the function (or the call site) to change the size.

### h) Out-of-FOV arrow (`V+0x2B8`)

| | |
|---|---|
| gates | `0x43409D27` not dormant `[esp+0x1B]`, `0x43409D32` not teammate `[esp+0x43]`, `0x43409D3D 80 BE B8 02 00 00 00 cmp byte [esi+2B8h], 0`, then a spoofed vcall on `[esp+0x48]` (`0x43409D4A..0x43409D71`); every gate fails to `0x4340A195` |
| whole block | `0x43409D77..0x4340A18D`; detour `0x43409D77 8B 07 / 8D 8C 24 CC 00 00 00  mov eax, [edi]; lea ecx, [esp+0CCh]` (9 bytes) -> stub, resume **`0x4340A18D`** (`mov edi, [esp+1Ch]; mov esi, [esp+30h]` restores `R` / `V`) |
| triangle call only | args computed in `0x43409D77..0x4340A162`; detour `0x4340A166 FF 74 24 78 / 8B 44 24 20  push [esp+78h]; mov eax, [esp+20h]` (8 bytes) -> stub, resume **`0x4340A18D`** (not `0x4340A18B`: at the site `edi`/`esi` hold `x3`/`y3`, `0x4340A18D` reloads `R`/`V`) |
| values at `0x4340A166` | `x1 [esp+0x34]`, `y1 [esp+0x4C]`, `x2 [esp+0x38]`, `y2 [esp+0x0C]`, `x3 = edi`, `y3 = esi` (tip), color (pulsed alpha) `[esp+0x78]`, `R` = `[esp+0x1C]`, `P` = `[esp+0x44]` |
| native | `R->vf 0x28 Triangle(x1, y1, x2, y2, x3, y3, color)` at `0x4340A188` (`call [eax+28h]`, 3 bytes) |

Inputs available for a full replacement at `0x43409D77`: `P+0x208` origin, camera `0x43479CCC`, view
angles `0x43479CD8` (pitch) / `0x43479CDC` (yaw), size `V[0x2CC]`, radius `V[0x2E0]`, color `V[0x2F4]`,
pulse time `*(float*)*dword_4346A334`.

### i) Skeleton (`V+0x22C`)

| | |
|---|---|
| gates | `0x4340AC1C cmp byte [esp+1Bh], 0 / jnz 0x4340AE66` (dormant: skips skeleton and LoS/radar), `0x4340AC27 80 BE 2C 02 00 00 00 cmp byte [esi+22Ch], 0 / jz 0x4340AE1C` |
| whole block | `0x4340AC34..0x4340AE1C`; detour `0x4340AC34 8B 4C 24 10 / E8 D0 26 FF FF  mov ecx, [esp+10h]; call loc_433FD30D` (9 bytes, rel call not replayed) -> stub, resume `0x4340AE1C` (`mov edx, [esp+10h]` = ent, then V+0x268 check; needs `esi = V`, `edi = R`) |
| per-line | `0x4340ADDD FF B6 40 02 00 00  push [esi+240h]` (6 bytes) -> stub, resume `0x4340AE05` (`jmp 0x4340AE0B`, needs `edi = R`) |
| values at `0x4340ADDD` | child screen pos `int[2]` at `*(int**)[esp+0x60]`, parent index `[esp+0x50]`, screen array `int[2]` per bone at `esp+0xD50`, so parent = `[esp+0xD50 + p*8]`, `[esp+0xD54 + p*8]`; color `V[0x240]`, `R` = `edi`; studio hdr wrapper `[esp+0x34]`, bone cache `[esp+0x6C]` |
| native | `R->vf 0x20 Line(parent.x, parent.y, child.x, child.y, V[0x240])` at `0x4340AE02` |

The block overwrites `[esp+0x34]` (weapon) and `[esp+0x60]`/`[esp+0x6C]`; nothing after reads them.

### j) Line of sight - NOT FOUND; `V+0x268` is **Radar**

`V+0x268` (`0x4340AE26`): if `!byte_43468E58` and `!ent->m_bSpotted` (netvar decrypted live = `0x93D`) it
calls `sub_433C11EB(ecx = ent, 1)`, which calls a client.dll function through the pointer at
`*(void**)0x43477B48` (live `0x521A4040` = `client.dll + 0x1E4040`) via the spoof trampoline
`sub_433C0554`. That is the radar reveal, not a line. Block `0x4340AE38..0x4340AE66`, nothing to restyle.
No reader of `V+0x204` / `V+0x218` (the red `0xFF0000FF` cb/color pair, the best LoS candidate among the unmapped
pairs; `0x44`, `0x18C`, `0x308` also unmapped) was found with `cmp/mov/movzx [reg+204h/218h]` byte searches over the image;
`V+0x1A0`/`0x1B4` is Visualize aimbot (`loc_43330FEE`, from `sub_433F0AEB`). LoS length: unresolved.

### k) Reaching `V` from C++

- **`*(uint8_t**)0x434758DC` = `V`** (verified live: `0x33B59B50`, `[V] = 0x434725A0`, `V[0xC4] = 0x82FFFFFF`).
  Readers `0x433E7234`, `0x433F0B04`; cleared at `0x43331A5C` (dtor) - null-check it.
- Alternative: the feature vector at `0x43475A9C` (begin) / `0x43475AA0` (end) of `this` pointers; the
  entry whose `[entry] == 0x43471E04` is `V + 8` (index 15 live).
- Settings are plain values at `V + off` (byte for cb, `u32` ABGR-ish `0xAARRGGBB` color, int slider):
  `*(bool*)(V + 0xB0)`, `*(uint32_t*)(V + 0xC4)`.

### l) `esp_get_bbox` (`0x433404E2`) and helpers

```cpp
// P = per-player record (same one esp_paint keeps in [esp+0x44]); out = {x, y, w, h}
using esp_get_bbox_t     = bool(__fastcall*)(void* P, int out[4]);          // 0x433404E2, prologue 55 8B EC 83 EC 14
using get_player_state_t = void*(__fastcall*)(int ent_index);               // 0x433B8A2B (allocs 0x1700 on first use)
// P array: void* g_player_state[64] at 0x434797BC (index & 0x3F); may be null for unseen players.
// w2s: bool __fastcall(const float* world /*ecx*/, int* sx /*edx*/, int* sy /*stack*/) at 0x433F44F5 (stack cleanup not checked)
```
Uses `P+0x214` (top) and `P+0x1F0` (bottom), filled by `esp_record_update_points`; for dormant
players these are the last seen positions, same as skeet.

### Layout offsets (move health bar to bottom / right)

`by` is stored at `0x4340A61A` (`mov [esp+3Ch], eax`, between the name's `cmp` and `jz`); the right
column `x` / `y` are computed **after the name** at `0x4340A6A6..0x4340A6C4` (both name paths join at
`0x4340A6A6`). Nothing reads `[esp+0x3C]` between `0x4340A61A` and the ammo bar, so one detour covers both:

```
4340A6A6  8B 54 24 60     mov edx, [esp+60h]    ; w
4340A6AA  8B 44 24 20     mov eax, [esp+20h]    ; y
4340A6AE  83 C2 02        add edx, 2
4340A6B1  03 54 24 2C     add edx, [esp+2Ch]    ; edx = x + w + 2   (15 bytes, no rel32 / absolute operands)
4340A6B5  80 3D 7C 90 46 43 00  cmp byte_4346907C, 0   ; resume here
4340A6BC  89 44 24 74     mov [esp+74h], eax    ; right column y
4340A6C0  8A 44 24 1B     mov al, [esp+1Bh]
4340A6C4  89 54 24 70     mov [esp+70h], edx    ; right column x
```

Stub at `0x4340A6A6` (jmp over the 15 bytes): replay the 4 instructions, `pushad`, call C++, `popad`,
`jmp 0x4340A6B5`. At the stub (no pushes, `esp` = block `esp`):

| value | where (before `pushad`) | after `pushad` |
|---|---|---|
| bottom-stack `by` (= `y + h`) | `[esp+0x3C]` | `[esp+0x5C]` |
| right-column `x` (`x + w + 2`) | `edx` (becomes `[esp+0x70]` at `0x4340A6C4`) | pushad `edx` slot `[esp+0x14]` |
| right-column `y` | `eax` (becomes `[esp+0x74]` at `0x4340A6BC`) | pushad `eax` slot `[esp+0x1C]` |

C++ adds its offset to `[esp+0x5C]` (`by`) and/or the `edx` slot; `popad` then carries them on. Also live:
`esi = V`, `edi = R`, bbox `[esp+0x88..0x94]` (+0x20 after pushad).

Calling conventions (from the vtable `0x43472A80` the renderer at `*0x4347690C` uses; verified by `retn`):

| function | convention | stack |
|---|---|---|
| `R` slot `+0x10` FilledRect `0x433EB76A` | `__thiscall(R, int x, int y, int w, int h, u32 color)`; `edx` ignored (zeroed inside) | callee cleans, `retn 14h` |
| `R` slot `+0xA4` RectOutline `0x433C14DB` | `__fastcall(R /*ecx*/, int thickness /*edx*/, int x, int y, int w, int h, u32 color)` | callee cleans, `retn 14h` |
| `sub_433C652F` health | `int __fastcall(void* ent /*ecx*/)` (thiscall-compatible; `edx` not an input, clobbered) | no stack args, `retn` |

## Chams hook points (extra materials)

### Global (3)

**`*(uint8_t**)0x43475A1C` = chams object `C`** (live `0x360FCCB0`, `[C] = 0x4346F0E4`; >10 code readers).
Also equal at runtime (no code xrefs): `0x434757BC`, `0x434757EC`. Feature-vector entry 11 (`[e] = 0x434704B8`) is `C + 0x10`.
Slot `k` (0..7) = `C + 0x454 + k*0x44`.

### Material hook (2): `chams_update_material` `0x433C6694`

`IMaterial* __thiscall chams_update_material(C /*ecx*/, Slot* M /*stack*/)`, `retn 4`; 13 callers
(`0x433E66EA..0x433E6E33` in `chams_draw_model`, `0x4340679C`, `0x434069ED` in `chams_draw_player`,
plus `sub_43327FF7`, `sub_43336B64`, `sub_434019FB`, `sub_43417FC3`). Every caller uses the return value
directly for `ForcedMaterialOverride` / `SetMaterialVarFlag`, so replacing the return value per slot is enough.

Option A (entry, MinHook-style trampoline; prologue has no relative/absolute operands):
```
433C6694  55                 push ebp
433C6695  8B EC              mov ebp, esp
433C6697  83 E4 F8           and esp, -8
433C669A  81 EC 98 01 00 00  sub esp, 198h          ; 12 bytes, 4 whole instructions
```
`IMaterial* __fastcall hk(void* C, void* /*edx*/, Slot* M) { auto m = orig(C, 0, M); return my_mat_for(M) ?: m; }`
Calling the original keeps skeet's per-slot rebuild (type / color change) and the slot state current.

Option B (common exit, every path joins here):
```
433C7749  5F        pop edi
433C774A  8B C1     mov eax, ecx            ; ecx = returned IMaterial* (0 for type 6 / M == 0; C[0x678] for type 1)
433C774C  5E        pop esi                 ; esi = M (slot ptr; may be 0)
433C774D  8B E5     mov esp, ebp            ; 6 bytes
433C774F  5D        pop ebp                 ; resume here (then retn 4)
```
Stub: `pushad; push ecx; push esi; call pick (cdecl, returns IMaterial*); add esp, 8; mov [esp+18h], eax` (pushad
ecx slot) `; popad; pop edi; mov eax, ecx; pop esi; mov esp, ebp; jmp 0x433C774F`.
Slot layout reminder: `M[0]` skeet's IMaterial, `M[12]` (`+0x30`) type combo item (`[item+0x10]` = value),
`M[13]` (`+0x34`) colour item. Type 1 and type 6 do not touch `M[0]`.

### Menu row -> material slot (1, verified live)

Each slot's type combo / material colour are UI items stored inside `C` (`M[12]`, `M[13]`). Mapped by reading
`[M[12]+0x10]` for all slots against `ui.get` of every VISUALS > Colored models ref, then confirmed by
`ui.set` on Hands (slot 5 type changed 1 -> 3, restored).

| slot | `C+` | material combo row (lua ref order: cb, colour, **combo**, material colour) | passes that use it |
|---|---|---|---|
| 0 | `0x454` | **Player behind wall** (combo + 2nd colour) | enemy visible ("Player", cb + colour only) and enemy hidden |
| 1 | `0x498` | **Teammate behind wall** | teammate visible ("Teammate") and hidden |
| 2 | `0x4DC` | **Local player** | local player |
| 3 | `0x520` | **Local player fake** | fake / desync model |
| 4 | `0x564` | **On shot** (has an extra slider ref, duration) | on-shot hitbox model |
| 5 | `0x5A8` | **Hands** | viewmodel arms (`chams_draw_model` kind 2) |
| 6 | `0x5EC` | **Weapon viewmodel** | viewmodel weapon (kind 1 + model-name hash check) |
| 7 | `0x630` | **Weapons** | attached / dropped weapon models (kinds 5 / 7) |
| - | `0x678` | none (Shadow has cb + colour only) | Shadow / backtrack: shared material `C[0x678]`, not a slot |

So the "kind 1 / kind 2" labels in "Where the chams materials are used" above are swapped: `+0x5A8` is Hands,
`+0x5EC` is Weapon viewmodel. Combo values seen: `1` Solid, `3` Metallic, `4` Glow, `5` Bubble,
`6` Original (`chams_update_material` returns 0 -> no override); `2` is the phong type (Shaded), `0` the bare
VertexLitGeneric (names for 0 / 2 not confirmed). Note type 1 (Solid) returns the shared `C[0x678]`, so
Solid slots and Shadow share one IMaterial - do not modify skeet's material, return your own.

### Colour / alpha per pass (4)

`chams_draw_model` (`0x433E655C`, chams vtable slot 9) is `__thiscall(C, IStudioRender* sr, DrawModelResults_t* res,
const DrawModelInfo_t* info, matrix3x4_t* bones, float* flex, float* flexDelayed, const Vector* origin, int flags)`,
`retn 20h` (`[ebp+8]` = `sr` .. `[ebp+0x24]` = `flags`). It saves `sr+0x240` (0x38 bytes: colour mod, alpha,
forced material) at entry and restores it after the final draw (`0x433E70E6`), so every override is undone per model.
For players it builds a pass descriptor at `[esp+0x44]` and calls slot 10 `chams_draw_player` (`0x433E70A3`):

```c
struct PassDesc { u32 flags; u32 vis_color; u32 hid_color; Slot* slot; };  // flags: 1 local, 2 ?, 4 visible, 8 hidden, 0x10 shadow
// enemy:    vis C+0x118 ("Player" colour), hid C+0x140 ("Player behind wall" colour), slot C+0x454; flag 4 <- Player cb C+0x104, flag 8 <- PBW cb C+0x12C
// teammate: vis C+0x190, hid C+0x1B8, slot C+0x498 (cbs C+0x17C / C+0x1A4)
// local:    vis C+0x208, slot C+0x4DC (cb C+0x1F4)
// shadow:   bit 0x10 from Shadow cb C+0x3FC && cl_lagcompensation; colour C+0x410, material C+0x678
```

Order in `chams_draw_player` (`IStudioRender` vf `+0x6C` SetColorModulation(float[3]) via `sub_433F4C0E(sr, u32 rgb)`,
`+0x70` SetAlphaModulation(float), `+0x84` ForcedMaterialOverride(mat, 0, -1)):

| pass | colour set | material | alpha | draw |
|---|---|---|---|---|
| hidden (`&8`, not local) | `0x43406790` `hid_color` | `0x4340679C` update_material, then `$ignorez 1`, `$nofog 1` | `hid_color.a/255`, or `1 - C[0x64]/100` when `C[0x64] != 100`; only lowered (`< sr+0x24C`) | `0x43406878` original DrawModel (own call), then override reset `0x43406889` |
| visible (`&4`) | `0x434069E1` `vis_color` | `0x434069ED` update_material, `$ignorez 0`, `$nofog 0`, override set | `vis_color.a/255` if lower than current | **not here**: returns, the draw is the final original DrawModel in `chams_draw_model` at `0x433E70D4` |

Colour/alpha are set on `sr` **before** `chams_update_material` is called, so a replacement IMaterial returned by
the hook gets the slot colour automatically as long as it honours colour/alpha modulation (VertexLitGeneric /
UnlitGeneric do; avoid `$color2`-only or additive shaders that ignore it). The material's *second* colour
(`M[13]`) is baked into skeet's own material vars only - replicate it yourself if wanted.

`$ignorez` / `$nofog` are set by skeet on whatever material the hook returns (`SetMaterialVarFlag` vf `+0x74`),
so a shared material of ours used for both passes is flipped per pass - fine because each pass sets it first.

Interference:
- **Local player transparency** (multiselect Grenade/Scoped) value is at `C+0x294` (verified by `ui.set` diff);
  the effective percent `C[0x64]` (100 = off) only changes alpha via `+0x70` - no material change.
  Without a hidden pass it temporarily sets `$ignorez`/`$nofog` on the model's own materials (`0x434068D0..0x434069C0`).
- **Disable model occlusion** and **Ragdolls**: toggling them changes no byte in `C+0..0x700`; they are not read
  in the chams draw path - no interference with the material override.

### Second draw pass / overlay layer (5)

There is no DrawModel for the visible pass inside `chams_draw_player`; the visible draw is the **last** call of
`chams_draw_model` (used for every model kind, players included):

```
433E70A6..433E70D4  push [ebp+24h] .. push [ebp+0Ch]; mov ecx, esi; call orig DrawModel   ; sr->vf 29 (+0x74)
433E70DB  6A 38           push 38h            ; <- detour here (6 bytes, no rel/abs operands)
433E70DD  8D 44 24 6C     lea eax, [esp+6Ch]
433E70E1  FF 74 24 5C     push [esp+5Ch]      ; resume
433E70E6  E8 ...          call memcpy         ; restores sr+0x240 (colour, alpha, forced material)
```

At `0x433E70DB`: `esi = sr` (IStudioRender*), `edi = C`, skeet's override/colour/alpha of the visible pass still
active, args intact in the frame: `res [ebp+0x0C]`, `info [ebp+0x10]`, `bones [ebp+0x14]`, `flex [ebp+0x18]`,
`flexDelayed [ebp+0x1C]`, `origin [ebp+0x20]`, `flags [ebp+0x24]`. Pass descriptor `[esp+0x44]` is only
meaningful on the player path; identify the entity from `info` instead (`info+0x18` = IClientRenderable*,
entity = renderable - 4, as skeet does at `0x433E6A00`).
Stub: `pushad; push ebp; call overlay /*cdecl*/; add esp, 4; popad; push 38h; lea eax, [esp+6Ch]; jmp 0x433E70E1`.
Anything the overlay sets on `sr` is undone by the memcpy right after.

Calling the original DrawModel again (bypasses skeet's hook, so no recursion):
```cpp
using DrawModel_t = void(__thiscall*)(void* sr, void* res, const void* info, void* bones,
                                      float* flex, float* flexDelayed, const float* origin, int flags); // callee cleans 0x1C
auto hook_meta = *reinterpret_cast<uintptr_t*>(*reinterpret_cast<uintptr_t*>(sr) - 8);   // [vtable - 8]
auto orig_vt   = *reinterpret_cast<void***>(hook_meta + 8);                                // original vtable
auto draw      = reinterpret_cast<DrawModel_t>(orig_vt[29]);                              // +0x74
// skeet decodes 0x74 as bswap(0xED05B3D0 + 1) + 0x2E4CFA87
sr_vt[27] SetColorModulation(float rgb[3]); sr_vt[28] SetAlphaModulation(float);
sr_vt[33] ForcedMaterialOverride(mat, 0 /*OVERRIDE_NORMAL*/, -1);
draw(sr, res, info, bones, flex, flexDelayed, origin, flags);
```

Hidden pass only (behind-wall overlay): after its own draw in `chams_draw_player`,
`0x4340687F 8B 07 / 8B CF / 6A FF` (`mov eax, [edi]; mov ecx, edi; push -1`, 6 bytes), resume `0x43406885`
(after replaying them). There `edi = sr`, `esi = PassDesc*`, args at `[ebp+0x14..0x2C]` of `chams_draw_player`
(`__thiscall(C, saved_state, ent [ebp+0xC], sr [ebp+0x10], res, info, bones, flex, flexDelayed, origin, flags, PassDesc* [ebp+0x30])`, `retn 2Ch`).
The overlay drawn there inherits `$ignorez` only if its own material sets it.

### Per-pass materials: every `chams_update_material` call site

All 13 callers (`ret` = return address an entry hook sees at `[esp]`). Slot = pushed `Slot*` (`C + off`).

| ret | caller | slot | row / pass |
|---|---|---|---|
| `0x434069F2` | `chams_draw_player` visible | desc slot: `0x454` / `0x498` / `0x4DC` | **Player** visible / **Teammate** visible / **Local player** (tell apart by slot) |
| `0x434067A1` | `chams_draw_player` hidden (`&8`, never local) | `0x454` / `0x498` | **Player behind wall** / **Teammate behind wall** |
| `0x433E6E38` | `chams_draw_model` desync model (gate `sub_43369C23`) | `0x520` | **Local player fake** |
| `0x43328083` | `sub_43327FF7` (from `chams_draw_model` `0x433E6653`) | `0x564` | **On shot** |
| `0x433E6C13` | `chams_draw_model` (gate `C+0x30C`) | `0x5A8` | **Hands** |
| `0x433E6744` | `chams_draw_model` (gate `C+0x35C`) | `0x5EC` | **Weapon viewmodel** (generic) |
| `0x433E6C85` | `chams_draw_model`, viewmodel hash `0xF8DBA852` | `0x5EC` | **Weapon viewmodel**, model with per-submaterial override (`ForcedMaterialOverride(mat, 3, 0/1)`) |
| `0x433E6CCC` | same, hash `0x9F053037` | `0x5EC` | **Weapon viewmodel**, same special case |
| `0x433E66EF` | `chams_draw_model` (gate `C+0x3AC`, team check `C+0x17C`) | `0x630` | **Weapons** (attached / dropped weapon models) |
| `0x433E6998` | `chams_draw_model`, models whose owner (`sub_433B1A30(renderable)`) is a player: builds the player desc, visible only (`$ignorez 0`), then the final draw | desc slot `0x454` / `0x498` / `0x4DC` | owner's **visible** row (player-attached / ragdoll-like models; exact entity class not confirmed) |
| `0x43336B7F` | `sub_43336B64` getter | `0x454` | not drawing: Lua material-name helper `sub_43408733` compares an IMaterial* with these to name it (`"chams"` etc.) - **return skeet's own material** here |
| `0x43401A16` | `sub_434019FB` getter | `0x5A8` | same helper (hands) |
| `0x43417FDE` | `sub_43417FC3` getter | `0x5EC` | same helper (viewmodel) |

Visible vs behind wall for the same slot is only distinguishable by return address (`0x434069F2` vs `0x434067A1`).
Colour for the pass (`vis_color` / `hid_color`) is already applied to `sr` when the hook runs.

### Shadow / History pass material

`chams_draw_player`, after the bones for the history record are built (`esi = C`, `edi = sr`):
```
434066D9  8B 8E 78 06 00 00   mov ecx, [esi+678h]     ; shared material (also Solid's)  <- detour (6 bytes, no abs/rel)
434066DF  89 4C 24 18         mov [esp+18h], ecx      ; resume here
434066E3  85 C9               test ecx, ecx
434066E5  74 24               jz 0x4340670B           ; 0 -> draw without override
434066E7  ...                 $ignorez = byte C+0x12C ("Player behind wall" cb) on [esp+18h]; ForcedMaterialOverride([esp+18h], 0, -1)
4340670B  ...                 original DrawModel (flags | 0x824), then override reset, alpha restore
```
Stub: `pushad; push esi; call pick_shadow /*cdecl, returns IMaterial**/; add esp, 4; mov [esp+18h], eax`
(pushad `ecx` slot) `; popad; jmp 0x434066DF`. Colour (`C+0x410`) and alpha were set before (`0x434066C1..0x434066D4`).
Shadow does **not** go through `chams_update_material`, so the entry hook never sees it.

### "Original" (type 6) behind wall

The hidden pass still calls `chams_update_material` (`ret 0x434067A1`); type 6 returns 0, so the override and
`$ignorez` are skipped (`jz 0x434067DB`) and the model draws with its own materials **without** `$ignorez`.
Returning a material there makes skeet apply `$ignorez 1` / `$nofog 1` and the override as for any type.
The loop that sets `$ignorez`/`$nofog` on the model's own materials (`0x434068D0..0x434069C0`) is a different
branch: no hidden pass (`!(flags & 8)`) and transparency `C[0x64] != 100`; it never calls `chams_update_material`.

## Chams type combo: values past Original (6)

### Q1: `chams_update_material` with type >= 7 (safe, falls into the "Default" path)

No jump table and no array indexed by type anywhere in it; every test is a compare chain:
```
433C66B5  mov eax,[esi+30h]; mov eax,[eax+10h]
433C66BB  sub eax,1 / jz 433C7753        ; 1 -> return C[0x678]
433C66C4  sub eax,5 / jz 433C7749        ; 6 -> return 0
433C66CF  call 4336BB4B                  ; ensure slot[0] material (VertexLitGeneric "m%I64u", type independent), eax = slot[0]
433C6819  type==1 || type==6 -> return   ; re-check
433C682D  type==0 -> cache hit if slot[+0x38]==0
          else   -> cache hit if slot[+0x38]==type && slot[+0x3C]==*(int*)(slot[+0x34]+0x10)   (last type, last colour)
433C684B  rebuild: find material vars into slot[+4..+0x2C] (names decoded inline, not a table)
433C6ECC  mov [ecx+38h], eax             ; slot[+0x38] = type (last-type cache)
433C6ECF  cmp 3/2/4/5, else jnz 433C771C ; anything else skips all var writes + Refresh
433C7706  slot[+0x3C] = colour; Refresh  ; only reached for 2..5
```
Type >= 7: no crash, no OOB. It returns the slot's own `slot[0]` material, vars untouched (so it looks like whatever
type last configured it; for a slot never set it's plain VertexLitGeneric = "Default"). Because `slot[+0x3C]` is only
written for 2..5, the cache never hits for >= 7, so the cheap var lookup re-runs every call (harmless).
Slot fields: `+0x00` IMaterial*, `+0x04..+0x2C` IMaterialVar* cache, `+0x30` type combo, `+0x34` colour element,
`+0x38` last type, `+0x3C` last colour.

### Q2a: draw-path and getter callers never read the type

Scanned every `[x+30h]` -> `[..+10h]` load in the binary: the only hits are the three inside `chams_update_material`
(`0x433C66B5`, `0x433C680F`, `0x433C6EC2`). No direct `[C+0x484/0x4C8/..+0x660]` (slot+0x30) reads in the chams code.
- `chams_draw_player` hidden `0x4340679C` / visible `0x434069ED`: only `test eax,eax`; 0 -> skip `$ignorez`/`$nofog`
  and `ForcedMaterialOverride` (`jz 0x434067DB` / `jz 0x43406A2C`). Pass flags (`PassDesc.flags` 4/8) come from the
  checkboxes, not the type. So "type 6" = "returned 0"; there is no caller-side `type==6` / `type==1` test.
- `chams_draw_model` callers `0x433E66EA, 0x433E673F, 0x433E6993, 0x433E6C0E, 0x433E6C80, 0x433E6CC7, 0x433E6E33`:
  same, null check on the result only (no `+10h` read of a slot item anywhere in `0x433E655C..0x433E7110`).
- `sub_43327FF7` (`0x4332807E`, slot `+0x564` On shot): null check, then `$ignorez` (`0x8000`) on the result.
- `sub_43336B64` / `sub_434019FB` / `sub_43417FC3`: 5-instruction getters (`lea eax,[C+454h/5A8h/5ECh]; push; call`),
  return value passed straight out (used by the Lua material-name helper `sub_43408733`).
So a value >= 7 is invisible to every caller: they only see whatever IMaterial* the function returns.

### Q2b: UI-side readers of the combo value

- The combo value lives in a **config var**, not the element: `M[12]` points to a 0x14-byte var
  `{next, prev, u32 hash @+8, u16 size @+0xC, u8 kind @+0xE (3 = int), value @+0x10}` linked into the global
  list `0x434798BC` (init `sub_43482470(hash, default)` -> `sub_43385AE4` push). The combobox element's value
  pointer `+0x5C` points at that `value`.
- `OnValueSet` `0x433ADEE6` (vtable `+0x1C`): `v = *[el+5Ch]`; linear search of Vars (`(+0x80 - +0x7C)/20`) for an
  entry whose **`Index` (+0x10) == v**; found -> `SelectedItem (+0x78) = position`; not found -> nothing (no clamp,
  no write-back, `SelectedItem` keeps the old position). So items are matched by their `Index` field, not position:
  appended items must carry `Index = 7, 8, ...`.
- `set_value` `0x433F49B3(el, v)`: `*[el+5Ch] = v` then vtable `+0x1C`. Callers: click in open list `0x4332540C`
  (bounds-checked position -> `Vars[pos].Index`), keyboard/scroll `0x4339DFE0` (`cmovb` clamp to count-1),
  Lua `ui.set` by name `0x4339F97E` (string match, no match -> no set), others for other element types.
- Item text paint `0x433B1508`: `if (pos < count)` before reading `Vars[pos]` - safe.
- The chams preview (our code, `docs/skeet_chams_preview_re.md`) only reads the type through the same var.
No other code reads `M[12]+0x10`; nothing indexes a table with it.

### Q3: config load/save never checks the value against the combo

Config vars are serialized by hash through the var list (`sub_43341D90` iterates `0x434798BC` and dispatches
`sub_433ADE66` -> per-kind handler table `0x43472D34[kind*12]`; diff/merge loop `0x433D0EB1` uses
`0x43472D38[kind*12]` with the stored size). The var has no link to its UI element, so a saved `9` is loaded as a
raw `9`. If our items are not yet appended when the config loads, `OnValueSet` finds no `Index == 9` and just
leaves the displayed item stale; the value itself survives (and is saved back as 9).
Caveat: the per-kind handler table `0x43472D34` is filled at runtime (`FFFFFFFF` in the dump), so the int handler
body itself was not read; conclusion rests on the var layout (no element pointer) and `OnValueSet` behaviour.

### Q4: recommendation

1. Entry hook on `chams_update_material`: `t = *(int*)(M[12]+0x10); if (t >= 7) return my_mat(t, M);` and do **not**
   call the original for those. No value swapping needed: nothing outside this function reads the type, and
   the original with `t >= 7` is safe anyway (Q1). Not calling it also avoids the per-call cache-miss work.
   Skipping it leaves `M[+0x38]` (last type) at the previous value; when the user goes back to that same type with
   the same colour the cache hits and `M[0]` is still configured for it, so it is correct.
2. Append the combo items with `Index = 7, 8, ...` (Vars entry `+0x10`), then call the element's vtable `+0x1C`
   (`0x433ADEE6`) once so `SelectedItem` resyncs for a config value loaded before the items existed.
3. Callers that act on the result (no raw-type handling needed): hidden pass `0x434067A1` sets `$ignorez 1`/`$nofog 1`
   on our material, visible `0x434069F2` sets them to 0, `0x43328083` (On shot) sets `$ignorez 1`; the three getters
   (`0x43336B7F`, `0x43401A16`, `0x43417FDE`) feed the Lua material-name helper - return skeet's own material there
   (check return address) if that helper matters.

## Glow object writes (for glow styles)

Static, IDA on the skeet dump. Code at `0x43385D9A..0x433861F2` was undefined in the IDB and was
turned into instructions there (IDB only, no byte patched).

### 1. Who writes the glow objects

- `g_glow_mgr` = `dword_43467460` (pointer to CGlowObjectManager: `[+0]` = definitions array,
  `[+0x0C]` = count, `[+0x14]` = m_nFirstFreeSlot). `dword_4346832C` = the game's
  RegisterGlowObject (found by skeet; called as `ecx = mgr, edx = 0, xmm0..2 = 0, xmm3 = alpha`,
  stack `ent, &color, occluded, unoccluded, -1`).
- **`glow_set` `0x43403018`** (`ecx = ent`, `edx = glow index`, stack `float color[4]*`, unused,
  `retn 8`): `def = mgr[0] + idx*0x38`. **Skips if** `def.color/alpha (+0x08..+0x14)` equal
  `color[0..3]` **and** `def+0x28 != 0`. Otherwise, if `def+4 == ent` and `def+0 == -2` (in use), it
  sets `mgr+0x14 = idx`, calls `RegisterGlowObject(ent, color, 1 /*occluded*/, 0 /*unoccluded*/, -1)`
  with alpha `color[3]`, so the game rewrites the whole slot (style 0, no bloom, stencil 0), then
  restores `mgr+0x14`. Skeet never writes the bytes itself.
- `glow_clear` `0x4340BF38` (`ecx = ent`, `edx = idx`): same trick with color 0, alpha 0,
  occluded 0, unoccluded 0 (skips if alpha already 0 and `+0x28 == 0`).
- **`esp_glow_update` `0x43385D9A`** (`this = V+0x18`, ESP feature object `V`):
  vtable `0x43472170` slot 3. Steps, in order:
  1. Players (`[V+0x164]` Glow checkbox, `byte_43468E58 == 0`, `byte_4346A65C` key on): color =
     `V+0x178` bytes / 255 (alpha = menu alpha). Loop `i = 1..maxclients` (`dword_43469300`),
     skips per-player flag `byte_4347BE29 + i*0x20`, dormant / dead / teammate (unless
     `V+0x254`), then `glow_set(ent, ent->m_iGlowIndex, color)` at `0x43385F41`.
  2. Dropped weapons (`V+0x290` bit 4): entities `maxclients+1 .. highest`, color `V+0x2A4`,
     `glow_set` at `0x43386073`, `glow_clear` at `0x4338607C` when off (one-shot via `V+0x6B8`).
  3. Planted bomb (`V+0x330`, color `V+0x344`, alpha 1.0): registers a new glow object itself if
     the entity's index is -1 (`0x433861C0`), else `glow_set` at `0x433861D4`.
- Reached each frame through the feature dispatcher **`0x4341B45A`** (iterates the feature list
  `dword_43475988..dword_4347598C`, `call [vtbl+0x0C]` = slot 3 for every feature). Its only
  reference is a function-pointer table entry at `0x434705F0` (no direct `call`); the hook that
  calls it was not resolved statically (the caller goes through that table). It is the
  "post screen effects" event: it runs after Lua `pre_render`/`paint` and before the glow is
  drawn, matching the live observation, so it runs **before** the original
  DoPostScreenSpaceEffects (which calls RenderGlowEffects).
- Note: because of the skip test, skeet only rewrites a player slot when the color/alpha at
  `+0x08..+0x14` differs from the menu color or `+0x28 == 0`. Changing only `+0x29/+0x2A/+0x30`
  (keeping color, alpha and occluded=1) is not undone by skeet; changing the alpha is.

### 2. Hook point: after all glow writes, before the render

**`0x433861EB`**, the shared epilogue of `esp_glow_update` (every path ends here: `0x4338608D`,
`0x433861DE`, `0x433861E6`; nothing jumps into `0x433861EC..0x433861F2`). Runs once per frame,
after the player, weapon and bomb glow writes.

```
433861EB  5F          pop  edi
433861EC  5E          pop  esi
433861ED  5D          pop  ebp
433861EE  5B          pop  ebx
433861EF  83 C4 4C    add  esp, 4Ch
433861F2  C3          ret
```

Overwrite 7 bytes `5F 5E 5D 5B 83 C4 4C` (no relative operands) with `jmp stub` + 2 nops. Stub:
`pushad; pushfd; call our_glow_fixup; popfd; popad; pop edi; pop esi; pop ebp; pop ebx;
add esp, 4Ch; jmp 0x433861F2` (or just `ret`, `0x433861F2` is a plain `ret`). Registers are not
useful here (`esi` is clobbered in the bomb path): read the manager from `[0x43467460]`
(`[mgr+0]` = array, `[mgr+0x0C]` = count) or our own client.dll pointer. `eax`/`ecx`/`edx` are
dead (the function returns void).

### 3. CRC range

`esp_glow_update` `0x43385D9A..0x433861F3`, `glow_set` `0x43403018`, `glow_clear` `0x4340BF38` are
all **inside** `0x4331E000..0x43423B12`: a patch at `0x433861EB` must be installed in dllmain
before skeet's `extra()` runs.

### 4. Non-player glow, stencil, style

- Yes: dropped weapons (`V+0x290` bit 4, color `V+0x2A4`), planted bomb (`V+0x330`, color
  `V+0x344`, alpha 1.0), both in `esp_glow_update` above. Also grenade projectiles: per-class
  callback `0x4332226A` (registered for 4 class hashes at `0x43483F2C..0x43483FA2`), color
  `dword_43468F60` rgb, alpha 1.0, `glow_set` at `0x4332246C`; it is not called from
  `esp_glow_update` (its caller, the per-class entity callback table, was not traced, so its
  order vs. the hook point is not proven).
- Skeet never writes `+0x2C` (stencil test value) or `+0x30` (style): every write goes through
  the game's RegisterGlowObject (`dword_4346832C`), which resets them to 0. The only fields
  skeet passes are color, alpha, occluded (1, or 0 to clear) and unoccluded (always 0).

## Hit marker sound

Static, IDA on the skeet dump (read-only, nothing patched). Strings were decoded by brute-forcing the
stack-XOR immediates (dwords XOR one 32-bit key broadcast with `pshufd`).

### 1. Handler, checkbox read, play call

Not part of the ESP object `V`: hit marker / hit marker sound live in their own feature object `H`
(heap, `0x4C` bytes, factory `0x43484954` -> ctor **`hitmarker_ctor` `0x43486513`**; vtables
`[H] = 0x4347253C`, `[H+8] = 0x4346F6A8`). Ctor registers:

| item | hash | value | meaning |
|---|---|---|---|
| `H+0x10` | `0x9C345DFA` | `H+0x20` (byte) | **Hit marker** (sets timer `H+0x38 = 0.4f` on hit) |
| `H+0x24` | `0x69C9D9F2` | `H+0x34` (byte) | **Hit marker sound** |
| `H+0x3C` | | `{char* begin, end, cap}` | sound name buffer (see 2) |

It then registers an event callback: `0x4336BAAD(ecx = 0x89FA8001 /*event hash, player_hurt*/, {H, 0x433BFDF6})`
at `0x43486619..0x4348662B`. `0x433BFDF6` is a thunk (`push [esp+4]; push edx; call 0x4337F176; retn 4`).

**`hitmarker_on_player_hurt` `0x4337F176`** (`ecx = H`, stack `event, local`; `retn 8`):
```
4337F17F  cmp byte ptr [esi+34h], 0   ; Hit marker sound
4337F183  jnz ...
4337F185  cmp byte ptr [esi+20h], 0   ; Hit marker   (both off -> return)
...       event key 0x455B4DBF (attacker) -> engine[0x4346A514]->GetPlayerForUserID (+0x24) == GetLocalPlayer (+0x30)
...       event key 0x8361150E (userid)   -> index 1..64 -> entitylist[0x4346A890]->GetClientEntity (+0x0C)
4337F247  call 0x4339EF8C             ; victim is enemy
4337F250  cmp byte ptr [esi+34h], 0   ; <- Hit marker sound checkbox read
4337F254  jz  4337F29D
4337F256  cmp byte_43468E58, 0        ; global visuals-suppress flag (same one esp_glow_update checks)
4337F25F  mov ecx, dword_434689C0     ; g_surface (vgui ISurface*), null-checked
4337F269..4337F28C  scans dword[64] at [0x4346D558] for == local idx, sets it to 0x7FFFFFFF (side effect, not sound)
4337F292  mov eax, [ecx]
4337F294  FF 76 3C            push dword ptr [esi+3Ch]      ; sound name (char*)
4337F297  FF 90 48 01 00 00   call dword ptr [eax+148h]     ; ISurface::PlaySound (vfunc 82)
4337F29D  cmp byte ptr [esi+20h], 0   ; Hit marker -> H+0x38 = 0.4f
```
Play call instruction: **`0x4337F297`**.

### 2. How the sound name is supplied

Stack-XOR string decoded **once in the ctor** (`0x43486581..0x43486614`): 9 dwords at `[esp+10h..30h]`,
key `0x3E5A3258` (stored at `[esp+0Ch]`), decoded in place to
**`"buttons/arena_switch_press_02.wav"`** (33 chars + NUL = 34 bytes). It is then copied by
`0x433B2213` (`ecx = H+0x3C`, arg = cstr; vector<char>-style range assign: `[+0]` begin, `[+4]` end,
`[+8]` cap) into a **heap buffer** whose pointer is `*(char**)(H+0x3C)`. The handler pushes that
pointer directly; there is no per-hit decode.

### 3. Patch point

**`0x4337F294`, 9 bytes `FF 76 3C FF 90 48 01 00 00`** (`push [esi+3Ch]` + `call [eax+148h]`, no
relative operands). State there: `esi = H`, `ecx = g_surface`, `eax = [g_surface]` (vtable). `eax`,
`ecx`, `edx` are dead after the call (next insn `0x4337F29D` only uses `esi`). Overwrite with
`jmp stub` + 4 `nop`:
```
stub: mov  edx, [g_hitsound_name]     ; our const char* (relative to sound/), or 0
      test edx, edx
      jnz  1f
      mov  edx, [esi+3Ch]             ; fallback: skeet's own "buttons/arena_switch_press_02.wav"
1:    push edx
      call dword ptr [eax+148h]       ; ISurface::PlaySound
      jmp  0x4337F29D
```
Exactly one sound plays, and skeet's checkbox (`H+0x34`) plus the enemy / attacker checks still gate it.

- Callee: **`ISurface::PlaySound(const char* fileName)`**, vgui surface vfunc 82 (`+0x148`), `__thiscall`
  (`ecx = surface`, callee pops the 4-byte arg). Surface pointer: `*(void**)0x434689C0`. Calling it
  ourselves: `((void(__thiscall*)(void*, const char*))(*(void***)s)[82])(s, "hitsounds/foo.wav")`.
- **Volume:** not set anywhere; PlaySound has no volume argument. For a volume control, NOP the call
  (`0x4337F297`, 6 bytes) and play ourselves via `ClientCmd_Unrestricted("playvol <file> <vol>")`.
- No-code alternative (not verified): write our own pointer into `*(char**)(H+0x3C)` (heap data, not
  CRC'd); restore the original before unload, because the dtor frees that buffer. `H` is reachable as
  `esi` in the handler; no global holding `H` was found (the factory at `0x43484954` has no direct xref).

### 4. CRC range

Handler `0x4337F176..0x4337F2B4` and the patch point `0x4337F294` are **inside** `0x4331E000..0x43423B12`:
install the patch in dllmain before skeet's `extra()` runs (same as the glow hook). The ctor / string
decode (`0x43486513..0x43486638`) is outside the range, but it runs at init and the string goes to the heap,
so patching it is not useful.
