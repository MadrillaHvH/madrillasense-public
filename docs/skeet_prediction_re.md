# skeet engine prediction (createmove): reverse-engineering notes

Static only. IDA on the skeet dump (raw x86, base `0x43310000`), decompiled from a private idalib copy
(`scratchpad/pred/db`). The names below are applied in the shared IDA database. "(?)" marks guesses.

## Summary

- skeet has no separate "engine prediction" module. Prediction is inlined in one function,
  `player_createmove_hook` (0x433D2E40). It hooks **the local player's `C_BasePlayer::CreateMove`
  (vtable slot 289, 0x484)**, not ClientMode or CHLClient. The slot was verified against the
  local `client.dll` (see "Verification against client.dll").
- skeet runs **one** `SetupMove` / `ProcessMovement` / `FinishMove` pass per command. Before it runs,
  the slot-2 features ("pre-prediction") have edited the cmd copy. The ctx is filled twice: once
  before prediction (unpredicted state) and once after (predicted state). Then the slot 3..8 features
  run on the predicted ctx. Nothing calls the movement code again afterwards, and no restore of the
  player's movement state was found (see "Restore").
- **No** `StartTrackPredictionErrors` / `FinishTrackPredictionErrors` call and **no** tickbase increment
  inside skeet's own prediction. There are no IPrediction / IGameMovement VMT hooks. The engine's
  RunCommand is wrapped by a **`C_CSPlayer::PhysicsSimulate` hook** (slot 155, 0x433EB3F4), which runs
  pre / post / tickbase callbacks. The tickbase callback corrects shifted ticks. The netvar compression
  fix (punch, view offset, stamina) is feature #8, and it is driven by those callbacks.

## Obstacles

- **Spoofed calls.** Engine vfuncs are called through `spoofed_call` 0x433E533F:
  `ecx = target`, `edx = this`, stack = args. It copies 0x100 bytes of stack and sets the return
  address to a gadget in a game module (`dword_43476448`). The vtable offset is decrypted inline,
  e.g. `ror(ror(K + 0x76FDF9A3, 0x12), 7)`.
- **Hooked-object original call.** Every VMT hook gets its original through
  `orig = *(*(*(this->vtbl - 8)) + 8 + off)`: `vtbl[-2]` points to skeet's hook record, and the
  record's `+8` holds the original vtable. Offsets are encrypted per site. `scratchpad/pred/hooks2.py`
  decodes all of them (82 sites).
- **Netvars** are read as `*(int*)(*slot ^ X ^ k)`, where `X` is a global that holds `k` (for example
  `dword_43468BC4 == 0x3D10B94C`), so the offset is just `**slot`. The image never writes the slot
  pointers (`*0x434693D8 = 0xE362B4AD` in the dump, with no code or data references that store to it).
  They are filled at load by the VM-protected init. The `k` values are **not** name hashes: neither
  FNV-1a nor FNV-1a `^ 0x92CA5DF1` (the hash in `sub_43359C70`) of the netvar name matches. Names were
  therefore identified from use, cross-checked against `client.dll` offsets and datamaps.
- **ConVars.** `G ^ K` is a `ConVar*` that is resolved at load. `p[7]` (+0x1C) is `m_pParent`, and `p[11]` / `p[15]`
  (+0x2C / +0x30) are the float / int values, which the engine stores XOR'd with the ConVar pointer:
  `p = G ^ K; while (p != p[7]) p = p[7]; value = p ^ p[11]`. Examples: `dword_4346794C ^ 0xC429E1BF`
  = weapon_recoil_scale, `dword_43468E94 ^ 0x2DC3CC20` = prediction gate.

## Interfaces and globals

| global | what | how it is used |
|---|---|---|
| `0x43469264` | `IPrediction*` | `+0x08` m_bInPrediction, `+0x0A` m_bEnginePaused, `+0x18` m_bIsFirstTimePredicted; slot 13 SetLocalViewAngles, 20 SetupMove, 21 FinishMove |
| `0x4346A7F8` | `IGameMovement*` | slot 1 ProcessMovement; `+0x08` = `mv` (backed up) |
| `0x43468EC8` | `IMoveHelper**` | `**` = helper; slot 1 SetHost |
| `0x43478CD8` | global `CMoveData` | passed to SetupMove / ProcessMovement / FinishMove |
| `0x43467B04` | `CGlobalVars*` | `+0x14` frametime |
| `0x43467EB8` | `float*` globals->curtime | |
| `0x4346A338` | `float*` interval_per_tick | |
| `0x434679AC` | `MD5_PseudoRandom` (fn ptr) | `cmd->random_seed = f(cmd->command_number) & 0x7FFFFFFF` |
| `0x43468328` | `int*` prediction random seed | |
| `0x43468D4C` | `int*` globals->tickcount | used by the PhysicsSimulate hook |
| `0x43475AB0/B4` | `std::vector<tick_cb*>` | RunCommand callbacks, invoked by the PhysicsSimulate hook (see below) |
| `0x434693A4` | `C_BasePlayer**` prediction player | |
| `0x4346A514` | `IVEngineClient*` | `+0x148` IsPlayingDemo, `+0x174` IsHLTV, `+0x138` GetNetChannelInfo |
| `0x4346A890` | `IClientEntityList*` | `+0x0C` GetClientEntity, `+0x10` GetClientEntityFromHandle |
| `0x434757DC` | `int*` clientstate choked commands | |
| `0x434759C0` | per-tick packet flags | `|= 0x20` while inside the hook |
| `0x434757A0/A4` | `std::vector<feature*>` | createmove feature list (see Feature order) |
| `0x43475978/7C` | second feature vector | used only when `cmd->tick_count == 0` |
| `0x43469060` | `int*` g_iModelBoneCounter | written into each player's most-recent bone counter |
| `0x43475BD4` | `Vector` | local abs origin after prediction (the ragebot doc calls it "local eye") |
| `0x434683D0` | `bool*` = `&C_BaseEntity::s_bAbsRecomputationEnabled` (client.dll+0xDACC0F, confirmed live: the client code around it is the stock 8-deep `PushEnableAbsRecomputations` / `PopEnableAbsRecomputations` bool stack) | set to 1 (`0x433F27C3`) or 0 (`0x433AC5BF`) and restored afterwards, so abs origin / angles are recomputed (or not) during every out-of-frame player simulation: the prediction block, lag-record restores (0x4331E487, 0x43345BA0, 0x43365DED, 0x43398B8C), and the DT `PhysicsSimulate` call (0x4335B554). |
| `0x43467C58` | `IPredictionSystem** ` = `&IPredictionSystem::g_pPredictionSystems` (client.dll+0x5334DA4, confirmed live). Nodes are `{vtable, +4 m_pNextSystem, +8 m_bSuppressEvent}`; the live list is `C_TempEntsSystem`, `IPredictionSystem`, `CEffectsClient` (RTTI) | Every system's `m_bSuppressEvent` is set to 1 just before SetHost / SetupMove / ProcessMovement / FinishMove and cleared right after (`0x433858CD` / `0x433E79F2`), the same as the engine does on re-predicted commands: temp entities and effects (impacts, sounds) are not created by skeet's own prediction. The DT `PhysicsSimulate` path clears them too. |

Netvar slots (`*slot ^ key ^ k`) seen in prediction:

| xor key `k` | field | evidence |
|---|---|---|
| `0x3D10B94C` | `m_nTickBase` | `curtime = tickbase * interval` |
| `0xE2FBE695` | `m_fFlags` | `& 1` on ground, `& 6` ducking |
| `0x7501CB91` | `m_MoveType` (byte) | `== 8 / 10` skip prediction |
| `0x2F4E97C4` | `m_iObserverMode` | non-zero skips prediction. Elsewhere it is compared with 4 / 5 (OBS_MODE_IN_EYE / CHASE) when the move type is 10 (observer), and with 2 |
| `0xCD812654` | `m_hActiveWeapon` | handle lookup |
| `0xC246315E` | `m_vecViewOffset` | added to origin |
| `0x36375C23` | `m_vecVelocity` | |
| `0x48442721` | `m_aimPunchAngleVel` | vec3 -> ctx+0x8C. It is the velocity argument of skeet's `DecayAimPunchAngle` copy 0x4336B421 (decay by weapon_recoil_decay2_exp / lin, then `punch += vel * dt * 0.5`), and is compression-fixed together with the aim punch |
| `0x3309C0CF` | float -> ctx+0x98 | `m_flDuckAmount` (stored next to the move state in anim records; the ragebot checks it >= 0.8) |
| `0x5AE32976` | `m_viewPunchAngle` (vec3) | `.x` -> ctx+0xA8. It is the third member of the punch triple that the netvar fix snapshots and restores with a 1/32 tolerance (aim punch, aim punch velocity, view punch), and its `.x` is added to the pitch pose in `pred_compute_shoot_pos` |
| `0xF58E6118` | `m_pCurrentCommand` | written with the cmd ptr |
| `0x1BAE1168` | `m_aimPunchAngle` | times weapon_recoil_scale |
| `0x66146802` | `m_flThirdpersonRecoil` | `= m_aimPunchAngle.x * weapon_recoil_scale`. The netvar-fix feature decrypts the string "m_flThirdpersonRecoil" (0x4347FACD) and snapshots this field per command |
| `0x6610746E` | `m_vecPreviouslyPredictedOrigin` | Saved and restored around skeet's movement. `CPrediction::FinishMove` in client.dll writes exactly two vec3 netvars: `+0x138` m_vecNetworkOrigin (this is skeet's `0xA9EE6062`, "m_vecOrigin") and `+0x35B8` m_vecPreviouslyPredictedOrigin (datamap). The netvar fix snaps it to the network origin when they are less than 64 u apart |
| `0x2B554AD0` | `m_iMostRecentModelBoneCounter` | set to `*g_iModelBoneCounter` (freezes the bone cache) |
| `0x17978090` | `CUtlVector<matrix3x4>` | cached bone array |
| `0x5C9F0FBB` | weapon `m_iItemDefinitionIndex` (u16) | 64 = R8, 49 = C4, 4 / 10 = burst |
| `0x6777C9CE` | weapon float -> ctx+0x100 | `m_flRecoilIndex` |

Vfunc slots used:

| object | slot (offset) | meaning |
|---|---|---|
| player | 10 (0x28) | GetAbsOrigin |
| player | 76 / 77 (0x130 / 0x134) | `OBBMins()` / `OBBMaxs()`: client.dll forwards to `m_Collision` (+0x320) ICollideable slots 1 / 2. Results go to ctx+0x1B8 / +0x1C4 |
| player | 158 (0x278) | IsPlayer |
| player | 289 (0x484) | `C_BasePlayer::CreateMove(float, CUserCmd*)`, ret 8 (**hooked**) |
| player | 340 (0x550) | `UpdateCollisionBounds`: `if (m_fFlags & FL_DUCKING) SetCollisionBounds(duck hull) else (stand hull)`, from `g_pGameRules->GetViewVectors()` |
| weapon | 435 / 436 (0x6CC / 0x6D0) | `GetInaccuracyStand(int mode)` / `GetInaccuracyCrouch(int mode)` = `CSWpnData +0x150 / +0x148 [mode != 0]` |
| weapon | 443 (0x6EC) | `GetZoomLevels()` = CSWpnData `+0x1D0` |
| weapon | 462 (0x738) | returns `+0x33E0` = `m_zoomLevel` (datamap offset 0x33E0). So `mode = zoom_levels ? (auto_scope ? 1 : m_zoomLevel != 0) : 0` |
| weapon | 453 (0x714) | `GetSpread()` = CSWpnData `+0x140 [m_weaponMode != 0]` |
| weapon | 455 (0x71C) | `GetWeaponType()` = CSWpnData `+0xC8` (9 = grenade) |
| weapon | 461 (0x734) | `GetCSWpnData()` (cached at `+0x33F0`) |
| weapon | 483 (0x78C) | GetInaccuracy |
| weapon | 484 (0x790) | UpdateAccuracyPenalty |

## Hook entry

```
0x4334F53D player_createmove_hook_entry(this=ecx, float sample_time, CUserCmd* cmd)  // ret 8
    push ebx; edx = esp          // edx -> {u8 bSendPacket (= caller's BL), u8 bh}
    player_createmove_hook(ecx=this, edx=&bl_slot, sample_time, cmd)
    pop ebx                      // writes the possibly modified bSendPacket back into BL
```
CS:GO's `CL_Move` keeps `bSendPacket` in BL. EBX is callee-saved through the CreateMove chain, so the
hook edits it in place. In the code below, `sp = edx`: `sp[0]` = bSendPacket, `sp[1]` = second flag.

## `player_createmove_hook` 0x433D2E40 (in order)

```
fix_something()                                          // 0x433CBDFD, swaps a ptr in GetNetChannelInfo (?)
ret = orig_CreateMove(this, sample_time, cmd)            // vtbl[-2] record, slot 289
if engine->IsPlayingDemo() || engine->IsHLTV(): return ret
if cmd->tick_count == 0:                                  // not a real command
    if !player.field(0x9D920E35) && !player.field(0xCDE290D2):
        if dword_43475A64: 0x4341B096(dword_43475A64, cmd)
        if ret: engine_set_view_angles(cmd->viewangles)    // 0x43368469; IPrediction::SetLocalViewAngles (slot 13)
        for f in list_43475978: f->vtbl[0](edx=player, cmd, &ret)
    return ret

for f in features: f->slot0(edx=player, cmd)               // ret 4
if player.field(0x9D920E35) || player.field(0xCDE290D2):   // dormant / not alive (?)
    if cmd->command_number % 3 == 0: 0x43384FD6(player)
    return ret
g_packet_flags |= 0x20
sp[0] = 1 when sp[1] && !sp[0] && the netchannel time check passes (0.25 * interval)
if dword_43475A64: 0x4341B096(...)
if ret: engine_set_view_angles(cmd->viewangles); ret = 0
// choke flag bookkeeping on 0x434759C0 bits 9..10 when choked == 0

// --- bone counter freeze for all players ---
for i in 1..64: if (e = ent(i)) && e->IsPlayer():
    saved_bc[i] = e.field(0x2B554AD0); e.field(0x2B554AD0) = *g_iModelBoneCounter

sp_local = sp[0]
if player.field(0x2F4E97C4) || movetype in {8 noclip, 10 observer} || (flags & 0x40 FL_FROZEN):
    -> "no prediction" path (0x433D57B0): G2 = backup{frametime, curtime, in_prediction}; set them as below;
       0x43326621(player, cmd, &sp_local, 1); restore G2; goto TAIL

// --- G1: globals for the whole hook ---
G1.frametime = globals->frametime; globals->frametime = pred->m_bEnginePaused ? 0 : interval
G1.curtime   = *curtime;           *curtime = player.m_nTickBase * interval
G1.inpred    = pred->m_bInPrediction; pred->m_bInPrediction = 1
weapon = ent_from_handle(player.m_hActiveWeapon)
for f in features: f->slot1(edx=player, weapon, cmd, &sp_local)       // ret 0xC
cmd_backup = *cmd (0x64 bytes)
*curtime = tickbase * interval
if cmd->tick_count == 0x7F7FFFFF (FLT_MAX bits): delete_ent(dword_4346DB1C) (?); aa_update_target(cmd); goto TAIL_G1
angles_copy = cmd->viewangles
// --- G2: same three globals, nested ---
G2 = backup{frametime, curtime, in_prediction}; frametime = paused ? 0 : interval;
*curtime = tickbase * interval; in_prediction = 1
cmd->random_seed = MD5_PseudoRandom(cmd->command_number) & 0x7FFFFFFF      // 0x433D3466
for f in features: f->slot2(edx=player, weapon, cmd, &angles_copy, &sp_local)   // ret 0x10, PRE-PREDICTION
globals_backup_restore(&G2)                                         // 0x433B0A4F

// --- build ctx (edx of slots 3..8 = &ctx), unpredicted state ---
ctx = {}; ctx.sendpacket = &sp_local; ctx.cmd = cmd_backup
ctx.command_number = cmd->command_number                            // +0xAC
ctx.choke_limit = sv_maxusrcmdprocessticks - 1                      // 0x433A13ED
for f in features: ctx.choke_limit = f->slot9(edx=ctx.choke_limit)  // +0xFC
ctx.flags: 8 (0x433C0714), 0x200000 (0x433EF6F7), 0x200, 0x4000, 0x2000 (+ctx+0x18C), 0x40 (can shoot (?) + ctx+0x1E8 max angle step)
fill_ctx(player, weapon)                                            // see "ctx layout", pre-prediction pass
ctx.view = angles_copy (slot-2 result)                              // +0x118
if !sp_local && choked >= choke_limit: sp_local = 1
angle-step limiter when attacking (cmd+0x30 & 1, or 0x800 for R8): clamp to ctx+0x1E8 vs the previous cmd in the input ring

// --- engine prediction (0x433D4389..0x433D4704) ---
if encoded(dword_43468E94) < 0 || cmd->tick_count == FLT_MAX: ctx.flags |= 1; skip to FEATURES
B0 = byteflag_backup_set1(*0x434683D0 = 1)                          // 0x433F27C3, restored at 0x433D4DE5
pcmd = *cmd                                                          // 0x64-byte copy (esp+0x340)
movement_fix(ecx=&pcmd, dl=movetype, xmm0..2=ctx.view, 1, !*sp)    // 0x433B7FEA
cmd_normalize_clamp(ecx=&pcmd, dl=(ctx.flags>>3)&1)                  // 0x4332B266
S = pred_scope_begin(player, &pcmd)                                  // 0x433697EE, see below
pred_suppress_flags_on()                                             // 0x433858CD
movehelper->SetHost(player)                                          // slot 1
prediction->SetupMove(player, &pcmd, movehelper, &g_movedata)        // slot 20
gamemovement->ProcessMovement(player, &g_movedata)                   // slot 1 (direct call, not spoofed)
prediction->FinishMove(player, &pcmd, &g_movedata)                   // slot 21
movehelper->SetHost(nullptr)
player->UpdateCollisionBounds()                                      // slot 340
if weapon:
    type = weapon->vfunc455()
    if type == 9 (grenade): goto NO_RECOIL
    id = weapon.m_iItemDefinitionIndex
    burst = (id == 4 || id == 10) && weapon.m_iBurstShotsRemaining(0xF93CEAF4) > 0
            && curtime >= weapon.m_fNextBurstShot(0x836CB5DB) && weapon.m_iClip1(0xCA5EC698) > 0
    if !burst && id != 49 (C4): weapon->UpdateAccuracyPenalty()      // slot 484
player.f(0x66146802) = player.m_aimPunchAngle.x * weapon_recoil_scale
NO_RECOIL:
pred_suppress_flags_off()                                            // 0x433E79F2
pred_scope_end(&S)                                                   // 0x433E2143: restores everything S saved
ctx.flags |= 1
fill_ctx(player, weapon)                                             // post-prediction pass: predicted origin, velocity,
                                                                     // flags, spread, inaccuracy, eye
ctx.aim_punch = get_aim_punch_scaled(player)                         // 0x433AE483, +0x9C
ctx.aim_dir = AngleVectors(cmd->viewangles + punch)                  // +0x174
pred_compute_shoot_pos(ecx=&ctx, edx=player, cmd)                    // 0x433B5BC4, eye -> ctx+0xDC
g_local_origin_43475BD4 = player->GetAbsOrigin()
byteflag_restore(&B0)                                                // 0x4341873D

// --- FEATURES (post-prediction) ---
for f in features: f->slot3(ecx=f, edx=&ctx, player, cmd)            // ret 8
for f in features: f->slot4(...)    // createmove: rage, AA, fakelag, exploits, grenades, ...
if choked < choke_limit && doubletap enabled (byte_43467224): DT / sendpacket logic (0x433D4E67..)
for f in features: f->slot5(...)
movement_fix(pcmd...) + cmd_normalize_clamp again (0x433D52A9 / 0x433D52BA)
for f in features: f->slot6(...)
0x433E9160(...), 0x4340C3FA()
for f in features: f->slot7(...)
0x4341999F(&ctx.flags), ...
for f in features: f->slot8(...)
if ctx.flags & 0x20 (bones were rebuilt by pred_compute_shoot_pos):
    re-invalidate the bone cache fields (see below); copy the saved bone array 0x43478CC8 back into player bones
TAIL_G1:
globals_backup_restore(&G1)                                          // frametime, curtime, in_prediction
cmd->headangles(+0x4C) = cmd->viewangles; cmd+0x58 = cmd->buttons
sendpacket finalize: if sp_local changed from 1 to 0 under conditions -> netchan->choked/out_seq-- fix (0x433D58CB..0x433D5945)
sp[0] = sp_local
g_packet_flags &= ~0x20
for i in 1..64: restore e.field(0x2B554AD0) = saved_bc[i]
return ret
```

### `pred_scope_begin` 0x433697EE (`__thiscall(S, player, cmd)`) / `pred_scope_end` 0x433E2143 (`__fastcall(S)`)

The backup is RAII, a list of {ptr, old value} pairs restored in reverse order.

| S offset | target | set to |
|---|---|---|
| +0x00 | `pred->m_bInPrediction` (+0x08) | 1 |
| +0x08 | `pred->m_bIsFirstTimePredicted` (+0x18) | 0 |
| +0x10 | `cmd->hasbeenpredicted` (+0x48) | 1 |
| +0x18 | `*prediction_random_seed` (0x43468328) | `cmd->random_seed` (+0x40) |
| +0x20 | `*prediction_player` (0x434693A4) | player |
| +0x28 | `player->m_pCurrentCommand` (0xF58E6118) | cmd (only if player != null) |
| +0x30 | ConVar `0x43469008 ^ 0xAAA77B8A` (float + int set to 0) | `sv_footsteps` (confirmed live) |
| +0x38 | ConVar `0x434685A0 ^ 0xDE58CE34` (set to FLT_MAX) | `sv_min_jump_landing_sound` (confirmed live) |
| +0x40 | `gamemovement->mv` (+0x08) | unchanged (backup only) |
| +0x48 | player vec3 (0x6610746E) | unchanged (backup only) |

curtime, frametime and in_prediction are **not** in S: G1 / G2 already set them for the whole hook,
`curtime = m_nTickBase * interval` and `frametime = paused ? 0 : interval`. The tick count is never
touched. The player's movement state (origin, velocity, flags, etc.) is **not** restored after
prediction. The predicted state stays on the player until the engine re-predicts.

### `globals_backup_restore` 0x433B0A4F (`__fastcall(rec)`)
`rec = {float* frametime, old, float* curtime, old, bool* in_prediction, old}`. Restored in the order
in_prediction, curtime, frametime. Used for G2 and G1.

## ctx layout (filled by the hook, `edx` of feature slots 3..8; the ragebot doc's `ws`)

Pre = written before prediction only. Pre+post = written again from the predicted state.

| ctx | content | pass |
|---|---|---|
| +0x00 | flags (1 = prediction ran/skipped, 2, 8, 0x20 bones rebuilt, 0x40, 0x200, 0x400, 0x2000, 0x4000, 0x8000/0x800 R8 bits, 0x40000 = on ground, 0x100000, 0x400000) | both |
| +0x08 | `bool* bSendPacket` (local copy) | |
| +0x0C | weapon; +0x10 weapon data (slot 461) | both |
| +0x14..+0x77 | cmd copy (after slot 1, before slot 2); +0x20/+0x24 view pitch / yaw | |
| +0x78 / +0x80 | cmd forwardmove / sidemove | pre |
| +0x7C | m_fFlags | both |
| +0x84 | eye.z - origin.z (after ModifyEyePosition) | post |
| +0x88, +0xC8 | m_nTickBase | pre |
| +0x8C | m_aimPunchAngleVel | pre |
| +0x98 | m_flDuckAmount | both |
| +0x9C..+0xA4 | aim punch * weapon_recoil_scale | both |
| +0xA8 | m_viewPunchAngle.x | both |
| +0xAC | command_number | pre |
| +0xB0 | weapon int netvar (0x572AA59F) | both |
| +0xC0 | speed (3D) | both |
| **+0xC4** | **weapon->GetInaccuracy()** (after UpdateAccuracyPenalty in the post pass) | both |
| **+0xD0** | **weapon->GetSpread()** | both |
| +0xD8 | item definition index | both |
| **+0xDC..+0xE4** | **shoot position**. The fill sets origin + (0,0,view_z); `pred_compute_shoot_pos` then sets origin + m_vecViewOffset and the ModifyEyePosition z | both |
| +0xF4 | weapon float (0xD2563274) | pre |
| +0xFC | choke limit | pre |
| **+0x100** | weapon `m_flRecoilIndex` | both |
| +0x104 | move type | both |
| +0x108 | copy of +0xC4 (pre-prediction inaccuracy) | pre |
| +0x10C..+0x114 | abs origin (predicted after the post pass) | both |
| +0x118 | slot-2 view angles | pre |
| +0x124 | weapon type (slot 455) | both |
| +0x128..+0x144 | 28 bytes from 0x433C8C4D (weapon info) | both |
| +0x150 | velocity (predicted) | both |
| +0x15C | choked commands | pre |
| **+0x160** | **min cone** = GetSpread + base inaccuracy (stand / crouch, slot 435 / 436, alt from 443 / 462 or auto-scope `byte_434693D4`). R8: constants 0.00252 (ducking) / 0.00592 | both |
| +0x164 | m_vecViewOffset.z | both |
| +0x168 | abs origin **before** prediction | pre |
| +0x174 | forward vector of (cmd angles + punch) | both |
| +0x180 | velocity before prediction | pre |
| +0x1B8 / +0x1C4 | player vfunc 76 / 77 vec3 | both |
| +0x1E8 | max angle step per tick (FLT_MAX by default) | |

So the ragebot tables use `T1 = spread(seed, inacc = +0xC4, spread = +0xD0, recoil = +0x100)` with
the **predicted** values, and `T2` uses `+0x160 - +0xD0` = the minimum inaccuracy
(the best case after stopping or ducking).

## Predicted shoot position (`pred_compute_shoot_pos` 0x433B5BC4)

`__usercall(ecx = ctx, edx = player, [esp+4] = cmd)`, ret 4. Runs only when the ragebot or AA is on
(`0x4341ACE0`: `byte_43467224 || byte_4346A740`).

```
save pose = player.f(0x1CAAF0A8)+0x30                    // pitch pose parameter
eye = GetAbsOrigin() + m_vecViewOffset                   // full vec3 -> ctx+0xDC
invalidate bone cache: f(0x54783141)+8 = 0, f(0x2B554AD0) = 0, f(0xC7E1ECD2) = -FLT_MAX,
                       f(0x471E13C) = 0, f(0xBB78DC43) &= ~2
need_mod = animstate (0x3D52A1A7) && (animstate+0x109 landing || animstate+0xA4 duck != 0
                                      || !(flags & FL_ONGROUND))                         // 0x433D6CD1
ctx.flags &= ~0x400000
if weapon && !(flags&0x40) && rage on && pitch AA set (dword_43467F60) && !(flags&0x200) && gun (0x433D24BB):
    pitch = (flags&8 && need_mod) ? -90 (flags |= 0x400000)
          : |ctx.cmdnum - last_shot_cmd(0x434759CC)| >= 10 ? ctx+0xB4
          : atan2-pitch towards last aim point (0x434759D0..D8) - ctx+0x9C
    normalize; pitch += eye pitch netvar; clamp [-90, 90]; set pose param (0x4331F306)
if SetupBones(player, bones, 0x300 BONE_USED_BY_HITBOX|ATTACHMENT) (0x433F8EEA):
    ctx.flags |= 0x20; f(0x54783141)+8/+0xC = 0xFFF00; f(0x2B554AD0) = *g_iModelBoneCounter
    if need_mod: modify_eye_position(bones[head], &ctx.eye.z)
ctx+0x84 = ctx.eye.z - ctx.origin.z
restore pose
```

`modify_eye_position` 0x433DF6A6 (`__fastcall(matrix3x4* head, float* eye_z)`) is the stock
`CCSGOPlayerAnimState::ModifyEyePosition`:
```
head_z = head[2][3] + 1.7
if eye_z > head_z:
    t = clamp((|eye_z - head_z| - 4) / 6, 0, 1)
    eye_z += (head_z - eye_z) * (3t^2 - 2t^3)
```
The head bone comes from studiohdr (`m_pStudioHdr` 0x32E4DAF1, `hdr + hdr[0xB0] + 12 * idx(0xC2B6FB10)`),
a cached head-bone index (?).

## Shot ring and "prediction error" (0x433866BD)

`shot_miss_analyze(this, shot, pos, dir)`: if `pos != null` and
`|pos - shot.shoot_pos(shot+0x24)| > 0.5` (`dword_43472240`, 3D Euclidean), then reason = 2
"prediction error". The caller `0x433240DD` (shot processing) passes `pos` as follows:
- it pops a 28-byte record `{int, vec3 pos, vec3}` from the queue at `this+0xE0`;
- if `|record.pos - shot.shoot_pos| <= 0.5`, it passes `&shot.shoot_pos` (no error); otherwise
  `&record.pos`.

In effect: **prediction error = the shoot position the server reported for the shot differs from
skeet's predicted ctx eye (stored in the shot at fire time, refreshed by feature #7 slot 6 0x4331E7AC
from ctx+0xDC) by more than 0.5 units.** The other call (0x43324143) passes `pos = null` for
timed-out shots.

### Who fills the queue: `fire_bullets_te_handler` 0x433C7A41

The queue is a `std::vector<rec28>` at shot-tracker `obj+0xF0` (begin / end / cap). That is
`this+0xE0` for the `obj+0x10` interface and `this+0xD8` for the `obj+0x18` interface. The object is
feature #7 (ctor 0x4347F721; vtables `+0 0x4346FDE8`, `+8 0x4346DC2C`, `+0x10 0x4346F68C`
(slot 3 = shot processing 0x433240DD), `+0x18 0x434727C8`). The writer is slot 0 of the `+0x18`
interface:

```
fire_bullets_te_handler(ecx = obj+0x18, edx = te)          // 0x433C7A41
    if !rage_enabled(byte_43467224) || !byte_4346754C: return
    if te.f(0xB6F85C08) + 1 != engine->GetLocalPlayer(): return   // TE m_iPlayer is index-1 -> our shot
    if shots.empty(): return
    rec = queue.emplace_back()                              // 28 bytes, zeroed
    rec.i   = engine->vfunc205()                            // clientstate+0x4D3C, a command number
    rec.pos = te.f(0x2A671B42)                              // TE m_vecOrigin = the server's real shoot position
    match the TE to a shot: shot+0xC == rec.i, and the TE angles (0xF62F1430) equal the shot angles
    quantised like the network (ushort * 360/65536) within a tolerance; also reads TE m_fInaccuracy /
    m_fSpread (0xE9392423 / 0xC6C62EBA) and m_flRecoilIndex (0x6777C9CE)
```

So `edx` is a `C_TEFireBullets` and this is a temp-entity post-data-update callback. The shot
processing pops one record per shot. The 0.5 check therefore compares the **server's FireBullets
origin** with the **predicted eye that skeet aimed from**.

## Feature order

Registration: `feature_register` 0x43345EBC (`ecx = feature` (the `+8` subobject)) does
`push_back(this)` into `0x434757A0`. It is called from static constructors. The constructors run in address order
(they are consecutive blocks of the one static-init region `0x4347D000..0x43490460`; there is no
pointer table), so the list order is:

| # | ctor call | vtable | non-default slots |
|---|---|---|---|
| 1 | 0x4347D02C | 0x4346FF8C | 2 0x433B383E, 6 0x4339FB7D, 7 0x43406B4B |
| 2 | 0x4347D9A1 | 0x4346F244 | 4 0x433EA2AA |
| 3 | 0x4347DC1C | 0x4346FC24 | 2 0x4341704A |
| 4 | 0x4347DF11 | 0x4346EDD4 exploits | 1 0x433ABC86, 2 0x433D6A11, 3 0x433B56ED, 4 `exploit_createmove` 0x433CE4BC, 5 0x4336663F, 7 0x43359E37, 9 0x4340165F |
| 5 | 0x4347E70C | 0x43472148 | 4 0x433229CE, 7 0x433B22CB |
| 6 | 0x4347F56E | 0x4346EED8 | (none) |
| 7 | 0x4347F721 | 0x4346DC2C | 4 0x4340C927, 6 0x4331E7AC |
| 8 | 0x4347F944 | 0x43470200 | 6 0x433E2400 |
| 9 | 0x4347FE62 | 0x4346F01C | 2 0x433E4CB6, 6 0x43323284 |
| 10 | 0x4347FF6A | 0x43470834 | 2 0x433E41AD, 4 0x4334A2C8, 6 0x4339F05D |
| 11 | 0x43480271 | 0x43471E50 | 2 0x433B92DC |
| 12 | 0x434802F1 | 0x43471EB8 | 4 0x433257DA |
| 13 | 0x434803CE | 0x43472A00 rage | 2 0x43358716, 4 `rage_createmove`, 6 0x4335CBFB, 8 0x433B76DE |
| 14 | 0x434806E0 | 0x43470478 | 4 0x4340029E, 7 0x43386E3E |
| 15 | 0x43482192 | 0x43471F0C | 2 0x43407336 |
| 16 | 0x434824DC | 0x4346F798 | 4 0x4334B1DA |
| 17 | 0x434845DF | ? | |
| 18 | 0x43485D5B | 0x434701A0 | 4 `zeus_bot` |
| 19 | 0x43485DE2 | 0x4346FE30 | 6 0x433E3C96 |
| 20 | 0x43486777 | 0x4346F0AC grenades | 1, 2, 4 `grenade_createmove`, 7 |
| 21 | 0x43486C5F | ? | |
| 22 | 0x4348DBE4 | 0x4346DCC0 | 4 0x433361BA |
| 23 | 0x4348DCC4 | 0x43472998 | 2 0x43401BDB |
| 24 | 0x4348E702 | 0x434700E4 | 6 0x4339EC1B |
| 25 | 0x4348FAA0 | 0x43470770 movement | 1, 2 0x4334659B, 4 0x433D1F99 (slow walk / fake duck) |
| 26 | 0x434901EB | 0x43470390 fake lag | 2, 4 `fakelag_createmove`, 6 `fakelag_on_shot`, 9 limit |
| 27 | 0x434902EF | 0x4346F1F4 | 4 0x43344A6C |
| 28 | 0x43490448 | 0x4346F2E0 AA | 2 `aa_micromove_roll`, 4 `aa_createmove`, 6 `aa_fake_animstate_update` |

Default slot bodies: 0 `0x433C95B7` (ret 4), 1 `0x4337D653` (ret 0xC), 2 `0x43337B12` (ret 0x10),
3..8 `0x4334A269` (ret 8), 9 `0x433D2AAC` (`return edx`).
So within one slot pass the ragebot runs before movement, fake lag and AA.

## Hook points

CRC range: `0x4331E000..0x43423B12`. Every routine below is **inside** it, so inline hooks must be
installed before `skeet_t::extra()`. Static ctors at `0x4347D000+` are outside the range.

| routine | address | convention | vtable slot |
|---|---|---|---|
| `player_createmove_hook_entry` | 0x4334F53D | `__thiscall(player, float sample_time, CUserCmd*)`, ret 8. Reads and writes caller EBX (BL = bSendPacket) | installed in the local player's replacement VMT, `C_BasePlayer::CreateMove` slot 289 (0x484) |
| `player_createmove_hook` | 0x433D2E40 | `ecx = player`, `edx = u8* {bSendPacket, flag}`, stack: float, cmd; caller cleans 8 | none (called only from the entry) |
| pre-prediction feature pass | 0x433D3483..0x433D34AD | loop calling slot 2 (`[vtbl+8]`), `edx = player`, args (weapon, cmd, &angles, &sendpacket) | feature slot 2 |
| G2 globals restore | 0x433D34B6 call `globals_backup_restore` 0x433B0A4F | `__fastcall(ecx = rec)` | |
| prediction start | 0x433D4389 (gate), 0x433D439D (`byteflag_backup_set1` 0x433F27C3, `__fastcall(ecx = rec)`) | | |
| `movement_fix` | 0x433B7FEA | `ecx = cmd`, `dl = movetype`, `xmm0..2 = old angles`, stack: bool, bool; ret 8 | |
| `cmd_normalize_clamp` | 0x4332B266 | `__fastcall(ecx = cmd, dl = flag)` | |
| `pred_scope_begin` | 0x433697EE | `__thiscall(ecx = S (0x58 bytes), player, cmd)`, ret 8; returns S | |
| `pred_suppress_flags_on/off` | 0x433858CD / 0x433E79F2 | `__fastcall`, no args | |
| SetHost / SetupMove / ProcessMovement / FinishMove / SetHost(0) | call sites 0x433D445A / 0x433D449A / 0x433D44AD / 0x433D44ED / 0x433D4527 | spoofed via 0x433E533F, except ProcessMovement (`call [eax+4]`) | IMoveHelper 1, IPrediction 20, IGameMovement 1, IPrediction 21. VMT-hooking these interfaces from the loader catches skeet's calls |
| UpdateAccuracyPenalty | call site 0x433D4696 | spoofed | weapon slot 484 |
| `pred_scope_end` | 0x433E2143 | `__fastcall(ecx = S)` | |
| post-prediction shoot position | `pred_compute_shoot_pos` 0x433B5BC4 | `ecx = ctx`, `edx = player`, stack: cmd; ret 4 | |
| `modify_eye_position` | 0x433DF6A6 | `__fastcall(ecx = matrix3x4*, edx = float* eye_z)` | |
| prediction finish | 0x433D4DE5 `byteflag_restore` 0x4341873D | `__fastcall(ecx = rec)` | |
| post-prediction feature passes | 0x433D4E12 (slot 3), 0x433D4E3F (slot 4), 0x433D4F5D (5), 0x433D538A (6), 0x433D542B (7), 0x433D568B (8) | `ecx = feature`, `edx = &ctx`, args (player, cmd), ret 8 | feature slots 3..8 |
| G1 restore | 0x433D585B | `globals_backup_restore` | |
| `feature_register` | 0x43345EBC | `__thiscall(ecx = feature)` | |
| `physics_simulate_hook` | 0x433EB3F4 | `__thiscall(ecx = player)`, no args | C_CSPlayer slot 155 (0x26C) |
| `tick_cb_register` | 0x4341CEE4 | `__thiscall(ecx = callback)` | |
| `netfix_store_post` | 0x43382703 | `__fastcall(ecx = iface, edx = player, [esp+4] = cmd)` | tick-callback slot 1 |
| `hook_slot230_firsttime_gate` | 0x4331E412 | `__thiscall(ecx = obj)`, no args: calls the original only when `pred->m_bIsFirstTimePredicted` | C_CSPlayer slot 230 (0x398): the muzzle-flash / shell-eject particle dispatch (`ProcessMuzzleFlashEvent`-like). It gets the active weapon and the view model, then calls DispatchParticleEffect for weapon slots 0x754/0x768 (muzzle) and 0x75C/0x76C (eject). skeet plays it only on the first prediction |
| `shot_miss_analyze` | 0x433866BD | `__thiscall(ecx = shot list owner, shot, pos, dir)`, ret 0xC | |
| `fire_bullets_te_handler` | 0x433C7A41 | `__fastcall(ecx = obj+0x18, edx = C_TEFireBullets*)` | slot 0 of skeet interface vtable 0x434727C8 |
| `netfix_restore` / `netfix_store` | 0x4332BBA4 / 0x433B265C | `__fastcall(ecx = iface, edx = player, [esp+4] = cmd)` | slots 0 / 3 of skeet interface vtable 0x43470924 |
| `local_anim_update` | 0x433F54D5 (via 0x43326621 / 0x4339FB7D) | `ecx = anim ctx`, stack: player, cmd, sendpacket*, bool | feature #1 slot 6 |

RunCommand: **hooked indirectly through `C_CSPlayer::PhysicsSimulate` (slot 155)** at 0x433EB3F4 (see the
RunCommand section). No IPrediction 19 / 20 / 21 or IGameMovement hooks exist: all 82 VMT original-call
trampolines were decoded (`pred/hooks2.txt`). Slot-1 trampolines exist (0x43320493, 0x43383CFA, 0x433E94C1, 0x433FD450),
but their bodies are entity / netvar hooks, not movement. Other notable
trampolines: slot 24 at hook 0x433FD2C4 (`if (0x433D5BCF(arg)) return 1; else orig(arg)`), slot 22 at
0x43416B45 (?).

## Netvar compression fix / per-command snapshot (feature #8)

Feature #8 (ctor 0x4347F944, createmove vtable `+8 0x43470200`: slot 1 0x4334BB84, slot 6
0x433E2400) decrypts "m_flVelocityModifier" and "m_flThirdpersonRecoil". It allocates:
- `obj+0x68`: a 150 x 12-byte ring (R8 `m_flPostponeFireReadyTime` per command);
- `obj+0x6C`: a 150 x 0x90 ring of **per-command predicted netvar snapshots**.

Its `+0x10` interface (vtable 0x43470924) has slot 0 `netfix_restore` 0x4332BBA4 and slot 3
`netfix_store` 0x433B265C. Both are `__fastcall(ecx = iface, edx = player, [esp+4] = cmd-like
struct)`. No direct caller was found; they are dispatched through skeet's interface lists.

```
netfix_restore / the first half of netfix_store (player, cmd):
    e = ring[(cmd#-1) % 150]; require e.cmd == cmd#-1
    if e.tickbase == player.m_nTickBase || (e.flags & 8) || |realtime - obj.t| <= 0.2:
        m_viewPunchAngle    = e.view_punch  if every |diff| <= 1/32 (0.03125)
        m_aimPunchAngle     = e.aim_punch   if every |diff| <= 1/32
        m_aimPunchAngleVel  = e.punch_vel   if every |diff| <= 1/32
        m_vecViewOffset.z   = e.view_z      if |diff| <= 0.25
        float 0x2F33C681 = e+0x3C if it differs from a quantised value (sub_433FD134)
        int 0xB5A66556 = (e.flags >> 4) & 7;  0xFB7E3404 +4 / +8 = e+0x50 / +0x54
        float[3] 0x317EEDE checked against -1/1024
    restore only (0x4332BBA4): if !(flags & 8) && byte(0x43FA575) == byte(0x334B460C):
        m_vecPreviouslyPredictedOrigin = m_vecNetworkOrigin if |diff|^2 < 4096
        R8: m_flPostponeFireReadyTime = ring68[(cmd#-1) % 150]
netfix_store (after the restore half) writes ring[cmd# % 150]:
    +0 cmd#, +4 tickbase, +8 view punch, +0x14 aim punch, +0x20 punch vel,
    +0x2C clamped view_z, +0x30 m_vecNetworkOrigin, +0x3C f(0x2F33C681),
    +0x40 / +0x44 / +0x4C misc player fields, +0x50 m_flThirdpersonRecoil, +0x54 / +0x58 (0xFB7E3404),
    weapon: +0x5C handle, +0x60 m_iClip1, +0x64 f(0x176A381), +0x48 m_flRecoilIndex, +0x68 f(0xD2563274),
    +0x6C f(0x15335AAC), grenade (type 9): +0x70 / +0x71 bytes, +0x74 dword
```

This is the aimpunch / viewoffset compression fix. **There is no fall-velocity rounding.**

## No-prediction path (observer / noclip / frozen): 0x43326621 -> 0x433F54D5

`0x43326621(ecx = player, edx = cmd, &sendpacket, 1)` calls
`local_anim_update` 0x433F54D5(anim_ctx = dword_434759B4, player, cmd, sendpacket,
is_last_cmd = anim_ctx.cmd_ring[cmd# % 150] == cmd#). It is the same per-command local animation
update that the normal path runs from feature #1 slot 6 (0x4339FB7D -> 0x433F54D5). A third caller
is 0x4335B669 (rage / DT extra commands, `choked++`).
It only runs when the ragebot or AA is on (otherwise it marks the anim record `= NaN`), and does
the following:
- `m_flThirdpersonRecoil = aimpunch.x * weapon_recoil_scale` (also saved to `ring76[cmd%150]+0xC`);
- copies the animstate (0x348 bytes) into a 1340-byte per-command anim record (`anim_ctx+0x3C`);
- sets `curtime = adj_tickbase * interval`, where `adj_tickbase` is the player tickbase passed
  through every entry of `dword_43475AB0..B4` (vfunc 2(cmd#, tickbase) -> tickbase). These are the
  tickbase correction hooks for shifted ticks used by the exploit features;
- on the last command of a packet: anim-layer / activity fixes (0x434011C8, 0x433B1A8F(4, 985),
  layer +0xE0) and the animstate update (0x433800F5).

So in that path there is no movement prediction at all, only the G2 time setup
(frametime, curtime = tickbase * interval, in_prediction = 1) and the animation update.

## Verification against client.dll

The local `csgo/bin/client.dll` (same legacy build) was checked through RTTI
(`.?AVC_CSPlayer@@` vtable 0x10BFCBCC, `C_BasePlayer` 0x10B9E0A4, `C_WeaponCSBaseGun` 0x10C89EA0,
`CPrediction` 0x10BE11FC; `pred/rtti.py`, `pred/cl2.py`):
- player 289 = `C_BasePlayer::CreateMove`: ret 8; vehicle handle `+0x3300`; `weapon->CreateMove`
  (`+0x520`); `FL_FROZEN` keeps `m_vecOldViewAngles` (`+0x3430`); `engine->SetViewAngles` (`+0x4C`);
  returns 1.
- player 340 = UpdateCollisionBounds; player 230 = muzzle-flash / eject particles.
- weapon 435 / 436 / 443 / 453 / 455 / 461 / 462: as in the vfunc table above.
- `CPrediction::FinishMove` (slot 21) writes `+0x138` (m_vecNetworkOrigin) and `+0x35B8`
  (m_vecPreviouslyPredictedOrigin).
- Datamap offsets: m_zoomLevel 0x33E0, m_vecPreviouslyPredictedOrigin 0x35B8.
- engine.dll `CEngineClient`: slot 12 GetLocalPlayer, 19 SetViewAngles, 82 IsPlayingDemo,
  93 IsHLTV, 205 returns clientstate `+0x4D3C` = **`command_ack`** (GetLastAcknowledgedCommand). Proof: engine's
  `CL_PreprocessEntities` (0x100D7760) runs prediction when `lastoutgoingcommand (+0x4D2C) == +0x4D3C`, then calls
  `PreEntityPacketReceived(+0x4D3C - last_command_ack (+0x4D34), m_nCurrentSequence (+0x11C),
  server_tick (+0x16C) - +0x4D38)`. The field is reset to -1 on connect.

## RunCommand: PhysicsSimulate hook and the tick-callback list

**`physics_simulate_hook` 0x433EB3F4**. It hooks `C_CSPlayer::PhysicsSimulate` (player vtable slot 155, 0x26C; client.dll
0x1020E2B0: simulation-tick check against `globals->tickcount`, `MoveHelper->SetHost`, `IPrediction::RunCommand(player,
&m_CommandContext.cmd, movehelper)`). It is `__thiscall(player)` with no args and is in the CRC range. Its original is
called through the trampoline at 0x433EB616 / 0x433EB66F.

```
ctx = &player.m_CommandContext (0x5DF1A4BC: +0 needsprocessing, +4 CUserCmd, +0x68 command_number)
if !player.m_bIsLocalPlayer (0xD070684C) || !ctx.needsprocessing || player.byte(0x9D920E35)
   || player.m_nSimulationTick (0xA249061A) == globals->tickcount || IsPlayingDemo || IsHLTV:
    return orig()
if ctx.cmd.tick_count == FLT_MAX:                      // skeet-made "skip" command
    for cb in tick_cbs: cb->slot3(edx = player, ctx)
    m_nSimulationTick = tickcount; ctx.needsprocessing = 0; return     // never reaches RunCommand
for cb in tick_cbs:           cb->slot0(edx = player, &ctx.cmd)       // pre-RunCommand
for cb in tick_cbs:           m_nTickBase = cb->slot2(edx = ctx.command_number, m_nTickBase)   // shifted-tick tickbase fix
if ctx.cmd.buttons & 0x801:   save m_bWaitForNoAttack (0x53E7C7D2); set it to 0
orig()                                                  // engine RunCommand runs here
restore m_bWaitForNoAttack
for cb in reverse(tick_cbs):  cb->slot1(edx = player, &ctx.cmd)       // post-RunCommand
m_flThirdpersonRecoil = m_aimPunchAngle.x * weapon_recoil_scale
```

The DT path (0x4335B4F0) fills `m_CommandContext` itself: needsprocessing = 1, cmd copy, command_number. It sets
`m_nSimulationTick = -1`, sets the `0x434683D0` flag, and calls `player->PhysicsSimulate()` (slot 155) through
`spoofed_call`. That runs the engine RunCommand, including this hook, for extra shifted commands.

`tick_cbs` (0x43475AB0) is filled by `tick_cb_register` 0x4341CEE4 from the ctors of features #1 (anim),
#3, #4 (exploits), #8 (netfix), #10 and #21. Callback interface: slot 0 pre(player, cmd*), slot 1 post(player, cmd*),
slot 2 `tickbase(cmd#, tickbase) -> tickbase` (identity 0x433E9F3B by default), slot 3 skip(player, ctx*).
`local_anim_update` also uses slot 2 to compute its curtime.

**Netfix dispatch (answers "which stage calls it").** Feature #8's `+0x10` object is a tick callback (vtable
0x43470924):
- slot 0 `netfix_restore` 0x4332BBA4 runs **before RunCommand**. It applies the compression fix from the snapshot of
  command `cmd#-1` (`[esp+4]` is the `CUserCmd*`, `+4` command_number).
- slot 1 `netfix_store_post` 0x43382703 runs **after RunCommand** and writes the snapshot for `cmd#`.
- slot 3 `netfix_store` 0x433B265C runs for FLT_MAX skip commands (`[esp+4]` is `&m_CommandContext`, so `+8` is
  the command_number). It restores, then stores.

## Netfix field names

| key | field | evidence |
|---|---|---|
| `0x2F33C681` | `m_flStamina` | Restored only when the networked value equals `quantize(snapshot, 14 bits, 0..100)` (`sub_433FD134(ecx = 14, xmm1 = 0, xmm2 = 100.0)`), the server's SendPropFloat encoding of stamina. The datamap entry m_flStamina is at 0x103D8 |
| `0xB5A66556` | `m_iMoveState` | small int (snapshot keeps 3 bits). Feature #8 decrypts the string "m_iMoveState" (0x4347FD30) next to the other names it snapshots |
| `0xFB7E3404` | `m_flDuckSpeed` | Duck integration elsewhere is `duck_amount += interval * k * f(0xFB7E3404)`, capped at 1 (0x43320C40, 0x4339F643), and fake duck requires it to be >= 6. Datamap m_flDuckSpeed 0x2FC0. The netfix copies the two dwords after it (0x2FC4 / 0x2FC8, not in any datamap) |
| `0x317EEDE` | vec3 snapped to 0 when a component equals exactly -1/1024 | It is never snapshotted, only zero-snapped, which matches the quantisation residue of a zero component. Most likely `m_vecBaseVelocity` (?) |
| `0x53E7C7D2` | `m_bWaitForNoAttack` | cleared during RunCommand of an attacking command; "m_bWaitForNoAttack" is decrypted in feature #8 |

## Features 17 and 21

- **#17** (ctor 0x434845D0, registers `obj+8`): vtable 0x4346F5B0, slot 0 0x4332CDEA (caches engine view angles),
  slot 4 0x43399A38 (66 KB createmove using `rage_is_valid_target`, `get_spread_offset`, latency and IN_ATTACK).
  It is the legit aimbot / triggerbot (?). Other subobjects: `+0` 0x4346FA04, `+0x10` 0x434704B4.
- **#21** (ctor 0x43486C40, registers `obj+0x18`): vtable 0x4346F048, slots 0 / 1 (0x433FA91C / 0x433AFBCC) record
  `(cmd#, value)` per command in a 150-entry ring. Its `obj+8` (vtable 0x4346F0D4) is a tick callback (pre 0x4332EFD2,
  post 0x43367D42, skip 0x4332B1EB). It tracks the view models (`m_hViewModel[2]`, 0x71DCEE42; skips EF_NODRAW ones) and
  their animation time across RunCommand, gated by option `byte_4346A328`: a **viewmodel animation fix** for
  predicted / shifted ticks.

## Uncertain / left

(`0x434683D0`, `0x43467C58` and the two prediction ConVars were confirmed by reading a live csgo.exe; see the globals table.)

- `0x317EEDE` = `m_vecBaseVelocity` (confirmed live: decodes to player+0x120, the datamap offset of
  m_vecBaseVelocity). Player byte `0xD070684C` = `C_BasePlayer::m_bIsLocalPlayer` (confirmed live: decodes to
  player+0x3634, which is neither a datamap field nor a networked prop (it sits between m_ubEFNoInterpParity 0x35E8
  and m_hPostProcessCtrl 0x37B8); it is 1 on the local player and 0 on bots, and client.dll reads it as a byte 84
  times, i.e. the inlined `IsLocalPlayer()`). So the PhysicsSimulate hook only acts on the local player. The two dwords after m_flDuckSpeed are unnamed.
- No `StartTrackPredictionErrors` / `FinishTrackPredictionErrors` call and no fall-velocity rounding exist.

## Animstate Update hook

TL;DR: **skeet does not hook `CCSGOPlayerAnimState::Update`** (client.dll RVA 0x43E9E0). It calls
the raw client address through `g_pfnAnimStateUpdate` (0x434693F0), which our own loader fills
(`skeet.cpp:552` / `:714`: `client + 0x43E9E0`). There is no trampoline, no detour installer and no
allow-gate on Update. The only animation hooks are VMT hooks on the player (slot 222, slot 224 called
through the hook record, slot 22 (?)).

### Evidence

- `0x434693F0` has 2 xrefs, both in `animstate_update_wrap` (read and `call [0x434693F0]`). The byte
  pattern of `client+0x43E9E0` from the dump session (`E0 E9 61 28`, client at 0x281E0000) occurs only
  there. No other global holds Update or a trampoline to it.
- If a skeet detour existed, skeet's own wrapper would enter it on every call (it calls the patched
  address). No such hook function exists; `g_in_skeet_anim_update` (the only "inside skeet's update" flag)
  is read only by the slot-222 hook below.
- On-disk client.dll: the sig `55 8B EC 83 E4 F8 83 EC 18 56 57 8B F9 F3 0F 11 54 24` matches once, at
  RVA 0x43E9E0. **Why it is missing in memory is not explained by skeet's code (static).** Possible
  causes: another module patched it, or the read ran on a different client image. Dump
  `client+0x43E9E0` (18 bytes) at runtime to confirm. Either way, madrillasense does not need the sig:
  use `*(void**)0x434693F0` (the pointer skeet uses) or `GetModuleHandleA("client.dll") + 0x43E9E0`.
- (?) The VM blob (0x4354xxxx) was not checked for runtime client patches; `ctx.h` holds no
  `0x2861E9xx` value.

### Update entry (client.dll 1.38.8.1, from disk)

```
// __vectorcall: ecx = animstate, xmm1 = yaw, xmm2 = pitch, [esp+4] = bForce, retn 4
Update(as, yaw, pitch, bForce):
    if (!as->player(+0x60) || !(player->vfunc_0x270() /*IsAlive-like*/ || player[+0x9AE1])) return
    if (!CacheSequences(as) /*0x444770*/) return
    pitch = normalize(pitch + player[+0x119EC] /*m_flThirdpersonRecoil*/)
    if (as+0x6C == globals->curtime || as+0x70 == globals->framecount) return     // bForce not used here
    s_bEnableInvalidateBoneCache(client 0xDAC0D0) = 0
    as+0x74 = max(curtime - as+0x6C, 0)        // so +0x6C = curtime - interval gives dt = interval
    as+0x78 = normalize(yaw) ...
    ...
    s_bEnableInvalidateBoneCache = 1          // 0x43EE8D
```

### `animstate_update_wrap` 0x433A0F80 (was `sub_433A0F80`)

```
// ecx = animstate, xmm1 = PITCH, xmm2 = YAW (swapped vs Update); no stack args; plain retn.
// clobbers eax, edx, xmm0..xmm3; eax = garbage (treat as void)
void animstate_update_wrap(CCSGOPlayerAnimState* as /*ecx*/, float pitch /*xmm1*/, float yaw /*xmm2*/)
{
    if (!g_pfnAnimStateUpdate /*0x434693F0*/) return;
    as->last_update_frame /*+0x70*/ = globals->framecount - 1;
    if (as->last_update_time /*+0x6C*/ == globals->curtime)
        as->last_update_time = globals->curtime - globals->interval_per_tick;
    g_pfnAnimStateUpdate(as, /*xmm1*/ yaw, /*xmm2*/ pitch, /*bForce*/ 1);   // edx = 0, xmm0 = 0
    if (g_pbEnableInvalidateBoneCache /*0x43467B24*/)
        *g_pbEnableInvalidateBoneCache = 0;
}
```

- It sets no curtime / frametime / allow flag itself. The callers set `g_in_skeet_anim_update` and
  swap player fields.
- `g_pbEnableInvalidateBoneCache` (0x43467B24) is a `uint8_t*` resolved at runtime by the VM (the dump
  holds a placeholder). (?) It is most likely `C_BaseAnimating::s_bEnableInvalidateBoneCache` (client
  RVA 0xDAC0D0): Update clears that byte on entry and sets it on exit, and skeet clears it again after
  every update it runs (wrapper, 0x433F8725, 0x4340C97D, 0x4340EB6C, 0x43415029, and hook 0x43416B44).
- Callers: 0x4331F17B (`sub_4331EE04`), 0x43322EE6, 0x433472EB (`aa_fake_animstate_update`, on the
  copy at `A+0x1D8`, with `player->m_PlayerAnimState` pointed at that copy), 0x433F6F69
  (`local_anim_update`, a copy with `g_in_skeet_anim_update = 1`), 0x43414C5A (`sub_434104F3`). All of
  them pass `xmm1 = angles.x` (pitch) and `xmm2 = angles.y` (yaw).

**It is safe for an outside caller**: no hidden state, and no re-entrancy concerns beyond Update itself.
It needs `ecx` = a valid animstate whose `+0x60` player is alive.

### How skeet runs the real local update (`local_anim_update` 0x433F54D5, site 0x433F8667..0x433F8738)

```
off_recoil = *0x43468FEC ^ *0x4346A3C4 ^ 0xA2A8247F   // m_flThirdpersonRecoil (Update adds it to pitch)
off_cmd    = *0x43468FD0 ^ *0x43467C70 ^ 0xF58E6118   // m_pCurrentCommand
off_as     = *0x43467F4C ^ *0x4346A8B0 ^ 0x3D52A1A7   // m_PlayerAnimState (0x9960)

save recoil;  player[off_recoil] = g_local_thirdperson_recoil (0x43476B40, = aimpunch.x * recoil_scale)
save cmdptr;  player[off_cmd]    = cmd
as = player[off_as]
if (as && as->last_update_time == curtime) as->last_update_time = curtime - interval
g_in_skeet_anim_update (0x43475BD3) = 1
player->UpdateClientSideAnimation()            // vslot 224 (0x380), original through the hook record
g_in_skeet_anim_update = 0
*g_pbEnableInvalidateBoneCache = 0
restore cmdptr, recoil
```

The **previous note that 0x433800F5 is "the animstate update" is wrong**: 0x433800F5 is a
**move-state fix**. It derives `m_iMoveState`-like 0 / 1 / 2 from the cmd buttons (IN_SPEED 0x20000,
mask 0x1618 = FORWARD | BACK | MOVELEFT | MOVERIGHT | RUN) and writes it to the player field
`*0x43468EE4 ^ *0x4346853C ^ 0x52899DF3`.

### The only hook that cares about `g_in_skeet_anim_update`: player vslot 222 (0x378), hook 0x43341FA7

```
// thiscall(player, a, b), ret 8. client calls slot 222 from the animstate code (return address client+0x4413A0)
if (g_in_skeet_anim_update && retaddr == client+0x4413A0 /*0x434688C4*/) {
    cmd = player->m_pCurrentCommand; as = player->m_PlayerAnimState
    if (cmd && as && anim_ctx(0x434759B4)) {
        derive forward / back / left / right from cmd->buttons (+0x30) and the velocity direction in the
        animstate's frame (as+0xE0/E4/E8, as+0xF8 speed); write player byte
        [*0x434679CC ^ *0x43467164 ^ 0x00A5BD68]           // strafing flag (?)
    }
}
return orig_slot222(player, a, b)
```

So when the flag is 0 (an outside call), Update runs fully vanilla. With the flag at 1 and
`m_pCurrentCommand = cmd`, you get skeet's strafe fix as well.

`hook_slot22_clear_invalidate_flag` 0x43416B44: a slot-22 hook. When the return address equals
`*0x43467DE8` (a runtime value), it clears `*g_pbEnableInvalidateBoneCache`, then calls the original.
(?) The object and the call site are unknown. It is not related to Update.

### SetupBones / ModifyEyePosition vs re-running `pred_compute_shoot_pos`

`pred_compute_shoot_pos` 0x433B5BC4:
- it invalidates the bone cache fields itself;
- it builds bones with **skeet's own rebuilt setup** `sub_43388720` (via 0x433F8EEA, mask 0x300; it
  reads poses, layers and abs angles from the player);
- it applies **skeet's own `modify_eye_position` copy** 0x433DF6A6.

It does not go through the game's SetupBones / ModifyEyePosition vfuncs, so no skeet or game VMT hook on
those can interfere. Re-running it after a manual Update sees the new poses and layers, and the new
`as+0x109` / `as+0xA4` (need_mod), which is the point. Side effects it leaves: `ctx.flags |= 0x20`,
`ctx+0xDC..E4` eye, `ctx+0x84`, the player bone cache fields / bone array. The createmove tail already
restores the bone array when `flags & 0x20`.

### Recommendation for madrillasense (`RebuildShootPosition`)

Drop the sig. Use skeet's wrapper (it does the +0x70 / +0x6C setup and passes bForce = 1). Optionally
replicate the skeet extras.

```cpp
// ecx = animstate, edx unused, xmm0 unused, xmm1 = PITCH, xmm2 = YAW. No stack args, callee "cleans" 0.
using WrapFn = void(__vectorcall*)(void* animstate, void* edx, float xmm0, float pitch, float yaw);
constexpr std::uintptr_t animstate_update_wrap = 0x433A0F80u;

auto* p_inv = *reinterpret_cast<std::uint8_t**>(0x43467B24u);   // s_bEnableInvalidateBoneCache (?)
const std::uint8_t inv_backup = p_inv ? *p_inv : 0;

At<float>(animstate, 0x6C) = curtime - interval;   // exactly one tick; the wrapper sets +0x70 itself
// optional, skeet parity: m_pCurrentCommand = cmd, m_flThirdpersonRecoil = *(float*)0x43476B40,
//                         *(uint8_t*)0x43475BD3 = 1 (strafe fix); restore all after the call
reinterpret_cast<WrapFn>(animstate_update_wrap)(animstate, nullptr, 0.f, cmd_pitch, cmd_yaw);
if (p_inv) *p_inv = inv_backup;
reinterpret_cast<ShootPosFn>(0x433B5BC4u)(ws, player, cmd);
// restore animstate / layers / poses / bone cache as before
```

Equivalent direct call, without the wrapper: `UpdateFn upd = *(UpdateFn*)0x434693F0;` (or
`client + 0x43E9E0`), and `upd(as, nullptr, 0.f, yaw, pitch, (void*)1)`. This is the existing
`UpdateFn` (xmm1 = yaw, xmm2 = pitch, 1 stack arg). You must then set `+0x70 != framecount` yourself,
as the current code does with 0.

Notes:
- Update adds `m_flThirdpersonRecoil` to the pitch. skeet sets it to `aimpunch.x * weapon_recoil_scale`
  in `local_anim_update`, so it is normally already current.
- Wrapper xmm order is **pitch, yaw**. Update's is **yaw, pitch**. Mixing them up silently swaps angles.
- The wrapper is in the CRC range, but calling it is fine (only patching is not).

## Final sendpacket after fake lag

Question: madrillasense's choke hold (`ApplyHold`: `*ws->sendpacket = false`, `g_move_flags &= ~0x200` after rage slot 4,
fake lag slot 4 and fake lag slot 6) still lets the packet go out on a mid-choke ragebot shot (choke 11 of 14, DT / hide
shots off). What writes the send flag after fake lag slot 6, and where can BL be forced?

Static only (live IDA, `skeet.bin.i64`). The post-slot-6 functions are undefined in the IDB (junk after
`test reg,reg / jnz`); they were followed with `rehelp.flow` and defined as code. "(?)" marks guesses.

### Answer in short

- **Nothing in skeet sets the flag back to 1 after fake lag slot 6.** The last forced send is at 0x433D52BF, between
  the slot 5 pass and the slot 6 pass. Every later reader only reads `*ws->sendpacket`. The finalize copies `sp_local`
  into BL unchanged in every branch.
- So when `ApplyHold` really runs in fake lag slot 6 for that command, `player_createmove_hook_entry` returns BL = 0.
  If the packet still goes out, the hold was **not applied on that command**. It was not armed, or one of
  `ApplyHold`'s guards failed. Something after skeet's hook is not the cause: skeet hooks nothing else in the
  CreateMove chain (see "Outside the hook").
- The robust fix is a wrapper on skeet's player VMT slot 289 that forces BL = 0 after skeet returns. Keep the in-skeet
  `ApplyHold` as well, so skeet's own bookkeeping also sees a choke (recipe below).

### Order within one command, from fake lag slot 6 to the return

`ctx` = `ws` = `esp+0x58` in `player_createmove_hook`. `sp_local` = byte `esp+0x1A` (`ctx+8` = `&sp_local`, set at
0x433D34BD). `sp` = `esp+0x40` = the entry's pushed EBX copy (`sp[0]` = BL, `sp[1]` = BH).

| # | where | what | writes the send flag? |
|---|---|---|---|
| 0 | slot 4 / slot 5 / 0x433D4F24 / 0x433D4F71 / **0x433D52BF** | all **before** slot 6 (rage 0x43355E8D, fake lag, exploit slot 5 0x4336663F, `if !*sp && choked >= ctx+0xFC: *sp = 1`) | yes, but before slot 6 |
| 1 | slot 6 pass 0x433D5368..0x433D539C, order #1 0x4339FB7D, #7 0x4331E7AC, #8 0x433E2400, #9 0x43323284, #10 `lua_run_command_dispatch` 0x4339F05D, #13 0x4335CBFB, #19 0x433E3C96, #24 0x4339EC1B, **#26 `fakelag_on_shot` 0x433A0EFE**, #28 `aa_fake_animstate_update` 0x433470E4 | `fakelag_on_shot` (shot command only, same can-fire tests as AA): `FL(this)+0x7C = *last_outgoing; g_move_flags = (f & ~0x400) \| 0x200`. It does **not** write `*send`. #28 only reads `*send` (it returns when it is 0) | no (after #26) |
| 2 | 0x433D53A5 | `if *sp`: `0x43476414 = cmd.viewangles` (last sent angles), `angles_normalize_inplace` 0x433E9160, ring `0x43476450[i % 150] = {i, 0x4340C3FA()}` for `i` in `last_out+1 .. cmd#` | no (reads) |
| 3 | slot 7 pass 0x433D541B..0x433D5439: #1 0x43406B4B, #4 `exploit_shift_execute` 0x43359E37, #5 0x433B22CB, #14 0x43386E3E, #20 0x4339C567 | #1 reads `*send`. #4 **returns immediately when `*ws->sendpacket == 0`** (0x43359E51). Only when it is already 1 and DT is armed (`E+0x14 & 9 == 9`, shift > 0) does it run the shifted commands and write `*send = 1` (0x4335B735) and `g_move_flags = (f & ~0x400) \| 0x200`. Otherwise, with hide shots (`E+0xF4 == 2`) and the last shot in `(last_out, cmd#]`, it sets ws flag 0x10000000. #5 / #14 / #20 have no send writes (#14 sets `this+0x24 = 1` on a fire command) | never 0 -> 1 |
| 4 | 0x433D543F `store_last_sent_view` 0x4341999F (`ecx = &ctx`, cmd) | `if tick_count != FLT_MAX && *ctx.sendpacket: 0x4347A4F0 = cmd.viewangles; 0x4347A4F8 = 0` | no (reads) |
| 5 | 0x433D5444..0x433D566A | `cmd.mousedx / mousedy` (+0x44 / +0x46) rebuilt from the angle delta | no |
| 6 | slot 8 pass 0x433D5681: #13 0x433B76DE | pushes a 0x1F4-byte ws snapshot into a 16-entry ring at `obj+0x151C` | no |
| 7 | 0x433D569F..0x433D575C | `ctx.flags & 0x20`: bone cache invalidation, copy the saved bones back | no |
| 8 | 0x433D585B | `globals_backup_restore(&G1)`; `cmd+0x4C = cmd.viewangles`, `cmd+0x58 = cmd.buttons` | no |
| 9 | 0x433D5860 | `cmp [esp+20h], 97h; jnz 0x433D5888` is an opaque predicate (the player pointer is never 0x97). The bytes after it are junk | |
| 10 | **finalize 0x433D5888..0x433D594D** | see below | `*sp = sp_local` |
| 11 | 0x433D594F.. | `g_move_flags &= ~0x20`, restore the bone counters, `retn 8` (**callee** cleans; the Hook points table's "caller cleans 8" is wrong) | no |

The slot-6..8 functions were also scanned for `ws` flag 0x1000, `obj+0x178`, `0x434759C4` and `0x434759CC`. Only #4 slot 7
reads `0x434759C4` (the hide shots flag above). Nothing keyed to "shot this tick" runs after slot 6, except the
reads in rows 2 to 4.

### Finalize (0x433D5888)

```
al = sp_local; cl = sp[0]                 // sp[0] = engine BL, possibly forced to 1 at hook start (0x433D306E)
if al == cl:            goto out          // sp[0] already holds the value
if al != 0:             sp[0] = 1; goto out
// skeet turned an engine "send" into a choke
if !sp[1] || !rage_enabled(byte_43467224) || !byte_4346754C (IDB name g_cfg_antiaim_correction; also gates
   fire_bullets_te_handler) || !engine->IsInGame() (vslot 26) || is_valve_ds_q() 0x433240A6 || !(nci = GetNetChannelInfo()):
    sp[0] = 0; goto out
ring_43475BE0[nci->m_nOutSequenceNr(+0x18) % 150] = { out_seq, *g_p_last_outgoing_cmd }
nci->SendDatagram(NULL)                   // vslot 46 (0xB8), spoofed; through skeet's own hook 0x433204DC
nci->m_nChokedPackets(+0x2C)--; nci->m_nOutSequenceNr(+0x18)--
sp[0] = 0
out: return
```

- It **never re-sends and never undoes a false.** BL always ends as `sp_local`.
- The SendDatagram branch is an empty **keep-alive datagram**: no `clc_Move`, clientstate `chokedcommands` is not
  touched, and the netchan counters are rolled back so the engine's following `SetChoked()` keeps the numbering. The
  ring maps that datagram's sequence to the last real command, for `seq_to_last_outgoing_lookup` 0x4339C502. The
  SendDatagram hook 0x433204DC calls it on its return value. That hook otherwise only saves and restores
  `m_nInSequenceNr` (+0x1C) around the original (fake latency) and calls 0x433B15CE first.
- `sp[1]` (BH) is another CL_Move flag. At hook start (0x433D300D) skeet does `if sp[1] && !sp[0] && 0 <
  [*0x43468E44 + 0x108] - nci->vfunc2() < 0.25 * interval: sp[0] = 1`, so BH is probably `bFinalTick`, and
  +0x108 is the next command time (?).
- If madrillasense forces BL = 0 **after** skeet returned `sp_local = 1`, this branch did not run (al == 1). The
  engine then does a plain `SetChoked()`, the same as any choke when byte_4346754C is off. **No netchan fix is
  needed.**

### Where gamesense `cmd.allow_send_packet` is applied

`lua_setup_command_dispatch` 0x43347D5C (`ecx = cmd`, `edx = &angles`, stack `bool* sp_local`, ret 4) is called by
**feature #10 slot 2** 0x433E41AD. That is in the pre-prediction pass, before rage #13, movement #25 and fake lag #26.
DT shift execution 0x4335B0BC also calls it for shifted commands. The Lua cmd struct is at `*0x43479300`:

| off | field | in | out (only if the Lua changed it) |
|---|---|---|---|
| +0x00 | chokedcommands | `**0x434757DC` | |
| +0x1C | **allow_send_packet** | `*sp_local != 0` | `*sp_local = value` |
| +0x1D | (?) | 0 | `g_move_flags \|= 0x80000` |
| +0x30 | (?) `no_choke`-like | `(g_move_flags & 0x600) != 0` | `g_move_flags` bits 9..10 = value (1 = 0x200 "send") |
| +0x31 / +0x32 / +0x33 | (?) | `g_move_flags` bit 3 / bit 18 / 0 | bit 3 / bit 18 / `\|= 0x100000` |

So `allow_send_packet = false` is a single write into `sp_local` at slot 2, and later code can override it. The rage
force-send, fake lag, exploits, the `choked >= limit` checks and #28 slot 2 (`*sp = 0` when choked == 0, 0x4339F5D1)
all run after it. It does not override anything, and it is not re-applied. Feature #10 slot 6 0x4339F05D is gamesense
`run_command`: `ws->choked` and `cmd#` only, read-only.

### Outside the hook

- The player CreateMove slot (289) is skeet's only hook in the CreateMove chain. The other decoded VMT hooks with
  CreateMove-like slots are not CreateMove: slot 24 0x433FD2C4 takes one argument, and slot 22 0x43416B44 takes none.
- `0x434757DC` is clientstate `chokedcommands` (`cmd# = *last_out + *choked + 1`, 0x43401984). Nothing in skeet stores
  to it, except the DT shift `inc` (0x4335B65A). The keep-alive datagram does not reset it, so the Lua's
  `cmd.chokedcommands == 0` really means CL_Move sent the packet.
- madrillasense hooks nothing else in that chain.

### Skeet's player VMT and the slot-289 entry

- The replacement VMT is **built at runtime** (VM-protected init). No code or data in the image holds 0x4334F53D, or
  the other player hook entries 0x433EB3F4 / 0x43341FA7 / 0x433D18B0. Find it at runtime: `vt = *(void***)local_player`
  while skeet is active, with `vt[289] == (void*)0x4334F53D`. `vt[-2]` is skeet's hook record, and `record+8` holds the
  original client.dll vtable (`orig_CreateMove = ((void**)record[2])[289]`). Whether the table is per object (rebuilt
  when the local player entity changes) or shared is unknown (?), and so is whether skeet re-checks the slot (?).
  Swap it lazily and re-check every command.
- The easiest place is inside `RageHook` / `FakelagHook`: the slot 3..8 stack arguments are `(player, cmd)`
  (`push edi(cmd); push esi(player)`), so `local` is the player whose `vt[289]` is the entry being executed.
- Entry `player_createmove_hook_entry` 0x4334F53D: `__thiscall(ecx = C_BasePlayer*, float sample_time, CUserCmd* cmd)`,
  `ret 8`, returns `bool` in AL. It does `push ebp; mov ebp,esp; push ebx; mov edx,esp; push cmd; push time; call
  0x433D2E40; pop ebx; mov esp,ebp; pop ebp; ret 8`. **BL in = engine bSendPacket, BL out = skeet's decision.** BH is
  read (`sp[1]`) but its value on return is the input value (the hook never writes `sp[1]`). All other registers follow
  the normal thiscall rules.

### Recommendation

1. **Wrapper on slot 289** (backstop, independent of skeet's internals). It calls skeet's entry with the original BL,
   then clears BL when this command is held:

```cpp
// skeet's local-player VMT slot 289 = player_createmove_hook_entry 0x4334F53D (BL in/out = bSendPacket)
constexpr std::size_t create_move_slot = 289;
constexpr std::uintptr_t skeet_create_move_entry = 0x4334F53Du;
void* original_create_move = nullptr;
std::int32_t bl_hold_cmd = -1; // command_number whose packet must stay choked, set where the hold is armed

bool __fastcall ForceChoke(const std::uint8_t* cmd) noexcept // MSVC keeps ebx
{
    return *reinterpret_cast<const std::int32_t*>(cmd + 4) == bl_hold_cmd;
}

__declspec(naked) void PlayerCreateMoveWrap() noexcept
{
    __asm {
        push    dword ptr [esp + 8]                  // cmd
        push    dword ptr [esp + 8]                  // sample_time
        call    dword ptr [original_create_move]     // ecx = player; reads / writes BL; ret 8
        push    eax                                  // CreateMove's bool
        mov     ecx, [esp + 0Ch]                     // cmd
        call    ForceChoke
        test    al, al
        jz      keep
        xor     bl, bl                               // bSendPacket = false
    keep:
        pop     eax
        ret     8
    }
}

// from RageHook (local = player): swap once skeet has hooked this player's table
void WrapCreateMove(void* player) noexcept
{
    auto** vt = *reinterpret_cast<void***>(player);
    if (vt[create_move_slot] != reinterpret_cast<void*>(skeet_create_move_entry)) return; // ours already, or skeet not on it
    original_create_move = vt[create_move_slot];
    DWORD old{};
    if (!VirtualProtect(&vt[create_move_slot], sizeof(void*), PAGE_READWRITE, &old)) return;
    vt[create_move_slot] = reinterpret_cast<void*>(&PlayerCreateMoveWrap);
    VirtualProtect(&vt[create_move_slot], sizeof(void*), old, &old);
}
```

   - Arm it where `held_ws` / `held_cmd` are set (`bl_hold_cmd = held ? ws->cmd_number : -1`). The existing
     `max_held_choke` guard already limits it. Restore `vt[289] = 0x4334F53D` on unload, before the DLL goes away.
   - No netchan handling is needed (see the finalize). The cost of forcing BL outside skeet: if skeet had ended with
     `sp_local = 1`, the "sent" bookkeeping already ran for a command that is now choked. That bookkeeping is rows 2 to 4
     above, AA slot 6 fake animstate, and the #1 slot 6 local anim (no last-sent record restore). It is visual / anim
     state only (?).
2. **Keep `ApplyHold` in fake lag slot 6.** Statically it is already the last word inside skeet, so when it applies,
   the wrapper changes nothing and skeet's state stays consistent.
3. **Find out why the hold did not apply on that command**, because the static result says it cannot be overridden
   after slot 6. In the wrapper, log `held_cmd == cmd#` together with BL **as skeet returned it**:
   - BL = 1 while armed: `ApplyHold` in slot 6 did not write. One of its guards failed (`ws != held_ws`,
     `cmd_number`, `choked >= 14`).
   - Not armed on the shot command: the Lua's `hold_choke(holding)` was false on that tick, or
     `skeetsdk.rage_hold_choke` was missing when the script loaded. The Lua binds
     `skeetsdk_.rage_hold_choke or function() end` once. `RegisterLuaApi` returns early when `skeetsdk.new_tab`
     already exists, so a skeetsdk table left over from an older build never gets `rage_hold_choke`.
   - BL = 0 but `chokedcommands` is 0 on the next command: the engine sent the packet itself. Static RE cannot see
     that.
