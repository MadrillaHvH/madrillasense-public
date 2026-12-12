# Fake chams / `aa_fake_animstate_update` RE

IDB: skeet.bin (ida-pro-mcp). `this` = A+8 in slot 6, so `[this+X]` = `A+(X+8)`. All offsets below are A-relative.
Encrypted player offsets were decoded live from csgo.exe (read_memory on the pointer + key globals).

## Summary

1. Slot 6 runs only on **sent** cmds with AA on (0x4346A740), Body yaw != 0 (0x434685B8) and a real animstate; no shot gate. `retn 8` confirmed.
2. It animates with **cmd->viewangles** (pitch, yaw) read at slot-6 time (after aa_createmove), overridden by `g_shot_angles_rec` on shot packets. No stored-angles global.
3. A+0x1D8 is **persistent** (re-seeded only on EF_NOINTERP, copy's player mismatch, and two (?) reset tests), one Update per sent packet, so dt = the whole choke.
4. Bones go to A+0x520; the only readers are the local fake chams (`sub_43369C23`, re-bases them to the current origin; hidden when fake feet are within 5 deg of real) and nothing else. A+0x258 (copy's feet yaw) is read by Opposite.
5. Minimal fix: wrap vtable entry 0x4346F2F8; on massive-fake sent packets set `cmd+0x10 = Y` (and 0x434685B8 non-zero if needed), call the original, restore. Safe except Opposite reads the fake copy (re-seed via `A+0x238 = 0` when leaving), shot packets ignore Y, and the chams draw also needs 0x434685B8 != 0 at render time.

## Q1. Gating (slot 6, 0x433470E4, `retn 8` confirmed at 0x433473FF)

Entry: `ecx` = A+8, `edx` = ws, `[ebp+8]` = local player, `[ebp+0Ch]` = CUserCmd*. Confirmed.

Returns early (does nothing) unless all of:
1. `byte 0x4346A740` != 0 (AA Enabled). confirmed
2. `dword 0x434685B8` != 0 (Body yaw combo). confirmed
3. `*(byte*)ws+8` != 0. `ws+8` = `&sp_local` (send flag), so **sent commands only**. confirmed
4. player != 0 (the `test esi,esi; jnz` is an opaque predicate followed by junk bytes). confirmed
5. `player->m_PlayerAnimState` (off `*0x43467F4C ^ *0x4346A8B0 ^ 0x3D52A1A7`) != 0. confirmed

Nothing else gates it: no shot test, no choke count, no "fake chams enabled" test before the Update. The only
optional part is the bone build (see Q4), gated by `*(byte*)[A+0x12C]` (a pointer to a bool cfg value).

## Q2. Angles passed to Update (`animstate_update_wrap` 0x433A0F80)

```
angles = cmd->viewangles (cmd+0x0C, +0x10, +0x14)          // 0x433472C9..0x433472D5
shot_angles_override_q(ecx = ws+0xAC (cmd#), edx = &angles)   // 0x433472D6
animstate_update_wrap(ecx = A+0x1D8, xmm1 = angles.pitch, xmm2 = angles.yaw)   // 0x433472EB
```
confirmed. It reads the cmd directly, no stored "sent angles" global. The override replaces pitch/yaw with
`g_shot_angles_rec(_prev)` when a recorded shot cmd# is in `(last_outgoing, cmd#]` and `g_nospread_off`.
Slot 6 runs in the slot-6 pass (order #28), i.e. **after** `aa_createmove` (slot 4) has written the final cmd yaw,
and before row 2/4 store the last sent angles.

Also around the Update (both restored afterwards at 0x433473E2..0x433473F8):
- `player->m_PlayerAnimState` = A+0x1D8 (old pointer saved);
- `player->m_flThirdpersonRecoil` (off `*0x43468FEC ^ *0x4346A3C4 ^ 0xA2A8247F`) = `g_local_thirdperson_recoil` 0x43476B40;
- `record_layers_poses` 0x4341D38E saves layers + poses before, `sub_4331ED0B` restores them after, then abs origin is
  restored through `dword_434688C8` (if set). So the real local layers / poses are untouched. confirmed
- `g_in_skeet_anim_update` is NOT set, so the Update is vanilla (no skeet strafe fix). likely (not set in this function)

## Q3. State of A+0x1D8: persistent, recopied only on reset conditions

The doc line "copy every sent packet" in skeet_antiaim_re.md is **wrong**. The copy at A+0x1D8 is persistent and only
advanced by one Update per sent packet. It is re-seeded from the real animstate (`memcpy(A+0x1D8, real_as, 0x348)`,
`memset(A+0x314, 0, 0x14)`, `A+0x1B4 = -1`, at 0x43347406..0x4334742B) only when any of:
- `player->m_fEffects` (decoded off **0xF0**) bit 3 = `EF_NOINTERP` (teleport / spawn). confirmed (offset decoded live)
- `byte player+0x35E9 != byte player+0x35E8` (decoded live). (?) meaning unknown, some "changed" pair
- `real_as->+0x6C` (last update time) == `float player+0x103C0` (decoded off 0x103C4, read at -4). (?) likely
  m_flSpawnTime, i.e. the real animstate was just reset
- `A+0x238` (copy's `+0x60` m_pBaseEntity) != player (first run / new local player). confirmed

dt seen by the Update: `animstate_update_wrap` only does `+0x70 framecount -= 1` and, if `+0x6C == curtime`,
`+0x6C -= interval`. Update then uses `curtime - copy+0x6C`. The copy's `+0x6C` is the curtime of the **previous sent
packet**, so **dt = the whole choke interval** (choked + 1 ticks), clamped by the game's Update itself. confirmed for
the persistence; the curtime value at slot 6 is whatever skeet's prediction left in globals (tickbase time). likely

## Q4. Output A+0x520 and its readers

Bone build (0x433472F0..0x433473C0), only when `*(byte*)[A+0x12C]`:
```
A+0x1B8 = player->GetAbsAngles()         // vfunc 0x2C, saved build-time abs angles
save eye angles (off *0x43467A60 ^ *0x43468BA4 ^ 0xC1B66EE8, +4); eye = 0x4347A4F0 (last sent view)
ok = sub_43388720(player, ..., out = A+0x520, A+0x1B0, mask 0xFFF00, time -1)   // skeet SetupBones rebuild
if ok: A+0x1B4 = ws+0xAC (cmd#)
restore eye angles
```
Reader: the local fake chams. In the player chams draw (`case 0x433E6E38` = return address of the material-update
call for chams slot `this+0x520` = local fake row, which is a **chams-object** offset, not A+0x520):
```
if chams+0x244 && 0x434685B8 && <player byte> && sub_43369C23(origin, &matrix)   // 0x433E6DDD..0x433E6E24
    draw the model with bone matrix = matrix (flags | 0x824)
```
`sub_43369C23` (A from `*0x43475940`, which holds A itself):
```
if !A || !A+0x1B0 (bone count) || |A+0x1B4 - *last_outgoing| > 16: return false
if dword_43475890 <= 0:
    d = normalize(A+0x258 (copy's goal feet yaw) - A+0x194)
    if |d| < 5 and |angles(0x43476414) - angles(0x4347A4F0)|^2 < 25: return false   // fake == real: hide
    copy A+0x520 bones, re-based to the current origin
else: rotate A+0x520 bones from the build abs angles (A+0x1B8) to the current transform
return true
```
confirmed (bones read at `esi+0x520` with esi = A, 0x4336A1E3 / 0x4336A2B3).

Notes on the chams path:
- The draw also tests `0x434685B8 != 0` (0x433E6DEA) and `chams+0x244` (local fake row on, likely). So with Body yaw
  Off at draw time, nothing is drawn even if A+0x520 is fresh. confirmed
- `A+0x194` = the **real** animstate goal feet yaw, written every cmd by AA slot 2 `aa_micromove_roll`
  (0x4339F45D: `A+0x194 = real_as+0x80`, when `*0x434757DC == 0`). confirmed. So the hide rule is
  "fake feet within 5 deg of real feet". `0x43476414` (row 2) and `0x4347A4F0` (row 4) are both the sent cmd's
  viewangles stored after slot 6, so the second test is almost always true (only slot 7 exploits change the cmd between).
- `dword_43475890`: picks re-base (<= 0) vs rotate (> 0) and enables the hide rule. (?) meaning unknown.
- A+0x12C (the bone-build gate pointer): not written in the ctor, set at runtime. (?) likely the local fake chams toggle.

Other readers of the copy (whole-binary scan for `+258h]`, `+520h]`, `+1B4h]`, `+1ACh]` non-stack operands):
- Opposite body yaw `aa_body_yaw_value` 0x43365848 / 0x4336586E (`esi` = A): `d = normalize(yaw - A+0x258)`,
  `if |d| > 5: A+0x1A0 = d > 0 ? -60 : 60`. confirmed. On a shot tick the mode is forced to Opposite (unless
  Static with offset 0), so this also runs for Jitter / Static users on shots.
- `sub_43369C23` (fake chams, above). confirmed
- No other hit belongs to A (the rest are the chams slot table `+0x520`, UI elements, other structs). likely

## Q5. Making the fake chams show a chosen yaw Y

Minimal method (wrap the slot itself, vtable entry **0x4346F2F8** = `0x4346F2E0 + 6*4`, currently 0x433470E4;
`__fastcall(void* ecx_this, ws_t* edx_ws, player, cmd)`, callee pops 8):
```
if (massive fake applied this packet && *ws->sendpacket) {
    float saved = cmd->viewangles.y;      // cmd+0x10
    int body = *(int*)0x434685B8;
    if (!body) *(int*)0x434685B8 = 1;     // only needed if Body yaw is 0 at this point
    cmd->viewangles.y = Y;                // e.g. last choked yaw = real + side*offset
    original_slot6(ecx, edx, player, cmd);
    cmd->viewangles.y = saved; *(int*)0x434685B8 = body;
} else original_slot6(...);
```
Why it works: slot 6 reads the yaw only from `cmd+0x10` (Q2), nothing else in slot 6 writes or keeps the cmd, and rows 2/4
(last sent angles) run after the slot, so they see the restored real yaw. The Update sets the player's abs angles to the
copy's feet yaw, and slot 6 stores `GetAbsAngles()` in A+0x1B8 right after, so the matrix in A+0x520 faces the fake feet
(clamped within max desync of Y), head toward Y. likely (abs-angle write is the game's Update, not traced here)

Caveats:
1. **Shot packets**: `shot_angles_override_q` overwrites pitch/yaw with the recorded shot angles, so Y is ignored on the
   packet carrying a shot (and every packet while the shot record is still newer than last_outgoing). confirmed
2. **Draw gate**: the chams draw itself needs `0x434685B8 != 0` at render time (0x433E6DEA). Since madrillasense parks
   Body yaw at 0 from setup_command until AaHook restores it, make sure it is the user's (non-zero) value outside
   createmove, or the fake chams vanish no matter what A+0x520 holds. confirmed
3. **Persistence**: A+0x1D8 is not re-seeded per packet (Q3). While Y is fed, the copy converges to the Y-driven
   state, which is what you want. When massive fake turns off, the copy keeps the fake feet and converges back only
   through Update's normal feet approach. To snap back, force a re-seed: `*(void**)(A+0x238) = nullptr` (copy's
   m_pBaseEntity != player -> memcpy from the real animstate on the next sent packet). confirmed (from the recopy test)
4. **Opposite body yaw is misled**: it picks its side from `yaw - A+0x258`. With a Y-driven copy it would choose the side
   relative to the fake. During massive fake you zero 0x434685B8 in aa_createmove, so `aa_body_yaw_value` should not
   run (?) (its callers were not traced; if it is called with mode 0 on a shot tick, the forced-Opposite rule would read
   the fake copy). After massive fake ends, use the re-seed in 3 so Opposite does not read a stale fake.
5. dt: one Update per sent packet with dt = the whole choke (Q3), same as stock skeet, so the feet approach per packet is
   the choke-length step. No extra overshoot from this change.
6. The hide rule hides the chams when fake feet are within 5 deg of the real feet (A+0x194). With a large offset this
   will not trigger.
