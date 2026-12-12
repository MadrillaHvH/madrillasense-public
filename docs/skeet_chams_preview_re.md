# Skeet enemy chams for a preview model (RE notes)

Image base 0x43310000 (skeet.bin.i64). "verified" = seen in disassembly at the given address; "guess" = inferred.

## 1. Chams object pointer

| what | address | status |
|---|---|---|
| global `CChams*` | `dword_43475A1C` (read `*(void**)0x43475A1C`) | verified (readers) |
| ctor | `0x4348E6E0` (sets vtable `0x4346F0E4` at 0x4348E74B) | verified |

Proof (all read the global and use it as the chams object):
- `sub_43336B64`: `mov ecx,[0x43475A1C]; test ecx,ecx; jz ->0; lea eax,[ecx+454h]; push eax; call chams_update_material(0x433C6694)` - enemy slot. verified
- `sub_434019FB`: same with `+0x5A8`; `sub_43417FC3`: same with `+0x5EC`. verified
- `chams_draw_model` 0x433E67DA / 0x433E6A63: `mov eax,[0x43475A1C]`, then reads the group settings (`+0x104`, `+0x118`, ...) and the slot `lea eax,[ecx+454h]` from it. verified
- No static writer found (value is 0 in the dump; the store is not a plain `mov [0x43475A1C],reg` anywhere in the image - byte search for the address finds only readers). Null-check it at runtime. verified (absence)

## 2. Enemy group settings (offsets from the chams object `C = *(char**)0x43475A1C`)

Read in `chams_draw_model` at 0x433E6FE5..0x433E7067 (player path; same block at 0x433E68AF and 0x433E6B38). All verified.

| field | offset | type | used as |
|---|---|---|---|
| visible enable | `C+0x104` | byte (bool) | `movzx [edx+104h]; shl 2; and 4` -> flag bit 2 |
| visible color | `C+0x118` | dword RGBA bytes (R=byte0, G=1, B=2, A=3) | struct `+4` |
| hidden (XQZ) enable | `C+0x12C` | byte (bool) | `shl 3; and 8` -> flag bit 3 |
| hidden color | `C+0x140` | dword RGBA bytes | struct `+8` |
| shadow/backtrack enable | `C+0x3FC` | byte | flag bit 4 (only if `cl_lagcompensation` != 0) |
| enemy material slot | `C+0x454` | 0x44-byte slot | struct `+0xC` |
| player transparency % | `C+0x64` | int (100 = off) | read in `chams_draw_player` 0x434067DF |

Team: `+0x17C` / `+0x190` / `+0x1A4` / `+0x1B8`, slot `+0x498` (0x433E6F97). Local: visible `+0x1F4`, color `+0x208`, no hidden, slot `+0x4DC` (0x433E6F59). verified

The settings are 0x14 apart, so they are most likely embedded 0x14-byte setting holders whose value lives at `+0x10` (`0xF4+0x10 = 0x104`, ...) - guess; irrelevant, just read the bytes.

Material type combo: not in the object directly. Slot `M[12]` (`slot+0x30`) is a pointer to the combo item, value = `*(int*)(M[12]+0x10)` (0x433C66B5: `mov eax,[esi+30h]; mov eax,[eax+10h]`). Slot `M[13]` (`slot+0x34`) is the color item for the material tint, value `*(uint32*)(M[13]+0x10)` (0x433C7709). verified
So enemy type = `*(int*)(*(char**)(C+0x454+0x30)+0x10)`.

Struct passed to `chams_draw_player` (last arg, built at `esp+44h`, 0x433E707A): `{ int flags; u32 visColor; u32 hidColor; Slot* slot; }`. Flags: bit 0 local, bit 1 (other path), bit 2 visible, bit 3 hidden, bit 4 shadow. verified

## 3. How the color/alpha is applied (`chams_draw_player` 0x434061C3, `__thiscall`, `retn 2Ch`)

- Color: `sub_433F4C0E(studiorender, rgba)` = `SetColorModulation` (vf 27, `+0x6C`) with `{R/255, G/255, B/255, 1.0}`. verified (decompiled)
- Alpha: `SetAlphaModulation` (vf 28, `+0x70`) with `A/255`, applied only if it is lower than the current alpha (`studiorender+0x24C`). verified (0x43406A2C, also `sub_433ADE29`)
- Material: `chams_update_material(C, slot)` -> `IMaterial::SetMaterialVarFlag` (vf 29, `+0x74`) for `0x8000` ($ignorez) and `0x4000` ($nofog), then `ForcedMaterialOverride(mat, 0, -1)` (vf 33, `+0x84`). verified

Pass order (verified, 0x43406779..0x43406A54):
1. Hidden (`flags & 8`): color = hidColor; ignorez=1, nofog=1; override; alpha = `1 - transp*0.01` if `C+0x64 != 100`, else `hidA/255`; draw original model; `ForcedMaterialOverride(0,0,-1)`.
2. No hidden but transparency != 100: model's own materials get ignorez/nofog for one draw, then cleared.
3. Visible (`flags & 4`): color = visColor; ignorez=0, nofog=0; override; alpha = min(cur, visA/255). The caller (`chams_draw_model` 0x433E70A6) then calls the original DrawModel, so the override is still active for it.

## 4. Getting the enemy IMaterial*

`chams_update_material` 0x433C6694 is `__thiscall(C, Slot*)`, `retn 4`, returns `IMaterial*`. verified
- type 1 -> returns `C+0x678` (shared material, not M[0]); type 6 -> returns 0 (no override). verified (0x433C66BB / 0x433C7753)
- otherwise `sub_4336BB4B(slot)` creates `M[0]` lazily if null (KeyValues "VertexLitGeneric", `CreateMaterial`) and returns it; the material is rebuilt in place when type or color changed, then `M[15]=color`. verified
- So `M[0]` stays valid once created, but it is wrong for type 1/6. Use the helper instead:

| helper | address | signature | status |
|---|---|---|---|
| enemy material | `sub_43336B64` | `IMaterial* __cdecl()` (no args, plain `retn`, null-checks the global) = `chams_update_material(C, C+0x454)` | verified |
| viewmodel weapon | `sub_434019FB` | same, slot `+0x5A8` | verified |
| arms | `sub_43417FC3` | same, slot `+0x5EC` | verified |

Call it on the render thread (it calls into materialsystem). Then set `$ignorez` yourself via `mat->SetMaterialVarFlag(0x8000, x)` for each pass, as skeet does - the flag is shared with skeet's own draw.

## 5. Shadow / glow (optional)

- "Shadow" = backtrack ghost (`flags & 0x10`, enable `C+0x3FC`): draws the oldest lag record with `C+0x678` (type-1 shared material), color `C+0x410`, ignorez = `C+0x12C`. Needs lag records, not meaningful for a preview. verified (from the visuals doc + 0x433E7013)
- `C+0x244` / slot `C+0x520` / color `C+0x258`: an extra pass only for the local player (local flag set), drawn at another pose (`sub_43369C23`) with `|0x824` draw flags - likely local "fake" ghost chams. guess
- Glow: not looked at.
