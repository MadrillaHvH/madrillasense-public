# primordial: local tickbase fix around DT / hide shots (RE + port)

Source: `primordial.bin.i64` (flat x86 image, base 0x40000000), static analysis in IDA only. Netvar `m_nTickBase` is the global `dword_40CCA134` (renamed `nv_m_nTickBase`, value 0x3440). The game build is CS:GO legacy, client.dll 1.38.8.1.
Reference C++ reconstruction: `primordial_tickbase_fix.cpp` (same folder). Supersedes `primordial_tickbase_notes.md`. See "Corrections to the notes" below.

## TL;DR

* primordial **does write `m_nTickBase`**. Every write goes through `nv_m_nTickBase` (`[netvar_global + player]`), so a scan for `[reg+3440h]` finds nothing.
* Every override is stored **per command** in a 150-slot ring (`0x40CE90D8`, index `command_number % 150`, 0x30-byte entries, `+0xC` tickbase, `+0x10` valid flag). The **RunCommand detour** (`0x402175E0`) and the CreateMove engine prediction (`0x401A8FC5`) then force `player->m_nTickBase = slot.tickbase` before the cmd runs. That is the whole "fix". Re-prediction then reproduces the server's tickbase for the shifted batch.
* **DT shot** (`0x401EBE30`, called as `(cmd, 6, false)` from `createmove_main 0x4048F9E9`): **shift = 6** (`min(6, avail)`), `tickbase -= shift` on the shot cmd **unconditionally**, `curtime = tickbase * interval`, stored in the slot. `0x401EA350` then chokes the shot and sends it together with the 6 shift cmds, so the server sees `sim = choked + 1 + 6` and (when it corrects) runs the shot at `ideal - sim + 1 + choked = ideal - shift`. In steady state `T == ideal`, so `T - shift` is the same value.
* **AdjustPlayerTimeBase emulation** (`0x401EA800` hide shots, `0x401EC040` DT variant): `tickbase = server_tick_estimate + corr - shift (+/-1)`, with `corr = TIME_TO_TICKS(clamp(sv_clockcorrection_msecs/1000, 0, 1))`. The previous `sim-1` cmds are back-filled with `tickbase - i`. Log strings: `"[1] correct tickbase from %i to %i | charge %i sim %i server tick %i %i"` and `"[2] correct tickbase from %i to %i | sim %i server tick %i %i"`.
* **Server tick estimate** `g_server_tick_estimate` (`0x4079E508`): `t = (lat_out + lat_in) / host_timescale / interval` (only `lat_out` while the fake-ping bind `dword_407A0528` is on); `if (t - floor(t) <= 0.3) t -= 1`; `estimate = (int)ceil(t) + cs->m_server_tick`; `estimate = m_server_tick` when `lat_out <= 1e-5`. The CRT thunks were resolved through the dump's IAT: `0x4052FF25 = floor`, `0x4052FEF5 = ceil`, `0x4052FF43 = roundf`. The convar hashes are FNV-1a 32: `0x4C1E593D host_timescale`, `0x31CB527 sv_clockcorrection_msecs`, `0x2437FE sv_maxusrcmdprocessticks`.
* **Can-fire** (`update_can_fire` `0x401A8600`) checks every attack time (next attack, next primary, burst, revolver) against `local_shifted_curtime(6)`. The **6 is the DT shot shift itself** (`dt_arm_shift_on_shot(cmd, 6, 0)`), so the weapon must be ready at the tick the server will run the shot. While `g_dt_shift_now > 0` (or the one-cmd latch `dword_4079E4D8`), can-fire is forced off and `IN_ATTACK` is stripped. That means no shot inside the shift cmds: the second shot comes on the next normal cmd.
* **Shift execution (DT)**: inside the CL_Move body, after the normal CreateMove, `0x401EA350` calls `CHLClient::CreateMove` (vfunc 22) `g_dt_shift_now` times. Before each call it runs `netchan->SetChoked(); ++cs->m_nChokedCommands`, and only the last call sends. Hide shots instead pad cmds in the `WriteUsercmdDeltaToBuffer` detour (`0x401EB7D0`) with filler cmds (`tick_count = INT_MAX`). RunCommand skips those and only `++tickbase` when the slot is not valid.

## Address table (renamed in the IDB)

| addr | name | role |
|---|---|---|
| `0x401A8AD0` | `local_curtime` | `tickbase * interval` |
| `0x401EA140` | `local_shifted_curtime(int req)` | curtime minus clamped shift (exact clamp below) |
| `0x401D2A40` | `max_shift_ticks` | 8 on Valve DS, else `sv_maxusrcmdprocessticks->GetInt()` when > 0 (hash `0x2437FE`, vfunc 13), else 16 |
| `0x4048A280` | `cmd_tickbase_slot(cmd_no)` | `&ring[cmd_no % 150]`, ring at `0x40CE90D8` |
| `0x402175E0` | `hk_run_command` | RunCommand detour (orig `dword_40CBF6B4`): applies the slot tickbase, skips INT_MAX filler cmds |
| `0x401A8F80..0x401A9073` | in `engine_prediction_run` | applies the slot tickbase before predicting, and `--tickbase` after when it was a preview run |
| `0x4048A2B0` | `cl_move_body` | CL_Move hook body: server tick estimate, `exploit_cl_move_tick`, real CreateMove, `exploit_run_shift_createmoves` |
| `0x401EAF00` | `exploit_cl_move_tick` | per-CL_Move DT/HS state machine (charge counter, target shift, reset on death/spawn) |
| `0x401EA350` | `exploit_run_shift_createmoves` | the DT shift loop (extra CreateMoves) |
| `0x401EB590` | `exploit_cmd_begin` | createmove start: `charged--`, pending tickbase add, strips attack bits during teleport |
| `0x401EBE30` | `dt_arm_shift_on_shot(cmd, req, no_sub)` | DT shot arm: `tickbase -= shift` |
| `0x401EC040` | `dt_arm_shift_server_tickbase(cmd)` | variant: tickbase from the server estimate |
| `0x401EA800` | `hs_correct_tickbase` | hide-shots `[1]` / `[2]` corrections |
| `0x401EB7D0` | `hs_write_usercmd_delta` | WriteUsercmdDeltaToBuffer body (detour `0x40216F30`) |
| `0x401EA080` | `shift_history_avg` | rounded average of the shift-history ring |
| `0x40CA0780` | `g_dt_target_shift` | `max_shift - 2` while DT/HS is armed and allowed, else 0 |
| `0x40CA0788` | `g_dt_charged_ticks` | `+1` per CL_Move (`0x401EB234`), `-1` per CreateMove (`0x401EB590`), clamped to `max_shift`. Skipped CreateMoves therefore charge it |
| `0x40CA0794` | `g_dt_shift_now` | ticks to shift in this CL_Move |
| `0x40CA08BC` / `0x40CA07B8[64]` / `0x40CA08B8` | `g_dt_last_shift` / `g_dt_shift_history` / index | -1 = none |
| `0x40CA08D4` | pending tickbase add | `choked - shift`, set by `hs_correct_tickbase` when `byte_40CA07B7`, applied in `exploit_cmd_begin` |
| `0x4079E508` / `0x4079E50C` | `g_server_tick_estimate` / `g_cs_server_tick` | estimate / `cs+0x16C` captured in a packet detour `0x40221200` |
| `0x103C0` (xor `0xB3B10984^0xB3B00A44`) | local float | compared against `dword_40CA08D8`. A change resets all DT state (uncertain: likely spawn time) |
| `cs+0x4D2C/0x4D30` (xor pairs, e.g. `0x5BA8820B^0x5BA8CF27`) | `last_outgoing_command` / `choked_commands` | |
| `cs+0x9C` -> vfunc 45 (`0xB4`) | `INetChannel::SetChoked` | |

## Cleaned pseudo-code

### local_shifted_curtime (0x401EA140), verified from disasm
```c
if (!dt && !hs) return local_curtime();
if (hs && g_dt_last_shift != -1) return local_curtime();
shift = (req != -1) ? req : g_dt_target_shift;
shift = min(shift, g_dt_charged_ticks);   // cmovl
shift = max(shift, 0);                    // cmovns
shift = min(shift, max_shift_ticks());    // cmovge
return shift ? (tickbase - shift) * interval : local_curtime();
```
All 4 callers pass 6: `update_can_fire 0x401A8726`, `local_build_cmd_bones 0x40485DEE`, `0x4019D2C0`, `0x4019DABA`.

### exploit_cl_move_tick (0x401EAF00), per CL_Move
```c
if (suspended || !local || !alive || local[0x103C0] != saved) { reset all DT state; history = -1; last_shift = -1; return; }
if (target_shift == 0 && !dt && !hs) shift_tick = 0;
if (recently disabled or sub_401D1FB0() or binds off) {
    if (charged == 0) { target_shift = 0; recharge_limit = max_shift - 1; }
    else teleport_flag = 1 ...;
} else if (charged < target_shift && !...) {
    if (!sub_401C6C50(1)) { target_shift = 0; ... }
} else if (sub_401C6C50(1)) {
    recharge_limit = 1;
    if (cs->choked <= 1) target_shift = max_shift - 2;
}
charged++;                                         // 0x401EB234
... HS: when ready, push (tickbase + 1) into vector 0x40CA08E8 and record history[idx] = target_shift
```

### dt_arm_shift_on_shot (0x401EBE30)
```c
avail = (last_shift == -1) ? charged : min(last_shift, shift_history_avg());
shift = clamp(min(req==-1 ? target_shift : req, avail), 0, max_shift);
shift_now = shift;  if (!shift) return;
shift_tick = tickcount;  no_sub = arg;
if (!no_sub) { tickbase -= shift; curtime = tickbase * interval; }
slot[cmd] = { tickbase, valid = true };
```

### dt_arm_shift_server_tickbase (0x401EC040)
```c
shift_now = clamped shift;  no_sub = 1;
if (last_shift == -1) {
    sim = min(max_shift, choked + 1);
    tickbase = server_tick_estimate + corr;  tickbase -= shift + sim;  tickbase += max(sim - 1, 0);   // ideal - shift - 1
    curtime = tickbase * interval;
}
slot[cmd] = { tickbase, true };  charged = 0;
```

### hs_correct_tickbase (0x401EA800)
```c
sim = min(max_shift, choked + 1);  ideal = server_tick_estimate + corr;
[1] (HS shifted last packet, not now): tickbase = ideal + 1 - sim + max(sim-1,0)          // = ideal
[2] (HS shifting now, not before):    tickbase = ideal - (shift + sim) + 1 + max(sim-1,0) // = ideal - shift
slot[cmd] = tickbase; curtime = tickbase*interval; for i in 1..sim-1: slot[cmd-i] = tickbase - i;
```

### hk_run_command (0x402175E0)
```c
e = slot[cmd->command_number % 150];
if (cmd->tick_count >= INT_MAX) { if (!e.valid) ++player->tickbase; return; }
if (e.valid) { player->tickbase = e.tickbase; curtime = tickbase * interval; }
original(...);
```

### Server tick estimate (0x4048A5A6..0x4048A700)
`ticks = (lat_out + lat_in) / interval`. If `ticks - floor(ticks) <= 0.3`, `ticks -= 1`. Then `estimate = (int)ticks + cs->m_server_tick`. If `GetLatency(0) <= 1e-5`, `estimate = cs->m_server_tick`.

## Server rule (for reference)
`CBasePlayer::AdjustPlayerTimeBase(sim)`: `corr = TIME_TO_TICKS(clamp(msecs/1000,0,1))`, `ideal = tickcount + corr`, `est = tickbase + sim`. If `est > ideal + corr || est < ideal - corr`, then `tickbase = ideal - sim + simTicksThisFrame`. Clock correction is applied twice (ideal and window) on purpose.
Shot index inside a `choked + 1 + shift` batch is `choked`, so `shot = ideal - sim + 1 + choked = ideal - shift`. primordial's HS `[2]` gives exactly `ideal - shift`. Its DT variant `0x401EC040` gives `ideal - shift - 1`. That variant has no `inc`, and its `sim` counts only `choked + 1` (shift excluded).

## Resolved / uncertain
**Resolved statically:**
* **Unconditional override (point 1).** Every DT-shot write is in `0x401EBE30` (`tickbase -= shift` + slot). There are 4 call sites in `createmove_main`:
  * DT shot `(cmd, 6, false)`
  * HS shot `(cmd, -1, true)`
  * teleport `(cmd, -1, true)`
  * discharge `0x401EC040`

  The only gates are `dt_ready` (`0x401EA2B0`: send_packet, `target > 0`, `charged >= target`, `sub_401EA250`, no teleport pending, and for HS `tickcount - shift_tick >= 16 && last_shift != -1`) and `attacking`. There is no window or "needs correction" check. Inferred, not traced: it still works because charging is only allowed while the ragebot has been idle for 0.35 s (`0x401C6C50`). By the time a shot arms, at least one normal cmd has been sent after the charge, so the server has already snapped the tickbase to `ideal`. The client sits at `T == ideal`, and `T + 7 > ideal + corr` (corr = 2 at 64 tick, 4 at 128 tick) forces the correction on the shot packet.
* **`0x401EC040` (point 2).** It writes the **current** cmd's slot. It is only reached when **not** attacking (discharge/teleport, `g_dt_no_tickbase_sub = 1`), so it never touches a shot cmd. Its packet is padded by `0x401EB7D0` to `max_shift + 1` new cmds with `INT_MAX` filler cmds (the server only does `++tickbase` for those), so the server's `simulation_ticks` is not `choked + 1 + shift`. The `-1` relative to `0x401EA800 [2]` comes from that different packet composition (no `inc` because the filler supplies it). It does not affect the shot formula.
* **Estimate rounding, CRT helpers and fake ping (point 3):** see the TL;DR.
* `local+0x103C0` = **`m_flSpawnTime`**. `player_time_since_spawn 0x4047F410` returns `[+0x268 (simtime)] - [+0x103C0]`. DT state resets when it changes, and DT needs more than 2 s since spawn.
* `sub_401C6C50` = **ragebot idle (recharge allowed)**: force bind `dword_407A64F0` active, or `realtime - last_target_time (0x4079E5E4) > 0.35`, or `(can_fire && realtime - last_scan_time (0x4079E5E0) > 0.5)`. The arg is ignored.
* **Fixed 6 in can-fire:** it equals the DT shot shift.

**Still uncertain:**
1. The exact `numnewcmds`/`numbackupcmds` the server sees for the discharge (`0x401EC040`) packet. That was not traced to the bit level in `0x401EB7D0`.
2. Ring slots are never invalidated in primordial (only the valid flag is set), so stale slots could be re-applied. Divinity checks `command_number`.
3. `sub_401EA250` (likely "weapon can shoot") was not decoded.

These can only be settled live; a plan is in the hand-back to the coordinator.

## Corrections to `primordial_tickbase_notes.md`
* "no direct writes to `m_nTickBase`": **wrong**. It is written in `0x401EBE30`, `0x401EC040`, `0x401EA800`, `0x401EB590`, `0x402175E0` and `engine_prediction_run`, all through `nv_m_nTickBase`.
* "the fix is a curtime correction, not a tickbase write": **wrong**. The curtime helper exists, but the actual fix is the per-command tickbase override applied in RunCommand.
* `max_shift_ticks`: `MEMORY[0x34]` is ConVar vfunc 13 `GetInt()`. It is **not** `GetInt()-2`. The `-2` is in `g_dt_target_shift = max_shift - 2`.
* `local_shifted_curtime`: HS does not always fall back. With HS on and `g_dt_last_shift == -1`, it still shifts. The clamp is `min(req, charged)` -> `max(0)` -> `min(max_shift)`.
* `dword_40CA0780` = target shift (`max-2`), `dword_40CA0788` = charged-tick counter. They are not "default shift / clamp bound".

## Ported to divinity
`C:\Users\user\Documents\!2018 stuff\divinity\divinity` (no commits):
* `features/combat/tickbase_fix.h/.cpp` (new, registered in `divinity_csgo.vcxproj` and `.filters` next to tickbase): `TickbaseFix g_tickbase_fix` with a 150-slot ring (`m_cmd`, `m_tickbase`).
  * `EstimateServerTick()` (anonymous namespace) = the primordial `0x4079E508` formula: floor/0.3/ceil, `host_timescale`, outgoing-only while `g_cl.m_fakelatency_amt > 0`, and `m_server_tick` when `lat_out <= 1e-5`.
  * `OnShot(shift)`: `sim = choked + 1 + shift`, `ideal = estimate + corr`, `est = tickbase - choked + sim`. When outside `ideal +/- corr`, `tickbase -= shift` (the primordial `0x401EBE30` value). It stores `[cmd % 150]`.
  * `Apply(player, cmd)`: in RunCommand, before the original, sets `m_nTickBase` from the slot when `command_number` matches.
  * `Reset()`: clears the ring.
* `features/combat/tickbase.cpp`: `OnCommand` calls `g_tickbase_fix.OnShot( shift_ticks )` when it arms the shift. `Reset` calls `g_tickbase_fix.Reset( )`. The DT logic is otherwise unchanged.
* `features/movement/prediction.cpp` `Hooks::RunCommand`: `g_tickbase_fix.Apply( player, cmd );` before the original call.
* **Kept divergence: the window check.** Primordial is unconditional because its charge gate guarantees a post-charge cmd. Divinity can arm the shift on the very first cmd after charging (`T ~ ideal - 14`, `est ~ ideal + 1`, inside the window, so the server does **not** correct). There the unconditional `-= shift` would be 14 ticks wrong. Whenever the server does correct, the check gives primordial's value.
* **Design difference, not ported:** primordial's DT shot shift is 6 and it never fires inside shift cmds. Divinity shifts 14 and lets the shift cmds run CreateMove normally. Divinity's `AGENTS.md`/`CODING_STANDARDS.md` forbid comments in AI-written source, so addresses and notes live here and in the reference `.cpp`.
* Not ported / follow-ups: HS, teleport/discharge, shifted can-fire (divinity's `ReadyBeforeShift` already checks readiness at `curtime - 14 ticks`). The lagcomp/LBY readers still use unshifted curtime (`lagcomp.cpp:274/813/1143`, `hvh.cpp:2073`, `movement.cpp:562`).

## DT state machine (ported to divinity, "dt is the teleport")
Scope: DT only. Hide shots and the `WriteUsercmdDeltaToBuffer` filler path are out of scope. The discharge path (`0x401EC040`) is part of DT on the same `double_tap` key.

### primordial, as reversed
* **Charge** (`exploit_cl_move_tick 0x401EAF00`): `charged++` on every CL_Move (`0x401EB234`) and `charged--` on every CreateMove (`0x401EB590`), clamped to `max_shift`. Only CL_Moves that create no cmd add net charge.
* **Target** (`0x40CA0780`):
  * `max_shift - 2` while DT is on and (`ragebot_idle_recharge_allowed 0x401C6C50` or the charge flags) and `choked <= 1`.
  * Reset to 0 while still charging if the ragebot is busy.
  * `recharge_limit (0x40CA07A8) = 1` while armed, `max - 1` otherwise.
* **Discharge trigger** (`byte_40CA07B2`): set when `charged > 0` and any of these holds:
  * the DT key is released
  * fake duck is active (`sub_401D1FB0`: key, MOVETYPE_WALK, on ground)
  * the weapon is not shootable (`sub_401EA250`: local, `sub_4047F4B0(local, allow_knife)` = gun with type 1..6 and clip >= 1 (zeus or knife only with the flag), active weapon)
* **dt_ready** (`0x401EA2B0`): `send_packet && target > 0 && charged >= target && sub_401EA250() && !discharge_pending`. The HS-only gate (`tickcount - shift_tick >= 16`) is not ported.
* **Shot** (`createmove_main 0x4048F9DD`): `dt_arm_shift_on_shot(cmd, 6, false)`. Shift is `clamp(min(6, charged), 0, max)`, `tickbase -= shift`, slot write, latch `dword_4079E4D8 = 1`. `0x401EA350` then chokes the shot and calls `CHLClient::CreateMove` `shift` times (with `SetChoked` and `++choked`), sending on the last one.
* **Discharge** (`0x4048FA48`): when not attacking, nothing is pending and `charged > 0`, `dt_arm_shift_server_tickbase` runs. Shift is `min(target, charged)`, then `charged = 0`. The slot gets `ideal - shift - 1` (primordial's packet is padded with filler cmds).
* **No shooting inside the shift** (`update_can_fire 0x401A89EF`): if `g_dt_shift_now > 0`, can_fire is off and `IN_ATTACK` is stripped. Otherwise, if the latch is > 0, it is decremented and the shot is blocked once.
* **Can-fire time:** `local_shifted_curtime(6)`, i.e. curtime minus `clamp(min(6, charged), 0, max)` ticks while the DT key is held.

### divinity port (`features/combat/tickbase.cpp/.h`, `core/client.cpp`, `sdk/gamerules.h`, `gui/tooltips.cpp`)
| primordial | divinity |
|---|---|
| `max_shift_ticks 0x401D2A40` | `Tickbase::MaxShift()`: Valve DS (new `C_CSGameRules::m_bIsValveDS()`, +0x7C) gives 8; else `sv_maxusrcmdprocessticks` if > 0, else 16 |
| charge ++/-- | the existing CL_Move skip (`ShouldSkipMove`): `m_charged = min(m_charged + 1, MaxShift())` per skipped CL_Move. The shot does `m_charged -= shift` (= the CreateMoves the shift loop runs) |
| target / recharge gate | `ShouldSkipMove`: `m_target = MaxShift() - 2` when `RechargeAllowed()` and `choked <= 1`, else `m_target = 0` while still charging |
| `0x401C6C50` | `RechargeAllowed()`: `realtime - m_last_target_time > 0.35`. `m_last_target_time` is stamped in `OnCommand` when `g_aimbot.m_aimplayer` or `g_cl.m_shot` |
| `dt_ready` | `Charged()`: `Armed()` (key, weapon, no fake duck), `m_target > 0`, `m_charged >= m_target`, more than 2 s since spawn (`simtime - m_flSpawnTime`). The shot also needs `choked == 0` (send_packet) |
| DT shot | `OnCommand`: `g_cl.m_shot && Charged()` gives shift = `clamp(min(6, charged), 0, MaxShift())`, `m_block_next_fire = true`, `Shift()` (`g_tickbase_fix.OnShot`). `RunShift` loops the original CL_Move. The shot cmd is choked and the last shift cmd sends |
| discharge | `OnCommand`: `!g_cl.m_shot && m_charged > 0 && !Armed()` gives shift = `min(m_target, m_charged)`, `m_charged = 0`, `Shift()` |
| can_fire block | `Client::DoMove`: `m_weapon_fire = CanFireWeapon() && !g_tickbase.BlocksFire()`. Fire is blocked while shifting or pending, and once more on the next cmd (the latch). The aimbot already strips `IN_ATTACK` when `!m_weapon_fire` |
| `local_shifted_curtime(6)` | `Tickbase::ShiftedCurtime()` used for every time compare in `Client::CanFireWeapon` |

Divergences and uncertain points:
1. **Discharge slot value:** primordial writes `ideal - shift - 1` because its discharge packet is padded with INT_MAX filler cmds. Without filler, divinity's packet is `choked + 1 + shift` real cmds, so `OnShot` uses the server rule (`T - shift` when the server corrects).
2. **Recharge gate:** only the 0.35 s "no target" branch is ported. The `can_fire && no scan for 0.5 s` branch and the force-recharge bind (`dword_407A64F0`) are not. Divinity's aimbot has no separate last-scan timestamp.
3. **Shift mechanism:** divinity keeps its loop of original `CL_Move` calls, which produces one CreateMove each, instead of primordial's direct `CHLClient::CreateMove` calls. These should be equivalent for the server packet but are untested in game.
4. Primordial lets a charged DT fire through the HS/"teleport while attacking" branch (`dt_arm_shift_on_shot(cmd, -1, true)`). That is HS-only and not ported.

## Close-out pass (points 1-4, fake lag slider, bugs A/B/C)

### 1. Discharge tickbase: the server rule is correct for divinity's packet
Divinity sends the discharge as `choked` earlier cmds, then the current cmd, then `shift` cmds. All of them are real, with no filler, so `sim = choked + 1 + shift`.
* `AdjustPlayerTimeBase` gives `est = tb_srv + sim`.
* If `est` is outside `ideal ± corr`, the first cmd is set to `ideal - sim + 1`.
* The current cmd is index `choked`, so it runs at `ideal - sim + 1 + choked = ideal - shift`.

Primordial's `ideal - shift - 1` only holds for its padded packet (INT_MAX fillers in `WriteUsercmdDeltaToBuffer`), which is out of scope. `TickbaseFix::OnShot` already stores `T - shift` exactly when the server corrects. No code change was needed and no filler is required.

### 2. Recharge gate: full `0x401C6C50` ported
Primordial's writers:
* `g_rage_last_target_time` (`0x4079E5E4`) is written when the ragebot finds a target:
  * `0x401C4234`: full scan, can fire.
  * `0x401C40FF`: quick best-candidate check `0x401E7690` while it cannot fire.
  * `0x401C2545`: secondary scan behind bind `dword_407A2568`.
* `g_rage_last_scan_time` (`0x4079E5E0`) is written on every ragebot tick that cannot fire (`0x401C410B`) and when a target has an aim point (`0x401C4319`).

Divinity mirrors these:
* `Aimbot::m_last_rage_target_time` and `m_last_rage_scan_time` are both set at "target selected".
* On the two cannot-fire early returns, `note_target_while_reloading` sets the scan time and runs `FindTarget( ..., on_ground = false, ... )`. Passing `on_ground = false` skips the early-stop side effect. If that finds a target, it sets the target time.
* `Tickbase::RechargeAllowed()` is `now - target > 0.35 || ( g_cl.m_weapon_fire && now - scan > 0.5 )`.

The force bind `dword_407A64F0` is not ported.

### 3. Shift mechanism: kept the original-CL_Move loop
The loop is equivalent on the wire because each original `CL_Move` call:
* calls `CHLClient::CreateMove` with `sequence = lastoutgoing + choked + 1`, which is what `0x401EA350` passes;
* chokes through the engine's own `m_NetChannel->SetChoked(); ++chokedcommands` whenever `*m_packet` is false. Divinity forces false on every cmd but the last shift cmd, which is primordial's `g_send_packet = (i == n-1)`;
* on the last cmd, runs `CL_SendMove` with `numnewcmds = choked + 1`.

Primordial bypasses the engine and calls the same vfunc with the same arguments.

### 4. charge_flag / recharge_limit
* `charge_flag` (`byte_40CA07B0`) is set while DT is disabled, fake ducking, or the weapon is unusable. It lets the target re-arm without waiting for ragebot idle, and is cleared once charged. Ported as `Tickbase::m_rearm`: set while `!Armed()`, it bypasses `RechargeAllowed()`, and is cleared when `m_target > 0 && m_charged >= m_target`.
* `recharge_limit` (`0x40CA07A8`) is only read in `0x401EB6D0` (the send hook). That hook pushes `(tickbase, choked + 1)` into the HS vector `0x40CA08DC`, so it is HS bookkeeping and was not ported.
* The teleport-while-attacking branch is dead: it needs `dt_ready()`, which requires `!byte_40CA07B2`, *and* `byte_40CA07B2`.

### Fake lag limit (dt)
* New slider `aimbot.double_tap_fake_lag`: range 0..9, default 1.
* While DT is held, `Tickbase::OnCommand` sends once `m_lag >= limit`. That runs after hvh's fakelag, so it caps it.
* Primordial has no separate DT cap. Its `fakelag_request` just chokes while a shift is pending and otherwise allows `choked < max_shift`. The default of 1 and max of 9 come from `choke + 1 + 6 <= sv_maxusrcmdprocessticks (16)`.
* `Shift()` clamps every shift to `MaxShift - choked - 1`.
* Charging only skips CL_Move when `choked <= 1`. The target is no longer zeroed just because `choked > 1`; only a busy ragebot zeroes it, as in primordial.
* `CL_MoveClamp = 60` only raises the engine's choke cap. Charging is CL_Move skipping, so it does not limit the charge. The limit is `MaxShift() - 2`.

### Bugs from in-game testing
* **A (can't shoot with DT) and C (stuck standing still with an uncharged DT):** both come from the same cause. `aimbot.cpp` refuses to fire on a cmd with `g_cl.m_lag == 0` (it chokes and returns), but `Tickbase::OnCommand` forced a send on every non-shot cmd while the key was held. So `m_lag` never reached 1, the aimbot never fired, and autostop kept the player pinned. Releasing the key or discharging stopped the forced sends, which is why that "fixed" it.
  * Fix: the choke-before-shot rule now skips when `g_tickbase.Armed()`, because the DT shift chokes the shot itself.
  * Fix: `ShiftedCurtime()` only shifts can-fire when `CanShiftShot()` (charged and a supported gun). This diverges from primordial, which shifts can-fire by `min(6, charged)` whenever the bind is on, so a partial charge never delays can-fire.
* **B (no charge with a knife):** `Armed()` no longer checks the weapon (key, alive, no fake duck). `CanShiftShot()` = `Charged() && WeaponSupportsShift()` gates the shot. Switching weapons no longer discharges; only key release or fake duck does. This diverges from primordial, where `sub_401EA250` false (knife without its flag) discharges.

### Live-debug plan (unchanged, not run)
`cl_showerror 2` first. Then x64dbg on `csgo.exe` with the divinity PDB, using logging breakpoints on `Tickbase::OnCommand`, `TickbaseFix::OnShot`, `TickbaseFix::Apply` and `Hooks::PostNetworkDataReceived`. Compare the stored shot tickbase with the networked `m_nTickBase` after the ack, minus the shift.

## Pass after the 18:24 build (DT misses, on-shot yaw, discharge jitter)
* **DT shots miss.** The record-validity check `0x4019D230` uses `local_shifted_curtime(6)` instead of `local_curtime()` whenever `dt_ready() && DT bind`, then checks `|correct - (curtime + a3*interval - simtime)| < 0.2`. The server runs the DT shot 6 ticks early, so its lag-comp `deltaTime` grows by 6 ticks. Divinity validated records against the unshifted tickbase and picked records the server rejects.
  * Ported: `Tickbase::ShotShiftTicks()` (`clamp(min(6, charged), 0, max)` when `CanShiftShot()`, else 0) is now subtracted from the tickbase in `LagRecord::valid`, `valid_interp` and the extrapolation `shot_time` (`lagcomp.cpp`). `ShiftedCurtime()` uses the same value.
* **On-shot yaw toward the target.** `Client::EndMove` feeds the local animation (`Hooks::EyeAngles` -> `m_sent_angles`) the angles of the *first* cmd in each choked batch (`last_choked_angles`). The aimbot's "choke one tick before shooting" rule (`aimbot.cpp`, `!g_cl.m_lag`) exists so that the shot cmd never leads a batch.
  * The previous pass disabled that rule while DT was armed. The shot cmd became the batch's first cmd and its aim yaw became the animated yaw.
  * Fix: the rule is restored. The real conflict (forced sends at `m_lag == 0`) is gone because the DT fake lag limit slider now has a minimum of 1: `OnCommand` only forces a send at `m_lag >= limit >= 1`. The DT batch is now [AA cmd, shot, 6 shift cmds], and the shift cmds run full AA because fire is blocked on them.
* **Discharge jitter.** The engine predicts all shift cmds in the next frame, and the predicted local player only interpolates across the last tick, so the camera jumps by `shift` ticks of movement. No smoothing could be found in primordial (its strings are encrypted; no `cl_smooth`/interp hits), so this is uncertain.
  * Divinity fix: in `Hooks::CalcView` for the local player, during the 0.2 s after `Tickbase::RunShift` (`m_last_shift_time`), the eye origin follows the previous frame's eye with `alpha = min(1, abs_frametime * 15)`. That is about 96% converged after 0.2 s at 144 fps; the residual snaps once.

## DT second shot (after the 19:32 build)
* **How primordial gets its second shot.** It never fires inside the shift: `update_can_fire` forces can_fire off while `g_dt_shift_now > 0`. It also blocks one more cmd through the latch `dword_4079E4D8`, and there is no second shift (`charged` drops 14 -> 8, below `target`, so `dt_ready` is false).
  * The second shot is a normal cmd once the gun is ready. It is early only because the first shot ran at `tickbase - 6`, so the follow-up comes 6 ticks sooner.
  * With the latch, a gun only fires twice in the burst if `cycle <= ~8 ticks` (rifles). Pistols, autos, the deagle and snipers just get a 6-tick head start.
* **Divinity root cause.** It matched that: a 6-tick set-back, fire blocked during the shift, plus the one-cmd latch. Guns slower than ~8 ticks never showed a second shot. This affected manual and aimbot fire alike.
* **Fix (divergence from primordial):**
  * The shot shift is now `min(charged, TIME_TO_TICKS(0.2) - 1, MaxShift - choked - 1)`, which is 12 ticks at 64 tick and 14 at 128.
  * The latch is removed.
  * The follow-up shot is ready `shift` ticks after a normal shot would be.
  * The cap of 12 keeps the shot's lag-comp `deltaTime` under `sv_maxunlag`'s 0.2 s window. `LagRecord::valid` subtracts the same shift, so it picks records that are older by `shift`.
  * Manual semi-auto guns (pistols, deagle) still need a re-press for the second shot; this is CS:GO's semi-auto rule.

## Shot latency pass
| delay source | before | after |
|---|---|---|
| choke-before-shot (`aimbot.cpp`, `!m_lag`) | +1 tick on every shot sent at `m_lag == 0` | +1 tick only when anti-aim is enabled (it only exists to hide the shot yaw from the first-cmd animation) |
| DT fire latch (`m_block_next_fire`) | +1 tick after every DT burst | removed |
| ShiftedCurtime can-fire | 6 ticks while DT is ready | `shift` ticks, only when the shot will actually shift (the server runs it that early, so this is required) |
| hvh max-choke send (`hvh.cpp`, `m_lag >= m_max_lag`) | +1 tick only at the choke cap | unchanged (the server would drop it) |
| autostop / hitchance / delay shot | accuracy gates and a user option | unchanged |
| "can't fire" recharge check | full `FindTarget` over all players every tick while cycling | `ScanPlayer` on the last selected target only, like primordial's single-candidate `0x401E7690` |

## Defensive DT / defensive AA

### What primordial has
* No defensive / LC-break path could be identified statically. Its strings are encrypted: `find_regex defens|break.?lc|lag.?comp|teleport` only hits `cl_lagcompensation`.
* The only filler-cmd writer is `hs_write_usercmd_delta 0x401EB7D0`, reached from the `WriteUsercmdDeltaToBuffer` detour `0x40216F30`.
  * The detour passes `caller_ebp - 0x58` as the `CCLCMsg_Move`, with `num_new_commands` at `+0x10`.
  * It writes the real cmds itself, then pads to `max_shift + 1` new cmds with copies of the newest cmd (forward/side/up zeroed) through `WriteUsercmd`.
  * This is the HS/discharge padding, not a per-tick defensive.
* So the divinity design below comes from the server source (`refs/csgo dump`), not from primordial.
* uncertain: primordial may hide a defensive behind the encrypted binds. Nothing in the reachable code toggles fillers per tick.

### Server facts used (csgo dump)
* `CCSPlayer::PlayerRunCommand` returns before `CPlayerMove::RunCommand` when `tick_count > tickcount + sv_max_usercmd_future_ticks` (8). Such a cmd:
  * does not move;
  * does not `++m_nTickBase`;
  * does not consume `m_flMovementTimeForUserCmdProcessingRemaining` (the sv_maxusrcmdprocessticks budget).
* It is still counted in `simulation_ticks` (`numcmds`) for `AdjustPlayerTimeBase`.
* So `k` such fillers appended after the real cmds give:
  * `est = T + choked + 1 + k`;
  * when that leaves `ideal +/- corr`, the first real cmd restarts at `ideal - sim + 1`, and the last real cmd runs at `ideal - k`.
  * Simulation time drops about `k` ticks below the previous record.
  * Server lag comp only adds a record when simtime is greater than the head, so those ticks are never recorded. That is broken LC.
* On the next normal packet, `est` is far below `ideal - corr`, so the server snaps forward to `ideal` and records normally again.
* A 1-tick shift cannot do this:
  * `est = ideal + 1` stays inside `ideal + corr`, where corr = 2 at 64 tick and 4 at 128 tick with the default `sv_clockcorrection_msecs 30`, so nothing is corrected.
  * Pairing it with a skipped CL_Move ("recharge 1") only halves the cmd rate, so the player walks at half speed.
* So "shift one, recharge one" is implemented per **packet**:
  * one packet carries the fillers (shift);
  * the next is a normal packet that lets the server snap the tickbase back (recharge);
  * repeat.
* The fillers never consume DT charge, so the charge stays topped up.

### Implementation (divinity)
* `CHLClient::WriteUsercmdDeltaToBuffer`:
  * **index 23**, matching the runtime layout that divinity already relies on (see "Runtime build" below).
  * Hooked in `core/hooks.cpp` (`CHLClient::WRITEUSERCMDDELTATOBUFFER`); the body is in `sdk/clientdll.cpp`.
* `WriteUsercmd`:
  * The pattern `55 8B EC 83 E4 F8 51 53 56 8B D9 8B 0D` is unique in the on-disk client.dll. The same pattern is used by `refs/kaaba` and `refs/newest-naphack-build`, which target the same old runtime build.
  * It is resolved in `CSGO::init` as `g_csgo.WriteUsercmd`. The hook falls back to the original call when it is missing.
  * It is called through the user's asm helper (ecx = buf, edx = to, push from, caller cleans the stack).
* Hook flow, only while `g_tickbase.m_defensive_ticks > 0`:
  1. Return true for every call with `from != -1`.
  2. On the first call, set `num_backup = 0` and `num_new = real + k` (`buf - 0x30` / `buf - 0x2C`).
  3. Write the real cmds `last - real + 1 .. last` through the original.
  4. Write `k` fillers: copies of the newest cmd with `command_number + i`, `tick_count + 200` and `buttons = 0`.
* `Tickbase::UpdateDefensive` runs at the end of `OnCommand`, after the packet decision:
  * The batch flag alternates on every sent packet. When the batch is defensive and `DefensiveAllowed()` holds, the send sets `k = min(m_target, MaxShift - choked - 1)`, so `choked + 1 + k <= MaxShift` (Valve DS 8).
  * `DefensiveAllowed() = Charged() && !m_shifting && m_shift_left == 0 && defensive key`. `Charged()` covers the DT key, fake duck, the discharge (`!Armed`) and spawn protection. Shot cmds are excluded too.
* Prediction (`TickbaseFix`): `ServerCorrects(est)` is the shared window check (`OnShot` now uses it, with the same result as before).
  * `OnDefensive(k)`: when the server corrects, it stores `first_tickbase - k` for the batch's first cmd (`cmd - choked`) and returns `k`.
  * `OnDefensiveRecover(k)`: on the next packet, when the server corrects, it stores `first_tickbase + k`.
  * A DT shot or shift packet clears the pending recover.
* Defensive AA: `HVH::DefensiveAngles()` runs right after `HVH::AntiAim()` in `Client::DoMove`.
  * It acts only when `Tickbase::LagCompBroken()` is true, i.e. the current cmd belongs to a defensive batch.
  * It skips attack, use, ladder, noclip, grenades, freeze time and round end.
  * Pitch: off / up (-89) / zero / random.
  * Yaw is an offset on the final AA yaw: off / flip 180 / left +90 / right -90 / jitter ±90 per tick / random.
  * The recover packets keep the normal AA, and those are the only ticks enemies can backtrack.
* Menu:
  * `aimbot.defensive` keybind (`defensive_double_tap`), under double tap.
  * `antiaim.defensive_pitch` and `antiaim.defensive_yaw` on the real page.
  * Tooltips in `gui/tooltips.cpp`.

### Uncertain
1. `buf - 0x30` / `buf - 0x2C` for `num_backup_commands` / `num_new_commands` is the widely used public layout.
   * Primordial's `ebp - 0x58 + 0x10` agrees only if `buf` sits at `msg + 0x3C`. That was not confirmed in engine.dll's CL_SendMove.
2. The live 1.38.8.1 server could differ from the 2017 dump on the future-tick early return. If it does `++tickbase` for skipped cmds:
   * the simtime drop still happens, because the last real cmd still runs at `ideal - k`;
   * the recover packet then sees no correction, and the stored `+k` still matches the server.
3. `LagCompBroken()` is predicted from our own packet pattern. The networked local simtime is not checked.
4. A DT shot right after a defensive packet can leave one batch with a tickbase mismatch, because the pending recover is dropped. The next server ack resyncs it.
5. Not verified: `CHLClient::FRAMESTAGENOTIFY = 36` in `sdk/clientdll.h`.
   * On this client.dll, vtable `[36]` starts by comparing against `"VguiScreen"` (InstallStringTableCallback).
   * `[37]` matches the usual FrameStageNotify prologue `55 8B EC 8B 0D ?? ?? ?? ?? 8B 01 8B 80 74 01 00 00 FF D0 A2`.
   * `CREATEMOVE = 21` is also off by one, but it is unused.

### Follow-up pass (emberlash port, DT fold-in, uncertain points)

**Runtime build.**
* Both installs carry DLLs stamped 1.38.8.1 (Oct 12 2023): `steamapps/common/Counter-Strike Global Offensive` and the hvh launcher folder `C:/Users/user/_`.
* 26 of divinity's 105 signatures in `core/csgo.cpp` do **not** match those files, including the CL_Move signature `55 8B EC 81 EC ?? ?? ?? ?? 53 56 57 8B 3D ?? ?? ?? ?? 8A`.
  * On disk, CL_Move starts with a return-address check: `55 8B EC 8B 4D 04 81 EC FC 0F 00 00 ... E8`.
  * DT is known to work in game, so the running engine/client is an older build than the files on disk. The launcher probably supplies its own binaries.
* In the on-disk client, CHLClient is `[22]` CreateMove, `[24]` WriteUsercmdDeltaToBuffer and `[37]` FrameStageNotify.
* In the runtime layout these are `[21]`, `[23]` and `[36]`:
  * divinity, `familyhook2023`, naphack and kaaba all hook FSN at 36;
  * the 2017 SDK order puts Write at CreateMove + 2 and FSN at CreateMove + 15.
* **FSN stays 36; nothing changed** (resolves the former uncertain point 5).
* WriteUsercmdDeltaToBuffer moved from 24 to **23**. The earlier "verified 24" only held for the on-disk build.
* uncertain: the runtime binary itself was not inspected, because there was no attach.

**Send-buffer layout check (uncertain point 1).**
* In the SDK, `CL_SendMove` declares `bf_write DataOut` as a separate local, not a member of `CCLCMsg_Move_t`. So `buf - 0x30` / `buf - 0x2C` are compiler stack offsets and cannot be proven statically without the runtime binary.
* Instead, the hook now checks them at runtime. The SDK always sets `num_backup = cl_cmdbackup = 2` and `num_new = choked + 1` before the loop.
* If `*(buf - 0x30) != 2` or `*(buf - 0x2C) != choked + 1`, then:
  * the hook calls the original;
  * `Tickbase::m_defensive_unsupported` is set, which disables defensive until the DLL is reloaded.
* A wrong layout therefore costs one normal packet, not memory corruption.
* Fillers are capped so that `choked + 1 + k <= 15` (`MAX_NEW_COMMANDS`).

**Server-confirmed broken LC (uncertain point 3).**
* `Tickbase::TrackServerSimtime()` reads the networked local `m_flSimulationTime` each cmd. A value below the max seen stamps `m_lagcomp_confirm_time`.
* The max resets on spawn and in `Reset()`.
* `LagCompBroken()` is now: the cmd is in a predicted defensive batch **and** the server showed a simtime drop within the last 1 s.
* The angles must be chosen before the server processes the cmd, so the readback gates the flick rather than driving it:
  * no head flick until the first confirmed drop (about one RTT after the cycle starts);
  * the flick stops by itself if the server stops correcting.
* The emberlash-style teleport check (origin delta² > 4096 between simtime updates) is not used. Defensive does not move the player.

**DT fold-in.**
* The separate keybind is gone. It is now the checkbox `aimbot.double_tap_defensive` (label "defensive") under the double tap key.
* Holding DT runs the cycle when the checkbox is on.
* The old config IDs `defensive_double_tap` and the old `defensive_pitch`/`defensive_yaw` item indices are replaced. Their item lists changed, so re-pick the modes in old configs.

**Defensive AA (ported from the user's emberlash script; logic only, no names).**
* Emberlash relies on the Neverlose engine:
  * it sets `hidden` pitch/yaw overrides, which Neverlose itself applies on its defensive ticks;
  * it reads `lagrecord.get_snapshot(local).command.no_entry` (x = current defensive tick, y = max) for the window;
  * its debug panel also flags "lag_comp_broken" from networked local simtime and the >64-unit teleport rule.
* Divinity applies the angles itself on `LagCompBroken()` cmds.
* Yaw is `m_view + 180 + offset`, the equivalent of Neverlose's hidden yaw offset on top of a backwards base.

Pitch modes (`defensive_pitch`, plus from / to / speed / randomization):

| mode | behaviour |
|---|---|
| static | `from` |
| switch | `from` or `to`, alternating every `floor(floor(1/interval) / speed)` ticks on `tick_count` |
| cycle | bounces between `from` and `to` by `speed` per defensive cmd (emberlash "Basic"; "Reset" not ported) |
| sway | `sin(phase) * from`, with `phase += speed * 0.2 * interval` per cmd (emberlash uses frametime per createmove) |
| random | one `RandomInt(from, to)` per defensive window, regenerated when the window ends (emberlash "Generation") |

* Every mode except random adds `ceil(RandomInt(-r, r) / 2)` (r = randomization), then clamps to ±89.

Yaw modes (`defensive_yaw`, plus offset / range / speed / randomization):

| mode | behaviour |
|---|---|
| static | `offset` |
| left & right | `offset ± range`; flips when `tick_count > last + speed` on a sent cmd (emberlash's switcher with "Lag" delay) |
| spin | `range - fmod(curtime * speed * 90, 2 * range)` |
| distortion | `sin(curtime * speed) * range` |
| freestand | `±range`, whichever side `DynamicFreestand` picks |
| breaker | random direction flip; target eye-yaw delta × direction + `rand(-50, 50)` (or `rand(-180, 180)` × direction with no target), + `rand(-15, 15)`, clamped |

* Yaw randomization works like pitch randomization and is skipped for breaker.
* Emberlash's per-state builder (stand/move/air presets) and its "force defensive on peek / always" were not ported. Divinity's cycle always runs while DT is held with defensive on.

**Still uncertain:**
* (2) live-server future-tick handling;
* (4) a DT shot right after a defensive packet drops the pending recover, so one batch can be off.

### Shift / recharge rhythm, re-derived (user: "shift ticks but don't teleport, then recharge")
Notation: server tick `t`, `c = TIME_TO_TICKS(sv_clockcorrection_msecs/1000)` (2 at 64 tick and 4 at 128 tick with the default 30 ms), `ideal = t + c`. A packet carries `n` real cmds and `k` fillers. Fillers have `tick_count + 200`.

* **Fillers never move the server tickbase.** `CCSPlayer::PlayerRunCommand` returns before `CPlayerMove::RunCommand`, so there is no `++m_nTickBase`, no movement and no budget use. They only add to `simulation_ticks`.
  * The offset `D = T - t` therefore does not change across consecutive filler packets: real cmds advance `T` exactly as fast as `t`.
  * **Nothing accumulates.** Each packet is judged on its own `est - ideal = D + n + k - c`.
* **Steady state** after a normal correction: `est - ideal = 1`.
* **Shift packet** (`n` real + `k` fillers):
  * the server corrects backwards iff `1 + k > c`;
  * the last real cmd then runs at `t + c - k`, which is behind the previous record iff `k > n`.
* **Recharge packet** (normal, `n` real):
  * `est - ideal = 1 - k`;
  * the server snaps forward to `ideal` iff `k > c + 1`.
* So the shift / recharge cycle works iff `k >= max(c + 2, n + 1)`: 4 at 64 tick and 6 at 128 tick for single-cmd packets.
* **Why 1 shift / 1 recharge cannot work:**
  * `k = 1` never leaves the window: `1 + 1 > c` is false for c = 2 or 4. Even with `c = 0` it only stalls the simulation time and can never snap forward, so the server stays stuck one tick behind.
  * Making "recharge" a skipped CL_Move does accumulate (`D` drops 1 per skip), but in the wrong direction: it only ever triggers forward corrections. It also drops every second real cmd, which halves walking speed.
* **Shipped rhythm:**
  * Sent packets alternate between shift (`k = min(m_target, MaxShift - n, 15 - n)` fillers, sent only when `k >= max(c + 2, n + 1)`) and recharge (a normal packet).
  * With no fake lag, every packet carries one cmd, so this is the per-tick 1/1 rhythm with a large enough `k`.
  * Real cmds stay at one per tick and fillers never run, so there is **no teleport and no speed change**.
  * The break is purely in simulation time: the server's lag comp skips any record whose simulation time is not past the head. So it works **standing and running** alike, and does not depend on the 64-unit teleport rule.

### Measured defensive tickbase prediction (after the cl_showerror 2 logs)
Logs: a constant `diff(-1)` on both phases, then stuck at `-14`, then `-27`.

**Root causes:**
* **-1:** the stored values were relative: local predicted tickbase ∓ k, on the assumption that the client sits exactly on the server's steady state. The server corrects *both* packets from its ideal (`first = ideal - sim + 1`, sim = real + fillers on the shift, sim = real on the recover). The client chain sits one tick off that value.
* **-14:** one shift packet was not corrected as expected. Likely reasons:
  * the server merged two packets into one `AdjustPlayerTimeBase` call (it sums `numcmds` over all pending contexts);
  * a lost packet;
  * latency jitter.

  The client still applied -k. Every later stored value was relative to that wrong predicted tickbase, so the error never re-anchored.
* **-27:** two unconfirmed relative offsets stacked.

**Fix:**
1. Both packets of the cycle now store an absolute value from the server formula. `TickbaseFix::StoreDefensiveBatch(fillers)` computes `first = EstimateServerTick() + corr + m_ideal_bias - (real + fillers) + 1` for the batch's first cmd. Nothing is relative to the predicted tickbase any more, so offsets cannot stack.
2. Each batch records the networked tickbase it expects after its last cmd (`first + real`), keyed by that cmd number.
3. `Hooks::PostNetworkDataReceived` calls `Verify(last_command_ack, m_nTickBase)` before the original. At that point the entity still holds the networked value.
   * `|error| <= 2`: `m_ideal_bias += error`. This calibrates the ideal-tick estimate, so the constant -1 disappears after the first ack.
   * Larger error: the server did not do what we assumed. All stored slots are cleared, so prediction falls back to the networked tickbase plus normal increments, and defensive pauses for 1 s (`Tickbase::m_defensive_pause_until`).
4. In-flight batches can mispredict for at most about one RTT. After that, every value comes from a calibrated formula or from the server.

* `OnShot` (the DT shot) is unchanged.
* uncertain: whether merged contexts are the actual trigger of the -14 phase. The verify / pause path covers any cause.

### Packet-exact defensive (after the 21:09 log)
Log `csgo/tickbase.log` (538 tickbase errors): `-1` ×233, `+1` ×224, `+12` ×82, `-14` ×81, plus a few ±13, -2, 27.
* The networked tickbase alternates high/low by about 12–16, as designed: the server *is* applying the pull-back and the snap.
* The `+12` / `-14` pairs come where the predicted phase is one packet off the server's.

**Confirmed causes:**
1. **The filler decision was not tied to the written packet.** `Tickbase::UpdateDefensive` (in `OnCommand`) chose fillers and stored the prediction whenever `*m_packet` was true. Code that runs *after* it can still flip the packet:
   * `HVH::ApplyFlick` (`hvh.cpp:611/620`);
   * the Luau `AntiAimPacket` stage (`hvh_lua.cpp:730-737`, including `m_final_packet`);
   * duck peek.

   When that happened, the pending fillers went out with a later packet than the one whose prediction was stored, so the phase was one packet off.
2. **Shift and recover back to back** leave no slack. When jitter makes the server process a shift and the following recover in one frame (`DetermineSimulationTicks` sums all pending contexts), the pull-back lands one packet late, and the next shift then finds the server still low. The `+12 → … → -14` cascades fit this. The two causes look the same in the log, so both are handled.
3. The old Verify could only use acks that hit a batch's last cmd, and it re-anchored with a fillers-based guess.

**Changes:**
* `WriteUsercmdDeltaToBuffer` is now the single source of truth. On the first call of every packet it computes the exact range (`last = lastoutgoing + choked + 1`, `real = choked + 1`) and calls `Tickbase::OnPacketWritten(last, real, fillers_supported)`. That function:
  * decides the fillers;
  * stores the shift / recover prediction for exactly those cmds;
  * advances the cycle.

  `OnCommand` only records a request (`m_defensive_requested`) and the `LagCompBroken` angle flag. The hook keeps `m_filler_packet` so the rest of that packet's calls are swallowed only when fillers were written.
* **Cycle:** shift, recover, then `defensive_cooldown_packets = 2` packets without fillers in total before the next shift. That leaves one normal packet after the recover, so a merged shift + recover snaps back by itself on that normal packet. A normal packet after a steady-state recover ends at the same tickbase as a corrected one, so it needs no override.
* **Prediction:** `StoreDefensiveBatch(last, real, fillers)` stores `first = ideal - (real + fillers) + 1` (anchored `ideal`) and records, for **every** cmd of the batch, the expected networked tickbase after it and the ideal at that cmd.
* **Verify (any acked cmd of a stored batch):**
  * `|error| <= 3`: re-anchor with `anchor_ideal = ideal_at_cmd + error`. This is an error-corrected anchor; nothing accumulates.
  * Larger: drop every stored override and check newer than the ack, keep the previous anchor, and pause defensive for 0.25 s. Prediction falls back to the networked tickbase plus normal increments.
* Real cmds remain one per tick and fillers never run, so there is still no teleport and no slowdown. The LC break now happens on one packet in three instead of one in two.
* uncertain:
  * Some acks are for datagrams that carry no cmds (keep-alive `SendDatagram` while choking). Those are simply not checked.
  * Whether the merge cases are fully gone needs another `cl_showerror 2` log.

### 21:17 build: no server pull-back
* Both runs of the 21:17 build show the networked tickbase only rising.
  * The quiet run (11 errors) stored nothing.
  * The noisy run (199 errors, a repeating `-13` / `-31` pattern) stored shift predictions that the server never applied.
* A diff of the hook flows shows **identical server-visible packets** for filler packets in 21:09 and 21:17:
  * the same counts are written at `buf - 0x30` / `buf - 0x2C`;
  * the same `real + k` entries go first.
  * 21:09 kept letting the engine's later calls write extra cmds after the fillers. Those bytes lie beyond `num_new` and are ignored.
  * The 3-packet cycle and the decision point cannot stop `AdjustPlayerTimeBase` from correcting either.
* **Most likely cause (uncertain):**
  * The correction window is the **server's** `sv_clockcorrection_msecs`. The client only reads its own local default (30 ms), because the cvar is not replicated.
  * The shift is pulled back only if `1 + k > c_server`. A server with a wide window (≥ about 200 ms at 64 tick) ignores every 13–14-filler shift.
  * The quiet run fits a session where nothing was sent: the `k >= c + 2` threshold, `Charged()` or the guard failed. It printed nothing, so it cannot be told apart. 21:09 may have been on a different server or setting.
* **Changes:**
  * The prediction is stored only when the fillers will really be written. `newest = GetUserCmd(last)` and the layout guard are checked *before* `OnPacketWritten`, so there is no store-without-write path.
  * `Verify` counts `m_missed_pullbacks`: a shift-batch check whose error is about `+fillers`. A correct shift check resets the count.
  * After 3 misses, `Tickbase::DisableDefensive(reason)`:
    1. sets `m_defensive_unsupported`;
    2. clears every stored override and check;
    3. prints one console line, tag `defensive`, naming the reason.

    A send-buffer layout mismatch also prints its values, `backup` / `new` against the expected 2 and `real`.
  * Either way, a disabled defensive is now visible instead of silently mispredicting. `Tickbase::Reset()` re-arms it.
  * Each mismatch still clears newer overrides and pauses for 0.25 s. The counter, not the pause, stops the cycle.
* **Next test:**
  * Run `sv_clockcorrection_msecs` on the server, or ask the host for its value.
  * If the window is wide, defensive by tickbase pull-back cannot work on that server. Only fillers > `c_server` would, and that is capped by `sv_maxusrcmdprocessticks` and the 15 new-cmd limit.

### Instrumentation (misc "debug info overlay")
The server has `sv_clockcorrection_msecs 30` and `sv_maxusrcmdprocessticks 16`, so the window theory is ruled out. All lines use the console tag `defensive` and start with `m_nTickBase dbg`, so `con_filter_text "m_nTickBase"` captures them:
* `shift last L real n fillers k new a->b backup c->d real_tick T filler_tick T+200..T+200 bits B ideal I server_tick S`: one line per filler packet, after the write.
  * `a` / `c` are the count fields before the write: they should read `n` / `2`.
  * `b` / `d` are the fields after the whole write: they should read `n + k` / `0`.
  * `bits` is the delta-buffer size after the fillers.
* `recover last L real n new a backup c ideal I server_tick S`: the packet after a shift.
* `verify ack A shift|recover fillers k expected E net N error e anchor C/I`: one line per checked ack.

Ordering against 21:09: in both builds, on the packet's first write call (`from == -1`), the hook writes all real cmds through the original (`to = last - n + 1 .. last`) **first**, then the `k` fillers, each delta'd from the newest real cmd with `command_number + i` and `tick_count + 200`. Fillers never precede the real cmds and command numbers stay increasing, so no ordering difference was found. The only stream difference is that 21:09 let the engine's later calls append the backup/real cmds again after the fillers. Those bytes lie beyond `num_new` and the server should not read them.

### Hiding server jitter (exact-zero pass)
* **Recover pair, i.e. a small Verify error but an engine `diff(-14)`:**
  * divinity forces `cl_pred_optimize 0`, but the engine still re-runs unacked cmds from the ack only when a new world update arrives;
  * the recover override is stored at send time, after the cmd's first prediction (CreateMove / CL_Move Update);
  * when jitter makes the server process the shift and the recover in one frame, the client gets no world update between storing the recover and its ack;
  * the engine therefore compares the recover's *first* predicted frame (no override, `shifted base + 1`) against the net value.
  * Verify, which uses our formula, agrees within ±1, which matches the log.
* **Fix, applied in Verify (before the original `PostNetworkDataReceived`) when a checked batch is within ±3:**
  * re-anchor;
  * add the error to every stored override, check and check-ideal newer than the ack, so their anchor matches;
  * write the networked `m_nTickBase` into `GetPredictedFrame(commands_acknowledged - 1)` at the packed offset of `m_nTickBase`.
    * The offset is found once, by name, in the local pred-desc map's flattened `m_pOptimizedDataMap` (`flat_offset[TD_OFFSET_PACKED]`).
    * The engine's own compare then sees no difference.
    * This is done only for acks of our own defensive batches. Every other ack and field is untouched.
* **uncertain:**
  * that `flat_offset[TD_OFFSET_PACKED]` of the flattened entry is absolute within the packed frame, which matches the Source 2013 / CS:GO `CPredictionCopy` layout;
  * that the flattened map is the one divinity's hooked `GetPredDescMap` ("Grimace") hands the engine.

  If either is wrong, the patch writes a different packed int. Disable it by turning defensive off if odd prediction errors on other fields appear.

### Spawn hold, normal-ack masking, one-tick slips (after the 21:45 test)
* **Post-spawn -13/-14 cluster:** defensive kept predicting from the pre-spawn anchor.
  * The `m_flSpawnTime` change in `Tickbase::OnCommand` now also clears the recover / cooldown state and `TickbaseFix::Reset()` (overrides, checks, anchor).
  * `Verify` resets the same way on any ack where the networked tickbase moved more than 64 ticks away from the command delta since the previous ack (round start, connect, spawn).
* **Anchor hold:**
  * `DefensiveAllowed()` requires `m_anchor_cmd > 0`.
  * After a reset, the first ack bootstraps the anchor as `ideal = net - 1`, the steady-state relation for a normal packet. It is approximate within the clock-correction window, and the first checked batch then corrects it exactly.
* **Masking on recover and normal acks:**
  * Shift and recover checks already went through the same ±3 path: re-anchor, shift newer overrides and checks, write the networked `m_nTickBase` into the predicted copy.
  * Normal packets during the cooldown after a recover now store a check without an override (`StoreDefensiveBatch(..., with_override = false)`, debug kind `normal`). Their acks are masked and re-anchored the same way.
* **One-tick slips** (`m_flNextAttack` / `m_flNextPrimaryAttack` 0.015625, velocity z / `m_flFallVelocity` 12.5, origin):
  * In the log these appear in error blocks **without** an `m_nTickBase` line, i.e. acks whose tickbase was masked.
  * The server really ran those commands at a different tick or frame than predicted (arrival jitter or a merged / rolled-over frame), so every time-derived field of that predicted copy differs.
  * The tickbase write does not cause them, and the engine still re-predicts because those fields differ. So forcing a re-predict would change nothing, and patching every time-derived field would only hide real divergence. Neither was done.
  * `CBaseViewModel::m_nAnimationParity` errors appear in every log, before defensive too, and are unrelated.
  * uncertain: whether the 12.5 gravity-tick slips are defensive at all. Correlate them with the `m_nTickBase dbg verify` lines (debug overlay on) to confirm.
* **Charging:** unchanged. An on-ground gate was tried and reverted at the user's request. The recharge camera hitch is handled on the render side in `CalcView` (main session).

### DT second shot / unshifted shot (deagle and USP "only one bullet")
* **Log:** about one `m_nTickBase net T pred T-12..15` per DT shot. The server ran the shot cmd **unshifted**, so `m_flNextPrimaryAttack` came from the unshifted time and the follow-up shot never became possible early. This applies to every gun.
* **Root cause:**
  * The shift batch (`choked + 1 + shift` real cmds) only gets pulled back if `est = T + sim > ideal + corr`.
  * Right after a recharge, the server tickbase lags by the skipped CL_Moves (up to 14). The same holds right after a defensive shift packet, where it lags by `k`.
  * When the shot is the first packet after that, `est = (ideal - 14) + 14` sits inside the window, so there is no correction and the shot runs at the client's unshifted tickbase.
  * `OnShot`'s window guess, based on the latency estimate, still stored `T - shift`, hence the diff.
* **Fixes:**
  * `Tickbase::BlocksFire()` is also true while `Armed()` and either:
    * `m_resync_pending`: set on every skipped CL_Move and cleared on the next written packet;
    * `m_defensive_recover`: a defensive shift is awaiting its recover packet.

    So a DT shot always rides a packet *after* the server has resynced, and the shift is always pulled back: `est - ideal ≈ 1 + shift > corr`. The cost is at most one packet of delay right after a charge or defensive shift.
  * `TickbaseFix::OnShot` now uses the server formula with the anchor:
    * it stores the batch as `StoreDefensiveBatch(shot + shift, choked + 1 + shift, 0, true)`, plus an override on the shot cmd itself (`first + choked`), because the shot cmd is the one the engine predicts first;
    * every cmd of the batch gets a check, debug kind `dt`. `Verify` masks and re-anchors on it like the defensive kinds.
  * **Anchor is time-based now:** `ideal = anchor_ideal + (send_tick - anchor_tick)`, using the client host tick at send. Command numbers jump by `shift` in one tick on a DT batch and stall while charging, so the old `last_cmd - anchor_cmd` drifted by about `shift - charge`.
  * `ShotShiftTicks()` is also capped at `15 - choked - 1` (`MAX_NEW_COMMANDS`).
  * The aimbot's choke-before-shot rule is skipped for 0.5 s after a real shift, so the follow-up fires on its first ready tick.
  * Shift cmds keep `IN_ATTACK` stripped (`Aimbot::StripAttack` runs before the `m_shifting` return). That release clears the server's `m_bWaitForNoAttack`. A held mouse1 or a kept aimbot target then fires on the first `CanFireWeapon` tick.
* **Expected ticks from the DT shot to the follow-up at 64 tick:**
  * Shift is 12: `TIME_TO_TICKS(0.2) - 1`, capped by `MaxShift - choked - 1` and by 15 new cmds. Follow-up = `max(1, cycle_ticks - 12)`.
  * USP-S / P2000 (0.17 s, 11 t), Glock / P250 / Five-SeveN / Tec-9 (0.15 s, 10 t), Dualies (0.12 s), CZ, rifles (AK 0.1 s, M4 0.09 s): **1 tick** (the next cmd after the shift).
  * Deagle (0.225 s, 15 t): **3 ticks**. Auto-snipers (0.25 s, 16 t): 4 ticks. Scout / AWP: no double (68+ ticks).
  * R8: excluded from the shift (`WeaponSupportsShift`), so it fires normally.
* **Limit:** a 1-tick deagle double would need a 14-tick shift. That puts the shot's lag-comp `deltaTime` past `sv_maxunlag` 0.2 s, so it is not done. The 12-tick cap stays.

## DT replaced by the Oversee port ("look in refs and just paste dt")
**Ref chosen: `refs/Oversee/.../Exploits/Exploits.cpp`.**
* kaaba's `TickbaseShift` is a "fake flick" exploit, not a DT: there is no shift on the shot, and its `WriteUsercmdDeltaToBuffer` hook is a stub returning 0.
* vader.tech's own comments call its tickbase fix incomplete.
* Oversee is the only one with charge, recharge, the shot shift, filler shifting, discharge and fire gating.

**Port (`features/combat/tickbase.cpp/.h`), Oversee to divinity:**

| Oversee | divinity |
|---|---|
| `IsRecharging` (CL_Move hook, before the original) | `ShouldSkipMove` |
| `OnMovePacket` (after the original) | `RunShift` |
| `SetupExploits` + `PostRageBot` | `OnCommand` (after the aimbot, before AA) |
| `WriteUsercmdDeltaToBuffer` | `Tickbase::WriteUsercmdDeltaToBuffer` (the CHLClient hook forwards to it) |
| `m_nTicksAllowed` | `m_charged` (rises 1 per skipped CL_Move during recharge, 0 after a shift, 1 after reset) |
| last real shift | `m_last_shift_time` |

**Logic, kept as in the ref:**
* **Recharge:**
  * starts when DT is enabled, or exactly 0.4 s after the last shift (`|server_tick - shift_tick| == 0.4 s`);
  * the cmd that starts it is forced networked and invalid;
  * CL_Moves are then skipped until `ticks_allowed` reaches max (16, or 8 on Valve DS).
* **First packet after a recharge:** carries `16 - ticks_allowed` filler cmds. That keeps the server tickbase lagging like the client's instead of snapping forward.
* **Shot:** on a valid sent packet with the gun ready and `IN_ATTACK`, the 14 (`min(14, MaxShift - 2)`) shift cmds are created after the shot packet by the CL_Move loop. Only the last one is sent.
* **Not shooting, i.e. Oversee's "break lagcompensation":** every valid sent packet carries 14 filler cmds (`tick_count + 3 s`), written after the real cmds.
* **Release:** releasing the DT key discharges `ticks_allowed - sim - 1` real cmds. This is Oversee's reset path.
* **After a shift:** shooting extends the recharge timer, and fake lag is uncapped until the recharge.
* **Fire:** gated during the shift cmds.
* **Tickbase:**
  * DT and break-LC write **no** per-command tickbase. Oversee only predicts tickbase for hide shots and reset-from-HS.
  * `TickbaseFix` is now Oversee's record: `SetTickbase(cmd, tb)`, applied once in RunCommand as `tb - 1`, then invalidated. It has no writers in the DT path.
  * The anchor / verify / masking layer, the defensive cycle and the debug lines are removed.

**Adaptations:**
* The divinity CL_Move loop replaces Oversee's direct `CHLClient::CreateMove` + `CL_SendMove` loop. The shift cmds run divinity's full CreateMove pipeline instead of Oversee's reduced one: no forced 450 movement boost and no Oversee autostop.
* Fillers are capped at 15 new cmds per packet, and the shot shift at `MaxShift - sim`.
* `SetMaxChoke(1)` became the existing "fake lag limit (dt)" slider, applied while no shift is pending.
* `CanAttack(true)` became `g_cl.m_weapon_fire`.
* The R8 stays excluded from the shift (`WeaponSupportsShift`). The Oversee "defensive on peek" (`IsPeeking`) has no divinity equivalent and is not ported.
* The break-LC fillers only run while `aimbot.double_tap_defensive` is on. Oversee runs them always.
* `LagCompBroken()` is true on the cmd that sends fillers, which drives defensive AA.
* `ShotShiftTicks()` returns 0 and `ShiftedCurtime()` returns curtime, as in Oversee: `GetPredictedTickBase` only subtracts for HS. Lag-comp record validity therefore uses the unshifted tickbase again.

**uncertain:**
* Oversee targets a later CS:GO build. Whether its "lag-state" charge (the server kept behind by the post-recharge fillers) interacts the same way with this server's `AdjustPlayerTimeBase` is untested.
* Without per-cmd tickbase prediction, expect `m_nTickBase` prediction errors whenever the server corrects a shift or filler packet.
