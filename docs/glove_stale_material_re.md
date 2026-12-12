# Glove stale first-person material: RE notes

## Summary

**Root cause.** The first-person glove does not draw the wearable's 512 composite. For the local player,
`C_CSPlayer::ApplyGloveMaterials` (0x103E0840) builds a separate 1024/2048 FP composite through
materialsystem `GetOrCreateCustomMaterial`. A swap manager then puts it on the viewmodel attachment's own
`CCustomMaterialOwner` (`att+0x9D8`). That materialsystem call (and `GetCompositeTexture` below it) dedupes
against live materials. The key is (sizeExp, format, paramId, srgb, serialized processor data = glove def /
paint kit / seed / wear). **Our tint is applied later, inside CreateMaterial, so it is not in the key.**
Every rebuild with the same glove therefore gets the old `cs_custom_material_12/_13` back. They stay alive
because the wearable, any surviving old attachment, or the item still references them, so no new
`compositing_material_*` is built and our hook never runs. The new 512 `_N` per rebuild are only the
item materials the hands drop a few frames later. A stale attachment can also survive a glove-changer
toggle (`RemoveViewmodelWearable` matches through the old wearable's handle, which is dead by then).
`mat_reloadwearablecustommaterials` is compiled out (no-op).

**Recommended fix (DLL, main thread, per recolor):**
1. Flip byte `ct+0x220` (`^= 2`) on every glove `CCompositeTexture` we saw in the hook that is still in
   the live `CCustomMaterialManager` list (`IMaterialSystem` vfunc 152 -> `+0xAC/+0xB8`). This
   makes both caches miss.
2. `C_BaseViewModel::RemoveViewmodelArmModels(vm)` (client+0x215FB0), then
   `UpdateViewmodelArmModels(vm)` (client+0x215080), with `vm = m_hViewModel[0]` (`local+0x3308`). If
   there are no orphan attachments, `UpdateAddonCustomMaterials(local, 41, 0)` (client+0x3E0CA0) alone is enough.

Details and signatures are in Q4.

## Setup

- Live ida-pro-mcp IDB is **skeet.bin** (`skeet\Binary\skeet.bin.i64`), not client.dll, and ida-pro-mcp
  can't switch databases. client.dll and materialsystem.dll (copied from the install,
  2026-04-04) were analysed headless with IDA 9.4 idalib (same IDA engine, no Binary Ninja) in the
  session scratchpad. Addresses are IDA base 0x10000000 and match glove_composite_size_re.md. Nothing
  touched csgo.exe.

## Q1. Where the first-person glove gets its material

### Q1a. OnDataChanged -> viewmodel attachment creation (answered)

`C_EconWearable::OnDataChanged` @ 0x107234F0 (thiscall on the secondary vtable, `this = ent+8`):

```cpp
BaseClass::OnDataChanged(type);                       // sub_106D6A60
if (type != DATA_UPDATE_CREATED) return;              // ONLY on creation of the wearable entity
if (!item.m_bInitialized /*ent+0x2FE4 byte*/) { log "Invalid EconItemView..."; return; }
log " ... Copying custom material %s to 3rd person wearable"
m_AttributeManager_vfunc3(&mgr /*ent+0x2DE0*/, ent+0x9D8);   // vtbl+0x0C, attribute manager owner hookup
player = owner (handle ent+0x14C);
if (!sub_10214E40(player, ent))  return;              // CanCreateViewmodelAttachment: player alive, not bot-ish flags, item has a model
vm = player->GetViewModel(0);                         // sub_1020E0A0
if (!vm || vm->GetOwner() != player) return;          // first-person only for the local / spectated player
log " ... Adding viewmodel attachments."
vm->RemoveViewmodelWearable(ent);                     // sub_10214F80 (ecx = vm)
vm->AddViewmodelWearable(player, ent);                // sub_10214EE0 (ecx = vm)
```

- `sub_10214F80` (C_BaseViewModel::RemoveViewmodelWearable): walks `vm+0x2A00` (CUtlVector of
  EHANDLEs, count `vm+0x2A0C`) of `C_ViewmodelAttachmentModel`s; for each attachment reads its owner
  wearable handle at `att+0x2994`, compares `wearable.item.GetStaticData()+0x268` (loadout slot / def
  field) with the new wearable's; on the first match it releases that attachment (`sub_101EBA00`) and
  removes it from the vector.
- `sub_10214EE0` (C_BaseViewModel::AddViewmodelWearable): model = `sub_10717210(&wearable.item /*+0x2DD0*/)`
  (item view's viewmodel/attachment model), `att = sub_10215570(vm, model, skintone)` =
  `AddViewmodelArmModel` (allocates 0x29B0 bytes, ctor `sub_10214A30`, `InitializeAsClientEntity(model)`,
  `att+0x297C = 1`, appends to `vm+0x2A00`, evicts duplicate arm models logging
  "Viewmodel arm model is being evicted: %s"), then `sub_106D64C0(att, wearable)` sets
  `att+0x2994 = wearable handle`, `att+0x14C (m_hOwnerEntity) = wearable handle`, `att+0x2998` byte from the def.

So the attachment does **not** copy a material pointer at creation; it only stores a handle to the
wearable. The attachment is (re)created **only** from `OnDataChanged(DATA_UPDATE_CREATED)` of a
`C_EconWearable` whose owner currently has viewmodel 0. (Material lookup at draw time: Q1b.)

### Q1b. Where the attachment's material actually comes from (answered)

Drawing: `C_BaseAnimating::DrawModel` @ 0x101D4A80 (attachment vtable slot 194 `sub_106D66D0` wraps it)
uses the entity's **own** `CCustomMaterialOwner` at `ent+0x9D8` (vector data `+0x9DC`, count `+0x9E8`):
for each valid `ICustomMaterial` (vfunc +0x14 IsValid) it does `g_pStudioRender->ForcedMaterialOverride(mat->GetMaterial(...))`.
So the hands draw whatever sits in `attachment+0x9D8`, not the wearable's list and not the item's.

Who fills `attachment+0x9D8`:
`C_BaseViewModel::AddViewmodelWearable` @ 0x10214EE0 ends with
`player->UpdateAddonCustomMaterials(def->loadoutSlot /*GetStaticData()+0x268*/, team)` = `sub_103E0CA0` (thiscall, ecx = C_CSPlayer):

```cpp
// sub_103E0CA0(C_CSPlayer* this, int slot, int team)
if (slot == 38 /*agent preset*/ && ...) { ... }               // character-item path
wearable = this->GetWearableForSlot(slot);                   // sub_103E0C10, player+0x2F14 handles
item     = wearable->m_AttributeManager.GetItem();           // vfunc1 on ent+0x2D80, returns item-0x40
if (slot == 41 /*gloves*/ && item->CustomMaterialCount() > 0) {
    ApplyGloveMaterials(this, wearable, item, 41);           // sub_103E0840
    att = this->GetViewModel(0)->FindViewmodelWearable(41);  // sub_102154C0 (scan vm+0x2A00, by slot)
    if (att) ApplyGloveMaterials(this, att, item, 41);
}
```

```cpp
// sub_103E0840(C_CSPlayer* this, C_BaseAnimating* ent, CEconItemView* item, int slot)   thiscall, 3 stack args
bool fp = this->m_bIsLocalPlayer /*+0x3634*/ || g_pLocal->GetObserverMode() /*vtbl+0x498*/ == 4 /*in-eye*/;
if (slot != 41) return;
item->CCMO /*item+0x10*/ ->DuplicateCustomMaterialsToOther(&ent->CCMO /*ent+0x9D8*/);  // vtbl+0x0C: copies item's ICustomMaterial* (refcounted) into ent
ent->vfunc_0x3B8(0);
for (i = 0; i < item->CCMO.Count() /*item+0x20*/; i++) {
    ICustomMaterial* m = item->CCMO[i];
    e = FindClothingSizeEntry(m, item->GetStaticData()+0x1B8);  // sub_103E07A0, 404-byte entries matched by name
    if (!e) continue;
    int size = fp ? e->fpSize /*+0x180*/ : e->tpSize /*+0x184*/;
    int exp  = fp ? (e->fpSize >= 2048 ? 11 : 10) : 9;
    if (!m->NeedsResize(size) /*vtbl+0x18*/) { SwapMgr_Cancel(ent->GetRefEHandle(), i); continue; } // sub_10407F10
    proc = item->FindVisualsProcessor(m->GetName() /*vtbl+0x1C*/);  // sub_10717850, item+0x230 list
    kv   = proc->GenerateKeyValues(fp);                             // vtbl+0x08, refcounted
    infos = { {proc,exp,5,0,1} /*$basetexture*/, {proc,exp,5,2,0} /*$bumpmap*/, {proc,exp,5,4,0} /*$masks1*/ };
    newMat = materials->GetCustomMaterialManager() /*vtbl+0x260*/ ->GetOrCreateCustomMaterial(kv, infos, 0); // vtbl+0x04 (materialsystem 0x1004AAA0, dedupes!)
    SwapMgr_Queue(ent->GetRefEHandle(), i, newMat);                 // sub_10407E20
}
```

`CCSCustomMaterialSwapManager` (global @ 0x1525FFA0, vector of 16-byte `{newMat, oldMat, idx, hEnt}` at
0x1525FFAC / count 0x1525FFB8, Update = `sub_10407CA0`, runs every frame): when `newMat->IsValid()`
(composite finished) it calls `hEnt->GetBaseAnimating()->CCMO.SetCustomMaterial(newMat, idx)` (vtbl+4 of
`ent+0x9D8`) and drops the entry.

So in first person the glove uses a **separate, higher-resolution (1024/2048) composite** built here, not
the 512 one from `UpdateCustomMaterials`. The 512 item material is copied in first and then replaced
by the swap manager when the FP composite finishes.

When this runs: **only** from `AddViewmodelWearable` (i.e. `C_EconWearable::OnDataChanged(CREATED)` on the
owner's viewmodel 0, and `C_BaseViewModel::UpdateViewmodelArmModels` @ 0x10215080 when the arm-model list
is empty) and from the player's think `sub_103E2560` (slot 0x26 = 38 agent only, not gloves).
Nothing refreshes `attachment+0x9D8` when the item's materials change later.

## Q3. mat_reloadwearablecustommaterials (answered: it is a no-op)

ConCommand object at 0x10DFCBDC (name 0x10C00A34, help "Reloads wearable custom materials for the
local player", flags 0x400A), callback **0x103E0780**:

```
103E0780  push ebp / mov ebp,esp
103E0783  cmp  dword_152A92F8, 0
103E078A  jz   ret
103E078C  mov  ecx, [ebp+4]          ; return address
103E078F  pop  ebp
103E0790  jmp  sub_107CD410          ; -> sub_107CD130(retaddr, 7, 10) -> sub_107CDD10: caller-module check/report
```

The body was compiled out in this build: it walks **nothing**, rebuilds nothing, reassigns nothing. It
only does a return-address module check (same helper the engine uses on many commands). That is why
it never changed anything in our tests. Stop calling it.

## Q2. What the "cached paint kit" path and UpdateGeneratedMaterial cache (answered)

**client side: no material cache keyed on item/paint kit.**

`C_EconEntity::UpdateCustomMaterials` @ 0x106D5EF0:

```cpp
xuid = this->vfunc_0x440();                         // original owner XUID (int64)
inv  = g_InventoryManager.FindInventory(&xuid);    // sub_106CACC0, ecx = 0x15270FF8: list +0x8C/+0x98, entry {.., +8 xuid, +16 type==1}
if (inv && inv->GetItemByItemID(m_Item.GetItemID() /*vfunc +0x38*/)) {   // sub_106E77A0
    m_Item.UpdateGeneratedMaterial(0, 0xFFFF, 9);   // own item view at ent+0x2DD0
    m_Item.GenerateStickerMaterials();              // sub_10719030
} else {
    // apply fallback prefab/seed/wear/killeater attributes, then
    if (paint kit valid) { m_Item.UpdateGeneratedMaterial(0, 0xFFFF, 9); g_InventoryManager.vfunc16(&m_Item); }
    m_Item.GenerateStickerMaterials();
}
```

- `sub_106CACC0` only finds *the local inventory that owns the item* (by XUID); `sub_106E77A0` looks the
  item id up in it. Both just pick a branch. Either way the materials are generated **on the entity's own
  `CEconItemView` (ent+0x2DD0)**; nothing is copied from an older item view.
- `CInventoryManager` vfunc16 @ 0x106E4800 only appends the item view pointer to a tracking list
  (`xmmword_152A9474`, used for later release). Not a lookup cache.
- `UpdateGeneratedMaterial` @ 0x10719630 only releases the item's own list when `sizeExp != 9`, then for
  `wearable_item` calls `CreateCustomClothingMaterials` -> `GetOrCreateCustomMaterial`.

**materialsystem side: this is the cache that hands out old materials.**

1. `CCustomMaterialManager::GetOrCreateCustomMaterial(kv, infos, 0)` @ 0x1004AAA0 (manager =
   `CMaterialSystem+0x2C7C`, returned by IMaterialSystem vfunc 152 @ 0x10018D30; list of
   `CCustomMaterial*` at manager+0xAC, count +0xB8): returns the first **live** material for which
   `CCustomMaterial::Matches(infos)` @ 0x10049C50 is true.
2. `CCompositeTextureGenerator::GetCompositeTexture` @ 0x100404F0 (generator = `CMaterialSystem+0x2D74`,
   vfunc 153 @ 0x10018D40; done list +0x04/+0x10, pending list +0x18/+0x24) does the same per texture.

Both compare, per composite texture:

| CCompositeTexture field | info field |
|---|---|
| +0x214 sizeExp | info+4 |
| +0x218 format | info+8 |
| +0x21C paramId (0 base / 2 bump / 4 masks1) | info+12 |
| +0x220 bSRGB byte | info+16 |
| +0x228 CUtlBuffer = serialized **processor data** (item def, paint kit, seed, wear, ...) | `proc->vfunc4()->vfunc2(ct+0x228)` |

The key is taken from the visuals processor **before** compositing. Our `CreateMaterial` hook rewrites the
`compositing_material_*` KeyValues later, so **the tint is not in the key**. Same glove + same paint kit +
same seed/wear means a cache hit, as long as the old material is alive.

Lifetime: `CCustomMaterialManager::Process` @ 0x1004A870 (vtbl slot 0, runs every frame) frees a
material only when its refcount is 1 (nobody but the manager holds it) and it is valid. Every
`CCustomMaterialOwner` holding it (item view +0x10, wearable +0x9D8, viewmodel attachment +0x9D8)
keeps it alive, and so does a pending swap-manager entry.

So: yes. A new wearable with the same item/paint kit gets the **old** `CCustomMaterial` back (no new
`cs_custom_material_N`, no `compositing_material_*`, so our hook never runs) whenever any old owner
still holds it. That explains the toggle that created a new wearable but no new material. Note also
`CCustomMaterial::NeedsResize` (vtbl 6 @ 0x100499C0) is `count > 0 && size != (2048 >> ct0->sizeExp)`.
That is effectively always true, so the first-person regen in Q1b always calls GetOrCreate and is always exposed to this dedupe.

## Q1c. Why the hands keep cs_custom_material_12/_13 (answered, from the code paths above)

Caches and stale holders on the first-person path:

1. **materialsystem dedupe (Q2)**: the FP regen in `sub_103E0840` asks `GetOrCreateCustomMaterial` for
   the same key every time (same glove, paint kit, seed, wear, and exp 10/11). While any owner still
   references the old FP material (`_12/_13`), it is returned again. No `compositing_material_*` is
   built and our hook never runs. The swap manager then puts `_12/_13` back on the new attachment.
2. **Who keeps `_12/_13` alive**: for the local player, `sub_103E0840` runs on the **wearable too**
   (`sub_103E0CA0` applies to the wearable, then the attachment). So the 3rd-person wearable's CCMO also
   holds the FP material, plus any not-yet-destroyed old wearable or attachment.
3. **Orphan attachments**: `RemoveViewmodelWearable` (0x10214F80) finds the old attachment through the
   attachment's wearable handle (`att+0x2994`) -> that wearable's def slot. If the old wearable is already
   gone when the new one's `OnDataChanged(CREATED)` runs, the handle resolves to null, the slot reads -1,
   nothing matches, and **the old attachment stays** in `vm+0x2A00`. It keeps drawing and keeps `_12/_13`
   alive. `AddViewmodelArmModel` only evicts an extra copy of the *same model name* ("Viewmodel arm model
   is being evicted"), so a different glove model never evicts it.
4. Nothing else re-copies materials onto an existing attachment. Weapon switch doesn't touch arm models.
   `UpdateViewmodelArmModels` (0x10215080) only rebuilds when `vm+0x2A0C == 0`, or clears everything when
   the player's arm config `player+0x9AD8` is null (model change), and the rebuild then hits cache 1 again.
   `mat_reloadwearablecustommaterials` is a no-op (Q3).

The 512 `cs_custom_material_N` you see per rebuild are the new wearable's **item** materials
(`UpdateCustomMaterials`, exp 9). The hands only show them for the few frames before the FP swap, so they look unused.

Live check: `vm = handle(local+0x3308)` (`m_hViewModel[0]`, read by `sub_1020E0A0`). `vm+0x2A0C` is the
attachment count (normally 2: arms + glove; more means orphans). For each attachment, `att+0x9DC[0]` is a
`CCustomMaterial*`, whose `+0x08` is the `IMaterial*` (`GetName` = vfunc 0) -> `cs_custom_material_N`.
Whether cause 1 alone or 1+3 is at work in your session isn't verified live. The fix below covers both.

## Q4. Cheapest reliable fix (answered)

Lua alone can't do it. `client.exec` has no command that helps: Q3 is a no-op, and `cl_fullupdate`
re-creates the entity but still hits the cache. Of the netvars, only the glove's paint kit, seed and wear
are part of the cache key (they are in the serialized processor data). Nudging wear by an epsilon would
probably miss the cache, but I did not verify that the wear float lands in that blob. So do it from the
DLL, on the main thread (FrameStageNotify), in two steps.

### Step 1: invalidate the stale glove composites (materialsystem)

Make every glove `CCompositeTexture` built before unmatchable, so the next request misses both caches and
builds a fresh composite (which goes through our CreateMaterial hook):

```cpp
// glove_cts: CCompositeTexture* recorded in the CreateMaterial hook (ct = name - 272, vftable check as in
// glove_composite_size_re.md) for glove composites. Only pointers found in the live list are touched.
void InvalidateGloveComposites(void* ms /*IMaterialSystem*/, const std::unordered_set<void*>& glove_cts)
{
    using GetMgr = std::uint8_t*(__thiscall*)(void*);
    auto mgr   = (*reinterpret_cast<GetMgr**>(ms))[152](ms);        // CCustomMaterialManager (= ms+0x2C7C)
    auto mats  = *reinterpret_cast<std::uint8_t***>(mgr + 0xAC);
    int  nmats = *reinterpret_cast<int*>(mgr + 0xB8);
    for (int i = 0; i < nmats; ++i) {
        auto cm = mats[i]; if (!cm) continue;                        // CCustomMaterial
        auto cts  = *reinterpret_cast<std::uint8_t***>(cm + 0x0C);
        int  ncts = *reinterpret_cast<int*>(cm + 0x18);
        for (int j = 0; j < ncts; ++j)
            if (glove_cts.count(cts[j])) cts[j][0x220] ^= 0x02;    // bSRGB byte: part of both cache keys
    }
}
```

Why `+0x220`: it is compared in both `CCustomMaterial::Matches` (0x10049CAB) and `GetCompositeTexture`
(0x10040567 / 0x100405CD) against `info.srgb` (0/1), so 2 or 3 never matches. After creation it is only
read again by the generator (`sub_1003FA60`) if that composite is regenerated (mat_picmip change), and
that only affects a texture being abandoned. Don't use +0x21C (paramId): `sub_10049FD0` (CCustomMaterial
finalize) binds textures by it. Don't use +0x214: the picmip recompute `sub_10049BB0` and `NeedsResize`
read it. The manager list is only walked on the main thread (GetOrCreate, Process). To also cover
composites no live material owns, the generator lists are at `vtbl[153](ms)` (= ms+0x2D74):
`+0x04/+0x10` and `+0x18/+0x24` (the second is shared with the generation thread under the mutex at
+0x48, so only flip bytes there, don't edit the list).

### Step 2: rebuild the local viewmodel's glove attachment (client)

```cpp
// all thiscall, 32-bit; client = GetModuleHandleA("client.dll"), IDA base 0x10000000
using VmFn = void(__thiscall*)(void* vm);
auto RemoveViewmodelArmModels = (VmFn)(client + 0x215FB0); // sig 51 56 57 8B F9 8B B7 0C 2A 00 00
auto UpdateViewmodelArmModels = (VmFn)(client + 0x215080); // sig 55 8B EC 83 E4 F8 83 EC 2C 53 8B D9 56 57 8B 03

void* vm = EntityFromHandle(*(uint32_t*)(local + 0x3308)); // m_hViewModel[0]
if (vm) {
    RemoveViewmodelArmModels(vm); // releases every C_ViewmodelAttachmentModel in vm+0x2A00 (orphans too), count = 0
    UpdateViewmodelArmModels(vm); // count == 0 -> AddViewmodelWearable(player, slot-41 wearable) + arm model
}                                 //   -> sub_103E0CA0 -> sub_103E0840 -> GetOrCreate (misses now) -> swap manager
```

`UpdateViewmodelArmModels` needs the player alive and holding a `C_WeaponCSBase` (otherwise it only
clears). It re-adds the sleeves arm model too. The new attachment shows the item's 512 material for the
few frames the new FP composite takes, then the swap manager (`sub_10407CA0`, every frame) puts the fresh one on.

Lighter alternative when there are no orphans (`vm+0x2A0C == 2`): skip the remove/update and only re-run
the material apply on the existing wearable + attachment:

```cpp
using ApplyFn = void(__thiscall*)(void* player, int slot, int unused);
auto UpdateAddonCustomMaterials = (ApplyFn)(client + 0x3E0CA0); // sig 55 8B EC 83 EC 28 53 56 57 8B 7D 08 8B D9 83 FF 26
UpdateAddonCustomMaterials(local, 41, 0); // retn 8; 41 = gloves loadout slot; 3rd arg unused on this path
```

Order per recolor: change tint -> Step 1 -> Step 2. The glove changer toggle and
`mat_reloadwearablecustommaterials` become unnecessary. The 512 item materials keep the old tint until
the wearable is re-created. For the local player that doesn't show, because `sub_103E0840` also swaps the
FP material onto the wearable (world model, thirdperson).

Addresses (IDA base 0x10000000, client.dll / materialsystem.dll from the 2026-04-04 install, same
addresses as glove_composite_size_re.md):

| what | address | notes |
|---|---|---|
| C_EconWearable::OnDataChanged | 0x107234F0 | sig `55 8B EC 56 8B 75 08 57 56 8B F9 E8 ?? ?? ?? ?? 85 F6 0F 85` |
| C_BaseViewModel::AddViewmodelWearable | 0x10214EE0 | thiscall vm, (player, wearable), retn 8; sig `55 8B EC 51 53 8B 5D 08 56 57 89 4D FC` |
| C_BaseViewModel::RemoveViewmodelWearable | 0x10214F80 | thiscall vm, (wearable) |
| C_BaseViewModel::AddViewmodelArmModel | 0x10215570 | thiscall vm, (model, skin) |
| C_BaseViewModel::FindViewmodelWearable(slot) | 0x102154C0 | |
| C_BaseViewModel::RemoveViewmodelArmModels | 0x10215FB0 | |
| C_BaseViewModel::UpdateViewmodelArmModels | 0x10215080 | called from C_CSPlayer vtbl slot 224 (0x103E7A80) |
| C_BasePlayer::GetViewModel(i) | 0x1020E0A0 | reads `this+0x3308+4*i` |
| C_CSPlayer::UpdateAddonCustomMaterials (name ours) | 0x103E0CA0 | thiscall player, (slot, unused) |
| C_CSPlayer::ApplyGloveMaterials (name ours) | 0x103E0840 | thiscall player, (ent, item, slot); sig `55 8B EC 8A 81 34 36 00 00` |
| CCSCustomMaterialSwapManager | 0x1525FFA0 | Update 0x10407CA0, Queue 0x10407E20, Cancel 0x10407F10 |
| C_ViewmodelAttachmentModel ctor / vftable | 0x10214A30 / 0x10B9F004 | size 0x29B0, owner wearable handle +0x2994 |
| C_BaseAnimating::DrawModel | 0x101D4A80 | draws own CCMO at +0x9D8 |
| materialsystem CCustomMaterialManager vftable | 0x100A0D64 | [0] Process 0x1004A870, [1] GetOrCreate 0x1004AAA0 |
| materialsystem CCustomMaterial vftable | 0x100A0D3C | [6] NeedsResize 0x100499C0; Matches 0x10049C50 |
| materialsystem GetCompositeTexture | 0x100404F0 | generator = ms+0x2D74 |
