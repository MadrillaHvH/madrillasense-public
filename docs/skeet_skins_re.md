# skeet SKINS tab / skin changer: reverse-engineering notes

Static only (IDA on the skeet dump, base `0x43310000`, CRC range `0x4331E000..0x43423B12`).
"(?)" marks guesses. Written incrementally.

## Obstacles

- No plaintext strings for skins: a scan of every inline XOR-encrypted stack string in the image
  (`mov [esp+x], imm32` runs XOR'd with a nearby dword key, 515 strings decoded) finds no
  `m_nFallbackPaintKit` / `m_iItemIDHigh` / "Glove" / "StatTrak" etc. Only `knife` (0x4347D466,
  0x4347D80A, a weapon-group classifier next to pistol/rifle/shotgun/sniper/grenade) and `weapon_`
  (0x4341D547). Menu labels come from the runtime string table (`push id; call loc_434938FE+1`, see
  skeet_antiaim_re.md), netvars from load-time-filled slots, so names are identified by structure.

## Q1. SKINS tab element list (builder 0x4348BF56..0x4348CB55)

Tab object `S` (0x158 bytes, vtable `0x43470684`), allocated at 0x4348BF5B, inserted with
`Menu_InsertTab` (0x43342275) at 0x4348CB55. Labels are runtime string-table ids (`push id; call
loc_434938FE+1` / `sub_434938FB`), not decryptable from the dump, so names are matched by structure
to the public Lua names. `S+0x98..+0x130` = 0x13 cfg-var value pointers fetched by hash
(`sub_433E7F74(hash) + 0x10`, 0x4348BFE6..0x4348C122).

Element creators: `sub_43486BB2(label, bool*)` checkbox; `sub_4347EA53("", int*)` label-less
combobox (`dword_434745B8` = empty string); `sub_4348017F` combobox; `sub_43484978(label, min, max,
int*, step)` slider; `sub_43484E7D(label, min, max, int*, step, '%')` % slider; `sub_43486FF9(label,
int*, w, h)` listbox; `sub_4348210C` groupbox (child), `sub_4347DE9B` add child; `Element_SetVisible
(0)` hides; the `[edx+70h]` list splices at e.g. 0x4348C484 make a combo depend on the checkbox above it.
Callbacks are attached with `sub_433C081C(elem+0x40, {S, fn})`.

Every knife/glove/model option is **per team** (two cfg vars each, T and CT); a hidden 2..3 slider
picks which team is being edited.

### Left groupbox (label id 0x4B30, = "Knife options"/"Glove options"... container (?))

| element (Lua name, ?) | creator / range | value (cfg var hash -> owner) | S field | callback |
|---|---|---|---|---|
| (hidden team selector, 2=T 3=CT) | slider 2..3, default 3 | `S+0xE4` | `S+0xEC` | `loc_433EB2C8` |
| **Override knife** (?) (id 0x4B60) | checkbox | `D347BC87` (T) / `D4F2A320` (CT) -> knife obj | `S+0xFC` | `loc_4335CA65` |
| **knife model** (unlabeled combo) | 19 items, ids 4B58,4B50,4B4C,4BA0,4B94,4B88,4B7C,4BD4,4BC4,4BB4,4BAC,4C04,4BF8,4BF0,4BE0,4C2C,4C20,4C18,4C0C (= the 19 CS:GO knives, itemdef order (?): Bayonet, Flip, Gut, Karambit, M9, Huntsman, Falchion, Bowie, Butterfly, Shadow daggers, Paracord, Survival, Ursus, Navaja, Nomad, Stiletto, Talon, Skeleton, Classic; string lengths match the first entries) | `E0BDA969` (T) / `B3C4B6CA` (CT) | `S+0x100` | `loc_433658FA` |
| **Override gloves** (?) (id 0x4C64) | checkbox | `3A8EF907` (T) / `E5249CA0` (CT) -> glove obj | `S+0xF0` | `loc_433D66B5` |
| **glove model** (unlabeled combo, filled at runtime) | itemdef, default **5027** (0x13A3, bloodhound) | `7439E8B5` (T) / `5101537E` (CT) | `S+0xF4` | `loc_4333CEA9` (refills skin list) |
| **glove skin** (unlabeled combo, filled at runtime) | paint kit | `E13F61E0` (T) / `7CFD0011` (CT) | `S+0xF8` | `nullsub_2` |
| override #3 (id 0x4C48) (?) agent / player model (?) | checkbox | `DE88B6DC` (T) / `F6D4D395` (CT) -> obj ctor 0x4347EBB0 | `S+0x104` | |
| its combo, 22 slots (items 0,1,3..21; slot 2 missing in dump) | combobox | `588FC522` (T) / `82097AD3` (CT) | `S+0x108` | |
| override #4 (id 0x4D18) (?) | checkbox | `191A5A61` / `6CAF4832` -> obj ctor 0x4347DAAB (vtables 0x4346F358 / 0x43472978) | `S+0x10C` | `loc_43384C8D` |
| its two combos (filled at runtime) | int vars `3EB3F20B`, `8191D9BC` (sub_43482470, default 0) | | `S+0x110`, `S+0x114` | |

Cfg-var owner objects: knife obj ctor 0x4348DDD0 (vtables `0x4346FF18` / `0x4346DC68`, vars at
+0x0C/+0x20/+0x34/+0x48); glove obj ctor ~0x43490740 (vtable `0x4346FEBC` at +8, vars +0x0C bool T,
+0x20 bool CT, +0x34 model T, +0x48 model CT, +0x5C skin T, +0x70 skin CT).

### Right groupbox (id 0x4D84) = **"Weapon skin"**

| element | creator / range | value | S field | callback |
|---|---|---|---|---|
| **Weapon** (hidden; current item def index) | slider 0..1000 | `S+0xE0` | `S+0x118` | `loc_4332CC0C` |
| **Enabled** (id 0x4D64) | checkbox | `cur+0x00` (byte) | `S+0x11C` | `loc_433E10CC` |
| **StatTrak** (id 0x4D50) | checkbox | `cur+0x01` (byte) | `S+0x120` | |
| **Quality** (id 0x4DD8) | slider 0..100 '%' (wear) | `cur+0x04` | `S+0x124` | |
| **Seed** (id 0x4DCC) | slider 0..1000 | `cur+0x08` | `S+0x128` | |
| **Filter by weapon** (id 0x4DA8) | checkbox | cfg var `9AB5333C` (+0x10) | | `sub_433FD925` |
| **Skin** (id 0x4D9C) | listbox 0x9E x 0x142 | `cur+0x0C` (paint kit list index (?)) | `S+0x12C` | `loc_43406ED3` |

`cur = S+0x130` = value of cfg var `B6218FEC` (registered at 0x4349032B): the per-weapon "current"
entry the UI edits.

## Q4. Per-weapon storage (weapon skin feature object `W`)

`W` ctor at 0x434902F0 (vtables: `+0x00` 0x4346F358, `+0x08` 0x4346F1F4, `+0x10` 0x4347030C).
Cfg var at `W+0x1C`: hash **`B6218FEC`**, size **0x410**, type 6 (blob). Value at `W+0x2C`:

```c
struct skeet_weapon_skin {      // 16 bytes, 65 entries, index = item definition index (0..64)
    uint8_t enabled;            // +0x00  "Enabled"
    uint8_t stattrak;           // +0x01  "StatTrak"
    int32_t quality;            // +0x04  "Quality" 0..100 (default 100), wear = max(c, 1.0 - q*0.01) (?)
    int32_t seed;               // +0x08  "Seed" 0..1000
    int32_t paint_kit;          // +0x0C  "Skin" -> written straight into m_nFallbackPaintKit
} entries[65];                  // W+0x2C .. W+0x43C
```

Knives use entries **42** (`weapon_knife`, CT) and **59** (`weapon_knife_t`, T) for their paint;
any def index 500..525 is redirected to 42/59 by the local player's team (0x4339D905).
No globals point at `W`; get it like skeet does: `cfg_find_var(ecx = 0xB6218FEC)` (0x433E7F74,
`__fastcall`, walks the cfg-var list at `dword_434798BC`, returns the var node; value = node+0x10).
The SKINS tab caches the same pointer in `S+0x130` (`S = *(*(dword_43476924)+0xC4)` (?), see 0x43344AD0).

Other cfg values (all `node+0x10`, find by hash with 0x433E7F74): knife override T/CT `D347BC87` /
`D4F2A320` (bool), knife model T/CT `E0BDA969` / `B3C4B6CA` (combo index); glove override T/CT
`3A8EF907` / `E5249CA0`, glove model T/CT `7439E8B5` / `5101537E` (item def, default 5027),
glove skin T/CT `E13F61E0` / `7CFD0011`.

## Q2/Q3. Weapon skin application: `skins_apply_weapons` 0x4339D6B2

`__thiscall(W+0x10, edx = local player, [esp+4] = entity-update list)`, `retn 4`; it is slot 1 of the
`W+0x10` vtable 0x4347030C (a per-update listener; caller is the hook's listener dispatcher, list =
`{+0x44: {int index, int flag}[...], +0x4044: count}` = entities updated this frame, i.e. the
FrameStageNotify / PostDataUpdate network-update stage (?)). Inside the CRC range.
Flow (netvars are `*slot ^ X ^ k`; names from use):

1. If **no entry has `enabled != 0`** (loop 0x4339D6D1..0x4339D6F0 over `this+0x1C..+0x42C`) -> return.
2. Local player netvar `9D920E35` (m_lifeState) != 0 -> return.
3. For each updated entity: `GetClientNetworkable(i) -> GetIClientUnknown -> GetBaseEntity`,
   `IsWeapon()` (vfunc +0x298, spoofed) else skip.
4. Ownership: weapon `3C1D8AA6`/`A1493792` (m_OriginalOwnerXuidLow/High) == local `player_info.xuid`
   (engine `GetLocalPlayer` +0x30, `GetPlayerInfo` +0x20); otherwise only if both xuids are 0, netvar
   `5FB21BA` == 0 and the list flag == 0, and `m_hOwnerEntity` (`4A3412EC`) & 0xFFFF == local index.
   **Local player's weapons only.**
5. `def = (u16) netvar 5C9F0FBB` (m_iItemDefinitionIndex); 0 -> skip; 500..525 -> 42/59 by team
   (`8B5586F6` m_iTeamNum: 2 -> 59, else 42); otherwise `def >= 65` -> skip.
6. **`if (!entries[def].enabled) skip`** (0x4339D94A). Unconfigured weapons are never touched:
   no ItemID / fallback write happens for them.
7. Writes (0x4339D965..0x4339DBB5):
   - `3C5CCD57` = -1 and `B4056E61` = -1 -> **m_iItemIDHigh = -1** and the other item-id half
     (m_iItemIDLow (?)) = -1 (forces fallback values).
   - `1136BA97` = local xuid low -> **m_iAccountID** (only when non-zero).
   - `C6D22EE2` = `paint_kit` -> **m_nFallbackPaintKit** (old value kept).
   - `2A595D03` = `seed` -> **m_nFallbackSeed**.
   - `67FC28B7` = `fmaxf(K1 - quality * K2, K3)` (`dword_43470514`, `dword_4346F908`,
     `dword_4347275C`) -> **m_flFallbackWear**.
   - If the paint kit did not change: done. Else if `stattrak`: `F2DC2C8A` -> **m_nFallbackStatTrak**
     = per-weapon counter looked up by weapon name in table `dword_43467EF4` / `dword_434670C4`, else
     random 1..10000 (call at 0x4339DB8A).
   - Then `dword_4346A8A0 = curtime + const`: schedules a full update. `0x43344A6C` (slot 4 of the
     `W+8` vtable) calls `sub_433F11C8` (ForceFullUpdate (?)) once curtime passes it, then sets it to
     FLT_MAX. It also auto-selects the held weapon in the menu (`S+0xE0 = def`, `sub_4333FF8D`).
   - Not written here: m_iEntityQuality, m_szCustomName, m_iItemDefinitionIndex, model index.

Gating answer: per weapon the only gate is `entries[def].enabled` (+ local owner, alive). With all
65 `enabled` bytes 0 the function returns at step 1 and skeet never writes ItemIDHigh/Low or
fallbacks on any weapon (including the knife paint).

## Q2/Q3. Gloves: `skins_apply_gloves` 0x43342310

`__thiscall(G+8, edx = local player)`, slot 1 of the glove object's `+8` vtable 0x4346FEBC. In the
CRC range. `this = G+8`; fields: `+0x14` override T / `+0x28` override CT (bools), `+0x3C` / `+0x50`
model item def T/CT, `+0x64` / `+0x78` paint kit T/CT, `+0x7C` handle of skeet's own glove entity,
`+0x80` cached wearable ClientClass*.

- Gates: local != null, engine vfunc +0x148 / +0x174 false (IsPlayingDemo / IsHLTV (?)), team
  (`8B5586F6`) 3 -> CT fields else T fields. **Override off -> 0x43342A9F**: if skeet's glove handle
  `+0x7C` is valid *and* equals the local `m_hMyWearables[0]` (`E96443C6`), it unequips/destroys it
  (spoofed vfuncs, `A2A8247F` cleared); otherwise it returns without touching anything. Local netvar
  `40C98EF6` != 0 or dead (`9D920E35`) -> return.
- If `m_hMyWearables[0]` already points at a wearable with the configured paint kit (`C6D22EE2`), def
  (`5C9F0FBB`) and a matching `47877DEB` (model index short (?)) it only refreshes; else
  `loc_433E320A(def, model)` re-inits it.
- Creation: **yes, a client-side CEconWearable**: `sub_43364942(ecx = wearable ClientClass, edx =
  ...)` calls `ClientClass->m_pCreateFn(0x7FE, 0x7FF)` (entity index 2046, serial 2047) and returns
  the networkable; handle stored in `+0x7C`. Then netvar `38CA5228 |= 0x80`, `E4E2D1A7 = 11`,
  `loc_433E320A(def, model)`, `m_hMyWearables[0]` (`8D1BD8D0` / `E96443C6`) set, Equip / InitializeAttributes
  / PreDataUpdate-style spoofed vfuncs, `4E36DFD7` = owner handle, fallback writes (`loc_433E2266(6|8)`
  = attribute/wear setters (?)).
- **Overrides off => skeet never creates or touches gloves it did not create.**

## Q2/Q3. Knife: `skins_apply_knife` 0x433E53A5

`__thiscall(K, edx = local player, [esp+4] = entity-update list)`, slot 1 of vtable 0x4346DC68
(the knife object; its ctor 0x4348DDD0 registers the 4 knife vars, values at `K+0x14` override T,
`K+0x28` override CT, `K+0x3C` model T, `K+0x50` model CT). In the CRC range.

- Part 1 (0x433E53BE..0x433E59D5): replays a queue `K+0x320..+0x324` of `{handle, short model,
  short seq}` captured by skeet's **RecvProxy hooks on the viewmodel's m_nModelIndex (`47877DEB`)
  and m_nSequence (`A25D8271`)**; originals called through `K+0x68` / `K+0x6C`. With override on
  (team-selected bool) and the viewmodel's weapon owned by the local player (xuid check) and
  ClientClass == knife (`K+0x60`), it swaps the model index to `K+0x94 + model*32` and **remaps the
  sequence** (activity lookup `sub_43387742(edx=0xD5)` / `sub_433DF1A9`, random inspect variant for
  one model, FNV hash `D4A1BEA9`). Override off -> original proxy values pass through unchanged.
- Part 2 (0x433E59E3..): same entity-update list as the weapon applier; local alive, not
  demo/HLTV, team-selected override **on**, weapon is a knife owned by the local player, model < 19.
  Saves original model/def at `K+0x70` / `K+0x74`, then writes from the 32-byte knife table at
  `K+0x78 + model*32`: `+0x78` (u16) -> **m_iItemDefinitionIndex** (`5C9F0FBB`), `+0x94` -> `1D7092B7`
  (m_nModelIndex / m_iViewModelIndex (?)), `+0x8C` -> `E7BAED36`, `+0x90` -> `26F3C118`
  (m_iWorldModelIndex / m_iWorldDroppedModelIndex (?)), `ADBAA629` = m_iEntityQuality (?), then
  SetModelIndex-style spoofed vfuncs. Paint kit for the knife comes from weapon entries 42/59 above.
- Override off => the knife is never touched.

## Q3 summary / Q5. Kill switch for an inventory changer

All three appliers are code **inside** the CRC range `0x4331E000..0x43423B12`
(`0x4339D6B2` weapons, `0x433E53A5` knife, `0x43342310` gloves), so patching them trips the CRC.
The clean switch is **data** (cfg values, outside code, written by skeet itself):

1. Weapons: zero the 65 `enabled` bytes of the `B6218FEC` blob (`cfg_find_var(0xB6218FEC)+0x10`,
   stride 16). `skins_apply_weapons` then returns at its first loop (0x4339D6E8) before touching any
   entity: no m_iItemIDHigh/Low, account id, fallback or StatTrak write, and no ForceFullUpdate
   scheduling (`dword_4346A8A0` stays FLT_MAX). Skeet never writes ItemID/fallbacks on a weapon
   whose entry is disabled.
2. Knife: `D347BC87` / `D4F2A320` (+0x10) = 0.
3. Gloves: `3A8EF907` / `E5249CA0` (+0x10) = 0 (skeet then only deletes a glove it created itself).
4. Also clear the two unidentified groups (`DE88B6DC` / `F6D4D395`, `191A5A61` / `6CAF4832`) (?).

These are `uint8` at `node+0x10`; `cfg_find_var` = 0x433E7F74 (`__fastcall`, ecx = hash, returns
node or 0). A config load rewrites them, so re-apply after load (or every frame) if the tab is removed.
Hook-level alternative: all three slots are `__thiscall`, `retn 4` (weapons 0x4339DBF1, gloves
0x43342BC5). Replacing the vtable pointer (data at 0x4346xxxx / 0x4347xxxx, outside the CRC range)
with a `retn 4` stub is fine for **weapons (0x4347030C slot 1)** and **gloves (0x4346FEBC slot 1)**.
**Do not stub the knife slot (0x4346DC68 slot 1)**: it also replays the deferred viewmodel
m_nModelIndex / m_nSequence RecvProxy queues (`K+0x320`, and a third queue `K+0x330` at
0x433E60C1) through the original proxies, so skipping it would freeze viewmodel model/sequence
updates for every weapon. Use the cfg bools for the knife.

## Q4 (cont.). Inventory use

No sign of CCSPlayerInventory / GetItemInLoadout: no inventory-related strings decoded, and all
three appliers read only skeet's own cfg values plus entity netvars (ownership via xuid /
m_hOwnerEntity). Item-def / model lookups for gloves go through `loc_433E320A(def, model)` (item
schema (?)). Treat as "not used" (?).

## Agent changer

### Correction: `DE88B6DC`/`588FC522` group is the **mask changer**, not agents

Owner ctor 0x4347EBB0 registers (via `sub_43385AE4`, `{+8 hash, +0xC u16 size, +0xE u8 type}`):
`+0x0C DE88B6DC` (size 1, type 1 = bool, T), `+0x20 588FC522` (size **4**, type **3** = int32, T),
`+0x34 F6D4D395` (bool, CT), `+0x48 82097AD3` (int32, CT). Its XOR'd stack strings decode to the
prefix `"facemask"`, the directory `"models/player/holiday/facemasks/"` and a `\x01`-separated list
split into 22 slots at `obj+0x84` (stride 16), i.e. the combo index (int32 at `node+0x10`, 0..21) is:

| idx | model (under models/player/holiday/facemasks/) | idx | model |
|---|---|---|---|
| 0 | facemask_hoxton.mdl | 11 | facemask_pumpkin.mdl |
| 1 | porcelain_doll.mdl | 12 | facemask_sheep_bloody.mdl |
| 2 | facemask_skull.mdl | 13 | facemask_devil_plastic.mdl |
| 3 | facemask_samurai.mdl | 14 | facemask_boar.mdl |
| 4 | evil_clown.mdl | 15 | facemask_chains.mdl |
| 5 | facemask_wolf.mdl | 16 | facemask_tiki.mdl |
| 6 | facemask_sheep_model.mdl | 17 | facemask_bunny.mdl |
| 7 | facemask_bunny_gold.mdl | 18 | facemask_sheep_gold.mdl |
| 8 | facemask_anaglyph.mdl | 19 | facemask_zombie_fortune_plastic.mdl |
| 9 | facemask_porcelain_doll_kabuki.mdl | 20 | facemask_chicken.mdl |
| 10 | facemask_dallas.mdl | 21 | facemask_skull_gold.mdl |

So the 0x4C48 checkbox + 22-slot combo = "Mask changer" (?) (per team). Also looks up ClientClass
hash `F89B2C53` at `obj+0x60` (CBaseAnimating / prop class for the mask entity (?)).
The agent changer must be the **0x4D18 group** (`191A5A61`/`6CAF4832` + `3EB3F20B`/`8191D9BC`),
analysed below.

### Agent group: owner object and cfg vars (Q1)

Owner ctor **0x4347DAAB** (was undefined bytes; vtables `+0` 0x4346F358, `+8` 0x43472978):
`+0x0C 191A5A61` bool (size 1 type 1) = **Agent changer T**, `+0x20 6CAF4832` bool = **Agent changer CT**,
`+0x34 3EB3F20B` int (`sub_43482470`, default 0) = **agent index T**, `+0x48 8191D9BC` int = **agent index CT**.
Values (`node+0x10`, also `this+0x14/+0x28/+0x3C/+0x50` with `this = obj+8`): the bools are `uint8`, the
two indices are **`int32` combo indices** into skeet's runtime agent lists (not item defs, not model
indices). The 0x4D18 checkbox = "Agent changer", its two combos (S+0x110 T, S+0x114 CT) are the lists.

### Applier (Q4): `agents_apply` 0x433466F7

Slot 1 of vtable 0x43472978, `__thiscall(this = obj+8, edx = local player, [esp+4])`, `retn 4`, same
per-frame listener path as the glove applier (FRAME_NET_UPDATE_POSTDATAUPDATE_START-ish (?)). Not
demo/HLTV (engine +0x148/+0x174). Team `8B5586F6`: **2 -> T** (`+0x14` bool, list `dword_43479078`,
index `+0x3C`), **3 -> CT** (`+0x28`, list `dword_43479088`, index `+0x50`); other teams / override off
-> restore. Skips while netvar `40C98EF6` != 0. `path = list[idx].+0` (16-byte entries, bounds checked),
`mi = sub_43331B0C(path)` (GetModelIndex/precache, -1 -> return), also precaches the arm-config glove /
sleeve paths (`g_GetPlayerViewmodelArmConfig(path)` +8 / +0xC). Then **writes `m_nModelIndex`
(`47877DEB`, u16) = mi** on the local player if alive (`9D920E35` == 0), else on the entity from handle
`D5D91363` (m_hRagdoll (?)). Override off: writes back the saved model index `dword_4346D650` if the
player's handle == `dword_4346D648` (saved at 0x4335CD0C). No SetModel / item def write: model index only.

### List builder (Q2/Q3): `skins_build_schema_lists` 0x433CD70E (called once from 0x4348D3F6, after the tab is built)

No static table: both agent lists are built **at runtime from the item schema** (the two combos are
created empty at 0x4348C8CF / 0x4348C8EF). Same loop also fills the glove-model combo.

```
schema = GetItemSchema()->vfunc0();  count = schema->vfunc+0x0C();   // GetItemDefinitionCount
for (def = 0, found = 0; def < 30000 && found < count; ++def) {
    d = schema->vfunc+0x10(def);  if (!d) continue;  ++found;          // GetItemDefinition(def)
    switch (hash(d->vfunc+0x0C()))                                     // GetItemTypeName
    case 0x2B7781D8 /* "#Type_CustomPlayer" (?) */:
        model = d->vfunc+0x18();                                       // GetBasePlayerDisplayModel
        name  = Localize(d->vfunc+0x08());  if (!name) break;          // GetItemBaseName, sub_43397087
        c = strrchr(model, '/')[1];
        if (c == 'c' && def != 5037) { CT.push_back(model); combo_CT(S+0x114).add(name, CT.size()-1); }
        if (c == 't' && def != 5036) { T.push_back(model);  combo_T (S+0x110).add(name, T.size()-1);  }
    case 0x8E47B046 /* "#Type_Hands" (?) */:   // needs world model (+0x1C) and player model too
        combo_glove(S+0xF4).add(Localize(d->vfunc+0x08()), def);       // glove combo value = item def
}
```

(hash = FNV-1a ^ 0x92CA5DF1, `skeet_hash_fnv1a_xor` 0x43359C70. The two type-name strings are inferred
from use: my FNV of "#Type_CustomPlayer" / "#Type_Hands" gives 0x2B77F7D8 / 0x8E483246, so the hashed
string differs slightly (?), but the agent branch is the only one that splits on `/ctm_` vs `/tm_`
player models and the other branch fills the glove combo.)

- **Index -> agent**: the combo index (= cfg int `3EB3F20B` T / `8191D9BC` CT) is the position in that
  team's list, i.e. the n-th `#Type_CustomPlayer` item in **ascending item-def order** whose player
  model filename starts with `t` (T) / `c` (CT). Skeet keeps only the model path (16-byte string
  entries in `dword_43479078` T / `dword_43479088` CT), never the def index; the label is the
  localized base name ("Butcher | Phoenix", "FBI", ...).
- **Separate lists**: yes, T and CT are separate vectors / combos; the team is decided by the model
  filename (`tm_*` vs `ctm_*`), not by `used_by_classes`.
- **Defaults**: only defs **5036** (T default) and **5037** (CT default) are dropped. Every other
  `#Type_CustomPlayer` def is kept, tradable or not, so the non-inventory model variants (e.g. "FBI"
  and the other map-default models, if the schema types them as CustomPlayer) are included at the
  position given by their def index; there is no "none" entry, index 0 = lowest qualifying def.
  The exact index -> def mapping therefore depends on the game's items_game.txt and must be
  reproduced at runtime (below), not hard-coded.

### Reproduction in C++ (summary)

```cpp
// skeet-compatible agent lists: index (cfg 3EB3F20B T / 8191D9BC CT) -> {item def, model path}
struct agent_t { int def; const char* model; };
std::vector<agent_t> agents_T, agents_CT;          // agents_X[idx]; no static table exists
for (int def = 0, found = 0, n = schema->GetItemDefinitionCount(); def < 30000 && found < n; ++def) {
    auto* d = schema->GetItemDefinition(def);       // vfunc +0x10
    if (!d) continue; ++found;
    if (strcmp(d->GetItemTypeName(), "#Type_CustomPlayer")) continue;   // vfunc +0x0C
    const char* mdl = d->GetBasePlayerDisplayModel();                   // vfunc +0x18
    if (!Localize(d->GetItemBaseName())) continue;                      // vfunc +0x08
    const char* f = strrchr(mdl, '/'); if (!f) continue;
    if (f[1] == 'c' && def != 5037) agents_CT.push_back({def, mdl});
    else if (f[1] == 't' && def != 5036) agents_T.push_back({def, mdl});
}
// apply (skeet 0x433466F7): local m_nModelIndex = modelinfo->GetModelIndex(agents_X[idx].model)
```

## Skin listbox (custom entries)

### Q1. Listbox element layout (`S+0x12C`, ctor 0x433EDA39, vtable 0x434708F0, 0xC0 bytes)

Same element as `SkeetSDK::Listbox` (skeetsdk.h) / `ui_listbox.cpp`; confirmed for the skin list:

| off | field |
|---|---|
| `+0x40` | callbacks `{void* ctx; fn}` x n (`sub_4334E09F` calls each `fn(ecx=ctx, edx=listbox)`) |
| `+0x5C` | `int* value` = **`&entries[def].paint_kit`** (re-pointed on weapon change, below) |
| `+0x60` | row height (18) |
| `+0x84` | scroll pos, `+0x88` **selected row** (index into the item vector) |
| `+0x90/+0x94/+0x98` | **item vector** `{begin,end,cap}` of 20-byte items (skeet allocator) |
| `+0xA0` | search text (`vector<wchar_t>`), `+0x7C` has-search, `+0x7D` search focused |
| `+0xB0/+0xB4` | `vector<u16>` **visible rows** = item indices passing the search (rebuilt by `sub_433F27E3`) |

```c
struct lb_item { uint32_t id; skeetvec<wchar_t> name; uint32_t pad; };  // 0x14; = SkeetSDK ListboxVar
```
For the skin list **`id` = paint kit id** (not a row number). `*value` holds the id, never a row:
- vtable slot 5 (+0x14) `lb_sync_from_value` 0x433293EA: linear search `items[i].id == *value` -> `+0x88 = i`
  (`sub_433B0844` = set selected row, bounds-checked). No match -> selection unchanged.
- Click (slot 2, 0x4336C2F0..0x4336C324): `row = hit_test(0x4336B2E0)` (maps the screen row through
  `+0xB0`, returns an item index or -1) -> `set_selected(row)` -> **`*value = items[+0x88].id`** ->
  run callbacks. Keyboard (slot 3, 0x433F23CC / 0x433F2434) does the same.
- Draw (slot 4, 0x434179DE) iterates `+0xB0` / `+0x90` every frame, so items changed in place show
  immediately; swapping the vector must go through `lb_set_items` (Q2) so `+0xB0` is rebuilt.

### Q2. Who fills it: `skins_fill_skin_list` 0x434084F0

`void __fastcall skins_fill_skin_list(S* ecx)` (plain `retn`, no stack args; `S` = SKINS tab object).
Callers (all pass `S`):
- `skins_select_weapon` 0x4333FF8D (`__thiscall(S, int def, int team)`, `retn 8`) via the hidden "Weapon"
  slider callback `loc_4332CC0C` (`push -1; push [S+0xE0]`), and from the per-frame W+8 slot 4 0x43344A6C
  (0x43344AFB: on a change of the **held weapon's def** it writes `S+0xE0 = def` and calls it with the
  local team). So the list is for **`S+0xE0`** (u16 item def, = held weapon unless the user moved the slider).
- "Filter by weapon" checkbox callback `sub_433FD925` (= `jmp 0x434084F0`).
- 0x433D7108 (reset/default (?)): fills the list, then sets every `entries[i].paint_kit = items[0].id`.
- **Search text does not refill**: typing only rebuilds the `+0xB0` visible-row vector (`sub_433F27E3`);
  the item vector and ids stay.

`skins_select_weapon(def, team)`: `def <= 0` -> return; `def >= 65`: only 500..525 accepted -> 42
(team 2 -> 59); `e = S+0x130 (blob base) + def*16`; re-points the value ptr (`+0x5C`) of
Enabled `S+0x11C` -> `e+0`, StatTrak `S+0x120` -> `e+1`, Quality `S+0x124` -> `e+4`, Seed `S+0x128` -> `e+8`,
**Skin `S+0x12C` -> `e+0x0C`**, calls each one's slot 5 (sync), then `skins_fill_skin_list(S)`.

Fill body (0x43408547..0x4340871D):
```c
if (!S->skin_lb) return;                                     // S+0x12C
kits = item_system()->get_paint_kits();                      // dword_43468B9C() -> vfunc0, cached dword_43476424
vector<lb_item> v;
if (!filter_by_weapon)                                       // byte_4346A498 = cfg 9AB5333C node+0x10 (static node 0x4346A488)
    for (id = 0; id <= S->max_paint_id /*S+0x134*/; ++id)    // every paint kit
        if (k = get_paint_kit(id) /*dword_43467040, thiscall(kits,id)*/) if (n = Localize(k->+0x24 desc_tag)) v.push_back({id, n});
else                                                          // per-weapon kits
    if (auto it = S->kits_by_def /*S+0x138, hash map u16 def -> vector<u16 paint>*/ .find((u16)S->+0xE0); it != end)
        for (short id : it->second) if (k = get_paint_kit(id)) if (n = Localize(k->+0x24)) v.push_back({id, n});
std::sort(v, by name);                                       // sub_433E9F7D + insertion sort (sub_433E30F3/sub_433E09A6), no "Default" row
lb_set_items(S->skin_lb, &v);                                // 0x433C9FBF, swaps v into +0x90, rebuilds +0xB0, clamps +0x88
S->skin_lb->vtbl[5](S->skin_lb);                             // sync: select the row whose id == entries[def].paint_kit
destroy(v);                                                  // sub_433FA343
```
`S+0x134` / `S+0x138` are built once in `skins_build_schema_lists` 0x433CD70E (0x433CD84A..0x433CDA18) from
the schema's alternate-icon keys (`key = def<<16 | paint<<2 | wear`): `max_paint_id = max(paint < 10000)`,
`kits_by_def[def].push_back(paint)`. Note the filtered lookup uses the **raw** `S+0xE0` (knife 500..525 too),
while the value pointer uses the redirected entry 42/59.

**Row -> paint id**: `items[row].id` (row = index into `+0x90`, after sorting), written as-is to
`entries[def].paint_kit` = cfg blob `B6218FEC` + `def*16 + 0x0C`.

### Q3. Selection callback `loc_43406ED3`

Called by the listbox (`fn(ecx = S, edx = listbox)`) **after** the element already did
`*value = items[sel].id`, i.e. the paint id is in `entries[def].paint_kit` before the callback runs.
The callback writes nothing to the entry:
```
43406ED3: push edx ; call 0x43320347 ; retn
43320347 (__thiscall S, arg listbox, retn 4):
    if (S->enabled_cb /*S+0x11C*/ ->value /*+0x5C*/ && *value) {   // "Enabled" ticked for this weapon
        sub_4334D9E5();                                            // in-game/local-player flag refresh (?) -> byte_43475BD2
        dword_4346A8A0 = *curtime + xmmword_4346DD4C;              // schedule ForceFullUpdate (applier, Q2/Q3 above)
    }
```
So row -> paint id mapping is entirely `items[row].id`; there is no table lookup anywhere.

### Q4. Hook point for appending rows

**Hook `skins_fill_skin_list` 0x434084F0** (`void __fastcall(S*)`, prologue `55 8B EC 83 E4 F8 83 EC 2C`, ends
0x43408724). It is the single funnel for every refill (weapon change, held-weapon auto-select, filter toggle,
reset), and nothing else writes the skin list's items. It is **inside the CRC range**, so install the MinHook
before `skeet->extra()` like the other in-range patches in dllmain.cpp (?: same rule as grenade_camera).
No-code-hook alternative: none clean; the refill triggers are spread over 3 callers (one per frame).

After the original returns: `lb = *(Listbox**)(S+0x12C)`, `n_skeet = lb->Info.Items.size()`.
Append in place (items are `SkeetSDK::ListboxVar`, skeet heap via `SkeetAllocator`), then
- `lb_rebuild_visible` **0x433F27E3** (`__thiscall(lb)`, no args, tail-jumps to the scrollbar update 0x4333FF11):
  rebuilds `+0xB0` with the current search text and resets scroll `+0x84 = 0`. Mandatory, else new rows are
  neither drawn nor clickable (hit-test and draw go through `+0xB0`).
- `vtbl[5](lb)` (0x433293EA, `__thiscall`) to re-select by id: the original's sync ran before the custom rows
  existed, so a saved custom id would otherwise not be highlighted.
(`lb_set_items` 0x433C9FBF `__thiscall(lb, skeetvec<ListboxVar>*)`, `retn 4`, also works but swaps/frees
the vector, so the in-place push is simpler.)

**Click on an appended row**: the element writes `*value = items[row].id` itself (Q1) and skeet's callback
writes nothing (Q3), so skeet never invents a paint id; whatever `id` you give the row ends up in
`entries[def].paint_kit` (and in the saved cfg blob, and in `m_nFallbackPaintKit` via the applier).
- Real paint kit ids (e.g. kits the filter hides, or kits without a localized name): nothing else needed.
- Synthetic rows: give them ids that can not be real kits (`id >= 0x10000` (?): real ones are < 10000,
  `S+0x134`), recognise them by `*lb->value >= base` or `lb->+0x88 >= n_skeet`, and translate them in
  madrillasense before the applier runs (or keep the applier off for that weapon). Add your own callback to
  the listbox: push `{ctx, fn}` onto `lb+0x40` (`sub_433C081C(ecx = lb+0x40, push &pair)`, or push_back on the
  SDK `Calls` vector); callbacks run in order, after the value write, as `fn(ecx = ctx, edx = lb)`.
- Keep the custom rows **after** skeet's: reset 0x433D7108 uses `items[0].id` as the default paint for
  all 65 entries.

```cpp
using fill_fn = void(__fastcall*)(void* S);
static fill_fn o_fill;
static void __fastcall hk_fill(void* S) {
    o_fill(S);
    auto lb = *reinterpret_cast<skeetsdk::PListbox*>(uintptr_t(S) + 0x12C);
    if (!lb) return;
    const int def = *reinterpret_cast<uint16_t*>(uintptr_t(S) + 0xE0);   // raw def (500..525 for knives)
    for (auto& e : my_extra_kits(def)) {                                 // {int paint_id, const wchar_t* name}
        skeetsdk::skeetvec<wchar_t> name(e.name, e.name + wcslen(e.name) + 1);
        lb->Info.Items.emplace_back(e.paint_id, name);
    }
    reinterpret_cast<void(__thiscall*)(void*)>(0x433F27E3)(lb);         // rebuild visible rows (+0xB0)
    (*reinterpret_cast<void(__thiscall***)(void*)>(lb))[5](lb);         // select row by *value
}
// before skeet->extra():  MH_CreateHook((void*)0x434084F0, &hk_fill, (void**)&o_fill); MH_EnableHook(...)
```
