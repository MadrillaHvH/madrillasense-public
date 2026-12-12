# Script tab icons (skeetsdk.new_tab(name, texture_id)) - RE notes

IDB: skeet at 0x43310000. Static reads only; nothing in the project was changed.

## Q1. Tab icon draw: `Tab_Render` 0x433AC635

CTab vtable 0x4346F9C8 slot 4, `__thiscall(CTab*, IRenderer* r, const Vec2* origin)`, ret 8. Called from
`Menu_Render` 0x433AC5E2 only for tabs whose `+0x15` (Visible) byte is non-zero
(`if (*(u8*)(tab+0x15)) tab->vtbl[4](tab, r, &menu->Pos)`), with `r = *(IRenderer**)0x4347690C`
(`Overlay_PaintFrame` 0x433AD585 / call 0x433AD656).

```
color = (menu->CurrentTab(+0x64) == tab->Index(+0x0C)) ? 0xFFFFFFFF
      : (tab+0x16 hover ? 0xC8FFFFFF : 0x64FFFFFF)
x = origin.x + tab.Pos.x(+0x20);  y = origin.y + tab.Pos.y(+0x24)
if (tab+0x80 != -1)                                   // 0x433AC684
    r->vtbl[23](r /*ecx*/, id = tab+0x80 /*edx*/, scale = 1.0f /*xmm0, 0x43470514*/,
                x + (Size.w(+0x28) - src.w(+0x8C)) / 2,
                y + (Size.h(+0x2C) - src.h(+0x90)) / 2,
                color, src.x(+0x84), src.y(+0x88), src.w(+0x8C), src.h(+0x90), mode 0)   // call 0x433AC6EB
else if (name(+0x38) non-empty && Pos.y + Size.h < menu->Size.h)
    r->vtbl[15] text, font flags 0x12, centred                                         // 0x433AC75B
then (current tab only) children Render.
```

So the icon is drawn at its **source size** (`+0x8C/+0x90`), not scaled (scale constant 1.0, no DPI
multiply), centred in the tab's cell. No "has icon" flag elsewhere; no alpha test in Tab_Render (the
menu fade is applied globally by `Menu_UpdateFade` -> SetAlpha). Unlike the text path, the icon path has
no "below the menu bottom" check.

Tab ctor 0x4348E41D sets only `+0x80 = -1`; `+0x84..+0x90` are **not initialised** (they are whatever
the allocator left), so whoever sets an id must also write the source rect - ui_tabs.cpp does.
No other code writes tab+0x80..+0x90 (scanned every `mov [reg+80h..90h]` in the image: hits are
other classes - combobox/multiselect ctors etc.).

Renderer path (all through the same object `*(IRenderer**)0x4347690C`):

1. Record: renderer vtable 0x43472A80 slot 23 = 0x433DF2CF. Applies the global alpha to the colour
   (`sub_433D0F44`) and appends draw command type 11 (40 bytes: x, y, id, color, sx, sy, w, h, mode, scale)
   via `sub_433AB0FA` (header `type << 27 | size`).
2. Execute: per-frame flush `sub_4338ACAE` walks the command buffer and calls handler table
   `off_4346D690[type]` with ecx = renderer+4; type 11 = 0x433AFCB9 -> renderer+4 vtable 0x4346F46C
   slot 23 = 0x43368EBB.
3. 0x43368EBB (`DrawTexture` backend) **draws nothing when**:
   - `id == -1`;
   - `id >= (backend+0xD4 - backend+0xD0) / 0x2C` (backend = *(renderer+8); entries 0x2C bytes,
     id = index);
   - `entry+0x24` (IDirect3DTexture9*) is null (the D3D texture is created lazily at the flush from the
     dirty entry; first frame after load may be empty, lost/failed creation keeps it empty).
   Otherwise `sub_433CCC5C` (quad): mode 0 with w,h == texture size samples the whole texture;
   otherwise u = sx/texW .. (sx+w)/texW (v stays 0..1). `w`/`h` = 0 gives a zero-size quad (invisible).
   It also returns early when `sub_4339E532(entry+0x24, 4, 0)` (bind texture) fails.

## Q2. renderer.load_svg

Common loader 0x4335BE35 (`__fastcall(lua_State* ecx, int format edx)`; -1 rgba, 0 svg, 1 png, 2 jpg;
reached from 0x4336BA1D). Returns **0 Lua values (= nil)** on any failure, else 1 integer:

- `*(IRenderer**)0x4347690C == nullptr` -> nil (renderer not created yet);
- fewer than 3 arguments, contents not a string / empty, width or height > 0xFFFF -> nil;
- per-script cache `sub_433E11EB(L)` (vector of {hash, id}); > 10000 entries -> nil;
  hash = `sub_4333D6A2(data, len) + w + h`; a hit returns the cached id;
- svg: `pfn_panorama_decode_svg` (0x4346D68C, resolved at runtime) == 0 -> nil; else decoded on the
  panorama thread (`decode_image_on_panorama_thread` 0x4332B8B2); decode failure -> nil;
- RGBA -> BGRA swap, then **renderer slot 19 (+0x4C) create** (forwards to renderer+4 slot 19
  0x4336B39C): pushes a new 0x2C entry into backend+0xD0 (w at +4, h at +8, pixels copied, dirty
  +0x28 = 1) and returns `count - 1`. `-1` -> nil.

So the id is an index into **the same texture table** Tab_Render's draw uses (same renderer object,
no separate icon atlas). A load_svg id is valid for tab+0x80. The D3D texture appears at the next
flush (lazily); nothing about "device ready" is needed at load time beyond the renderer object
existing and the panorama SVG decoder being resolved - both are true once skeet's menu exists, which
new_tab requires anyway ("the menu is not ready yet").

Loader details checked: arguments 1..3 must all be non-nil (`sub_433E8DC7(L, 3)`: `lua_type(i) > 0`
for i = 3..1); the cache is upvalue 2 of the C closure (lightuserdata, `sub_433E11EB`). The decoder
needs `0x4346D67C/680/688/68C` (panorama.dll + 0x9E220 / 0x9A320 / 0xA3C80 / 0xAB6F0), which
`skeet.cpp:587-591` writes at injection, and a live panorama UI engine (`decode_image_on_panorama_thread`
returns false if `dword_43468E98->vtbl[11]()` / `->vtbl[29]()` / `+0x88` is null - only before the
panorama UI exists, i.e. never once the menu is up).

## Q3. Does our code break it?

> **WRONG (retracted, see "Live findings" below):** the `set_visible(tab, 0)` root cause below is wrong.
> Upstream skeet-debug has the same line and its script tabs show; live, the script tabs are in the bar
> with tex 5 / 7 and src {0,0,48,48}. Do not change ui_tabs.cpp.

ui_tabs.cpp `CreateTab` (780-826):

- Writes `+0x80 = id`, `+0x84/+0x88 = 0`, `+0x8C/+0x90 = 48`: exactly what Tab_Render reads. Correct,
  and needed since the ctor leaves +0x84..+0x90 uninitialised. Written after `insert_tab`/`ApplyScale`;
  neither they nor `Tab_ResetLayout` 0x43384477 nor slot 10 0x433817D6 touch +0x80..+0x90.
- **Line 823 `set_visible(tab, 0)`** (`Element_SetVisible` 0x433E000B: `tab+0x15 = 0`). The comment
  ("the builder hides every tab it makes") does not hold: `Element_ctor` 0x43383D2B sets `+0x15 = 1`,
  and no code in skeet clears it for the built-in tabs (no `Element_SetVisible` call on a tab register
  after any of the 9 tab-ctor sites, no `mov byte [reg+15h]` in any function that walks `menu+0x54`).
  Both readers of a tab's `+0x15` skip a tab whose byte is 0:
  - `Menu_Render` 0x433AC60E `cmp byte ptr [ecx+15h], 0 / jz` -> **Tab_Render is never called** for the
    script tab: no icon, no name text, no containers;
  - `Menu_DispatchMouseToTabs` 0x4334EB11 -> the cell is not clickable either.
  So every `new_tab` tab is invisible in the bar regardless of its icon (its cell stays empty because
  `MakeRoomInTabBar` already moved the tabs below it down).
  ShowTab/RestoreHidden then restore the saved flag 0, so `ui.set_visible("GLOVES", true)` would not
  fix it either (`if (flag) set_visible(tab, *flag)` -> 0).
- `ReadTextureId`/`NativeNewTab`: fine (a number >= 0; LuaJIT double read from the TValue).

menu_anim.cpp:
- `RenderHook` always calls `original_render` (the trampoline into Menu_Render) for the frame and tab
  bar; only the content area is redrawn during a slide (`DrawTabChildren`), the bar is not touched.
  Bounds hooks only clip while `clipping` (set after original_render). No effect on icons.
- `FlushHook` -> `CapturePreview` swaps the D3D texture of **its own** entry only (`preview_texture`,
  made by `AddTexture`); ids are vector indices that are never reused, so it cannot hit a script's id.

renderer_blur.cpp: works on the blur context (0x43475A20) and the D3D device; no texture entries, no
command handlers. esp_dpi.cpp: wraps command-handler table slots 0 and 10 (text) and the font-set
lookups; type 11 (texture, handler 0x433AFCB9) is untouched. Neither can drop the icon.

## Q4. Root cause and fix

**Root cause:** `skeet/ui_tabs.cpp:823` `set_visible(tab, 0);` in `CreateTab`. It clears the tab's
Visible byte (`+0x15`), and `Menu_Render` (0x433AC60E) only calls `Tab_Render` 0x433AC635 - the only
code that reads `+0x80..+0x90` - for tabs with `+0x15 != 0`. The icon data, the texture id from
`renderer.load_svg` (index into the same backend table, valid) and the draw path are all fine; the
draw call is simply never made. (Same for clicks: `Menu_DispatchMouseToTabs` 0x4334EB11.)
The deployed `%TEMP%\skeet.dll` / `Release\skeet.dll` (2026-11-02) are newer than ui_tabs.cpp
(2026-10-28), so the line is in the running build.

**Fix** (ui_tabs.cpp, `CreateTab`): delete line 823, i.e. keep the visible byte the constructor
set (1), like every built-in tab:

```cpp
            ResetLayout(tab);
            script_tabs.push_back(tab); // removed again when the Lua state is closed
            return Status::Created;
```

(If an explicit call is wanted: `set_visible(tab, 1);`.) Nothing else changes: HideTab saves the
byte (now 1) and ShowTab restores it, so `ui.set_visible("GLOVES", false/true)` keeps working.

If, after that, a tab shows its **name text** instead of the icon, then `+0x80` is -1, i.e.
`tab_icon()` returned nil: `renderer.load_svg` fails only for the reasons in Q2 (renderer null,
missing args, panorama decode failure). A non-nil id always draws (once its D3D texture was built at
the next flush). Nothing to change in glove_color.lua / utils.lua.

## Live findings (game running, debug server 127.0.0.1:27100)

### The repeated pixel is an XOR key: the decoded SVG pixels are all 0
`renderer+4` slot 19 = 0x4336B39C (create texture): it copies the pixels into the entry (+0x10 vector),
then `rdtsc` -> `entry+0x20` and `sub_4341CC03(entry)` = `for each dword p: p ^= entry+0x20`. So the
stored pixel vector is XOR-obfuscated with a per-entry rdtsc key (+0x20), and the upload un-XORs it.
"Every pixel == +0x20" therefore means **every plaintext pixel is 0x00000000** (fully transparent): the
SVG rasterizer returned success and the right size but an all-zero buffer. The tab bar draws it, but
it is invisible.

Controls run live (same session):
- `renderer.load_rgba` 4x4 red -> tex 26: stored `96c40960` ^ key `96c4f69f` = `0xFFFF0000` = red BGRA. Works.
- `renderer.load_png` 4x4 green PNG (generated, passed as a Lua string) -> tex 27: `4c33ed52` ^ `4cccedad`
  = bytes `00 ff 00 ff` = opaque green. **load_png works** (workaround available).
- `renderer.load_svg` 8x8 half-red rect -> tex 25: all pixels == key -> all zero. Broken.

### Panorama pointers are correct
panorama.dll base `0x635A0000` (PE timestamp 1693351546 = 2023-08-29, the last CS:GO build).
Live values: `0x4346D628 = +0x3DFE0`, `0x4346D62C = +0x3E020`, `0x43469234 = base`,
`0x4346D67C = +0x9E220`, `680 = +0x9A320`, `684 = +0xA1B80`, `688 = +0xA3C80`, `68C = +0xAB6F0`: all as
skeet.cpp / upstream set them, and every target is a function start (`55 8B EC ...`, preceded by CC
padding or a ret). `+0xAB6F0` (disassembled from bin\panorama.dll on disk) is the panorama SVG decode:
`ctor(doc, data=ecx, len=edx)` 0xA55C0 -> `parse` 0xAB640 (fails -> returns false) -> optional style
(arg5, skeet passes 0) -> if scale > 0 rescale w/h (skeet passes -1.0: w,h kept) -> `render(buf, &w, &h)`
0xAAC50 -> un-premultiply. `render`: CUtlBuffer EnsureCapacity(w*h*4), memset 0, then cairo
(`cairo_image_surface_create_for_data(buf, ARGB32, w, h, 4w)`, `cairo_create`, `cairo_scale(w/docW, h/docH)`,
clear with operator SOURCE, operator OVER, `0xA72D0(doc, cr)` draws the document, destroy). Skeet's call
chain matches that signature exactly: job vtable 0x4346F570 slot 1 = 0x4339F131 -> `sub_433E0A29(data,
len, &CUtlBuffer, &w, &h, -1.0f, 0)` -> `pfn(ecx=data, edx=len, ...)`, then copies w*h*4 bytes out of
the CUtlBuffer. So the offsets are not the problem; the zeros come from inside panorama's document draw
(0xA72D0 painting nothing), i.e. the parsed doc has no paintable content/paint state when called this way.
Not finished: the game exited while probing this (see below).

### gamesense/images ("Failed to determine image type")
`images.get_panorama_image` upvalue 3 is the file reader: for
`materials/panorama/images/icons/equipment/hegrenade.svg` it returns a 51,280-byte string starting
`<svg width="25" height="33" view...` (correct SVG). `images.load` (upvalue 4 of get_panorama_image)
still throws "Failed to determine image type"; its upvalues hold only the PNG (`89504e470d0a1a0a`) and
JPEG (`ffd8ffdb`, `ffd8ffe0...JFIF`) magics, so the SVG branch is decided elsewhere (one of its function
upvalues) - not yet identified. The file read is fine; the failure is in the type check / SVG step.

**CS:GO exited during the next probe** (one lua_exec running `images.load(svg)`, `images.load_svg(svg)`,
`images.load_svg(hegrenade.svg)` and `renderer.load_svg(hegrenade.svg, 25, 33)`); the server stopped
answering and csgo.exe was gone. Which call took it down is unknown; do not batch those again.

### Fix / workaround
- Scripts (no C++ change): give the tabs PNG icons. In `lua/glove_color.lua` `tab_icon()` (~line 148-152)
  and utils.lua `tab_icon()` (lines 51-56), replace `renderer.load_svg(svg, 48, 48)` with
  `renderer.load_png(png_bytes, 48, 48)` where `png_bytes` is a 48x48 RGBA PNG of the same icon embedded
  as a Lua string (or `renderer.load_rgba(rgba, 48, 48)`). Both verified to give correct pixels.
- Real fix for load_svg: still open - find why 0xA72D0 paints nothing (needs the game back up; check
  the parsed doc `[ctx+0x1C]` size fields +0x68/+0x70 and its node list after 0xAB640 for a known SVG).
