# Glove composite texture size: RE notes

Target: CS:GO legacy materialsystem.dll (IDA base 0x10000000), client.dll.

## Q1. Where the composite size is decided

Answered. The size is a **CompositeTextureSize_t exponent passed by the requester (client.dll)**, then
shifted down by **`mat_picmip`** in materialsystem, then snapped to an existing `_rt_CustomMaterialN`.
There is no dedicated size cvar.

Chain (client IDB: scratchpad `cl\client.dll.i64`, materialsystem IDB: `ms\materialsystem.dll.i64`, both renamed/commented/saved):

1. client `CEconItemView::UpdateGeneratedMaterial(bIgnorePicMip, defIdxOverride, sizeExp)` @ 0x10719630.
   For `wearable_item` items (gloves) it calls
   `CEconItemView::CreateCustomClothingMaterials` @ 0x10718890 (`CCSClothingVisualsDataProcessor`,
   "CustomCharacter"), which builds `SCompositeTextureInfo` entries with `size = sizeExp`, format 5,
   for `$basetexture` (param 0, sRGB), `$bumpmap` (param 2), `$masks1` (param 4).
2. materialsystem `CCustomMaterialManager::GetOrCreateCustomMaterial` @ 0x1004AAA0 ->
   `CCompositeTextureGenerator::GetCompositeTexture_FromInfo` @ 0x100404C0 (info layout
   `{+0 processor, +4 sizeExp, +8 format, +12 paramId, +16 srgb}`) with **bIgnorePicMip hardcoded 0**
   (0x1004AB97 `push 0`) -> `GetCompositeTexture` @ 0x100404F0 -> `CCompositeTexture` ctor @ 0x1003E8F0.
3. ctor: `res = (1 << sizeExp) >> mat_picmip` (only if mat_picmip > 0; stored at +620).
   `mat_picmip` is the "Texture Detail" video setting (High 0, Medium 1, Low 2).
4. `CompositeRT_IndexForResolution` @ 0x1003E5D0 picks `_rt_CustomMaterial{2048,1024,512,256,128}`
   from `g_CompositeRTTable` @ 0x100BCB00 (exact match, else smallest larger; 2048 skipped when
   `gpu_level` or `gpu_mem_level` is 0 or on XP).

Size exponents used by client call sites of 0x10719630:

| call site | caller | size |
|-----------|--------|------|
| 0x106D5F86, 0x106D60FA | `C_EconEntity::UpdateCustomMaterials` @ 0x106D5EF0 (in-game weapons **and wearables/gloves**, via `C_EconWearable` @ 0x10723060) | 9 = 512 |
| 0x106CABA4 | inventory preview MRU @ 0x106CAAA0 (3 most recent previewed items) | 10 = 1024 |
| 0x106CAB55 / 0x106CAC17 / 0x106CCBB2 / 0x10730A9A / 0x1073279F | eviction / icon / model-panel helpers | 9 = 512 |
| 0x1071AD4B | `econ_build_pinboard_images...` dev command | 11 = 2048 |
| 0x1078B0B2 / 0x1078B1C1 | UI merged-model panel (`sub_10762380`), size = panel field `this+0x28` | variable |
| 0x104925B4 / 0x10493DA9 | inspect/model panel, size = `[obj+0x18C]` | variable |

## Q2. Reading the size from inside the CreateMaterial hook

Answered (materialsystem.dll, analysed headless in a separate IDB because the live ida-pro-mcp
instance holds skeet.bin: scratchpad `ms\materialsystem.dll.i64`, renamed + commented + saved).

`CCompositeTexture::CreateCompositingMaterial` @ 0x1003F5E0 passes `this + 272` directly as the
name: `g_pMaterialSystem->CreateMaterial(this + 272, kv)` (vtable +0x14C). So **inside the hook,
`name - 272` is the `CCompositeTexture*`**. No stack walking, no globals.

CCompositeTexture layout (from ctor @ 0x1003E8F0, sizeof 736):

| off | type | meaning |
|-----|------|---------|
| +0x000 | vtable | `CCompositeTexture::vftable` = 0x1009F8DC (RVA 0x9F8DC) |
| +0x00C | char[260] | `composite_texture_%d_%d_%d_%d` (texture name) |
| +0x110 (272) | char[256] | `compositing_material_%d` -> the `name` our hook receives |
| +0x214 (532) | int | requested size **exponent** (CompositeTextureSize_t: 8=256, 9=512, 10=1024, 11=2048) |
| +0x218 (536) | int | format (1 -> image fmt 65, else 66) |
| +0x21C (540) | int | id/seed (used in the texture name) |
| +0x220 (544) | bool | bSRGB-ish flag (part of the cache key) |
| +0x224 (548) | int | state (3 = CreateCompositingMaterial, 4 = after) |
| +0x26C (620) | int | **resolution in pixels** = `(1 << [+532]) >> mat_picmip` (picmip skipped if [+652] bIgnorePicMip) |
| +0x274 (628) | IVTFTexture* | result VTF (from g_CompositeRTTable[idx].result) |
| +0x278 (632) | ITexture* | **the `_rt_CustomMaterialN` render target actually rendered into** |
| +0x28C (652) | bool | bIgnorePicMip |

The RT is picked in `CCompositeTexture::CreateResultVTF_PickRT` @ 0x1003EC70 (runs right after
construction, i.e. before state 3) via `CompositeRT_IndexForResolution` @ 0x1003E5D0 over
`g_CompositeRTTable` @ 0x100BCB00: `_rt_CustomMaterial2048/1024/512/256/128`. Exact match is used;
otherwise the smallest larger created RT; on XP or `gpu_level`/`gpu_mem_level` == 0 the 2048 entry is
skipped. So [+620] equals the RT size in every normal case; the RT's own width is the ground truth.

Reading code (32-bit, inside `CreateMaterialHook`, name already checked for `compositing_material_`):

```cpp
// CCompositeTexture* from the name buffer (materialsystem 0x1003F5E0 passes this+272)
static int composite_size_from_name(const char* name)
{
    auto ct = reinterpret_cast<const std::uint8_t*>(name) - 272;
    static const auto ms = reinterpret_cast<std::uintptr_t>(GetModuleHandleA("materialsystem.dll"));
    if (*reinterpret_cast<const std::uintptr_t*>(ct) != ms + 0x9F8DC) // CCompositeTexture vftable
        return 1024;                                                // not ours / layout changed
    int res = *reinterpret_cast<const int*>(ct + 620);              // (1<<exp)>>picmip
    // ground truth: the render target itself (ITexture::GetActualWidth, vtable idx 3 = +0x0C)
    if (auto rt = *reinterpret_cast<void* const*>(ct + 632)) {
        using Fn = int(__thiscall*)(void*);
        res = (*reinterpret_cast<Fn* const*>(rt))[3](rt);
    }
    return (res >= 128 && res <= 2048) ? res : 1024;
}
```

ITexture vtable: 0 GetName, 1 GetMappingWidth, 2 GetMappingHeight, 3 GetActualWidth,
4 GetActualHeight (verified against `CTexture` vtable: idx 3 = 0x10043E90 returns the actual-width word). If you'd rather not call into the RT, `[+620]` alone
is enough.

## Q3. Viewmodel vs world model vs inventory sizes

Answered.

- **In game (viewmodel and world model share one composite):** the glove is a `C_EconWearable`;
  its custom materials are created once by `C_EconEntity::UpdateCustomMaterials` @ 0x106D5EF0 with
  size exponent 9 -> **512 >> mat_picmip** (512 on High texture detail, 256 Medium, 128 Low).
  `C_EconWearable::OnDataChanged` @ 0x107234F0 then logs "Copying custom material %s to 3rd person
  wearable" and adds the viewmodel attachments (sub_10214F80 / sub_10214EE0) using the same item
  view's materials, so the first-person glove uses that same 512-class composite. No separate
  viewmodel-size request exists.
- **Inventory / loadout preview:** 1024 for the 3 most recently previewed items (0x106CAAA0), dropped
  back to 512 when evicted; Panorama model panels pass their own size (variable).
- **Dev pinboard command:** 2048.

Practical upshot: don't hardcode — read `[ct+620]` (or the RT width) per composite as in Q2. For the
in-game first-person glove expect 512 (or 256/128 with lower texture detail).

## Patching the glove composite size to 2048

### P1. The instruction that supplies exponent 9

Answered. Verified in the IDB and byte-for-byte against the on-disk `csgo/bin/client.dll` (the IDB's copy is identical).

**Where the 9 comes from (do NOT patch these):** `C_EconEntity::UpdateCustomMaterials` @ 0x106D5EF0 has two
`push 9` (`6A 09`) feeding `CEconItemView::UpdateGeneratedMaterial(0, 0xFFFF, 9)`:

| RVA | bytes | note |
|-----|-------|------|
| 0x6D5F7B | `6A 09 68 FF FF 00 00 6A 00 8B CF E8 ..` | path when the item already has a cached paint kit (sub_106CACC0 hit) |
| 0x6D60EF | `6A 09 68 FF FF 00 00 6A 00 8B CF E8 ..` | normal path |

These are shared by **every C_EconEntity** (weapons, knives, gloves). Changing them to `6A 0B` would also
make all in-game weapon skins 2048, and has a side effect: `UpdateGeneratedMaterial` starts with
`cmp edi, 9 / jz` (0x1071963B) and, for any size != 9, calls `sub_101ACC80(this+0x10)` which releases the
item's existing custom-material list. Not wanted.

**Glove-only patch site (recommended):** inside `CEconItemView::UpdateGeneratedMaterial` @ 0x10719630, the
`wearable_item` branch that calls `CEconItemView::CreateCustomClothingMaterials` @ 0x10718890. The size
exponent lives in `edi` (loaded at 0x10719636 `mov edi,[ebp+10h]`) and is pushed as the last arg at
0x10719713. Right before it is a call to `CEconItemView::GetStaticData` (sub_10715880, pure getter, only
VProf scope + RTDynamicCast) whose return value is discarded, and `ecx` is reloaded with `esi` at 0x10719717
anyway. So that 7-byte pair is free real estate:

```
1071970C  8B CE                mov  ecx, esi
1071970E  E8 6D C1 FF FF       call CEconItemView::GetStaticData   ; result unused
10719713  57                   push edi                            ; sizeExp -> CreateCustomClothingMaterials a7
10719714  FF 75 0C             push [ebp+0Ch]
10719717  8B CE                mov  ecx, esi
10719719  FF 75 08             push [ebp+08h]
1071971C  83 EC 0C             sub  esp, 0Ch
1071971F  E8 6C F1 FF FF       call CEconItemView::CreateCustomClothingMaterials
```

- **RVA 0x71970C**, 7 bytes
- original: `8B CE E8 6D C1 FF FF`
- patched:  `BF 0B 00 00 00 8B CE`   (`mov edi, 11` ; `mov ecx, esi`)

`edi` is callee-saved and popped at 0x10719724, nothing else reads it after the call, so this only changes
the exponent the clothing path stamps into its three `SCompositeTextureInfo` entries (`$basetexture`,
`$bumpmap`, `$masks1`). The `cmp edi,9` release logic at the top already ran with the caller's real value,
so behaviour is otherwise unchanged. To force it to 11 only, keep the byte `0B`; for 1024 use `0A`.

Scope of this site: every `wearable_item` composite that is not a preset character item
(`sub_107187D0`: def+616 == 38 goes to `sub_107186B0` instead, no compositing). In practice that is gloves:
in-game (viewmodel + world model share it), and also inventory/loadout previews and Panorama model panels
of gloves (they all go through the same branch, they would just become 2048 too). Weapons/knives go to
`sub_10719770` and are untouched.

Caveats: composites are cached by `(processor, sizeExp, ...)` in materialsystem, so already-built 512
gloves stay until the glove's custom materials are rebuilt (respawn with a new glove, `cl_fullupdate`, or
changing the skin). The `E8` rel32 is module-relative, so the original bytes are the same on every load.

### P2. Later caps / overrides (picmip, gpu_level, RT table)

Answered. Nothing on the client side clamps the exponent after the patch: `CreateCustomClothingMaterials`
copies `a7` verbatim into all three `SCompositeTextureInfo.size` fields and hands the array to
`CCustomMaterialManager::GetOrCreateCustomMaterial` (materialsystem 0x1004AAA0), which only dedupes against
existing custom materials and then calls `GetCompositeTexture_FromInfo(info, bIgnorePicMip=0, 1)` per entry.
The only things that can still change the final size are in materialsystem:

1. **mat_picmip shift** (`CCompositeTexture` ctor @ 0x1003E8F0): `res = (1 << exp) >> mat_picmip` when
   `mat_picmip > 0` and bIgnorePicMip ([+652]) is 0. bIgnorePicMip is hardcoded 0 on this path
   (0x1004AB97 `push 0`), and the in-game caller also passes 0. So exponent 11 gives
   2048 on Texture Detail High (picmip 0), 1024 on Medium (1), 512 on Low (2).
   If you want 2048 regardless, write `0B + mat_picmip` (read the cvar at patch time / when it changes)
   instead of a fixed `0B`: e.g. picmip 1 -> exponent 12 -> 4096 >> 1 = 2048. Do **not** use 12 with
   picmip 0: res would be 4096, `CompositeRT_IndexForResolution` finds no exact/larger RT and falls back to
   the first allowed entry (2048), so [+620] (4096) and the RT (2048) would disagree.
2. **Render-target pick** (`CompositeRT_IndexForResolution` @ 0x1003E5D0 over `g_CompositeRTTable`
   @ 0x100BCB00, 5 entries of 16 bytes `{char* name; int res; u8 bigFlags; u8 created; pad; IVTFTexture* vtf}`:
   2048/1024/512/256/128). Start index is 1 (2048 skipped) when **any** of:
   - `Plat_GetOSVersion() == 51` (Windows XP),
   - `gpu_level` ConVar `GetInt() == 0` (Shader Detail lowest),
   - `gpu_mem_level` ConVar `GetInt() == 0` (lowest model/texture memory level).
   Then it returns the exact match if that entry's `created` byte is 1, otherwise the smallest larger
   created entry, otherwise the start index. So with 2048 skipped a 2048 request silently becomes
   `_rt_CustomMaterial1024` (never fails). The ConVarRefs are resolved once (static init guard
   `dword_100FDB7C`) but `GetInt()` is read on every call, so changing the cvars at runtime takes effect
   for the next composite.
3. **RT existence** (`CCompositeTextureGenerator::Init_CreateRTs` @ 0x10040120): at materialsystem init it
   creates all five `_rt_CustomMaterialN` (N x N, flags 0xC0000 for 2048/1024/512, 0x40000 for 256/128)
   plus a CPU `IVTFTexture` of N x N per entry, and sets `created = 1`. Only XP skips 2048. If the 2048 RT
   failed to allocate it logs "Failed to create %d x %d render target for composite texturing!" and leaves
   `created = 0`, and the pick falls back to 1024. So on any normal Win7+ box `_rt_CustomMaterial2048`
   exists; the only runtime gate is gpu_level / gpu_mem_level != 0.

No `r_texture_stream` / viewmodel-specific clamp exists on this path (not referenced by the composite
code; the composite is a procedural render-target result, not a streamed VTF).

Practical caveats:
- Each glove composite is 3 textures (`$basetexture`, `$bumpmap`, `$masks1`); at 2048 each is 16x the
  pixels of 512 (16 MB RGBA vs 1 MB, plus mips). The patch applies to **every** player's gloves that get
  composited in-game, not just the local player's, and to inventory glove previews. In a 32-bit process
  with 10 gloved players that is several hundred MB more. If that is a problem, toggle the patch only
  around the local player's glove rebuild (write `0B`, force the local wearable's
  `UpdateCustomMaterials`, write back the original bytes) instead of leaving it on.
- Generation runs on `CompositeTextureGenerationThread`; 2048 composites take noticeably longer, so the
  glove shows the fallback material a bit longer after spawn.
- Already-built 512 composites are not upgraded by the patch; the glove must be rebuilt (see P1).
- Verify at runtime with the P2 code from the first part of this doc: `[ct+620]` should read 2048 and the
  RT width (`ITexture::GetActualWidth`) 2048.

### P3. Byte signature for the patch site

Answered. Scanned over the whole on-disk client.dll (file offset 0x718B0C = RVA 0x71970C, .text raw delta 0xC00).

Short signature, **unique** (1 hit), match address = patch address:

```
8B CE E8 ?? ?? ?? ?? 57 FF 75 0C 8B CE FF 75 08 83 EC 0C E8
```

Longer signature, also unique, starts 0x10 bytes before the patch site (RVA 0x7196FC), use it if you want
more context:

```
8B CE E8 ?? ?? ?? ?? 83 B8 C4 01 00 00 00 7E ?? 8B CE E8 ?? ?? ?? ?? 57 FF 75 0C 8B CE FF 75 08 83 EC 0C E8
```

Patched form (for "already patched" detection / restore), 0 hits in a clean binary:

```
BF ?? 00 00 00 8B CE 57 FF 75 0C 8B CE FF 75 08 83 EC 0C E8
```

Extra verification after the short-sig match at `p` (both rel32 are module-relative, so stable):
- `p + 7 + *(int32*)(p + 3)` == client + 0x715880 (`CEconItemView::GetStaticData`)
- `p + 24 + *(int32*)(p + 20)` == client + 0x718890 (`CEconItemView::CreateCustomClothingMaterials`)

Write (VirtualProtect PAGE_EXECUTE_READWRITE, 7 bytes, restore protection, FlushInstructionCache):

```cpp
// p = sig match; original 8B CE E8 6D C1 FF FF
static const std::uint8_t patch[7] = { 0xBF, 0x0B, 0x00, 0x00, 0x00, 0x8B, 0xCE }; // mov edi,11 ; mov ecx,esi
```

Keep the 7 original bytes for restore. Only one thread can be mid-instruction there in theory (the main
thread runs UpdateGeneratedMaterial), so patch from the main thread (e.g. in a FrameStageNotify hook) to
be safe.
