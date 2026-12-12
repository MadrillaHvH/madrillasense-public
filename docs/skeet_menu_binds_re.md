# skeet menu: right-click binds / search RE

IDB: skeet/Binary/skeet.bin.i64, image 0x43310000. All addresses absolute.

Questions:
1. Coordinate space of element Pos/Size, Checkbox IsHovered rect, child scroll, Visible flag, abs-rect formula.
2. WndProc / menu input path, re-hook behaviour, existing right-click handling, cursor storage.
3. Setting a checkbox programmatically (callbacks, tied elements, hotkey evaluation).
4. HotkeyPopup look (sizes/colors/fonts) and vkey -> short name function.
5. Is CMenu::Render called every frame when closed/fading.
6. Textbox focus / keyboard input.

---

## 1. Coordinate space

Chain (all decompiled):
- CMenu::Render 0x433AC5E2 -> `tab->Render(renderer, &menu->Pos)` (CTab vtable 0x4346F9C8, Render slot 4 = 0x433AC635).
- CTab::Render 0x433AC635: draws its tab button at `origin + tab.Pos`, then (only if `menu->CurrentTab == tab.Index`)
  iterates `tab->Childs` (+0x70/+0x74) back-to-front, `if (child.Visible(+0x15)) child->Render(renderer, origin)` - **same origin,
  so Child.Pos (+0x20) is relative to menu->Pos**, not to the tab.
- Child vtable 0x4347072C; Render slot 4 = 0x433AE90F -> element pass 0x433D0330:
```c
ex = origin.x + child.Pos.x;  ey = origin.y + child.Pos.y;
clip = { ex, ey + (scrollable?7:0), child.Size.x, child.Size.y - (scrollable?9:0) };  SetBounds(clip)
scroll = (*(bool*)(child+0x94)) ? *(int*)(child+0xA8) : 0;      // child+0x94 = scrollbar enabled, +0xA8 = scroll offset (px)
elemOrigin = { ex, ey - scroll };
for e in child elements (sorted copy, sub_433FC71A):
    if (e.Visible(+0x15) && e.Pos.y >= scroll - e.Size(+0x2C).y) e->Render(renderer, &elemOrigin);
```
  (SDK naming note: Child+0x94 / +0xA8 are scroll fields, not `PWidgets`/`Widgets` for normal containers.)
- Checkbox::Render 0x4338902F: box at `elemOrigin + Pos + (0,3)`, size `Size(+0x60)` (8x8 default), label at
  `x + TextPadding(+0x68)` (20 default); label width clip = `child.Size.x - Pos.x - 28`.

**Element Pos (+0x20) is child-content space: relative to (menu->Pos + child->Pos), before scroll.** ActivateSize (+0x28)
is the hit size: ctor 0x433ADF35 sets 150x13 when the checkbox has a name, 17x0 when unnamed (DefActivateSize +0x30 = copy;
HandleDPI may rescale, so read live values).

**Checkbox IsHovered (slot 1, 0x4339C9E1)**, `__thiscall(this, const Vec2* cursor)`, inclusive:
```c
h = ActivateSize.y ? ActivateSize.y : 13;
return cursor.x >= Pos.x && cursor.x <= Pos.x + ActivateSize.x && cursor.y >= Pos.y && cursor.y <= Pos.y + h;
```
cursor must be in element space. Child::HandleMouse (slot 2, 0x4333F951) builds it as:
```c
local = cursor - child.Pos;  if (child+0x94) local.y += *(int*)(child+0xA8);
for e: if (e.Editable(+0x14) && e.Visible(+0x15) && (!nearEdge || e->vtbl[12]() > 0) && e->HandleMouse(msg, &local)) {focus(e); return 1;}
// nearEdge (scrollable only): local.x<5 || local.x>Size.x-10 || local.y<20 || local.y>Size.y-10
```
and the cursor Child/CTab receive is relative to menu->Pos (CTab::HandleMouse 0x433ECEA1 forwards its cursor unchanged to
children; see Q2 for where CMenu subtracts its Pos).

So: **neither absolute nor (cursor - menu->Pos) is right for IsHovered**; pass
`{ cur.x - menu.Pos.x - child.Pos.x, cur.y - menu.Pos.y - child.Pos.y + scroll }`.

**Absolute screen rect of an element** (honor visibility: tab is current, child.Visible, e.Visible; also clip to the child clip rect):
```c
x = menu.Pos.x + child.Pos.x + e.Pos.x;
y = menu.Pos.y + child.Pos.y + e.Pos.y - (child.scrollable(+0x94) ? child.scroll(+0xA8) : 0);
w = e.ActivateSize.x;  h = e.ActivateSize.y ? e.ActivateSize.y : 13;      // checkbox hit rect
```
Confidence: high.

## 2. WndProc / input path

**Hook = comctl32 window subclass, not SetWindowLongW(GWL_WNDPROC).**
- Install 0x433CA545 `__fastcall(HWND)`, called once from entry code at 0x4341F7C4 (the `push hWnd` imm at 0x4341F7C0 that
  skeet.cpp patches). Saves GWL_WNDPROC (W/A) into 0x43475848/0x4347580C, generates subclass id `rand|1` -> 0x434798D4,
  hwnd -> 0x434797B4, temporarily spoofs TEB ClientId.UniqueThread to the window's thread, then
  `SetWindowSubclass(hwnd, 0x4341F1DF, id, 0)` (through an import pointer). Afterwards stores current WndProc W/A in
  0x43475780/0x43475B5C.
- Uninstall 0x4335B9C9: `RemoveWindowSubclass` (ptr 0x43476914) and restores GWL_WNDPROC only if it still equals the value
  saved after install (so it will not clobber a subclass placed above it). Called on WM_NCDESTROY and from 0x433E445B (unload).
- **No periodic re-hook** (install has a single caller). A later `SetWindowLongW(GWL_WNDPROC)` from us sits above comctl's
  subclass dispatcher; call the previous proc with `CallWindowProcW` and skeet keeps working. (Our own
  `SetWindowSubclass` would need to run on the window's thread.)

Subclass proc **0x4341F1DF** (SUBCLASSPROC): WM_NCDESTROY -> uninstall; else builds `MsgInfo{hwnd,msg,wp,lp}` and calls
**0x43405C69** (`__fastcall(MsgInfo*)`); returns 1 (message eaten) if it returns nonzero, else `DefSubclassProc` (ptr 0x43476910).

0x43405C69 (global input dispatcher):
```c
if (dword_4347C9FC) return 0;                       // input globally disabled
normalize: DBLCLK -> DOWN (203->201, 206->204, 209->207, 20D->20B); WM_SYSKEYDOWN/UP -> KEYDOWN/UP; WM_KILLFOCUS -> releases ALT
filter: 0x100..0x102, 0x200..0x20E, 0xA090 (custom "run queued callbacks" msg) else return 0
snapshot key bitmap (RTL_BITMAP 0x43468560, bits 0x43476428)
for (CMenu* m = *(CMenu**)0x4347691C; m; m = m->NextMenu(+4))   // menu list (main menu = *(0x43476924) is in it)
    if (CMenu::HandleMessage 0x433BA305(m, &msg)) { eaten = 1; break; }
0x433B49FE(&msg, eaten): updates key bitmap (RtlSetBit/RtlClearBit); mouse button bits from MK_ flags
on key-press edges: walks toggle-hotkey list 0x434798C4 { next, prev, ctx(+8), fn(+0xC), keybits(+0x10, key<<2|state) },
   flips state bit 1 and calls fn(ctx /*ecx*/, node /*edx*/); M1/M2 skipped while menu open, VK 0 and ESC ignored
return eaten;
```
CMenu vtable 0x4346F40C (ctor around 0x43485780). **CMenu::HandleMessage 0x433BA305**:
```c
if (msg == 0xA090) { run queued callbacks; return 1; }
if ((menu.MenuStatus(+0x34) & 1) && menu.MenuFadeType(+0x8C) == 0) {           // open and not fading
    e = Tab_GetActiveElement(Tabs[CurrentTab]);                                 // 0x4336EAD1
    if (e && e.Type(+0x19) in {5,6,9,10} && e->HandleInput(msg)) return 1;   // vtbl[3]; 9 = Hotkey (focused element gets first shot)
    handler = menu.msgmap(+0x90/+0x94 buckets, +0x98 count)[msg]; if (handler) return handler(menu, msg);
}
return 0;   // menu closed: nothing is routed, nothing eaten
```
Message map (filled in the ctor at 0x43485800..0x43485994):

| msg | handler | does |
|---|---|---|
| 0x100 KEYDOWN | 0x433B6EEC | Ctrl+Tab cycles tabs (Menu_SwitchTab 0x433B75D3), tracks shift/ctrl in Mouse.Status bits 4/8, else focused element HandleInput |
| 0x101 KEYUP | 0x433CF538 | |
| 0x102 CHAR | 0x433EB7BA | `Tab_GetActiveElement(curTab)->HandleInput(msg)` only |
| 0x200 MOUSEMOVE | 0x4339E90B | updates Mouse.Pos, dispatch; menu drag (status&4) / resize (status&8); synthesizes button down/up from MK_ flags |
| 0x201 LBUTTONDOWN | 0x43327C83 | Status\|=1; dispatch; if not consumed and cursor inside menu rect: start drag (MenuStatus\|=4), eat |
| 0x202 LBUTTONUP | 0x433EE1F2 | |
| 0x204 RBUTTONDOWN | 0x4334C26E | Status\|=2; dispatch; eat if inside menu rect |
| 0x205 RBUTTONUP | 0x433D0B03 | Status&=~2; dispatch |
| 0x20A MOUSEWHEEL | 0x43408192 | |

Dispatch = 0x43398693: `Mouse.Pos = {(short)LOWORD(lp), (short)HIWORD(lp)}` then **Menu_DispatchMouseToTabs 0x4334EAE8**:
`rel = Mouse.Pos - menu.Pos; for tabs back-to-front: if (tab.Visible) tab->HandleMouse(msg, &rel)` ->
CTab::HandleMouse 0x433ECEA1 (tab button: LBUTTONDOWN switches tab; if current tab: active child first, then every visible child
`child->HandleMouse(msg, &rel)` unchanged) -> Child::HandleMouse 0x4333F951 (subtract child.Pos, add scroll, element
HandleMouse vtbl[2], see Q1). A consuming element becomes the tab's active element (Element_MakeActive 0x4337ED94, needs
Flags.AllowMouseInput +0x17).

**Cursor storage**: `CMenu+0x3C/+0x40` (Mouse.Pos), int, **window client coordinates** straight from lParam (absolute, same
space as menu->Pos and as drawing). Mouse.Status +0x38: bit0 LMB, bit1 RMB, bit2 shift, bit3 ctrl. +0x44/+0x48 = drag anchor.

**Existing right-click behaviour**: RBUTTONDOWN/UP go down to every element's HandleMouse. Checkbox::HandleMouse
(0x4333043A) only handles 0x200/0x201/0x202, so right click on a checkbox does nothing, but **0x4334C26E still eats
WM_RBUTTONDOWN if the cursor is inside the menu rect** (returns 1 -> message not passed on). So intercept RBUTTONDOWN/UP in your
own WndProc before calling the original.
Hotkey::HandleMouse (vtable 0x4346F928 slot 2, 0x4332604C):
```c
if (Popup && Popup->HandleMouse(msg, cur)) return 1;  if (Popup && Popup.Open(+0x64)) return 0;
0x200: Hovered = IsHovered(cur);  0x201: if IsHovered -> pressed(+0x61)=1, eat;  0x202: if pressed && hovered -> SettingKey(+0x60)=1
0x204: if (Popup && sub_433EB3B9(cur)) pressed=1, eat       // right-press on the hotkey
0x205: if (Popup && pressed && sub_433EB3B9(cur)) { Popup.Open(+0x64) = 1; pressed = 0; return 1; }   // opens HotkeyPopup on right-release
```
Confidence: high for routing/hook; message-map key->handler pairing read from the ctor (high).

## 3. Setting a checkbox programmatically

Checkbox vtable = **0x434721E8** (ctor 0x433ADF35, type 3, allocated 0x78 by 0x4347E7A8).
Slots: 0 Decay 0x433950FD, 1 IsHovered 0x4339C9E1, 2 HandleMouse 0x4333043A (was undefined code, made a func),
3 HandleInput 0x43336939, 4 Render 0x4338902F, 5 0x433B927E, 6 0x4332C42A, 7 OnValueSet 0x4334C75F,
8 0x4332EF98, 9 0x433CCE8E, 10 0x433E085C, 11 0x433CCE8E, 12 0x43336942.

**Call `Checkbox::SetValue` = 0x433AD3C8, `__thiscall(Checkbox* this, bool value)` (ret 4).** This is exactly
what the click path uses (HandleMouse WM_LBUTTONUP: `SetValue(this, !*Value)`):
```c
SetValue(this, a2): cur = Value ? *Value : 0;
  if (cur != a2) { if (Value) *Value = a2; this->vtbl[7](this); }   // OnValueSet
```
OnValueSet (slot 7, 0x4334C75F, `__thiscall(this)` no args):
```c
sub_4334E09F(this):  for (Call* c = Calls.begin; c != Calls.end; ++c) c->function(c->ecx /*ecx*/, this /*edx*/);  // __fastcall
for (node = *(this+0x70); node != this+0x70; node = *node)   // tied-elements intrusive list
    SetVisible(node-4 /*ecx*/, *Value);                        // 0x433E000B __thiscall(elem, bool)
```
So: write nothing yourself, just `SetValue(cb, v)`; it no-ops when unchanged. If you already poked +0x5C, call
`vtbl[7](cb)` (OnValueSet) to fire callbacks + tied visibility. Calls vector entries are `{void* ecx; fastcall fn(ecx, element)}`.
Confidence: high (decompiled).

**Lua `ui.set_callback`**: element callbacks only exist as the Calls vector (+0x40); OnValueSet is the only place that walks
it, and the click path reaches it only via SetValue, so SetValue fires whatever Lua registered too. (Lua strings are
encrypted, so the ui.set_callback -> Calls push itself was not traced: medium confidence on that last link, high on "SetValue ==
click".)

**How skeet evaluates a Hotkey** (no per-element tick; each feature checks inline):
```c
// e.g. 0x4333FD0C:  return cb_value && funcs_434721C4[node.Mode](node /*ecx*/);
funcs 0x434721C4[4] (__thiscall(HotkeyNode*) -> bool):
  0 Always on  0x433422C6: return 1;
  1 On hotkey  0x43386E1B: return RtlTestBit(&keymap 0x43468560, node.keybits >> 2);   // held
  2 Toggle     0x433AE8A5: return (node.keybits >> 1) & 1;                            // toggle bit
  3 Off hotkey 0x433A1464: return !RtlTestBit(&keymap, node.keybits >> 2);
```
`keymap` (RTL_BITMAP at 0x43468560, 256 bits) is maintained in the WndProc dispatcher 0x433B49FE (Q2) from
WM_KEYDOWN/UP/mouse MK_ flags. The Toggle bit is flipped (`keybits ^= 2`) by the dispatcher 0x43405C69 on each press edge for
every node in the registered list 0x434798C4, which then calls `node.fn(+0xC)(node.ctx(+8) /*ecx*/, node /*edx*/)` if ctx != 0.
Real HotkeyNode layout (0x18): `+0 next, +4 prev, +8 ctx, +0xC fn, +0x10 keybits (key<<2 | bit1 toggle state), +0x14 mode`
(SDK's `LinkedNodeBase.hash/data_size` at +8/+0xC look wrong for these nodes; medium confidence). Hotkey element: `Info +0x5C ->
node`; `Hotkey::SetMode` 0x4331FFE8 `__thiscall(hotkey, mode)` writes node.Mode and syncs the popup selection;
`Hotkey::SetKey` 0x4341859F (see Q4).

So for your binds: keep your own (key, mode, toggle) per checkbox, evaluate the same 4 rules (you can test held state with
`RtlTestBit((PRTL_BITMAP)0x43468560, vk)` to match skeet exactly, or GetAsyncKeyState), and call `SetValue(cb, state)` when the
result changes. SetValue is a no-op when unchanged, so calling it every frame is cheap.

**Thread**: skeet's own clicks call SetValue from the window thread (the subclass proc -> CMenu handlers), which in CS:GO is the
main thread. Calling it from your subclassed WndProc is exactly the same context: safe. Avoid calling it from the D3D/render hook
if mat_queue_mode puts that on another thread (callbacks would then race the main thread).

## 4. HotkeyPopup look / key names

HotkeyPopup: ctor 0x4339D578 (alloc 0x84, type 14), vtable **0x4346FAB0** (1 IsHovered 0x4332FAE6, 2 HandleMouse 0x433AFC02,
4 Render 0x43330648, 10 HandleDPI 0x433E8BC8). Created by Hotkey ctor 0x4334DD58 with the 4 strings at 0x4346D49C and
SetMode callback 0x4331FFE8. Real layout (differs from SDK `HotkeyPopup`):
`+0x14 Editable, +0x20 x, +0x24 y (rel. to the hotkey's abs pos), +0x28 w, +0x2C h, +0x60 item height, +0x64 bool Open,
+0x65 bool pressed, +0x68 int Hovered (-1), +0x6C int Selected (-1), +0x70 callback, +0x74/+0x78/+0x7C vector<wstring_view{ptr,len}> items`.
Ctor defaults: item h = 20, w = 100, h = 20*n, x = -100 (+LeftPadding), Hotkey ctor then sets y = 12. HandleDPI rescales
w/itemh via 0x433CC0D6 and sets y=0, x = +0x54 - w: **read the live +0x20..+0x2C/+0x60 of any existing hotkey's popup
(Hotkey+0x6C) rather than hardcoding.**

Render 0x43330648 `__thiscall(popup, IRenderer*, const Vec2* origin)`; origin = the hotkey's absolute pos
(Hotkey::Render 0x43330CC3 calls `Popup->Render(r, &(elemOrigin + hotkey.Pos))`). Only draws when Editable && Open:
```c
bp = r->vt[27]();  a = r->vt[30]() /*float*/;  r->vt[26](false) /*ResetBounds: no clip*/;  r->vt[29](0.15f);   // restored at end
x = origin.x + p.x;  y = origin.y + p.y;
r->vt[42](edx=1, x, y, p.w, p.h, 0xFF232323 /*fill*/, 0xFF0C0C0C /*border*/);   // __fastcall, filled + 1px border
off = (itemH - r->vt[34](edx=0) /*font height*/) / 2;
for i: bold = 0;
  if (i == Hovered) { r->Rect(x+1, y+1+i*itemH, w-2, itemH-2, 0xFF191919); bold = 1; }      // slot 4 __thiscall
  color = (i == Selected) ? *(u32*)0x43468FB0 /*menu accent*/ : 0xC8FFFFFF;
  r->Text(flags = bold /*0 normal, 1 bold*/, x+10, y+off+i*itemH, color, maxw = p.w, item.ptr, item.len);  // slot 15
```
Colors are ABGR-packed as elsewhere. Popup IsHovered: `[hotkey.Pos + p.xy, +p.wh]` in element space. HandleMouse: 0x200 sets
hover via 0x4338798F(cur,0); 0x201 inside -> pressed; 0x202 inside -> select (0x4338798F(cur,1), calls SetMode) and closes.
(Hotkey key text, for reference: `swprintf(L"[%s]", KeyText)` drawn via 0x4334DBF5 with flags 0x84 at
`x + ActivateSize.x, y+1`; color red 0xFF0000FF while SettingKey, 0x82FFFFFF hovered, 0x64FFFFFF normal.)

**Key names**: `Hotkey::SetKey` **0x4341859F**, custom conv: `ecx = Hotkey*`, `edx = vk`, stack = lParam (0 for mouse), ret 4.
Updates `Info(+0x5C)->Key` (and calls OnValueSet vtbl[7] if changed; skipped when Info == null), then writes KeyText (+0x62,
max 3 wchar + NUL):
- vk 0 or 27 (ESC) -> `"-"`
- else vk < 256 -> 4-char big-endian table **0x43472DE0** (`uint32 table[256]`, every entry non-zero, so this always hits):
  M1 M2 CAN M3 M4 M5, BCK TAB CLR ENT SHF CTR ALT PAU CAP ESC SPC PGU PGD END HOM LEF UP RIG DOW INS DEL, `0`-`9`, `A`-`Z`,
  WIN, KP0-KP9 KP* KP+ KPS KP- KP. KP/, F1-F24, NUM SCR, `;:` `+` `,` `-` `.` `/?` `` `~ `` `[{` `\|` `]}` `'"`, others hex ("3A").
  Decode: `u32 v = table[vk]; for 4 bytes MSB->LSB: if (byte) out += byte;`
- fallback GetKeyNameTextW (unreachable for vk < 256).
No standalone vk->name function; simplest is to read the table directly (or call SetKey on a zeroed 0x70-byte fake with Info = 0).
Mouse VK mapping used when binding: L=1, R=2, M=4, X1/X2 = HIWORD(wParam)+4 (5/6).
Confidence: high.

## 5. CMenu::Render frequency

**No: it is only called while the menu is open or fading.** Per-frame overlay 0x433AD576 (called by hook 0x4338A69A, whose
pointer sits in the hook table at 0x43466D60; it calls the original afterwards):
```c
if (dword_4347C9FC) return;  r = *(IRenderer**)0x4347690C;  if (!r || !r->vt[1]() /*ready*/) return;
r->vt[28](1.0f) /*SetAlpha*/; ...indicators / widgets...
for (m = *(CMenu**)0x4347691C; m; m = m->NextMenu)
    if ((m->MenuStatus & 1) || m->MenuFadeType(+0x8C) != 0) CMenu::Render(m, r);    // 0x433AC5E2
r->vt[2]();   // end
```
CMenu::Render 0x433AC5E2: `Menu_UpdateFade 0x43384045(r)` first, then `if (MenuStatus & 1) { vt[2] frame; tabs }`.
Menu_UpdateFade: FadeType 2 = fade-in, MenuAlpha(+0xB0) = elapsed/150ms -> 1, then FadeType = 0; FadeType 1 = fade-out,
MenuAlpha = 1 - elapsed/150ms; when done clears MenuStatus bits 0|2|3, FadeType = 0, alpha = 1.0, and calls every tab's
vtbl[6] (ResetInputState). It then applies alpha via `r->vt[28](MenuAlpha)` (SetAlpha) so everything drawn after it inherits the fade.
Implications: your draw inside the Render hook runs only while the menu is visible; anything you draw after the original call
is already alpha-scaled by MenuAlpha. Input: CMenu::HandleMessage ignores everything while FadeType != 0 (Q2), so do the same.
Confidence: high.

## 6. Textbox input

Textbox: ctor **0x4336A72D** `__thiscall(this, Child* parent)` (alloc 0xE8, type 10, font 25, size 158x20, +15 h if named),
vtable **0x4347232C** (1 IsHovered = generic rect 0x433EB3B9 `[Pos, Pos+Size(+0x28)]`, 2 HandleMouse 0x4332AD0F,
3 HandleInput 0x43344B4D, 4 Render 0x43364B5C, 6 ResetInputState 0x433E2E4E). Layout: `+0x60 spinlock, +0x64 Length,
+0x68 wchar_t Text[64]`. Lua-created one: alloc at 0x433B105D, then 0x4336C436 inserts it.

- **Focus** = being the tab's active element (`CTab +0x64 child idx, +0x68 element idx, +0x6C element Index`, read by
  Tab_GetActiveElement 0x4336EAD1). HandleMouse returns 1 on WM_LBUTTONDOWN when Editable && hovered; Child::HandleMouse then calls
  Element_MakeActive 0x4337ED94 (needs Flags.AllowMouseInput +0x17 and Visible) -> Tab_SetActiveElement 0x433B1444.
- CMenu::HandleMessage gives the active element of type 5/6/9/10 first shot at every message via HandleInput (Q2);
  WM_CHAR (0x102) is routed only to the active element.
- HandleInput 0x43344B4D:
```c
WM_KEYDOWN: VK_BACK -> Length-- (Ctrl held, menu Mouse.Status&8 -> Length = 0);  VK_ESCAPE -> Tab_SetActiveElement(tab, null) (unfocus);
            return 1   // eats EVERY keydown while focused
WM_CHAR:    if (ch != 8 && ch != '`' && Length < 63) { spinlock(+0x60); Text[Length++] = ch; unlock; }  return 1
```
  No callbacks fire on typing (Calls not walked); Lua polls the text.
Reusing it for search: creating a real skeet Textbox means placing it inside a Child (ctor + 0x4336C436 / 0x4348206A insert)
and polling `Length`/`Text`; it only gets keys while it is the current tab's active element and the menu is open. Doing your own
box in your WndProc (eat WM_CHAR/WM_KEYDOWN while focused) is simpler and avoids layout side-effects.
Confidence: high for input/focus, medium for the insert helpers.

## 7. Why scrollbars draw over the overlay (depth buffer, not a deferred pass)

**There is no later pass. Skeet draws with the Z-buffer on, and scrollbars and popups use a smaller depth than the default.**
That is why they win even though they are drawn before your overlay.

- IRenderer 0x43472A80 is a **command recorder**. Every slot appends `{opcode<<27 | end}` + payload through 0x433AB0FA into
  the buffer at renderer+0x64.
  - Slot 2 (0x434183CF) = EndFrame: it hands the buffer to the D3D side and draws nothing.
  - Overlay_PaintFrame 0x433AD576 calls slot 2 last (`call [eax+8]` at 0x433AD666), after every CMenu::Render.
- Playback 0x4338ACAE runs in the D3D flush (renderer+4 interface, vtable 0x4346F46C, flush 0x433C95CE). It replays the
  commands in order through the handler table 0x4346D690[opcode].
- Device state set by the flush 0x433C95C6:
  - `D3DRS_ZENABLE=1`, `ZWRITEENABLE=1`, `ZFUNC=4 (LESSEQUAL)` (SetRenderState calls at 0x433C98AD / 0x433C98D4 / 0x433C990A).
  - Default depth = 0.5 (0x433C9D67, and 0x4338AD16 in the replay).
- **Slot 29 = SetDepth(float)**, 0x433B360E: stores renderer+0x7C and records opcode 0x0F. On playback, device slot 29
  0x433EBBA6 writes `state+0xEC`, which becomes the vertex Z of every following quad (Rect 0x433E99C8 writes `v.z = state[0xEC]`).
  **Slot 30 = GetDepth()**, 0x433CFD53, returns renderer+0x7C in xmm0.
- Who changes the depth (each saves it with slot 30 first and restores it after):
  - Child_RenderElements 0x433D0330 sets depth **0.25** for the scrollbar gutter, the top/bottom fade (0x43326909 / 0x433C9F33) and the arrow (0x433E7AFE) (0x433D04CA, restored at 0x433D0654).
  - HotkeyPopup_Render, ColorPicker_Render, and the combobox/multiselect popups (0x433B3A48, 0x433B8D0F) use **0.15**.
  - Everything else stays at 0.5.
- With LESSEQUAL, your quads at z=0.5 fail the depth test wherever a scrollbar (0.25) or popup (0.15) already wrote. Draw order
  does not matter.

**Recommended fix: keep the existing CMenu::Render hook (0x433AC5E2) and set depth around your drawing.**
```cpp
// renderer = the IRenderer* passed to CMenu::Render (vtable 0x43472A80)
using GetDepthFn = float(__vectorcall*)(void* self);            // slot 30: ecx = self, returns xmm0
using SetDepthFn = void (__vectorcall*)(void* self, float z);   // slot 29: ecx = self, xmm0 = z, plain ret
using BoundsPresentFn = bool(__thiscall*)(void* self);          // slot 27
using EnableClipFn = void(__fastcall*)(void* self, bool on);    // slot 26: ecx = self, dl = bool
float old_z = GetDepth(r);  bool clip = BoundsPresent(r);
EnableClip(r, false);        // no clipping (same as the popups do)
SetDepth(r, 0.1f);           // below 0.15 = in front of skeet popups and scrollbars; 0.0f also fine
/* draw dropdown / search box */
SetDepth(r, old_z);  EnableClip(r, clip);
```
In a C++ class layout, declare these as `virtual ... __vectorcall` members, like menu_anim's SetAlpha. Under MSVC x86,
`this` stays in ecx and the float goes in or comes out in xmm0. A plain `__thiscall` float return would come back in ST0,
which is wrong here.

State right after the original CMenu::Render returns:
- **Alpha**: still MenuAlpha (Menu_UpdateFade set slot 28 at the start, and nothing resets it). Your drawing fades with the
  menu, which is what you want.
- **Clip**: children leave clipping off or restored, but call slot 26(false) anyway to be safe.
- **Depth**: back to 0.5.

If you still want to run strictly last, the only frame-wide point is Overlay_PaintFrame's EndFrame call
(`call dword ptr [eax+8]` at 0x433AD666, renderer = `*(void**)0x4347690C`). You could swap renderer vtable 0x43472A80
slot 2 the same way PatchBounds swaps slots 24/26: `__thiscall(renderer)`, no args. But it is shared with every other user
of the renderer, it runs whether or not the menu is open, and by then alpha is no longer the menu's. Not needed once the
depth is set.
Confidence: high (ZFUNC, the vertex-Z write and the depth values all come from disasm).

## 8. Slider / Combobox / Multiselect: setting values, encoding, hover

All three have a SetValue that works like `Checkbox::SetValue`: `__thiscall(this, int v)`, ret 4.
It reads the current value from `*Value(+0x5C)`. If the new value differs, it writes it and calls vtbl[7] (OnValueSet).
If the value is unchanged, it does nothing.
**Writing `*(int*)Value` yourself and then calling vtbl[7] is equivalent.** OnValueSet re-syncs every derived field itself.
**None of these OnValueSets walk a tied-elements list. That list (+0x70) exists only on Checkbox.**
They all run the Calls vector through 0x4334E09F, so Lua callbacks fire.

| | Slider (type 5) | Combobox (type 4) | Multiselect (type 13) |
|---|---|---|---|
| vtable | 0x4346FB78 (ctor 0x433CF6B2, alloc 0x124) | 0x4346DD00 (ctor 0x43399927, alloc 0xA8) | 0x434724B8 (ctor 0x433230AD, alloc 0x32C) |
| SetValue | **0x43398ECF** (writes with InterlockedExchange) | **0x433F49B3** (plain write) | **0x433F49B3** (same function) |
| user path | drag / click: HandleMouse 0x433E5250 -> SetValue(posToValue 0x43365AF6); clicking left/right of the bar = value-1 / +1; Ctrl+wheel = +-1. Arrow keys: HandleInput 0x4336BC61 does `*Value +-= 1` (5 with Shift), then vtbl[7] directly | HandleMouse 0x4340C49A -> pick 0x43325388 (vtbl[13]) -> `SetValue(Vars[i].Index)` | HandleMouse 0x433A1483 -> item hit 0x433B24C6 (vtbl[14]) -> `SetValue(mask ^ Vars[i].Index)` (can't clear the last bit if +0x6A "NotNull" is set) |
| vtbl[7] OnValueSet | 0x433A1670: **clamps** `*Value` to `[Min(+0x94), Max(+0x90)]` (InterlockedExchange), runs Calls, then 0x4334A31C (refreshes the displayed value) | 0x433ADEE6: finds i with `Vars[i].Index == *Value` and sets **SelectedItem(+0x78) = i** (left unchanged if nothing matches), runs Calls | 0x433FFD49: runs Calls, then vtbl[13] 0x433FD945 **rebuilds StringValue(+0x70, "a, b, ...")** from the set bits |
| encoding | int; final value clamped to Min..Max by OnValueSet. Step(+0x98) is not applied by SetValue (display scale only) | `Vars(+0x7C..+0x80)`, 20-byte entries `{vector name; pad; int Index @+0x10}`. Value = `Vars[i].Index`, normally i | bitmask. Item i's `Index(+0x10)` = `1 << i` (set by the Lua creator 0x433D0C82...), so bit i = item i. Vars at +0x80..+0x84 |

Extra fields need no manual sync: Slider is clamped, Combobox SelectedItem and Multiselect StringValue are rebuilt by OnValueSet.
Combobox: store the item's `Index` value. An out-of-range value is written but leaves SelectedItem stale.

**IsHovered (vtbl[1])**: same element-space cursor as Checkbox (`cur - menu.Pos - child.Pos + (0, scroll)`). All three are
pure geometry with no side effects, so they are safe to call any time, popup open or not.
- Slider 0x433BA3F2: `x in [Pos.x-10, Pos.x+Size.x+10]`, `y in [Pos.y-2, Pos.y+Size.y+2]`. Size = 158 x (25 if named, else 10), so
  the label row is included when named (medium confidence on the label: inferred from the 25 vs 10 height).
- Combobox 0x43388257: `x in [Pos.x, Pos.x+Size.x]`.
  - y range: `[Pos.y+lbl, Pos.y+Size.y]`, where `lbl = +0x6C` when named (and byte +0x18 == 0). The **label row is excluded**; only the box counts.
  - While open (+0x70), the height grows by `itemH(+0x64)*min(n,8)+1`, so the dropdown list counts as hovered.
- Multiselect 0x4336A4FB: same shape. Label = +0x64, item height = +0x60, open flag = +0x68, size 158 x (35 named / 20).
- Note: the Combobox and Multiselect HandleMouse **eat WM_RBUTTONDOWN/UP whenever hovered** (return IsHovered).
  Intercept right clicks in your WndProc before calling the original.

**Threading**: same as Checkbox. Skeet's own changes come from the window (main) thread through the subclass proc. SetValue
and OnValueSet don't look at menu state (open, fade, alpha), so calling them while the menu is closed is fine.
Call them only from the WndProc/main thread: Multiselect OnValueSet reallocates StringValue, and the Combobox write is not atomic.
Confidence: high (decompiled), except where marked.

## 9. Hotkey key text "[M3]": flags, placement, hit rect, ColorPicker

**0x4334DBF5 = `Textf`**, cdecl:
`Textf(IRenderer* r, int x, int y, u32 color, int flags, int maxw, const wchar_t* fmt, ...)`.
It runs `_vsnwprintf` into a 1024-wchar buffer, then calls `r->Text(flags, x, y, color, maxw, buf, len)` (slot 15).
Hotkey::Render 0x43330CC3 calls it as `Textf(r, X, Y, color, 0x84, 0, L"[%s]", KeyText)`.
So **calling slot 15 directly with flags 0x84, maxw 0 and your own "[M3]" string gives the identical result.**

Text flags. Font selection is 0x4332AF73; layout and effects are in the device text function 0x4334173D:

| bit | meaning |
|---|---|
| 0x01 | bold font (font set +12) |
| 0x02 | large font (+24, wins over 0x01) |
| 0x04 | small pixel font (+0x30, used when neither 1 nor 2 is set) |
| 0x08 | drop shadow: copy at (+1,+1), color 0x010101, alpha min(a, 0x80) |
| 0x10 | centered on (x, y) in both axes |
| 0x20 | outline: 8 offset copies in 0x0C0C0C with the text's alpha |
| 0x80 | **right-aligned: x is the RIGHT edge** (draws at x - width, width capped by maxw if nonzero) |
| 0x100 | font set selector (sub_434172EC). `(flags & 0x104) == 4` with DPI scale != 1.0 forces 0x08 (auto shadow on the small font) |

**0x84 = small pixel font + right-aligned.**
MeasureText (recorder slot 17 0x4341825C -> device 0x4332B578, which I made into code) selects the font with the same 0x4332AF73(flags).
So `MeasureText(out, text, len, 0x84)` measures with the same font. Alignment and shadow don't change the size it returns.

**Hotkey placement** (Child layout 0x433AD23F; pad = child+0x68 Padding.x, rowY = Pos.y of the last normal element):
- Normal element: `Pos = (pad + LeftPadding(+0x54), y)`, then `y += Size.y(+0x2C) + 5` when Size.y > 0.
- SameLine (+0x18) element of type 9 (Hotkey) or 12 (ColorPicker): `Pos.x = child.Size.x + LeftPadding - e.Size.x(+0x28) - 2*pad`,
  `Pos.y = rowY + 1`. Then **rowY += e.Size.y + 5**: a second right-side item on the same row is stacked BELOW the first, not
  placed to its left.
- Other SameLine types: `Pos = (pad + LeftPadding, rowY)`.
- Hotkey ActivateSize = 17x11 (ctor 0x4334DD58; HandleDPI may scale it). Render draws the text at
  `X = elemOrigin.x + Pos.x + ActivateSize.x`, `Y = elemOrigin.y + Pos.y + 1`.
  That right edge simplifies to **child.Size.x - 2*pad (+LeftPadding, normally 0)**, which does not depend on the hotkey's own size.
- **For a row with no Hotkey element, in element space:** `rightX = child.Size.x - 2*child.Padding.x`, `textY = row.Pos.y + 2`.
  Absolute: add `menu.Pos + child.Pos - (0, scroll)`.
  Colors: 0xFF0000FF while binding, 0x82FFFFFF hovered, 0x64FFFFFF normal. KeyText empty -> nothing drawn.

**Hotkey IsHovered** (slot 1 of 0x4346F928, 0x433AD751), element space:
popup hovered, OR `x in [Pos.x - ActivateSize.x, Pos.x + 25]` and `y in [Pos.y, Pos.y + ActivateSize.y]`.
With the defaults that is x in [rightX-34, rightX+8] and y in [rowY+1, rowY+12].
The right-click popup test (sub_433EB3B9) uses the plain `[Pos, Pos+ActivateSize]` = x in [rightX-17, rightX].

**ColorPicker** (alloc 0x138 at 0x43342D5E -> ColorPicker_ctor, vtable 0x43470274, type 12): SameLine = 1 by default, Size = 17x11.
Same layout rule as the hotkey: `Pos.x = child.Size.x - 17 - 2*pad`, `Pos.y = rowY + 1`. **Swatch = [rightX-17, rightX] x
[rowY+1, rowY+12]** in element space. IsHovered 0x433E08B0 = that rect, or its open picker, or its right-click popup (+0xA4).
Because the layout stacks a second right-side element below, skeet never puts a hotkey to the left of a ColorPicker. A
hotkey added after a ColorPicker on the same row lands at rowY + 11 + 5 + 1, same right edge.
To mimic "label left of the swatch", put your right edge at `rightX - 17 - gap`.
Choosing that gap is up to you; skeet has no equivalent case.
Confidence: high (decompiled), except that DPI-scaled sizes should be read live from +0x28.
