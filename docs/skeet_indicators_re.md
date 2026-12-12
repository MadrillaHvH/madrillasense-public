# skeet on-screen indicators (DT / DUCK / FAKE / LC / renderer.indicator)

IDB: skeet DLL at 0x43300000. Static reads only. CRC-checked range: 0x4331E000 .. 0x43423B12 (dllmain.cpp).

## Q2. Shared draw helper: `draw_indicator` 0x4340047A (inside the CRC range)

```
void __thiscall draw_indicator(int* cursor /*ecx*/, IRenderer* r, const char* text, int len,
                               u32 color /*r | g<<8 | b<<16 | a<<24*/, int icon_tex /*-1 = none*/,
                               float progress /*< 0 = no circle*/);   // retn 18h (6 stack args)
```
Entry bytes (0x4340047A): `55 8B EC 83 E4 F8 81 EC 48 40 00 00 8B 55 10 56 8B F1`
(push ebp / mov ebp,esp / and esp,-8 / sub esp,4048h / mov edx,[ebp+10h] / push esi / mov esi,ecx).
First 6 bytes = 3 whole instructions, no relocations -> clean trampoline.

Body: `if (!len) return;` then `if (indicator_event_registered()) fire Lua "indicator" event (0x433F05B5) and return`
(no draw, cursor untouched); else UTF-8 -> wide, measures text (r slot 0x44/17), screen (slot 0x48),
draws two half gradient bars (slot 7 x2, colour 0x33000000), optional icon (slot 23), text (slot 15, font 10)
at 0x434007C9, optional progress circle (slot 12), then `*cursor += row_height` (0x434008B1). Ends `retn 18h` at 0x434008B8.
Y on screen = screen_h - *cursor (cursor = pixels from the bottom, starts at round(dpi*350)).

All 12 callers (direct `call 0x4340047A`):
0x43325FF8 (sub_43325F7B, a paint feature), 0x4332B1CB (renderer.indicator), 0x4334621C, 0x43346361,
0x4337F612, 0x4337F65A, 0x4337F6AD, 0x43384C22 (sub_43384B72), 0x433DF549, 0x433E1CDB, 0x433E90A0, 0x43408FB1.
Which built-in each one is: not mapped (?) - irrelevant for a patch at the helper.

## Q1. `renderer.indicator` 0x4332B09D (Lua C function, inside the CRC range)

`push ebp; mov ebp,esp; and esp,-8; sub esp,81Ch` ...
- gettop >= 5, ctx = sub_433CF503(L) (upvalue -10003 = &g_paint_ctx 0x4347BD50 {IRenderer* r; int* cursor}),
  null outside paint -> returns nothing.
- r,g,b,a = sub_434249C0(L,1..4); text = sub_433FFE91(L, 5, buf, 0x800) (concats args 5..top).
- if `sub_4339DF5B()` (Lua up and indicator-event ref dword_4346D56C != -1): fire event (call 0x4332B168
  -> 0x433F05B5), return 0 values (nil).
- else: r->slot 0x48 (screen size) -> `y = h - *ctx.cursor` (esi), then
  `draw_indicator(ctx.cursor, ctx.r, text, len, rgba, -1, -1.0f)` at **0x4332B1CB**, then `lua_pushinteger(L, y)` (0x4332B1D2), return 1.
  Call-site bytes 0x4332B1C9: `FF 33 E8 AA 52 0D 00` (push [ebx] / call draw_indicator).
- The y return value is computed in the Lua function BEFORE the helper runs, so a stub at the helper that
  returns without drawing does not affect it (renderer.indicator still returns y; cursor just is not advanced,
  so every script indicator in the frame returns the same y).

Where script indicators are drawn: wherever the Lua callback runs with g_paint_ctx set:
- Lua "paint" feature slot0 0x433870EE (vtable 0x4346FD9C), run in the features loop (0x433AD617) with the frame cursor;
- paint_ui 0x4336F85E (0x433AD637) with the same cursor.
So both built-ins and script indicators share one cursor and one helper.

## Native "indicator" event (no patch needed) (?)

0x433F05B5 (`__fastcall(ctx* ecx {r, cursor}, const char* text edx, len, r, g, b, a)`, retn 14h): swaps
g_paint_ctx to ctx, rawgeti(REGISTRY, dword_4346D56C), if function: calls it with a table
`{ text = <text>, r, g, b, a }` (fields built 0x433F0667..0x433F06DE), restores ctx. Recursion guard
dword_4347CA48. While any script has this callback registered, draw_indicator draws nothing for every
indicator (built-in and renderer.indicator) and hands it to the callback instead; renderer.indicator returns nil.
This matches gamesense's `client.set_event_callback("indicator", fn)` - event name not seen in plain text (strings
are encrypted) (?).

## Q3. Recommended patch

Option A (no C++): the Lua HUD registers the "indicator" event callback; all native indicators are suppressed
and delivered to it as {text, r, g, b, a}. Draw them itself. (Verify in game (?)).

Option B (runtime flag, C++): 5-byte JMP at 0x4340047A to a naked stub, installed before skeet_t::extra()
(inside the CRC range, same as grenade_camera / skin_models):
```
stub:  cmp byte ptr [g_hide_indicators], 0
       jz  tramp
       ret 18h                     ; thiscall, 6 stack args; cursor untouched
tramp: push ebp / mov ebp,esp / and esp,-8   ; 55 8B EC 83 E4 F8 (original 6 bytes)
       jmp 0x43400480
```
Check the 6 entry bytes before writing (HasBytes), write `E9 rel32` + `90`. Covers built-ins and renderer.indicator
(both go through the helper); the indicator event is skipped too while the flag is on.
