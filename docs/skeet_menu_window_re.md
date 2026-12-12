# Skeet menu window: drawing one tab in a second floating window (RE)

Image base 0x43310000 (skeet IDB). Static analysis via IDA. Builds on `skeet_color_picker_popup_re.md`,
`skeet\ui_tabs.cpp` and `skeet\menu_anim.cpp`.

Goal: draw one existing tab (a `new_tab` "GLOVES" tab) in a second, separately draggable window, with all
its controls interactive, while the main menu keeps working.

## Questions

1. Render path: how the current tab is drawn inside menu render 0x433AC5E2 (Tab/Child Render, origins,
   clip rects, frame / background / title / tab strip functions).
2. Input path: WndProc entry, dispatch menu -> tab -> child -> element, coordinate space, menu drag,
   "mouse over menu" / input blocking.
3. Element positions: cached absolute or recomputed from the parent; does hit testing follow a different origin.
4. Feasibility of a second window: approaches, conflicting global state, recommended hook points and call sequence,
   hiding the tab from the main tab strip.
5. Crash hazards (vector reallocation during dispatch etc.) and how to avoid them.

(answers below, filled in as they are found)

## Q1. Render path

Skeet already has a **window list**: `g_window_list` = `*(CMenu**)0x4347691C`, linked through `window+0x04`
(SDK `CMenu::NextMenu`). Only the main menu is in it in practice, but every consumer walks the list:

- `Overlay_PaintFrame` (code at 0x433AD63C..0x433AD660, inside the per-frame paint):
  ```cpp
  for (CMenu* w = *(CMenu**)0x4347691C; w; w = w->NextMenu)
      if ((w->MenuStatus & 1) || w->MenuFadeType != 0)   // +0x34 bit0 open, +0x8C fade
          Menu_Render(w, renderer);                       // 0x433AC5E2
  ```
- `Skeet_InputDispatch` 0x43405C7F (see Q2) walks the same list for messages.

`Menu_Render` 0x433AC5E2, `__thiscall(CMenu*, IRenderer*)`, ret 4:
```cpp
Menu_UpdateFade(menu, r);                       // 0x43384045: +0xB0 alpha / +0x8C fade, ends with r->SetAlpha (slot 28)
if (menu->MenuStatus & 1) {
    menu->vtbl[2](menu, r);                     // frame: CMenu vtable 0x4346F778 slot 2 = Menu_DrawFrame 0x433D2AB3
    for (CTab* t : menu->Tabs)                  // +0x54..+0x58, in order
        if (t->Visible /* +0x15 */) t->vtbl[4](t, r, &menu->Pos /* +0x0C */);
}
```

`Tab_Render` 0x433AC635 = CTab vtable 0x4346F9C8 slot 4, `__thiscall(CTab*, IRenderer*, const Vec2* origin)`, ret 8:
- A tab object **is the tab-strip icon button**: tab+0x20 Pos / +0x28 Size (75x64) is the icon slot,
  relative to `origin`. The ctor 0x4348E41D sets Pos = running position, Size = 75x64, Menu (+0x60) = owner.
- It first draws the icon: texture `+0x80` (id), `+0x84/+0x88` (offset), `+0x8C/+0x90` (size) via renderer slot 23
  centred in `origin + tab->Pos`; if no texture (`+0x80 == -1`) it draws the decrypted name as text (slot 15) but only
  while `Pos.y + Size.y < menu->Size.y`. Colour: white when active, dim / hover (`+0x16`) otherwise.
- Then, **only if `tab->Menu->CurrentTab (+0x64) == tab->Index (+0x0C)`**, every visible child, last to first:
  `child->vtbl[4](child, r, origin)` with the **same origin** (menu Pos). No offset is added for the tab.

So all positions are **relative to the window origin** (`menu->Pos`): tab Pos, child Pos (+0x20) and element Pos
(+0x20) are stored relative to menu Pos and the origin is added at draw time. Rendering a tab's children with another
origin moves them (menu_anim's slide already does exactly that).

Clip rects: Menu_Render / Tab_Render set none. Each child (container) sets its own clip through renderer slot 24
SetBounds / 26 ResetBounds (save, set, restore, no intersection; see menu_anim.cpp). Nothing to set per window.

Frame drawing (`Menu_DrawFrame` 0x433D2AB3, `__thiscall(CMenu*, IRenderer*)`, ret 4) reads only `menu+0x0C Pos`,
`+0x14 Size`, `+0x54/+0x64` (current tab Pos/Size for the tab-column notch) and `+0xDC`:
- `Menu_DrawBorder` 0x433AD3F2 (custom: renderer in edx, menu pushed on the stack, ret 4): nested outline rects
  (slot 41) and fill rects (slot 4), then the background texture `+0xDC` (slot 23) at `(x+6, y+10, w-12, h-16)`.
- tab column: dark fill rects left of the current tab's right edge with the notch around the active tab (inline).
- `Menu_DrawGradientBar` 0x4338490E (`__fastcall(CMenu* ecx, IRenderer* edx)`): the rainbow line at `(x+7, y+7, w-14, 2)`
  (slot 7 gradients, slot 4 shade). There is no title text; the "title area" is just the frame.

To draw a second frame at another position, the frame code only needs a CMenu-shaped object with Pos/Size,
a Tabs vector whose CurrentTab entry is valid (for the notch), and `+0xDC`. Simplest: let the second window *be* a
CMenu (Q4) and call `Menu_Render` on it, or call `Menu_DrawFrame` on it directly.

## Q2. Input path

WndProc -> `Skeet_SubclassProc` 0x4341F1E0 (window subclass, `__stdcall(hwnd, msg, wp, lp, id, ref)`) builds a
`MsgInfo {HWND hwnd; UINT msg; WPARAM wp; LPARAM lp;}` on the stack and calls
`Skeet_InputDispatch` **0x43405C69**, `__fastcall(MsgInfo* ecx)` -> int. Non-zero = eaten (SubclassProc returns 1,
the game never sees it), zero = forwarded to the original proc (`*(WNDPROC*)0x43476910`).
Prologue `55 8B EC 83 E4 F8 83 EC 60` (9 bytes, position independent: hookable like Menu_Render).

`Skeet_InputDispatch`:
- returns 0 at once while `*(int*)0x4347C9FC != 0`;
- normalises the message in a local copy: 0x203->0x201, 0x206->0x204, 0x209->0x207, 0x20D->0x20B (double clicks become
  downs), 0x104->0x100, 0x105->0x101 (sys keys), WM_KILLFOCUS(8) with Alt held -> fake KEYUP VK_MENU; WM_KEYDOWN with
  the menu key -> `Menu_Toggle` 0x4338579D; only 0x100..0x102, 0x200..0x20E and 0xA090 go further;
- walks the window list: `for (w = *(CMenu**)0x4347691C; w; w = w->Next) if (Menu_HandleMessage(w, &msg)) { eaten = 1; break; }`;
- then hotkey processing (hotkey list at 0x434798C4, only while the main menu is closed) and key-state bookkeeping.

`Menu_HandleMessage` **0x433BA305**, `__thiscall(CMenu*, const MsgInfo*)` -> bool, ret 4:
```cpp
if (msg->msg == 0xA090) { run the queued callbacks (lp); return true; }   // skeet's own cross-thread queue, NOT for a 2nd window
if (!(menu->MenuStatus & 1) || menu->MenuFadeType != 0) return false;    // open and not fading
CTab* cur = menu->Tabs[menu->CurrentTab];
if (auto* e = Tab_GetActiveElement(cur))                                 // 0x4336EAD1
    if (e->Type == 5 || e->Type == 6 || e->Type == 9 || e->Type == 10)   // slider, listbox, hotkey, textbox
        if (e->vtbl[3](e, msg)) return true;                             // HandleInput first
return handler_map[msg->msg](menu, msg);   // unordered_map at menu+0x90 (buckets +0x94, count +0x98)
```
Handlers (registered in `Window_ctor` 0x43485772, all `__thiscall(CMenu*, const MsgInfo*)` -> bool):

| msg | handler | what it does |
|---|---|---|
| 0x100 KEYDOWN | `Menu_OnKeyDown` 0x433B6EEC | Ctrl/Shift tracking in `+0x38` bits 4/8; Ctrl+Tab = next visible tab; then current tab's active element `vtbl[3]` |
| 0x101 KEYUP | `Menu_OnKeyUp` 0x433CF538 | clears the Ctrl/Shift bits, returns false |
| 0x102 CHAR | `Menu_OnChar` 0x433EB7BA | current tab's active element `vtbl[3]` (textbox queues the char) |
| 0x200 MOUSEMOVE | `Menu_OnMouseMove` 0x4339E90B | dispatch, drag/resize, synthesises L/R down/up from `wp & 0xF` vs `+0x38`; eats if over the window |
| 0x201 LBUTTONDOWN | `Menu_OnLButtonDown` 0x43327C83 | dispatch; unhandled inside rect -> reset all tabs, start drag (bit 4) or resize (bit 8) |
| 0x202 LBUTTONUP | `Menu_OnLButtonUp` 0x433EE1F2 | clears bits 4/8 and `+0x38` bit0, dispatch; slider (type 5) `+0x68 = 0` |
| 0x204 RBUTTONDOWN | `Menu_OnRButtonDown` 0x4334C26E | `+0x38 |= 2`, dispatch; eats inside rect |
| 0x205 RBUTTONUP | `Menu_OnRButtonUp` 0x433D0B03 | `+0x38 &= ~2`, dispatch |
| 0x20A MOUSEWHEEL | `Menu_OnMouseWheel` 0x43408192 | lp is in screen coords: `ScreenToClient(menu+0x08 hwnd)`, dispatch; eats inside rect |

Mouse dispatch (`Menu_UpdateMouseAndDispatch` 0x43398693 stores the client cursor `(short)lp` into `menu+0x3C/+0x40`,
then `Menu_DispatchMouseToTabs` 0x4334EAE8):
```cpp
Vec2 rel = { menu->Mouse.x - menu->Pos.x, menu->Mouse.y - menu->Pos.y };   // window-relative
bool any = false;
for (CTab** t = Tabs.end; t != Tabs.begin; ) { --t;                       // last to first, does NOT stop
    if ((*t)->Visible && (*t)->vtbl[2](*t, msg, &rel)) any = true; }       // Tab_HandleMouse 0x433ECEA1
return any;
```
`Tab_HandleMouse` 0x433ECEA1 `__thiscall(CTab*, const MsgInfo*, const Vec2* rel)`: on 0x200/0x201 hit-tests the tab's
own icon rect (`vtbl[1]` 0x433EB3B9, rel vs tab Pos/Size) -> 0x201 = `Menu_SwitchTab(tab->Menu, tab->Index)`, 0x200 = hover
`+0x16`. Then **only if `tab->Menu->CurrentTab == tab->Index`**: the active element's child first, then every visible
child: `child->vtbl[2](child, msg, rel)`.
`Child_HandleMouse` 0x4333F951 makes the point child-relative (`rel - child->Pos`, plus the scroll offset `child+0xA8`),
iterates a *copy* of its element list (stack buffer) and on the first element whose `vtbl[2]` returns true calls
`Element_MakeActive` 0x4337ED94 -> `Tab_SetActiveElement(Element_GetTab(e), e)` (0x433B1444, 0x43330228). It also does
scroll (wheel / scrollbar drag) for scrollable children (`+0x94`).

So coordinates are **never absolute** below the window: the window subtracts its Pos, a child subtracts its Pos, and
elements compare against their own (child-relative) Pos/Size. Popups (colour picker, combobox list) are just a bigger
`IsHovered` rect of their element, so they work wherever the element's window is.

Keyboard / char go only to `menu->Tabs[CurrentTab]`'s active element (the per-tab triple at tab+0x64/+0x68/+0x6C).

Window drag: `Menu_OnLButtonDown` sets `MenuStatus |= 4` (or `|= 8` = resize when the click is in the bottom-right grip,
unless `*(bool*)0x43467E4B` "lock menu" or `MenuStatus & 0x10`), stores the anchor `+0x44/+0x48 = +0x3C/+0x40`.
`Menu_OnMouseMove` with bit 4: `Pos += Mouse - anchor`, clamped so a third of the window stays inside
`GetClientRect(menu+0x08)`; with bit 8: `Size += Mouse - anchor`, min from `+0x1C/+0x20` (DPI-scaled by 0x43328177), then
`tab->vtbl[9]` (`Tab_HandleResize` 0x433CCAE7 -> `Tab_ResetLayout`) on every tab. Bits 4/8 are cleared on LBUTTONUP and
when a fade ends. Any click on empty window space starts the drag (there is no title-bar test).

"Mouse over the menu": MOUSEMOVE / RBUTTONDOWN / WHEEL handlers return true when the cursor is inside
`[Pos, Pos+Size]`, LBUTTONDOWN returns true for any click in the rect; that return value is what `Skeet_InputDispatch`
reports to the subclass proc, so the game never gets those messages. The broader "menu open blocks the game" is done
once by `Menu_Toggle` (main menu only: 0x433C0428 on open / 0x4339F7FB on close, input-system / cursor calls), so a
second window that is only shown while the main menu is open needs no extra blocking.
`Menu_Toggle` on close also walks the window list and starts the fade-out of **every** open window in it
(`+0x88 = GetTickCount(), +0x8C = 1`); on open it opens only `*(CMenu**)0x43476924`.

## Q3. Element positions / layout

Nothing is cached in screen space. Positions are **window-relative and cached**, recomputed only by the layout pass:

- `Tab_ResetLayout` 0x43384477 = CTab vtable slot 14 (`__fastcall(CTab*)`; ui_tabs calls it as `ResetLayout`):
  ```cpp
  CMenu* m = tab->Menu;                                   // tab+0x60, NOT the global
  RECT r = { 0, 0, m->Size.x, m->Size.y };                // origin 0,0: window-relative
  int pad = tab->Padding;                                 // tab+0x94 (10)
  r.left   += m->TabStartPadding.x /*+0x24*/ + pad + tab->Size.x /*+0x28, icon column width 75*/;
  r.top    += pad + m->TabStartPadding.y /*+0x28*/;
  r.right  -= pad + m->TabEndPadding.x   /*+0x2C*/;
  r.bottom -= pad + m->TabEndPadding.y   /*+0x30*/;
  // every child: Pos/Size/DefSize = 24ths of r from its block layout child+0x70 (x, w, y, h bytes),
  // children stacked per column (+0x6C margin), last row/column snapped to r's right/bottom
  ```
  Children then lay out their elements (`Child_LayoutElements` 0x433AD23F, reached from child vtable slot 8 and from
  `Tab_LayoutChildrenElements` 0x433CF58B): element Pos = child padding `+0x68` + element x offset `+0x54`, y stacked
  with 5 px gaps; sets the child's scroll flag `+0x94` / extent `+0x98..+0xA0` when the elements overflow.
- Triggers: `Menu_InsertTab` 0x43342275 (also sets `tab->Index = position` and pushes it), ui_tabs' explicit
  `ResetLayout`, and window resize (`Menu_OnMouseMove` bit 8 -> `Tab_HandleResize` 0x433CCAE7 on every tab of *that*
  window). Moving a window does not re-layout: only `Pos` changes.

Consequences:
- Render with another origin -> everything moves (Tab_Render/Child_Render add `origin + Pos` while drawing).
- Hit tests follow automatically as long as the *window* that dispatches the message has that origin in its `Pos`,
  because `Menu_DispatchMouseToTabs` subtracts `menu->Pos` before anything else. There is no other origin.
- The layout's origin is (0,0) of `tab->Menu`, and its extent is `tab->Menu->Size` minus padding minus `tab->Size.x`.
  So if `tab+0x60` points at a second window, `Tab_ResetLayout` lays the tab out for that window's size; setting
  `tab->Size.x = 0` removes the icon-column gap on the left.
- The menu global `0x43476924` is not read by any of the render / input / layout code above, and none of its ~25 code
  xrefs is in an element vtable function (they are config / Lua / menu toggle / init code; e.g. 0x43386DE8 is
  `ui.mouse_position`, which returns the main menu's `+0x3C/+0x40`). Elements reach their tab through
  `Element_GetTab` 0x43330228 (walks `Header.Parent` up to type 1), and only `Element_MakeActive` / textbox Esc use it.
