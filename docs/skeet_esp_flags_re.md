# skeet Player ESP "Flags": RE for a per-flag multiselect

IDA on `skeet\Binary\skeet.bin.i64` (base `0x43310000`). Builds on `skeet_visuals_re.md` (ESP object `V`,
`esp_paint` 0x43408EC9). `(?)` = unconfirmed.

## 1. The "Flags" checkbox

| what | value |
|---|---|
| item | `V+0x1B8` (registered at `0x4348286B` in `esp_feature_ctor` 0x43482632, `sub_43385AE4`) |
| hash | `0x084A8B33`, type word 1 (checkbox) |
| value byte | `V+0x1C8` (u8), gate `cmp byte ptr [esi+1C8h], 0` at `0x4340A790` |
| colour picker | **none**. The next item (`V+0x1CC`, value `V+0x1DC`) is Ammo, with its own picker at `V+0x1F0`. Every flag uses its fixed per-entry colour from the table. |

Note: `esp_paint`'s `esi` here is the `V` pointer used by `esp_styles.cpp` as `frame_esp` (`[esp+30h]`), and the
gate is `cmp byte ptr [esi+1C8h], 0` at `0x4340A790`, consistent with the ctor's `V+0x1C8`.

## 2. Functions

| function | address | conv | called from |
|---|---|---|---|
| `esp_player_flags_mask(ent)` | `0x43417468` | `__thiscall`/fastcall, `ecx = ent` (C_CSPlayer*), returns u32 mask in eax | `esp_paint` `0x4340A7A1`; also `0x43368185` (?) |
| flags draw loop (inline in `esp_paint`) | `0x4340A790..0x4340A814` | - | - |
| Lua `register_esp_flag` extras | `0x4336918D` (call at `0x4340A82A`, `call near ptr loc_4336918B+2`) | `ecx = renderer`, `edx = [esp+88h]` (?), stack: `&y_line`, font height | `esp_paint` only (?) |

### Draw loop (`esp_paint`, inline)

```
4340A790  80 BE C8 01 00 00 00   cmp  byte [esi+1C8h], 0        ; Flags checkbox
4340A797  0F 84 92 00 00 00      jz   4340A82F                  ; off: skips table AND Lua flags
4340A79D  8B 4C 24 10            mov  ecx, [esp+10h]            ; ent
4340A7A1  E8 C2 CC 00 00         call esp_player_flags_mask     ; <- gate here (see 4)
4340A7A6  89 44 24 4C            mov  [esp+4Ch], eax
4340A7AA  85 C0 / 74 6A          test eax,eax / jz 4340A818     ; mask 0 -> straight to Lua flags
4340A7B2  ecx = 0x43479128 (entry+8), counter = 0x12 (18 entries)
4340A7C6  85 71 F8               test [ecx-8], esi              ; entry.mask & mask
4340A7C9  74 39                  jz   next
          renderer->Text(x=[esp+84h], y=edx, color=[ecx-4], 0, wstr=[ecx], len), edx(font flags)=4   ; vfunc +0x3C at 4340A7E9
4340A7EC  y += [esp+28h] (font 4 height)  ; only when drawn, so gated flags leave no gap
4340A82A  call 4336918D                   ; Lua register_esp_flag entries, always after the table
```

All 15 built-in flags share this one loop: there is no per-flag call site, only per-flag bits in the mask.

### Lua `client.register_esp_flag` (`0x4336918D`)

Separate path, runs after the table whenever the checkbox is on (also when the built-in mask is 0). Walks the
vector `[0x4346D720]..[0x4346D724]` (stride 0x18: `+0` Lua registry ref of the callback, `+4/+8` wstring text,
`+0x14` colour), calls each callback with the player (`lua_rawgeti(L, LUA_REGISTRYINDEX, ref)` + pcall); a string
result is drawn via `render_text_fmt` `"%s"`, a truthy result draws the registered text; colour `+0x14`, font flags
4, `y += font height`. Not touched by gating the mask call below.

## 3. The flags (table `0x43479120`, stride 0x18: `+0` mask, `+4` colour ABGR, `+8` std::wstring)

Masks, colours and texts read **live** from csgo memory (static dump has them stripped). Condition addresses are in
`esp_player_flags_mask` 0x43417468 (ecx = ent; `P` = skeet player record, `[esp+14h]`, from `sub_433B8A2B` at 0x43417490).

| # | text | bit | colour (ABGR) | condition | sets bit at |
|---|---|---|---|---|---|
| 0 | `H` | 0x1 | `0xC8FFFFFF` white | helmet (`0x43468C04`), armor <= 0. H/K/HK skipped when a cvar/mode == 2 (`cmp eax,2` 0x434174B5) (?) | 0x434174D8 `setnz cl` / `cmovle` 0x434174F2 |
| 1 | `K` | 0x2 | white | armor (`0x43467908`) > 0, no helmet | 0x434174DD `or edi,2` |
| 2 | `HK` | 0x4 | white | helmet and armor (3 -> 4) | 0x434174F8 `cmovz edi,eax(4)` |
| - | | | | **dormant -> skip 3..10** (vfunc +0x24 IsDormant) | 0x43417505 jnz 0x4341767B |
| 3 | `ZOOM` | 0x8 | `0xD2E1B43C` (60,180,225 a210) | `m_bIsScoped` (`0x43468DA4`) | 0x43417512 / `cmovz` 0x4341752B |
| 4 | `BLIND` | 0x10 | light blue | `m_flFlashDuration` (`0x43467434`) > 20.0 (`0x4346EEB0`) | 0x43417530 / `cmovbe` 0x43417553 |
| 5 | `RELOAD` | 0x20 | light blue | active weapon clip (`0x4346A60C`) != -1 and `sub_433CEFB3(ent)` (reload progress) != 1.0 | 0x43417628 `or edi,20h` |
| 6 | `C4` | 0x40 | `0xFF3200FF` red (255,0,50) | ent index == player resource C4 carrier (`0x4346A370`), unless 2 resource bytes (`0x4346746C`, `0x4346921C`) set (?: bomb planted / dropped) | 0x434176F0 `or edi,40h` |
| 7 | `VIP` | 0x80 | red | byte `0x43467C38` (m_bIsVIP ?) | 0x43417563 / `cmovz` 0x43417572 |
| 8 | `DEFUSE` | 0x100 | red | int `0x434688B0` == 3 (team CT ?) and `m_bIsDefusing` (`0x4346A7E0`) | 0x434175A2 `or edi,100h` |
| 9 | `FD` | 0x200 | white | `sub_433D1FFD(ent)` fake-duck detector | 0x434175B3 `or edi,200h` |
| 10 | `PIN` | 0x400 | red | active weapon type == 9 (grenade) and `m_bPinPulled` (`0x434670EC`) | 0x43417675 `or edi,400h` |
| 11 | `HIT` | 0x800 | white | `abs(P+0x100 - (int)(curtime/interval + 0.5)) <= 16` (ragebot hit this player recently) | 0x43417705 `or ebp,800h` / `cmovg` 0x43417732 |
| - | | | | **ragebot off (`byte_43467224`) -> skip 12..14** | 0x4341773E jz 0x43417808 |
| 12 | `O` | 0x1000 | white | ent == `g_rage_current_target`, local alive, `byte_4347CA30` (?: shot pending / onshot) | 0x4341779B `or esi,1000h` |
| 13 | `X` | 0x2000 | white | `P+0x5D8 != 0` (records) and `sub_4334D33C(P)` (?: no valid / unhittable record, lagcomp broken) | 0x43417802 `or esi,2000h` |
| 14 | `X` | 0x20000 | red | newest record (`P+0x5DC + (P+0x5D4 & 31)*4`) `+0x4C` > `(int)(simtime/interval + 0.5)` (?: tick shifted back / defensive) | 0x434177EF `or esi,20000h` |
| 15-17 | (empty) | 0 | 0 | mask 0, never drawn | - |

Bits 0x4000/0x8000/0x10000 are unused. `$money` is **not** a flag: own gate `byte_4346907C` at 0x4340A6B5, drawn
above the flags (colour `0xD215C27B`). No ping / LC / resolver text exists in the built-in list.

Second caller `0x43368185` caches the mask per tick into `obj+0x228` (Lua `entity.get_esp_data` / shared ESP (?)).
Hooking the mask function itself would change that too, so gate the esp_paint call site only.

## 4. Gating each flag

The mask bits ARE the table's bits, so one AND gates any subset. Smallest patch: redirect the call at
`0x4340A7A1`:

| | |
|---|---|
| site | `0x4340A7A1`, original `E8 C2 CC 00 00` (call 0x43417468) |
| patch | `E8 <rel32 to FilterFlags>` (same length, no stub needed) |
| thunk | `std::uint32_t __fastcall FilterFlags(void* ent) { return reinterpret_cast<std::uint32_t(__fastcall*)(void*)>(0x43417468)(ent) & g_flag_mask; }` |
| safety | original is fastcall-shaped (`ecx` in, `eax` out, plain `retn`); the caller reloads `ecx`/`edx` after, so a normal `__fastcall` clobbering eax/ecx/edx is fine |

Multiselect item -> bit: H 0x1, K 0x2, HK 0x4, ZOOM 0x8, BLIND 0x10, RELOAD 0x20, C4 0x40, VIP 0x80, DEFUSE 0x100,
FD 0x200, PIN 0x400, HIT 0x800, O 0x1000, X 0x2000, X(red) 0x20000. H/K/HK come from one helmet/armor computation
(gate them as one "Armor" item = 0x7 if wanted). Lua flags and money are unaffected; keep skeet's "Flags" checkbox
(`V+0x1C8`) as the master switch since it also gates the Lua flags.

## Summary

- Flags checkbox = `V+0x1C8` (hash 0x084A8B33), no colour picker; colours are per-entry constants in table 0x43479120.
- One mask function (0x43417468) + one draw loop over an 18-entry table; Lua flags appended by 0x4336918D afterwards.
- Plan: 5-byte call retarget at 0x4340A7A1 to a fastcall thunk ANDing our u32 multiselect mask. No per-flag patches needed.
