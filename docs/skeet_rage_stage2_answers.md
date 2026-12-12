# skeet rage stage 2: answers (lag window, stopped spread, autowall damage, DT swap, sim calls, extrapolation)

Base 0x43310000. Everything was read in IDA through ida-pro-mcp. The IDA plugin listens on 127.0.0.1:13338, but
the Claude MCP config points at 13337, so the calls went to the same server over JSON-RPC.
IDB renames added: `get_lerp_time` 0x43320386, `cl_interp_amount` 0x4331E237, `nci_latency_in_plus_out` 0x4333600F,
`lagcomp_dead_tick` 0x4337F00E, `lagcomp_latest_tick` 0x4337EA43, `lagcomp_earliest_tick` 0x4339438E,
`lagcomp_select_records` 0x433AEBA8, `movement_sim_init` 0x433B0D5C, `movement_sim_tick` 0x433D7606,
`movement_sim_full_stop` 0x433CE0FE, `lagcomp_extrapolate_record` 0x43387BCE, `extrap_simulate_record` 0x43322B09,
`extrap_tick_count` 0x433F94AA, `fbd_scaled_damage` 0x433E9ECD, `weapon_accurate_speed` 0x433F0C03, `autowall` 0x43329D2B.

**Correction to skeet_rage_stage2.md:** 0x43367633 is not a latency getter. It is `fminf_nan(xmm0, xmm1)`, a NaN-aware
`fminf` (sign-aware min). Also, `ws+0x198` is the **lerp**, not the latency.

## 1. ws+0x198, the latency, and the lag window

**What writes ws+0x198.** In `player_createmove_hook`, `ws` = esp+0x58:
```
433D3717  call get_lerp_time        ; 0x43320386
433D3729  push eax                  ; esp -= 4
433D372A  movss [esp+1F4h], xmm0    ; = ws+0x198
```
```
cl_interp_amount 0x4331E237 = fmaxf(cvarA, cvarB / cvarC)   // three ConVar::GetFloat reads (+0x2C ^ this), i.e.
                                                            // max(cl_interp, cl_interp_ratio / cl_updaterate) (?)
get_lerp_time    0x43320386 = fmaxf(*(float*)0x43469254, cl_interp_amount())   // 0x43469254 = 0.015625, set at 0x43320941
```
So ws+0x198 is the **lerp in seconds**, with no latency in it. The same value is written into the DT-rebuilt ws at
0x43323xxx (sub_434104F3 copies are a different struct).

**The latency** is the global `dword_43476928` (seconds). It is written at 0x43320558 and 0x433CFACC (netchannel hooks):
```
nci_latency_in_plus_out 0x4333600F: nci = engine->GetNetChannelInfo() (vfunc 78, +312);
    return nci ? nci->GetLatency(0) + nci->GetLatency(1) : 0        // vfunc 9 (+36), FLOW_OUTGOING + FLOW_INCOMING
```
Hex-Rays const-folds it to `+ 0.0` because it is 0 in the dump. The disassembly shows the `addss xmm0, dword_43476928`.

**The window**, from `lagcomp_select_records` 0x433AEBA8 (ecx = ws, edx = ?, [esp+4] = ring R+0x5D4,
[esp+8] = out tick vector, [esp+C] = ?):
```
now      = *curtime (*0x43467EB8)          // = ws.tickbase * ivl inside the hook (G1), = ws+0x1D8 * ivl after a DT swap
unlag    = *(int*)0x43468230 * 0.001f      // int slider in ms, 200 in the dump (UI 0x4348BD2D: 200..1000, "ms") (?), sv_maxunlag stand-in
lat      = fminf(ws+0x198 + g_rtt_43476928, unlag)                   // lerp + out + in latency, clamped
earliest = max( ceil((now - lat - 0.2f) / ivl) + 1,  dead )          // 0.2 = dword_4346F868
latest   = min( floor((now - lat + 0.2f) / ivl) - 1, ws+0x144 + ws+0x18C )
dead     = (int)( (float)(int)((ws+0xD4 + ws+0x18C) * ivl - unlag) / ivl + 0.5f )   // lagcomp_dead_tick 0x4337F00E
```
- The ceil and floor are done with cvtss2si plus a compare fix-up (0x433AEC5A..0x433AECA6), so they are exact.
- `dead` truncates **seconds** to int, like the server's `int deadtime = curtime - sv_maxunlag`.
- Walk newest -> oldest. Stop at a teleport (`dist^2 > 4096`) or at `rec.sim_tick (+0x4C) < earliest`, and skip
  `rec.sim_tick > latest`. If `cl_lagcompensation` is off (`lagcomp_is_active` 0x43383E62 false), only the newest
  record's tick is output.
- `ws+0xD4` = `server_tick_est (0x4340C3FA) + avg_latency_ticks (0x43385D57)`. In the hook it is stored at
  433D36F7 `[esp+12Ch]`, in the DT ws at 0x433239C9. It is the server's tick on arrival.
- `ws+0x14C` = avg_latency_ticks.
- `ws+0x144` = `ws+0xD4 + ConVar(0x43468528).GetInt()` (`+0x30 ^ this`, 433D3710 / 0x433239F4). This is the
  upper bound for a usercmd tick, i.e. `sv_max_usercmd_future_ticks` (?) (the cvar name is not decrypted).
- `ws+0x18C` = 0, or 1 in DT mode 1 when sending (rage 0x4334FB29).
- "now" is `*curtime`, which equals `tickbase * ivl` because the hook sets curtime from m_nTickBase. The DT checks
  in rage use `ws+0xC8 * ivl` / `ws+0x1D8 * ivl` directly.
- If no record is valid and the newest one is blocked only by `dead`, the function predicts the player's next update
  from their choke pattern (the same logic as `extrap_tick_count`). That is the extrapolation trigger inside selection (?).

**For the rebuild:** `lat = min(ws->lerp + nci->GetLatency(0) + nci->GetLatency(1), 0.2f)` (or read the float at
0x43476928); `now = *curtime`; `latest` cap = `ws+0x144 + ws+0x18C` (not tickbase); `dead` from `ws+0xD4 + ws+0x18C`
with int-second truncation; ceil / floor as above. rage_aimbot.cpp ValidRecords currently uses `ws->latency` (lerp
only), caps at tickbase, and rounds differently.

## 2. Stopped spread and "min inaccuracy"

**The stopped table.** In `rage_final_hitchance` 0x4341B4C2 (ecx = obj+8):
```
4341C661 test byte ptr [ecx+178h], 8 ; eax = 0xD1C ; cmovnz eax, 0x111C ; table = this + eax
```
Both tables are built at 0x433500D9..0x433501F5 with `spread_offset 0x433ADB4F(ecx = item id, edx = ws+0xB0 mode,
xmm0 = spread, xmm1 = inaccuracy, xmm2 = ws+0x100 recoil index, stack: seed byte_4346FC50[i], bullet idx, bullets)`:
- now (this+0xD1C, i.e. `edi+0x1114-0x400`): inaccuracy = `ws+0xC4`, spread = `ws+0xD0`;
- stopped (this+0x111C): **inaccuracy = `ws+0x160 - ws+0xD0`**, spread = `ws+0xD0`.

`ws+0x160` = GetSpread + base inaccuracy (stand / crouch per weapon mode, or the alt values; see
skeet_prediction_re.md). So the stopped inaccuracy is the weapon-info stand / crouch inaccuracy. Flag 8 also skips the
teammate-in-cone block (0x4341B7A5, 0x4341BBCF) and the hitchance-failed bookkeeping (0x4341C85C).

**Min inaccuracy for g_move_flags 0x10** (rage_createmove 0x433572A1..0x43357319):
```
if (obj+0x170 & 0x40) && (ws.flags & 0x40000):
    min = (ws+0x7C & FL_DUCKING(2)) ? weapon->vfunc436(ws+0xB0)   // GetInaccuracyCrouch(mode), decoded 0x6D0
                                    : weapon->vfunc435(ws+0xB0)   // GetInaccuracyStand(mode),  decoded 0x6CC
    if fabsf(ws+0xC4 - min) < *(float*)0x434723EC: g_move_flags |= 0x10
```
**0x434723EC is the epsilon** (`0x38D1B717` = 1e-4), not the value. The value comes from the weapon vfunc. (Inside
`rage_final_hitchance` 0x4341C948 there is a separate "settled" test: `0 <= ws+0x108 - ws+0xC4 < 1e-4`.)

**For the rebuild:** the stopped table `inacc = ws->cone - ws->spread` is correct. For 0x10, compare `ws->inaccuracy`
against `weapon->GetInaccuracyStand/Crouch(ws->weapon_mode)` (vtable +0x6CC / +0x6D0), picked by `m_fFlags & 2`, with
eps 1e-4. Gate it on "hitchance failed this tick" and ws.flags 0x40000. `cone - spread` matches except with alt
inaccuracies (scoped / auto-scope).

## 3. Autowall damage

`autowall` 0x43329D2B `(ecx = local, edx = start*, [esp+4] = end*, [esp+8] = filter, [esp+C] = FireBulletData)`, retn 0Ch.
It returns `(int)dmg` and also stores `FBD+8 = dmg`.
- **Reached the point** (`dist_traveled >= dist_to_point`): `dmg = FBD.damage * pow(range_modifier, d/500)` after the
  penetration losses. This is **raw distance-attenuated damage, with no hitgroup and no armor.**
- It hit a player before the point. This happens only when `filter+0x18 & 0x40000000` (CONTENTS_HITBOX), and the
  ragebot's mask 0x0600400B never sets it. Then `dmg *= scale_damage_mult(hitgroup FBD+0x70)`.

Hitgroup scaling is done by the caller, `fbd_scaled_damage` 0x433E9ECD `(ecx = FBD, [esp+4] = player, [esp+8] =
hitgroup)`, retn 8:
```
return FBD.bullets(+0x24) * (int)(FBD.damage(+8) * scale_damage_mult(ecx = player, edx = hitgroup,
                                                                     xmm0 = FBD.armor_ratio(+0x1C), [esp+4] = item(+0xC)))
scale_damage_mult 0x4338A519: item 31 -> 1.0; m = {1,4,1,1.25,1,1,0.75,0.75,1...}[hg & 15];
                              if armored(player, hg) (0x433FC78E: m_ArmorValue > 0 && hg in {0,2,3,4,5}, or hg in {1,8} + helmet (?))
                                  m *= armor_ratio * 0.5
```
Skeet's armor model is simplified. It always uses x4 on the head, has no heavy-armor case, and does not cap the
reduction by the armor value. The filter's need-damage = `min_dmg / hg_mult` (0x433571E7).

**For the rebuild:** `bullets * floor(ScaleDamage(data.damage, ...))` on top of the autowall result is **correct, not
double counting**. The autowall value is unscaled. Our ScaleDamage (the game formula) is stricter than skeet's
`mult * armor_ratio/2` (it differs with heavy armor or low armor). To match skeet exactly, use its formula.

## 4. Double-tap tickbase swap

Flags in rage_createmove: `[esp+22h]` = R8 cocking, `[esp+98h]` = can fire (ws.flags 0x400 / 0x800), `[esp+83h]` =
fires next tick, `[esp+33h]` = "ready only on the shifted clock" = `item != 64 && ws.flags & 0x4000000`. That
flag is set by exploit slot 4 when DT is charged and m_flNextAttack / m_flNextPrimaryAttack fall inside the shifted
window. With `ws+0x1D4 == 2` (hide shots) can-fire is forced to 0 and only this path can fire (0x4334FBE1).

`win(tb) = fabsf(lat - (tb*ivl - t.tick(+0xB4)*ivl)) <= 0.2f`, with `lat` exactly as in section 1.

- **Swap A** (0x43354C93): not R8, not can-fire, not next-tick, and `[33h]`. Requires
  `t.tick <= 0 || win(ws+0x1D8)`. Then `ws.flags |= 0x400`, `ws+0xC8 = ws+0x1D8`, `*curtime = ws+0x1D8 * ivl`,
  swapped = 1, can-fire = 1.
- **Swap B** (0x43354E10): all of: item != 64, `ws+0x1D4 != 0`, `cl_lagcompensation`, `ws+0xC8 < ws+0x1D8`,
  `t.tick > 0`, `!win(ws+0xC8)`, `win(ws+0x1D8)`. Then `ws+0xC8 = ws+0x1D8`, `*curtime = ws+0x1D8 * ivl`, swapped = 1.
- On fire (0x43355E2E): if swapped, `ws.flags |= 0x20000000`. Exploit slot 5 then chokes instead of shifting.
- Restore (0x433576DA): `ws.flags` bit 0x400 comes back from the saved copy. If `ws+0xC8 != saved_tb (0x4334FA92)`
  and **no shot went out** (`!(obj+0x170 & 0x800)`): `ws+0xC8 = saved_tb`, `*curtime = saved_tb * ivl`. Nothing else
  is swapped.
- `ws+0x1D8` = `TIME_TO_TICKS(0.03) + server_tick_est + avg_latency_ticks` while an exploit is active, else the tickbase.

**cmd.tick_count** (0x433560C9):
```
if t.tick > 0:
    tc = t.tick + (int)(fmaxf(ws+0x198, 0.015625f) / ivl + 0.5f)     // lerp = ws+0x198 (no separate global)
    if tc <= ws+0x144 + ws+0x18C: cmd.tick_count = tc
```
`ws+0x144` = server tick on arrival + the future-ticks cvar (?) (section 1).

**For the rebuild:** evaluate the window at the current tickbase first. Swap to `ws+0x1D8` (tickbase and `*curtime`)
only when the record fails there and passes at `ws+0x1D8`, or when `ws.flags & 0x4000000` and the gun is not ready
now. Keep the swap if you fire, restore it otherwise. Gate tick_count with `ws+0x144 + ws+0x18C` and take lerp from
`ws+0x198`.

## 5. Movement sim calls (as used in the DT stop prediction 0x4335A3BE..0x4335A48C)

The rage "Early" copy (cfg bit 1) is in an anti-disassembly region (0x433563DC..0x43356C5D, not decoded) (?). The
exploit slot 7 copy is identical and readable:
```cpp
struct sim_state { uint8_t raw[0x120]; };  // 0x120 bytes (sub_433376C3's frame: v11[72]; tick writes up to +0x11F)
// +0x00 player, +0x04 origin, +0x10 velocity, +0x1C m_fFlags, +0x20 tickbase, +0x98 = 1.0, +0xFC.. cvars, +0x100 ivl

// movement_sim_init 0x433B0D5C: __thiscall, retn 0x24, returns ecx
//   ecx = state; [esp+4] player; [+8..+10] origin (3 floats by value); [+14..+1C] velocity (by value);
//   [+20] int m_fFlags; [+24] int tickbase
using sim_init_t = sim_state*(__thiscall*)(sim_state*, void* player, float ox, float oy, float oz,
                                           float vx, float vy, float vz, int flags, int tickbase);

// movement_sim_tick 0x433D7606: __thiscall, retn 8 (caller does not clean; [esp+0Ch] loop counter survives)
//   ecx = state; [esp+4] player; [esp+8] CUserCmd* (0x64 B, the move inputs read from cmd+0x24..)
using sim_tick_t = void(__thiscall*)(sim_state*, void* player, void* cmd);

// movement_sim_full_stop 0x433CE0FE: __fastcall, retn 8. ecx unused (caller passes ws), edx = player,
//   [esp+4] = cmd, [esp+8] = state. If state.flags & FL_ONGROUND:
//   full_stop 0x43388405(ecx = player, edx = cmd, xmm0..2 = state.velocity, [esp+4] = &cmd->viewangles)
using sim_stop_t = void(__fastcall*)(void* ws, void* player, void* cmd, sim_state* state);
```
Call pattern (DT copy; Early per the stage-2 doc uses the same inputs):
```
acc = weapon_accurate_speed(ecx = weapon)            // 0x433F0C03: (GetMaxSpeed() or 250) * 0.34 - 1, in xmm0
movement_sim_init(&s, player, ws+0x10C origin, ws+0x150 velocity, ws+0x7C flags, ws+0xC8 + 1)
for i in 0..13:
    if acc*acc >= s.vel.x^2 + s.vel.y^2: break
    cmd = copy of ws+0x14 (0x64 B)
    movement_sim_full_stop(ws, player, &cmd, &s)
    movement_sim_tick(&s, player, &cmd)
```
**For the rebuild:** these 3 can be called directly with the typedefs above, on the main thread, from createmove.
Allocate `alignas(16) uint8_t state[0x140]`. Init reads cvars and player netvars itself.

## 6. Extrapolation 0x43387BCE

**When.** In target setup (0x43351937 / 0x4335441B), when `lagcomp_is_active(ecx = ws, edx = player)` 0x43383E62
returns false:
- false when `cl_lagcompensation` == 0;
- otherwise, only for a player whose bit is set in the `ws+0x1EC` 64-bit mask (set at 0x43400354, a per-tick player
  set difference (?)): false when `round(R+0x110 / ivl) < R+0x168 - 1` and `R+0x1D4 > 1` and the ring is non-empty
  and that tick < newest.sim_tick. That is a player whose update is late / choking (R field names (?)).

The caller then does `target.tick (+0xB4) = target+0x13C` (= rec.sim_tick) and `target.flags |= 4`.

**Convention.** `int __fastcall-like (ecx = ws, edx = player, [esp+4] = lag_record_t* out (0x10A0, target+0xF0),
[esp+8] = u32* flags)`, retn 8.
1. `out = newest ring record` (memcpy 0x10A0) if `round(R+0x110/ivl) >= R+0x168-1 || >= newest.tick`; else
   `record_fill(ecx = out, edx = player)` from the live entity.
2. `n = extrap_tick_count(ecx = ws, edx = player, [esp+4] = &R->ring)` 0x433F94AA: the choke pattern of the last
   <= 10 record intervals, clamped to max_choke. It steps until the tick reaches `ws+0xD4 + ws+0x18C`, and returns 0
   if `|server_tick - tick| >= 128` or the newest has flag 0x200.
3. If `n > 0`: `extrap_simulate_record(edx = player, [esp+4] = R, [esp+8] = out, [esp+C] = n)` 0x43322B09, retn 0Ch.
   It returns n, or 0 when n > 32 / no animstate. It sets the entity from the record, runs movement_sim n ticks, and
   writes back `+0x4C += n`, `+0x08 += n`, origin +0x30, velocity +0x0C, flags +0x1C, maxs_z +0x18, duck +0x3C, +0x40,
   layers / poses. It clears flags `0x84` and restores the entity.
4. If anything changed: `*flags |= 0x20`; `0x4339C8E2(ecx = player, edx = out)` rebuilds the matrices; unless
   `*flags & 0x40`, `0x433FAC08` builds the desync variants; tail `0x43327659(ecx = ?, edx = player, out)`, whose
   return is the function's (?).

**For the rebuild:** call `lagcomp_extrapolate_record` directly on the main thread with skeet's ws, the player, an
`alignas(16)` 0x10A0 buffer and `uint32_t flags = 0`. Read `out.sim_tick` for `cmd.tick_count`. It needs skeet's
per-player state R (it fetches it itself) and a valid ws (+0xD4 / +0x18C / +0x1EC).
`extrap_simulate_record` 0x43322B09 alone does not rebuild the bones, so prefer 0x43387BCE.
