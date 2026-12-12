# Community build ("skeet_client hackvshack.net.dll") port notes

Binary: full source rewrite of skeet (clang/libc++, Itanium RTTI + symbols kept), NOT a patched dump.
So nothing maps to our dump's addresses; only behaviour is portable.

## ESP preview (`skeet::ui::EspPreview`)
- Ctor 0x101ef730 `EspPreview(MenuWindow&, const Tab&, ConfigRegistries&, IconCache*)`: registers itself as a
  `MenuPanel` on the MenuWindow (vector at window+0x7c). `visible()` 0x101efb20 = menu open && active tab == the
  tab passed in (the Visuals/Players tab). So it's a separate panel docked beside the menu, only on that tab.
- `Values` ctor 0x101f6110: 81 `ConfigLink`s looked up by key hash (box, name, health, ammo, distance, flags,
  weapon text/icon, glow, skeleton, colors...). Preview reads the live ESP config, no copy.
- `draw` 0x101f1ec0: `draw_window_frame` + `draw_window_accent` (same skeet window look), title "ESP Preview",
  then `draw_model`, then the *same* ESP routines the in-game ESP uses on a fake target rect:
  draw_box_styled / draw_box_3d, draw_name_styled, draw_health_styled, draw_ammo_styled, draw_distance_styled,
  draw_flags(default_flag_entries), draw_weapon_icon, preview_steam_avatar_texture.
  Lambda $_3 0x101f46b0 draws triangles (out-of-FOV arrow sample).
- `draw_model` 0x101efd90: reads an .mdl via IconCache::read_game_file, `parse_studio_model` +
  `studio_skeleton`, loads VTF textures, then **CPU software rasterizer** `render_studio_model(mesh, textures,
  ModelScene, w, h, yaw, ...)` -> `IconCache::upload_image` -> `RenderQueue::texture`. Re-renders only when the
  ModelScene (yaw/size/...) changes. Skeleton drawn with `line`, background `vertical_gradient`.
- `mouse` 0x101efb40: drag inside the panel rotates the model (yaw wrapped with fmodf).

## Weapon preview (`skeet::ui::WeaponPreview`, 0x102c02e0..)
Same rasterizer idea for weapon models in the skins menu (Model3D::load_definition, update_paint for skin paint
kits, orbit camera with reset button).

## Other items seen
- `skeet::ui::KeybindManager` ("Show/Hide keybinds", "No keybinds bound yet") + hud::draw_info_windows
  (keybind list / spectator list / watermark info windows, "(no spectators)").
- `skeet::ui::LuaEditor` ("Open In Lua Editor", "Editor Options").

## What was ported (2026-11-24)
- ESP preview -> extended the existing `lua/player_preview.lua` (madrillasense already renders the real agent
  model with skeet's chams through `skeet/player_preview.cpp`, which beats the community build's CPU rasterizer).
  Added: Weapon icon (game's `equipment/elite.svg` read via VBaseFileSystem011), Money split from Flags,
  Line of sight (follows the drag yaw), Visualize sounds ring at the feet, Out of FOV arrow sample.
  Not shown: Skeleton (needs the CMergedMDL bone matrices from our dump), Glow (needs a second model pass in C++).
- Keybind list (NL style), spectator list, watermark -> new `lua/info_windows.lua` (VISUALS > Other ESP > Info windows).
  Also lists madrillasense right-click binds via new native `skeetsdk.binds()` (feature_binds.cpp).
- Auto buy -> new `lua/auto_buy.lua` (MISC > Miscellaneous).
- Configs auto-loading their Luas: already in `skeet/config_scripts.cpp`, nothing to port.
- Skipped: Lua editor (big UI widget, low value next to an external editor), custom model changer
  (`lua/model_changer.lua` already exists), weapon preview (`lua/skin_preview.lua` already exists),
  ragebot fixes (source rewrite, nothing maps to our dump).

## Second pass: matching their preview (draw 0x101f1ec0)
- Skeleton: the build's preview skeleton is a hardcoded stick figure, not bones (neck 16, chest 40, pelvis 115,
  shoulders +-24@43, elbows +-32@76, hands +-32@108, knees +-9@168, feet +-9@220; black alpha 0xA0 outline pass).
  Ported as-is, turned with the drag yaw.
- Glow: lambda $_3 redraws the model's triangles at 8 offsets in the glow colour (alpha 0x38..0x58) under it.
  Ported in C++ (player_preview.cpp): 8 flat-material draws of the model offset 0.3 units, glow alpha * 0.35.
- Flags (default_flag_entries 0x1013fae0, colours ABGR): H, K, HK, ZOOM (light blue), BLIND, RELOAD, C4/VIP/DEFUSE
  (red), FD, PIN, HIT, O, X. Preview draws "$16000" in the money colour first, then mask 0x80a (K, ZOOM, HIT),
  from box right + 2.
- Chams colour: CMDL::Draw sets colour/alpha modulation from CMDL::m_Color (white), overriding ours. Now written
  into m_Color (found by its white default at object +0x4A/+0x48/+0x46; Oversee says CMDL+0x46).
- Weapon preview showing the player model: both previews hid their drawing under the menu's top-left corner.
  Player preview now hides against the menu's right edge; menu_anim skips corners overlapping it.

## Third pass: extra ESP / chams options (2026-11-24) - inventory

Checked live (ui.reference on our skeet, VISUALS) and in `lua/` + `skeet/`. "Have" = our dump already has it natively.

| Option (community build) | madrillasense today | Fits as |
|---|---|---|
| Box type Default/Corner, Fill box, Fill gradient + 2 colors, Fill opacity, Outline, Corner length | only native 3-outline box (`esp_paint` 0x4340AB68) | C++ detour of the box draw (settings made by a Lua script) |
| Health bar style Solid/Gradient, Position L/B/R, Show number, Threshold | native bar, number at fixed threshold 92 (0x4340A270) | C++ detour of the health block |
| Name: Steam avatar (+pos, size), Upper/Lower case | native name only | case: C++ at the name text; avatar: Lua (`renderer.load_rgba` from Steam friends avatar) |
| Weapon text case; Weapon icon size, drop shadow | native, always uppercase / fixed size | C++ at the weapon text / icon calls |
| Ammo gradient, Show count, Low (<25%) | native, count only below 25% | C++ at the ammo block |
| Distance unit FT/M | native FT only | C++ (format string swap) |
| Line of sight length | native, fixed | C++ / RE needed |
| Skeleton head circle | native bones only | Lua (head hitbox via `entity.hitbox_position`) |
| Out of FOV arrow filled | native filled triangle (have size/radius/color) | outline-only variant: C++ |
| Glow style (Rim 3D, Edge highlight, Pulse, Full bloom) | native Glow (color only) | C++ glow object manager (style field m_nGlowStyle 0..3 + pulse) |
| Hit marker size, custom hitsounds folder | Hit marker + Hit marker sound (checkboxes) | Lua (player_hurt event, own drawing / `playvol`) |
| Visualize aimbot (safe point) | **have** | - |
| Materials Default/Solid/Shaded/Metallic/Glow/Bubble/Original | **have** | - |
| Materials Pulse glow, Wireframe, Ghost, Pearlescent, Rainbow glow, Crystal, Crystal blue, Velvet, Glass, Scanline, Fishnet, Hydra crystal | missing | C++: own KeyValues materials, applied in skeet's chams path (`chams_update_material` 0x433C6694) |
| Overlay layers (Crystal, Fishnet) | missing | C++: second DrawModel pass with the overlay material |
| Targets Local player transparency, Local player fake, On shot, Ragdolls, Hands, Weapon viewmodel, Weapons, Props, Disable model occlusion | **have** | - |
| Targets Scoped, History | missing (we have "Shadow" = backtrack record, which is History in all but name) | Scoped: local transparency when scoped, Lua; History: = Shadow, skip |

## Community build: styled ESP / chams details

Colors are packed `0xAABBGGRR` (alpha in top byte; inferred from defaults `0xff50e178` = green, `0xff2820e8` = red).
`a*k/100` style math is done as `(a*k*0x28f60) & 0xff000000` (= a*k/100 in the alpha byte), with a floor of alpha 1 when `a*k < 100`.
Menu sliders below: (min, max, default, suffix).

### 1. Bounding box (`draw_box_styled` 0x102dd6a0)
Args: rect `{x,y,w,h}` (ints), color `C` = cfg+0x88 (box color picker), BoxStyle built in `draw_live_prepared_player`:

| BoxStyle | cfg off | menu | default |
|---|---|---|---|
| +0x00 type | 0x2a4 | Box type: `2D` / `Corner` / `3D` | 0 (2D) |
| +0x04 fill | 0x2e0 | Fill box | off |
| +0x05 gradient | 0x2f4 | Fill gradient | off |
| +0x08 grad color 1 | 0x31c | Gradient color 1 | `0xffffffff` |
| +0x0c grad color 2 | 0x330 | Gradient color 2 | `0xff282828` |
| +0x10 opacity | 0x2b8 | Fill opacity (5, 80, 25, `%`) | 25 |
| +0x14 outline | 0x308 | Outline | **on** |
| +0x18 corner len | 0x2cc | Corner length (10, 50, 25, `%`) | 25 |

Type >= 2 goes to `draw_box_3d` instead (not this function). There is **no gradient direction**: always top→bottom.

Fill (any 2D type, only if `fill && w>=3 && h>=3`), drawn first:
- `op = clamp(opacity, 1, 100)`
- solid: `rect(x+1, y+1, w-2, h-2, C with a = C.a*op/100)`
- gradient: `vertical_gradient(x+1, y+1, w-2, h-2, top = col1 (a=col1.a*op/100), bottom = col2 (a=col2.a*op/100))` (box color alpha not used for gradient).

Default (type 0), `rectangle_outline(rect, color, thickness=1)`:
- outline on: `(x-1,y-1,w+2,h+2, 0x8c000000)`, `(x,y,w,h, C)`, `(x+1,y+1,w-2,h-2, 0x8c000000)` (black a=140, constant, not scaled by C.a)
- outline off: `(x,y,w,h,C)` only.

Corner (type 1): corner length is **percent of each side**:
`p = clamp(len, 10, 50); cw = p*w/100; ch = p*h/100; if (cw<4) cw=3; if (ch<4) ch=3;`
8 filled 1px rects in C; with outline, each is preceded by a black `0x8c000000` rect 1px bigger on every side:
```
TL  horiz (x,        y,       cw,1)  bg (x-1,      y-1,      cw+2,3)
    vert  (x,        y,       1,ch)  bg (x-1,      y-1,      3,ch+2)
TR  horiz (x+w-cw,   y,       cw,1)  bg (x+w-cw-1, y-1,      cw+2,3)
    vert  (x+w-1,    y,       1,ch)  bg (x+w-2,    y-1,      3,ch+2)
BL  horiz (x,        y+h-1,   cw,1)  bg (x-1,      y+h-2,    cw+2,3)
    vert  (x,        y+h-ch,  1,ch)  bg (x-1,      y+h-ch-1, 3,ch+2)
BR  horiz (x+w-cw,   y+h-1,   cw,1)  bg (x+w-cw-1, y+h-2,    cw+2,3)
    vert  (x+w-1,    y+h-ch,  1,ch)  bg (x+w-2,    y+h-ch-1, 3,ch+2)
```
Order per corner: bg-horiz, horiz, bg-vert, vert (so later bg rects overdraw earlier lines slightly; keep the order).

### 2. Health bar (`draw_health_styled` 0x102de780)
Signature `(rq, Rectangle{x,y,w,h}, int cursor_y, int hp, int threshold, u32 C, HealthStyle&)`; returns new bottom cursor.
C = cfg+0x114 (Health bar color). HealthStyle:

| field | cfg off | menu | default |
|---|---|---|---|
| +0x00 gradient | 0x344 | Bar style: `Solid` / `Health gradient` | 0 |
| +0x04 col1 (full hp) | 0x380 | Gradient color 1 | `0xff50e178` (120,225,80) |
| +0x08 col2 (0 hp) | 0x394 | Gradient color 2 | `0xff2820e8` (232,32,40) |
| +0x0c position | 0x358 | Position: `Left` / `Bottom` / `Right` | 0 |
| +0x10 number | 0x36c | Show number: `Threshold` / `Always` / `Never` | 0 |
| +0x14 font flags | 0x3a8/0x3bc/0x3d0 | font controls, `resolve_esp_text_flags(..., 7, 20)` | 7 |

Threshold is **not a slider**: caller passes 92, except when the local weapon is id 64 (R8 revolver): `thr = int(dmg * rangeMod^(dist*0.002) * 1.25 * (armor>0 ? 0.5*armorRatio : 1))` (lethal-damage estimate).

Math (`h = clamp(hp,0,100)`, `a = C.a`):
- `bg = black, alpha = a*160/255` (`a*0xa0a140 >> 24`)
- `txt = white, alpha = a*240/255` (`a*0xf0f1e0 >> 24`)
- Solid: fill color = C.
- Gradient: `c2' = col2 with alpha col2.a*a/255`, `c1' = col1 with alpha col1.a*a/255`; `cur = lround(c2' + (c1'-c2') * min(1, h*0.01))` per channel (incl. alpha), clamped 0..255.
- Show number: Threshold → `hp > 100 || h <= thr`; Always → yes; Never → no.

Left (x0 = x-6) / Right (x0 = x+w+2), vertical bar, `fh = h*hgt/100`, `empty = hgt - fh`:
```
rectangle_outline(x0, y-1, 4, hgt+2, bg, 1)
rect(x0, y-1, 4, empty, bg)                         // unfilled top part
if (h*hgt >= 100):
  solid:    rect(x0+1, y+empty, 2, fh, C)
  gradient: vertical_gradient(x0+1, y+empty, 2, fh, top=cur, bottom=c2')
number: text(x0 + (Right ? 5 : -1), y+empty+1, txt, font, flags=0, "%d" hp)
returns cursor_y unchanged
```
Bottom: `fw = h*w/100`
```
rect(x-1, cursor_y+2, w+2, 4, bg)
if (h*w >= 100):
  solid:    rect(x, cursor_y+3, fw, 2, C)
  gradient: horizontal_gradient(x, cursor_y+3, fw, 2, left=c2', right=cur)
number: text(x+fw, cursor_y+5, txt, font, flags=0, "%d" hp)
returns cursor_y+5
```
Number is raw `hp` (unclamped, sign handled). Text alignment comes from the font flags (`flags` arg 0).

### 3. Name (`draw_name_styled` 0x102df2b0)
Signature `(rq, Rect{x,y,w,h}, u16string_view name, u32 C, int font_h, NameStyle&)`; C = cfg+0x9c (name color).

| NameStyle | cfg off | menu (Name gear) | default |
|---|---|---|---|
| +0x00 avatar on | 0x3e4 | Steam avatar | off |
| +0x04 avatar pos | 0x40c | Avatar position: `Left` / `Above` / `Right` | 0 (Left) |
| +0x08 avatar size | 0x420 | Avatar size (10, 24, 14, px) | 14 |
| +0x0c uppercase | 0x3f8 | Uppercase (toggle) | off |
| +0x10 font flags | 0x434/0x448/0x45c | font controls, `resolve_esp_text_flags(..., 9, 24)` | 9 |
| +0x14 texture id | - | `player_steam_avatar_texture(steamid64)`, -1 = none | |

- Case: name only has **Uppercase** (`towupper` per char16). There is no name lowercase; the "Lowercase" toggle in the menu belongs to the **Flags** gear (cfg hash 0x20be37d7).
- Avatar only requested when the toggle is on, the player is not a bot, and steamid64 != 0. Drawn only if `tex >= 0` and `s = clamp(size, 8, 28) > 0`; otherwise just the text.
- `cx = x + w/2`, `ty = y - (font_h+2)/2` (text is drawn centered at `cx`, font flags carry centering), `tw = measure_text(name)`.
- Outline color `O = black, alpha = C.a*180/255`; avatar tint `T = white with alpha C.a` (`C | 0xffffff`); texture UV 0..1.
```
Left (0):  L = cx - (s+tw+3)/2
           rectangle_outline(L-1, ty - s/2 - 1, s+2, s+2, O, 1)
           texture(L, ty - s/2, s, s, tex, T)
           text(L + s + 3 + tw/2, ty, C)
Above (1): text(cx, ty, C)
           ay = y - (font_h + s) - 4
           rectangle_outline(cx - s/2 - 1, ay - 1, s+2, s+2, O, 1)
           texture(cx - s/2, ay, s, s, tex, T)
Right (2): L = cx - (s+tw+3)/2
           text(L + tw/2, ty, C)
           rectangle_outline(L + tw + 2, ty - s/2 - 1, s+2, s+2, O, 1)
           texture(L + tw + 3, ty - s/2, s, s, tex, T)
```
Avatar fetch (`player_steam_avatar_texture` 0x102e0e10), cached per steamid64 in an `unordered_map` under a mutex:
- Interfaces resolved once from `steam_api.dll`: `SteamClient()`, `SteamAPI_GetHSteamUser/Pipe`, `GetISteamFriends` (vt+0x20) "SteamFriends015" then "SteamFriends017", `GetISteamUtils` (vt+0x24) "SteamUtils009"/"010"/"007"; fallbacks to exported `SteamFriends()` / `SteamUtils()`.
- Per entry: retry at most 12 times, at least 600 ms apart (GetTickCount).
- `img = ISteamFriends::GetMediumFriendAvatar` (vt idx 35, 64x64); if <= 0 `GetSmallFriendAvatar` (idx 34, 32x32); if still <= 0, `RequestUserInformation(id, false)` (idx 37) once, retry later.
- `ISteamUtils::GetImageSize` (idx 5), reject 0 or > 256; `GetImageRGBA` (idx 6); swap R<->B per pixel (RGBA -> BGRA/ARGB for D3D) then `RenderQueue::upload_texture(-1, w, h, pixels)`; texture id cached.

### 4. Ammo bar (`draw_ammo_styled` 0x102df9a0)
Signature `(rq, Rect{x,y,w,h}, int cursor_y, int ammo, int capacity, float frac, u32 C, AmmoStyle&)`; only called when `ammo != -1 && capacity > 0`. C = cfg+0xb0 (ammo color).

| AmmoStyle | cfg off | menu (Ammo gear) | default |
|---|---|---|---|
| +0x00 gradient | 0x54c | Bar style: `Solid` / `Gradient` | 0 |
| +0x04 col1 (left) | 0x574 | Gradient color 1 | `0xe6c88c50` (80,140,200,230) |
| +0x08 col2 (right) | 0x588 | Gradient color 2 | `0xe6ffc864` (100,200,255,230) |
| +0x0c count | 0x560 | Show count: `Low (<25%)` / `Always` / `Never` | 0 |
| +0x10 font flags | 0x59c/0x5b0/0x5c4 | font controls, `resolve_esp_text_flags(..., 7, 20)` | 7 |

```
f = (frac == 1.0f) ? ammo / (float)capacity : frac;   // frac != 1 = reload animation
f = clamp(f, 0, 1); fw = int(w * f)
rect(x-1, cursor_y+2, w+2, 4, black a=C.a*160/255)
if (fw > 0):
  solid:    rect(x, cursor_y+3, fw, 2, C)
  gradient: horizontal_gradient(x, cursor_y+3, fw, 2, left=col1, right=col2)  // each alpha *= C.a/255
// count only when not reloading (frac == 1):
show = Always || (Low && f < 0.25)
if show: text(x+fw, cursor_y+5, 0xc8ffffff /*white a=200, constant*/, font, flags=0, "%d" ammo)
return cursor_y+5
```
Gradient is not hp-style lerped: col1→col2 stretched across the filled width only.

### 5. Distance (`draw_distance_styled` 0x102dfef0)
Signature `(rq, int cx, int cursor_y, float dx, float dy, float dz, u32 C, DistanceStyle&)`; delta = local origin - player origin, `cx = x + w/2`. C = cfg+0x27c. Style: +0 unit = cfg+0x5d8 (`Feet (FT)` / `Meters (M)`, default 0 = FT), +4 font flags (cfg+0x5ec/0x600/0x614, defaults 7, 20).
```
d = sqrt(dx*dx + dy*dy + dz*dz)            // hammer units
FT: v = ((int(d/12) + 2) / 5) * 5;  str = itoa(v) + " FT"   // feet, rounded to nearest 5
M:  v = lroundf(d * 0.0254f);       str = itoa(v) + " M"    // metres, nearest 1
text(cx, cursor_y + 6, C, font, flags=0, str)
```

### 6. Weapon text/icon, LOS, skeleton, OOF arrow, hit marker, hitsounds

**Weapon text** (`draw_weapon_text` 0x101a3f10): name = localized `#SFUI_WPNHUD_*` string (fallback: schema token with its 13-char `#SFUI_WPNHUD_` prefix stripped). Text case (cfg hash 0x7d12e0f3): `Uppercase`(0, default) → `_wcsupr_s`, `Normal`(1) untouched, `Lowercase`(2) → `_wcslwr_s`. Drawn at `(cx, y-1)`, y = cursor+6; font controls default 7.

**Weapon icon** (`draw_weapon_icon` 0x102e2090): `Icon size` (8, 24, 12) cfg+0x524, `Drop shadow` (default **on**) cfg+0x538, color cfg+0x1f0. Knives (def idx 500..525) use icon 42; only ids 1..64 + knives drawn.
```
s  = clamp(size, 8, 28)                   // target icon height in px
k  = s / native_h                         // native_h usually 12
iw = int(native_w*k); ih = int(native_h*k)
ix = cx - iw/2;  iy = cursor_y + 5
if shadow: texture(ix, iy, iw, ih, tex, black alpha = min(C.a, 180))   // shadow at +1,+1
texture(ix-1, iy-1, iw, ih, tex, C)
```
(`*out_w = iw` for layout.)

**Line of sight** (`draw_line_of_sight` 0x10217810): `Length` (30, 250, 200) cfg+0x68c, color cfg+0x22c. Per alive, non-dormant enemy (teammates too if cfg+0x1c8):
`L = clamp(len,30,250) * 10` units. `start = origin + view_offset`; `dir = (cos p*cos y, cos p*sin y, -sin p)` from m_angEyeAngles; `end = trace_world(start, start + dir*L).endpos`; drawn with debug overlay vfunc +0x50 `(start, end, r,g,b,a, noDepthTest=false, duration=0)` (AddLineOverlayAlpha-style, world-space, one frame).

**Skeleton** (`EnginePlayers::skeleton` 0x1021dcd0): color cfg+0x240, `Head circle` cfg+0x664 (default off), `Outline` cfg+0x678 (default off). Lines child→parent for bones with `BONE_USED_BY_HITBOX`, both projected.
- outline: first every line again at `(x1+1,y1+1,x2+1,y2+1)` color `0xa0000000` (black a=160), then the colored lines.
- head circle: `top = projected joint with min y` (its x), `hgt = maxY - minY` over all drawn joints, `r = max(hgt,12)*0.085; r = r<3 ? 3 : min(r,18)`. `circle_outline(top.x, minY, r, C, thickness 1.2)`; if outline, before it `circle_outline(top.x, minY, r+1, 0xa0000000, thickness 1.5)`.

**Out-of-FOV arrow** (`draw_out_of_fov_arrow` 0x102f7be0): Style choice (hash 0x3984201, cfg+0x6a0) `Filled`(0, default) / `Outline`(1). Args from OverlayConfig: size +0xd8, radius % +0xec, color +0x100; shown when target is outside `fov/2`.
```
a = normalize180(yaw_to_target - view_yaw); a = a>0 ? max(a,90) : a<0 ? min(a,-90) : 0  // as decompiled
W2 = sw/2; H2 = sh/2; s = size
r = (H2 - s) * radius * 0.01;  rx = W2/H2 * r       // ellipse following screen aspect
c = cos(a); n = sin(a)
p0 = (int(0.5*s*c + W2 - rx*n), int(H2 - r*c - 0.5*s*n))
p1 = (int(p0.x - c*s),          int(p0.y + n*s))
p2 = (int(W2 - (rx + s)*n),     int(H2 - (r + s)*c))
alpha = C.a/255 * (cos(t*5)*117 + 137)              // pulses 20..254, t = curtime
Filled:  triangle(p0, p1, p2, col)
Outline: line(p0,p1) line(p1,p2) line(p2,p0)       // 1px, same pulsing color, no black border
```

**Hit marker** (`HitMarker::player_hurt` 0x1022b890, `emit_marker` 0x1022bcb0). Config: enable 0x9c345dfa, color +0x3c (`0xffffffff`), `Size` slider (4, 20, 10), `Gap` slider (0, 10, 5). On player_hurt where attacker == local and victim is an enemy: timer = 0.4 s.
```
alpha = (uint8)(min(max(t/0.4, 0), 0.9) * 255)      // t = remaining time
s = clamp(size, 5, 20); h = max(int(s*dpi*0.5), 2)  // (<3 -> 2)
g = int(clamp(gap,0,10) * dpi); o = h + g
cx = sw/2, cy = sh/2
4 diagonals: (cx±o, cy±o) -> (cx±g, cy±g)
shadow pass first: same lines +1,+1, black alpha = alpha/2
then lines in rgb with alpha
```

**Hitsounds** (`misc::refresh_hitsounds` 0x102b51f0, `hitsound_path` 0x102b6fc0, `open_hitsounds_folder` 0x102b7110). Selection int hash 0x8186165b (default 0).
- Folder: `<dir of csgo.exe>\csgo\sound\hitsounds\` (created with CreateDirectoryW for `csgo\sound` and `hitsounds` if missing). "Open hitsounds folder" = `CreateProcessW("explorer.exe \"<folder>\"")`.
- List = `Default`(0) + builtins 1..7 + files sorted by name (ids 8+). Builtins (paths relative to `sound/`):
  `1 Metal physics/metal/metal_solid_impact_bullet2.wav`, `2 Bell training/bell_normal.wav`, `3 Wood physics/wood/wood_solid_impact_bullet3.wav`, `4 Glass physics/glass/glass_impact_bullet1.wav`, `5 Bleep buttons/blip1.wav`, `6 Flick ui/csgo_ui_crate_item_scroll.wav`, `7 Bubble buttons/button9.wav`.
- Scan: `scan_directory(hitsounds\, prefix "hitsounds/")` then the `sound\` root itself (prefix ""); extensions `.wav` / `.mp3` (case-insensitive); dedup via unordered_set; "Refresh sound list" rescans and rebuilds the combo.
- Play: on hit, `ISurface::PlaySound(path)` (vgui surface vfunc 82, path relative to `sound/`); id 0 uses the binding's default path.

### 7. Glow style (`effects::update_glow` 0x102f4e20, called from `GlowRuntime::update` 0x102f51d0)
Menu `Style`: `Default`(0, default) / `Rim Glow 3D`(1) / `Edge Highlight`(2) / `Edge Highlight Pulse`(3) / `Full bloom`(4). Writes the CS:GO `GlowObjectDefinition_t` (0x38 bytes) in place, after first calling the game's own glow-register thunk `(ent, color, occluded, unoccluded, -1)` so the slot exists:

| off | field | value |
|---|---|---|
| +0x08..+0x14 | m_vGlowColor rgb + m_flGlowAlpha | color as float[4] 0..1 |
| +0x18 | m_bGlowAlphaCappedByRenderAlpha | 0 |
| +0x1c | m_flGlowAlphaFunctionOfMaxVelocity | 0.0 |
| +0x20 | m_flGlowAlphaMax | 1.0 |
| +0x24 | m_flGlowPulseOverdrive | 0.0 |
| +0x28 | m_bRenderWhenOccluded | see below |
| +0x29 | m_bRenderWhenUnoccluded | see below |
| +0x2a | m_bFullBloomRender | see below |
| +0x2c | m_nFullBloomStencilTestValue | 0 |
| +0x30 | m_nGlowStyle | see below |

| menu style | m_nGlowStyle | occluded | unoccluded | full bloom |
|---|---|---|---|---|
| 0 Default | 0 | 1 | 0 | 0 |
| 1 Rim Glow 3D | 1 | 1 | 1 | 0 |
| 2 Edge Highlight | 2 | 1 | 1 | 0 |
| 3 Edge Highlight Pulse | 3 | 1 | 1 | 0 |
| 4 Full bloom | 0 | 1 | 0 | 1 |

(The 6th bool arg forces unoccluded=1 for styles 0/4; every caller passes 0.) Only the player path passes the configured style; weapons/bomb/other glow always use style 0. Writes are skipped when nothing changed (color/alpha/flags/style compared first). The pulse of style 3 is the engine's own (no per-frame math in the cheat).

## Ported: box + health styles (2026-11-24)
- `lua/esp_styles.lua` (VISUALS > Player ESP): Box type Default/Corner, Corner length, Box outline, Fill box (+ opacity,
  gradient with top/bottom colours), Health bar style Solid/Health gradient (+ full/empty colours), position
  Left/Bottom/Right, Health number Threshold/Always/Never. Sends the values each frame to `skeetsdk.esp_style(slot, v)`.
- `skeet/esp_styles.cpp`: detours in `esp_paint` (hook points in skeet_visuals_re.md): box `0x4340AB75`, health
  `0x4340A270`, layout `0x4340A6A6` (moves ammo stack +5 for a Bottom bar, money/flags +6 for a Right bar). Falls back
  to skeet's own drawing when the options equal skeet's look, so the R8 damage threshold keeps working there.
  Solid health keeps skeet's red->green colour (our skeet has no Health bar colour picker); number font stays skeet's
  small font (flags 0x14). Gradients are drawn one 1 px rect per row/column (no gradient primitive in our renderer).
- Box type 3D not ported (not asked). Corner bg rects drawn before all lines instead of interleaved (theirs blackens
  one pixel of each corner's horizontal line).
- `lua/player_preview.lua` draws the same styles on the preview model (health at 64 hp).

### 8. Chams materials (`ModelRenderRuntime::prepare_material` 0x1018b750, `prepare_game_material` 0x1018b4d0, `create_material` 0x1018b2c0)
**No VMT text exists in this build.** Custom materials are `new KeyValues("VertexLitGeneric")` (empty), `IMaterialSystem::CreateMaterial("m%llu" <rdtsc>, kv)` (vt+0x14c), then every var is set at runtime through `FindVar`/`IMaterialVar` setters and `SetMaterialVarFlag` (vt idx 29). The blocks below are the equivalent VMT. Textures loaded once with FindTexture: `vgui/white`, `editor/cube_vertigo_blurred_hdr` (= CUBE_HDR), `models/effects/cube_white` (= CUBE_WHITE), `_rt_Fullscreen`.

Material ids (combo value = index): 0 Default, 1 Solid, 2 Shaded, 3 Metallic, 4 Glow, 5 Bubble, 6 Original, 7 Pulse glow, 8 Wireframe, 9 Ghost, 10 Pearlescent, 11 Rainbow glow, 12 Crystal, 13 Crystal blue, 14 Gold, 15 Velvet, 16 Glass, 17 Scanline, 18 Fishnet, 19 Hydra crystal.
`C` = row color (diffuse via `SetColorModulation`/`SetAlphaModulation`), `S` = row's second color picker (shown for ids 2..5, 7..10), used for tints; `S/255` = rgb floats, `S.a` = alpha byte.

Shared by ids 2,3,4,5,7,8,9,10,11: `$basetexture vgui/white` (shader param 6), `$allowdiffusemodulation 1`, flag `BASEALPHAENVMAPMASK` (0x100000) = 1.
Flags: `ADDITIVE` (0x80) for 5,7,8,9,11; `NOCULL` (0x2000) for 8,9; `WIREFRAME` (0x10000000) for 8.

```
// 0 Default: plain VertexLitGeneric, no vars set
"VertexLitGeneric" { }

// 1 Solid: an existing game material found at init by name-hash (FNV1a ^ 0x92ca5df1), likely a flat/unlit one; unresolved name

// 2 Shaded
"VertexLitGeneric" { $basetexture vgui/white $allowdiffusemodulation 1 $basemapalphaphongmask 1
  $phong 1 $phongboost 1.0 $phongexponent "max(255 - S.a, 1)" $phongtint "[S.rgb/255]" $phongfresnelranges "[1 0 0]" }

// 3 Metallic
"VertexLitGeneric" { $basetexture vgui/white $allowdiffusemodulation 1 $basemapalphaphongmask 1 $phong 1
  $phongtint/$phongfresnelranges reset to default  $phongboost 0
  $envmap editor/cube_vertigo_blurred_hdr $envmapcontrast 0 $envmaptint "[S.rgb/255]" $envmapfresnel "1 - S.a/255" }

// 4 Glow
"VertexLitGeneric" { $basetexture vgui/white $allowdiffusemodulation 1 $phong 0
  $envmap models/effects/cube_white $envmapcontrast 0.95 $envmapfresnel 1 $envmaptint "[S.rgb/255]" }

// 5 Bubble   (+ADDITIVE)
"VertexLitGeneric" { $basetexture vgui/white $allowdiffusemodulation 1 $phong 0 $additive 1
  $envmap "" $envmapcontrast 0 $envmapfresnel 1 $envmaptint "[S.rgb/255]" }

// 6 Original: no override (game material)

// 7 Pulse glow  (+ADDITIVE) = Glow + animated tint
"VertexLitGeneric" { ...as 4... $additive 1 }
// per frame: k = sin(t*3.5)*0.45 + 0.55;  $envmaptint = S.rgb/255 * k

// 8 Wireframe (+ADDITIVE +NOCULL +WIREFRAME) = Glow vars
"VertexLitGeneric" { ...as 4... $additive 1 $nocull 1 $wireframe 1 }

// 9 Ghost (+ADDITIVE +NOCULL)
"VertexLitGeneric" { $basetexture vgui/white $allowdiffusemodulation 1 $additive 1 $nocull 1
  $basemapalphaphongmask 1 $phong 1 $phongboost 2.0 $phongexponent 8
  $envmap models/effects/cube_white $envmapcontrast 1 $envmapfresnel 1
  $envmaptint "[S.rgb/255]" $phongtint "[S.rgb/255]" $phongfresnelranges "[0 0.5 1]" }

// 10 Pearlescent
"VertexLitGeneric" { $basetexture vgui/white $allowdiffusemodulation 1 $basemapalphaphongmask 1 $phong 1
  $phongboost 3.0 $phongexponent 12 $envmap editor/cube_vertigo_blurred_hdr $envmapcontrast 0.35
  $envmapfresnel 1 $envmaptint "[S.rgb/255]" $phongtint "[S.rgb/255]" $phongfresnelranges "[0.25 0.75 1]" }
// per frame: h = hsv_to_rgb(frac(t*0.22), s=0.75, v=1)
//   $envmaptint = (S.rgb/255 + h) * 0.5 ;  $phongtint = h

// 11 Rainbow glow (+ADDITIVE)
"VertexLitGeneric" { $basetexture vgui/white $allowdiffusemodulation 1 $phong 0 $additive 1
  $envmap models/effects/cube_white $envmapcontrast 0.85 $envmapfresnel 1 }
// per frame: $envmaptint = hsv_to_rgb(frac(t*0.35), 1, 1)
```
`hsv_to_rgb(h,s)`: standard sector form, v = 1 (`i = int(frac(h)*6) % 6`, `f = frac(h*6)`, p=1-s, q=1-s*f, t=1-s*(1-f)). `t` = engine time in seconds (double from bindings+0x18 vfunc 5). Animation runs on every `prepare_material` call (each draw) when type and S are unchanged and the material has `$envmaptint`; a type or S change re-runs the full setup above and `Refresh()`.

Game materials (ids 12..19), `FindMaterial(name, <group>)`, cached, override used as-is (diffuse color C still modulates):
```
12 Crystal        models/inventory_items/trophy_majors/crystal_clear
13 Crystal blue   models/inventory_items/trophy_majors/crystal_blue
14 Gold           models/inventory_items/trophy_majors/gold
15 Velvet         models/inventory_items/trophy_majors/velvet
16 Glass          models/inventory_items/cologne_prediction/cologne_prediction_glass
17 Scanline       models/inventory_items/dogtags/dogtags_lightray
18 Fishnet        models/props_shacks/fishing_net01
19 Hydra crystal  models/inventory_items/hydra_crystal/hydra_crystal
```
Scanline/Fishnet additionally: flags `ADDITIVE` (0x80)=1, `NOCULL` (0x2000)=1, and per frame `$basetexturetransform` (SetMatrixValue) =
```
[ s 0 0 t*k ]   Scanline: s = 2.0, k = 0.55
[ 0 s 0 t*k ]   Fishnet:  s = 3.0, k = 0.3
[ 0 0 1 0   ]
[ 0 0 0 1   ]
```

**Passes** (`apply_player_passes` 0x1018db60). ModelPassSettings flags: 0x4 visible, 0x8 behind wall, 0x10 history. Row "X behind wall" has its own material slot (falls back to the visible row's material).
- Behind wall (0x8): `SetColorModulation(hidden C)`, material flags `IGNOREZ` (0x8000)=1 + `NOFOG` (0x4000)=1, `ForcedMaterialOverride(mat)`, call original DrawModel, override(nullptr), flags back to 0. Alpha = hidden C.a/255 (or `1 - transparency%` for local), only lowered, never raised. "Original" (no material) behind wall sets IGNOREZ/NOFOG on the model's own materials for the draw and clears them after.
- Visible (0x4): color C, mat IGNOREZ=0/NOFOG=0, `ForcedMaterialOverride(mat)`, then the hook's normal original DrawModel draws it; alpha = C.a/255 if lower than current blend.
- So it is exactly 1 or 2 DrawModel calls per entity; there is **no separate overlay layer pass** in this build. The "Crystal"/"Fishnet" overlay names in the string pool are the same combo entries (ids 12 / 18), not a second layer.

**History** (flag 0x10, `apply_gated_player` 0x1018e1b0 → `draw_shadow` 0x1018d740): enemies only, enabled by cfg+0x380, not on the behind-wall-only path. Picks a lag-comp record (`ModelShadowSource::select`), captures anim state, restores the record's anim layers/poses, `build_bone_matrices`, restores live anim, then DrawModel with those matrices and the History row's material/color. = our "Shadow" (backtrack) chams.

**Scoped** is not a chams row: it is an option of the `Local player transparency` multiselect (`Grenade`=1, `Scoped`=2) (`update_local_transparency` 0x1018e7e0). Target alpha = Local player transparency color alpha (if the local row is on, else 255); if (Grenade && active weapon type 9) or (Scoped && m_bIsScoped / resume-zoom) → `alpha = min(alpha, 100)`. Smoothed toward target by `frametime*5` per frame (0..1 units), applied with entity `SetRenderMode(alpha<255 ? kRenderTransAlpha(4) : 0)` + `SetRenderColorA(alpha)`.

## Ported (untested in game yet): rest of the ESP options + per-pass chams (2026-11-24)
- `skeet/esp_styles.cpp` also: ammo Gradient / count Low-Always-Never (0x4340A8AE), name uppercase (0x4340A624),
  distance FT/M (0x4340AA10), weapon text case (calls 0x433F26E0 / 0x433F2656), OOF arrow outline (0x4340A166),
  skeleton outline (0x4340ADDD). Natives `list_files`, `open_path` for hit sounds.
- `lua/esp_styles.lua` menu for those + Lua head circle. `lua/esp_extras.lua`: glow style (writes the glow object
  manager entries of players skeet glows), custom hit marker size/gap, hit sounds (built-ins + csgo\sound\hitsounds),
  local transparency when Scoped / Grenade (m_nRenderMode / m_clrRender alpha).
- `skeet/chams_extra.cpp` + `lua/chams_extra.lua`: one extra material + tint per pass (Player, Player behind wall,
  Teammate(+hidden), Local, Local fake, On shot, Hands, Viewmodel, Weapons, History), picked by the return address of
  chams_update_material; History at 0x434066D9. Materials are VMT files written to csgo\materials\madrillasense\.
- Not done: Steam avatar, weapon icon size / drop shadow, line of sight length (our LoS reader not found),
  Scanline/Fishnet texture scrolling, Box type 3D.

## Menu placement: options under the built-in rows (skeetsdk.ui_move)

- A menu group (container) keeps its items in a pointer vector at group+0x80 (begin) / +0x84 (end) / +0x88 (cap),
  in display order (checked live: "Player behind wall" is the 3rd entry of Colored models). An element's parent group
  is at element+0x10, its type byte at +0x19 (3 checkbox, 12 colour picker).
- `skeetsdk.ui_move(item, anchor[, 1])` (skeet/esp_styles.cpp) rotates `item` to just after `anchor` and its colour
  pickers; with 1 also past the anchor's own sub-items up to the next checkbox. Rotates in place, never reallocates.
- chams_extra.lua: each row's "<row> material" + tint sit under that row (History = skeet's "Shadow" row), shown while
  the row is on; the "Material layer" selector is gone.
- esp_styles.lua / esp_extras.lua: box options under Bounding box, health under Health bar, name/avatar under Name,
  weapon case under Weapon text, ammo under Ammo, unit under Distance, skeleton options under Skeleton, arrow style
  under Out of FOV arrow, glow style under Glow, hit marker / hit sound under Hit marker / Hit marker sound.
- Removed esp_extras' "Local transparency when": skeet already has "Local player transparency" (Grenade, Scoped).
- player_preview.lua draws the name again (uppercase option) with your own Steam avatar.
- Not yet verified in game: needs the new skeet.dll loaded (built; copy to %TEMP% waits for the unload).

## Extra materials inside skeet's own material dropdowns

- `skeetsdk.chams_extend(ref)` (skeet/chams_extra.cpp) appends Pulse glow .. Hydra crystal (values 7..19) to the 8
  material type combos (slot+0x30 config value; combo found in the group by its +0x5C value pointer), then runs the
  combo's OnValueSet so a saved value >= 7 shows its name. Item entries: {wchar* begin, end, cap = end + 1 char, 0, Index}.
- The chams_update_material hook shows skeet type 6 (Original, no material work) for values >= 7 and returns ours,
  tinted with the row's material colour (slot+0x34 value, RGBA bytes). RE: docs/skeet_visuals_re.md "Chams type combo:
  values past Original (6)": nothing else reads the type; config keeps raw values.
- chams_extra.lua keeps its own "<row> material" combo only for Player, Teammate (both otherwise follow the "behind
  wall" dropdown) and Shadow.
- Verified in game: the Player behind wall dropdown accepts "Gold"; Hands with "Rainbow glow" renders (restored after).
