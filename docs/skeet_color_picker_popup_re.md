# Skeet colour-picker popup state (RE)

Image base 0x43310000 (skeet IDB). Static analysis via IDA.

## Q1. Lua ui reference -> element object

A ui reference is an **index** into a global vector of 0x1C-byte slots:

- `g_lua_ui_refs_begin` = `*(uintptr_t*)0x43479760`, `g_lua_ui_refs_end` = `*(uintptr_t*)0x43479764`.
- slot = `begin + ref * 0x1C`; `slot+0x00` = element* (the menu object), `slot+0x04` = 0x14-byte config node,
  `slot+0x08/+0x0C` = callback vector begin/end, `slot+0x18` = byte flag.
- Creation (ui.new_color_picker, code at 0x43342D56..0x43342DA6, not a defined function): allocates 0x138,
  `ColorPicker_ctor` 0x43406A63, stores the element at `slot+0`, then pushes
  `(end - begin) / 0x1C - 1` with lua_pushinteger 0x43432AD4. The same "push count-1" tail exists at
  0x433B1088, 0x433CBD99, 0x433E1945, 0x4341A935 (other ui.new_* / ui.reference paths).
- Lookup (e.g. 0x433F9073, a ui.* native): `ref = lua_tointeger(L,1)` (0x434249C0),
  `slot = begin + ref*0x1C`, valid iff `ref < (end-begin)/0x1C && slot->element != 0`.

```cpp
void* ElementFromRef(int ref) {
    auto b = *reinterpret_cast<std::uintptr_t*>(0x43479760);
    auto e = *reinterpret_cast<std::uintptr_t*>(0x43479764);
    if (ref < 0 || static_cast<std::uintptr_t>(ref) >= (e - b) / 0x1C) return nullptr;
    return *reinterpret_cast<void**>(b + ref * 0x1C);
}
```

## Q2. Colour-picker class and "popup open" state

- Class: `vt_ColorPicker` = **0x43470274**, object size 0x138, ctor `ColorPicker_ctor` 0x43406A63
  (header type byte `+0x19` = 12). Vtable: [0] dtor 0x433E0711, [1] IsHovered 0x433E08B0,
  [2] HandleMouse 0x433C88CF, [4] Render 0x4333C000, [6] ResetInputState 0x43364A7C,
  [8] ResetInputStateIfHidden 0x4332EF98.
- The popup state is a **per-picker byte**, there is no global "open popup" pointer:
  - `picker+0xA1` (byte) = **popup open**. Toggled in HandleMouse on WM_LBUTTONUP when the press
    started on the swatch (`status == 1`): `+0xA1 = !+0xA1`; closing also sets status 0.
    IsHovered switches to the popup rect while `+0xA1` is set; Render draws the popup only if set.
  - `picker+0xA0` (byte) = left button held on the picker.
  - `picker+0x128` (int) = drag status (0 idle, 1 swatch, 2 tint square, 3 hue, 4 alpha).
  - `picker+0x108` (byte) = right-click copy/paste menu open (WM_RBUTTONUP sets it and clears `+0xA1`).
  - `picker+0xA4` = embedded sub-widget (own vtable) that gets mouse input first.
  - Popup rect: offset `+0x60/+0x64` from Pos(`+0x20/+0x24`), size `+0x68/+0x6C`.
- Read: `*(void**)picker == (void*)0x43470274 && *(uint8_t*)(picker + 0xA1) != 0`.

## Q3. Reliability / other popup kinds

`+0xA1` is set for exactly as long as the popup is drawn. Every close path goes through
`ColorPicker_ResetInputState` 0x43364A7C (vfunc 6), which zeroes `+0xA0/+0xA1` (word) and `+0x128`:

- Click on the swatch again: HandleMouse toggles `+0xA1` off.
- Right-click on the picker: opens the copy/paste menu and clears `+0xA1`.
- Click on another element in the same tab: the child's HandleMouse (0x4333F951) calls
  `Element_MakeActive` 0x4337ED94 -> `Tab_SetActiveElement` 0x433B1444, which calls vfunc 6 on the
  previously active element (the tab remembers it as child idx / element idx / element id at
  tab+0x64/+0x68/+0x6C, resolved by `Tab_GetActiveElement` 0x4336EAD1).
- Click on empty space inside the menu: `Menu_OnLButtonDown` 0x43327C83 (WM_LBUTTONDOWN) calls
  vfunc 6 on every tab (Tab -> Child 0x433CDFD7 -> every element).
- Tab switch: `Menu_SwitchTab` 0x433B75D3 resets the old tab.
- Menu closed: `Menu_UpdateFade` 0x43384045 resets every tab when the 150 ms fade-out ends. So during
  that fade the flag can still be 1; gate on "menu open" too if that matters.
- Element hidden: vfunc 8 0x4332EF98 resets it when `+0x15` (Visible) is 0.

Gap: a left click **outside the menu rect** that no element takes only drops textbox/listbox focus
(`Tab_DropTextFocus` 0x4332A762), so the picker popup stays open. That matches what is drawn, so the
flag is still truthful.

Other popups do not share any global; each has its own field, so read the picker field only after the
vtable check:
- Combobox: vtable 0x4346DD00 (`Combobox_ctor` 0x43399927), open byte `+0x70` (skeetsdk.h).
- Multiselect: vtable 0x434724B8 (`Multiselect_ctor` 0x433230AD), open byte `+0x68` (skeetsdk.h).
- Hotkey mode popup: separate HotkeyPopup object at hotkey `+0x6C`.
The only shared state is the tab's "active element" triple above, which also covers textboxes, so it
does not say whether a popup is open.

## Q4. Suggested C++ reading code

```cpp
// ui.is_color_picker_open(ref) -> bool  (lua_tointeger 0x434249C0, lua_pushboolean of your choice)
bool IsColorPickerPopupOpen(int ref) noexcept
{
    constexpr std::uintptr_t refs_begin = 0x43479760, refs_end = 0x43479764;
    constexpr std::uintptr_t vt_color_picker = 0x43470274;
    auto b = *reinterpret_cast<std::uintptr_t*>(refs_begin);
    auto e = *reinterpret_cast<std::uintptr_t*>(refs_end);
    if (ref < 0 || static_cast<std::uintptr_t>(ref) >= (e - b) / 0x1C) return false;
    auto picker = *reinterpret_cast<std::uint8_t**>(b + ref * 0x1C);
    if (!picker || *reinterpret_cast<std::uintptr_t*>(picker) != vt_color_picker) return false;
    return picker[0xA1] != 0;   // popup open; picker[0x15] = visible if you also want that
}
```

Optional: also return false while the menu is closed or fading out (see Q3).
