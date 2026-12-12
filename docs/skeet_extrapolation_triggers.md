# Skeet ragebot: what a target can do to force extrapolation

Binary: skeet (gamesense CS:GO) raw dump, base 0x43310000, IDA.

## 1. lagcomp_select_records extrapolation branch

IDB: renamed `lagcomp_restore_record` 0x4336C53B, `origin_ring_has_sim_lag` 0x433FC6C6; comments at 0x433AED57,
0x433AED73, 0x433AEDF9, 0x433AEFA9, 0x433AF1B7, 0x433AF265, 0x433515CB, 0x43351689.

There are **three** places that turn a target into an "extrapolated" shot. The selection branch you asked about is
only one of them, and the least common. All three are covered below, because the target behaviour that matters is
decided by the second one (the caller fallback).

### 1.1 The window (re-checked)

`lagcomp_select_records(ecx = ws, edx = player, [esp+4] = &R->ring (R+0x5D4), [esp+8] = out vector, [esp+C] = budget)`:
```
lat      = fminf(ws+0x198 (lerp) + g_rtt 0x43476928, 0.2)
A        = ceil((now - lat - 0.2) / ivl) + 1              // time lower bound (select uses ceil; lagcomp_earliest_tick 0x4339438E uses round)
dead     = round( (float)(int)((ws+0xD4 + ws+0x18C)*ivl - 0.2) / ivl )   // whole seconds! lagcomp_dead_tick 0x4337F00E
earliest = max(A, dead)
latest   = min(floor((now - lat + 0.2) / ivl) - 1, ws+0x144 + ws+0x18C)
```
`now` is the shooter's tickbase time, about `ws+0xD4` (the server tick when the shooter's command arrives). So
`now - lat` is about the newest snapshot's tick minus lerp. In practice, at 64 tick with lerp = 1 tick:
- a record fails `A` when its sim tick is >= ~14 ticks (0.2 s + lerp) behind the newest snapshot tick;
- a record fails `dead` when `T - 0.2` (T = the server tick when the shot arrives) has crossed a whole-second boundary
  after the record's sim time. That takes 0.2 s at best and 1.2 s at worst. For a record of age `a` s (vs T) the
  chance is about `clamp(a - 0.2, 0, 1)`;
- "too new" (`sim > latest`) needs a sim more than ~0.2 s ahead of the snapshot, or past `ws+0x144` (server tick +
  the future-ticks cvar). The server's tickbase correction does not allow that, so it is not a practical trigger.
  Too-new records are just skipped: the next older valid one is shot, with no extrapolation.

### 1.2 The walk (0x433AED07..0x433AEDDC)
```
prev = R+0x13C (current network origin)
for k = 0.. (newest -> oldest):
    if |rec.origin - prev|^2 > 4096: { if (!mask) mask = 1; break }   // teleport: NEWEST is forced, validity not checked
    if rec.sim > latest: skip
    elif rec.sim < earliest:
        if k == 0 && rec.sim >= A: v110 = 1          // newest blocked ONLY by dead
        break
    else mask |= 1 << k
    prev = rec.origin
```
- `k == 0` matters: v110 is set only when the **newest** record is the first one checked and it fails. If the newest
  is too new and the second one is too old, v110 stays 0.
- A teleport never produces extrapolation here. If nothing valid came before the jump, bit 0 (the newest) is used
  anyway.

### 1.3 The selection extrapolation branch (0x433AEDE6..0x433AF27B), all conditions
```
mask == 0                                          // no valid record before the walk stopped
&& v110                                            // newest.sim in [A, latest] but < dead
&& ring.count >= 2
&& !(newest.flags & 0x200)                         // 0x200 = record made in a reset/EF_NOINTERP update (section 3)
&& |ws+0xD4+ws+0x18C - newest.sim| < 128
-> samples = choke pattern (1.5) if
       (round(R+0x110/ivl) >= R+0x168-1 || round(R+0x110/ivl) >= newest.sim)   // simtime not lagging / not behind
       && !origin_ring_has_sim_lag(R)              // none of the last <= 6 real updates had sim < arrival-1
       && origin ring count (R+0x238) >= 2
       && !newest.0x200
       && (arrival(newest real upd) - arrival(previous real upd) > 3 || newest.recv(+8) - rec1.recv < 8)
   else samples = {2}
   tick = newest.sim; arr = R+0x168 (arrival tick of the last real update); i = 0
   while (tick < dead || tick < A-1 || tick > latest):
       step = samples[i % n]; arr += step
       if arr > ws+0xD4+ws+0x18C: break            // that packet would arrive after our shot
       if arr == ws+0xD4+ws+0x18C && GetLocalPlayer() < target index: break   // server runs lower index first
       if tick + step >= latest: break             // (tick is NOT advanced on this break)
       tick += step; i++
   tick = min(tick, latest)
   output tick only if (tick <= newest.sim || lastSnapshotTick - R+0x168 <= 2) && tick != -1
```
`lastSnapshotTick` = `round(engine->GetLastTimeStamp() / ivl)` (vfunc 14). So this branch only extrapolates a target
**whose last real update arrived at most 2 ticks before the newest snapshot**, and whose newest record was already
older than `dead` when it arrived.

### 1.4 The caller fallback (rage_createmove 0x433515CB..0x4335174F): the common path

This runs when `lagcomp_select_records` outputs nothing: every record is too old or too new, or the extrapolation
branch declined:
```
if ring empty: skip target
ref = sim of the first record (newest -> oldest) with flag 0x200, else the oldest record's sim
if latest < ref: skip target                         // everything too new
if layer6.playback_rate (anim layers +0x178) < 0.0015:   // target not running (standing / very slow)
    loc_433E63FD(...)  -> [esp+145] (eye-yaw change over the last <= 3 records; does not gate)
elif lastSnapshotTick - newest.recv(+8) > 2: skip target   // moving target: only if the newest record is FRESH
e = max(lagcomp_earliest_tick, dead)
tick = latest < e ? latest : clamp(newest.sim, e, latest)
push tick
```
Then `lagcomp_restore_record` 0x4336C53B is called with `flags bit0 = (target == g_rage_current_target)`
(0x433519AC..0x433519E4). When the tick is >= newest.sim (the walk stopped at index 0), bit0 is set and count > 1, it
does one of two things:
- in-air LC-break case (newest not on ground, and newest/rec1 or rec1/rec2 > 64 u apart, see 1.6): the
  `0x4333D6D9` prediction, out flag 0x40;
- otherwise, if `tick > newest.sim`: `extrap_simulate_record(R, out, tick - newest.sim)` 0x43322B09 (returns 0 if
  n > 32), out flag **0x20**. This path has no 0x200 check.

The caller maps restore flags to scan flags at 0x43351A3B..0x43351A82: 0x10 -> 8 (interpolated), 0x20 -> 0x10
(extrapolated), 0x40 -> 0x20 plus target+0xDD = 1 (teleported / LC-break). The aim_fire "extrapolated" field is most
likely the 0x20 restore flag, or the target flag 4 of 1.7 (?). The event builder's strings are encrypted and were not
traced.

So the fallback extrapolates by `n = max(A', dead) - newest.sim` ticks (A' = the round-based A), starting from the
newest record. It goes **only to the oldest allowed tick**, not to the time the shot reaches the server. For a moving
target it needs the newest record to be fresh (<= 2 ticks) and already too old.

### 1.5 The 10-sample choke prediction (same code in extrap_tick_count 0x433F94AA)
```
samples = []
for k = 1 .. count-1 (rec[k] = k-th newest):
    if k >= 2 and !(rec[k-1].flags & 8):            // skip intervals that end at a shot record
        samples += clamp(rec[k-1].sim - rec[k].sim, 1, max_choke)
        if len == 10: break
    if rec[k].flags & 0x200: break                  // stop at a reset record
if len < 10: samples += max(clamp(newest.sim - rec1.sim, 1, max_choke),
                             clamp(lastSnapshotTick - newest.recv + 1, 1, max_choke))
step i uses samples[i % len]
```
`max_choke_ticks` 0x433A13ED = 16 on community servers (7, or 3, on Valve DS; 7 without game rules).
- **Order.** Sample 0 is the **second-newest** interval (rec1 - rec2), then the older ones. The newest interval comes
  **last** (or the time elapsed since it, whichever is longer). This predicts the next interval correctly for a
  constant pattern or a 2-periodic one (A,B,A,B). With a period >= 3 the cycle runs backwards in time and is wrong.
  Random lengths are also wrong.
- `extrap_tick_count` returns the sum of the steps whose predicted arrival `R+0x168 + sum` is <= the shot's server
  arrival tick (same index tie-break). It returns 0 if `|server_tick - round(R+0x110/ivl)| >= 128`. Samples = {2}
  under the same "sim lagging / origin_ring_has_sim_lag / 0x200 / arrival gap" conditions as in 1.3.

### 1.6 Teleport / break-LC
- Selection: a > 64 u jump stops the walk. If no valid record comes before it, the newest is forced. This is not
  extrapolation.
- `lagcomp_restore_record` walks from the newest to the chosen tick. It **returns 0 (tick dropped,
  target+0xB4 = -1)** if any walked record is > 64 u from the previous one; the first compare is against R+0x13C. So
  older records behind a jump are never shot.
- If the newest is chosen and the target is the current target, `v164` (the choke length) is non-zero only when the
  newest is **not on ground** (or is on ground while rec1 is not, and a layer timing check on +0xFC/+0x104/+0x108
  fails (?)), and one of these holds:
  - newest/rec1 are > 64 u apart: v164 = their sim delta;
  - rec1/rec2 are > 64 u apart, with count > 2, rec1 not 0x200, and speed2d(rec1) - speed2d(newest) <= 50.

  Then `0x4333D6D9` predicts (flag 0x40, "teleported" (?)). This is not the 0x20 path.

### 1.7 lagcomp_is_active false (target setup 0x4335193A)
Only the newest record's tick is selected. Then `lagcomp_extrapolate_record` 0x43387BCE runs (extrap_tick_count
steps) and sets `target.flags |= 4`. Section 2 covers when this happens.

For the target:
- **A moving target is extrapolated only in a narrow case.** It must be within 1-2 ticks after one of its updates
  arrives, and that update's simtime must already be too old: about 14+ ticks (0.2 s + lerp) behind the snapshot it
  arrived in (fails A), or behind the whole-second `dead` floor. Normal choking cannot do that, because a choked
  packet's simtime is about 1 tick behind its arrival. Choking 14-15 only makes the newest record age out in the last
  tick or so of the choke cycle. By then the record is not fresh, so a moving target is **skipped** (no shot), not
  extrapolated. As an extrapolation trigger this is useless. As a "don't get shot for ~1 tick per cycle" effect it is
  weak.
- **What works is a lagging simtime:** an update whose sim tick is far behind its arrival. Only a tickbase shift back
  produces it (defensive DT / force-defensive (?)), together with the record merge in section 3 that makes such an
  update the newest record. That update is then fresh and already too old, so the fallback extrapolates it (or the
  selection branch does, when it fails only `dead`).
- A standing target (layer 6 rate < 0.0015) with no valid record is always "extrapolated" by the fallback, which has
  no freshness check for it. Extrapolating a standing player is accurate, though.
- A teleport > 64 u (break LC) does not give "extrapolated". It drops every record older than the jump and forces the
  newest; in the air it uses the 0x40 LC-break predictor.
- A simtime that jumps forward (too new) is skipped, never extrapolated, and is not practical anyway.

## 2. lagcomp_is_active false path

The decode from skeet_rage_stage2_answers2.md section 1 was re-checked at 0x43383E62..0x43383EF3:
```
if cl_lagcompensation == 0                      -> false      // shooter's own cvar
if !(ws+0x1EC mask bit of idx)                   -> true
k = round(R+0x110 (m_flSimulationTime) / ivl)
if k >= R+0x168 - 1                              -> true       // R+0x168 = arrival tick of the last REAL update
if R+0x1D4 <= 1                                  -> false
if ring.count == 0                               -> true
if k >= newest.sim                               -> true
                                                 -> false
```
**Without the shooter's fake latency it is never false except through cl_lagcompensation 0.** The mask is built only
by `lagcomp_build_untransmitted_mask` 0x4340029E, which returns with the mask cleared unless byte_43467984 (the
fake-latency feature (?)) is on and the acked tick differs from the newest snapshot. `cl_lagcompensation` is the
shooter's own cvar. The target controls neither.

**R+0x1D4 (new finding).** It is incremented only at 0x4337E19C (player_net_update_simtime, which is the
**PostDataUpdate** hook: its original call index decodes to `ror(ror(0xC102065D + 0x76FDF9A3, 18), 7) = 0x1C` =
vfunc 7). It is reset to 0 in only two places:
- 0x4337E27E: when netvar 0x9D920E35 (byte) is non-zero during a PostDataUpdate. The anim update uses the same netvar
  to treat the player as dead/dying and clear its rings, so it is most likely **m_lifeState** (?);
- 0x4339CFD4, in the new `player_notify_should_transmit_hook` 0x4339CFA8. That is the IClientNetworkable vfunc 3 hook
  (original index `ror(ror(0xA102065D + 0x76FDF9A3, 18), 7) = 0xC`), i.e. **NotifyShouldTransmit**. State 1
  (SHOULDTRANSMIT_END, the entity leaves the shooter's PVS / goes dormant) gives R+0x1D4 = 0. State 0 (START) sets
  R+0x1A4 = arrival tick and refreshes R+0x120 / R+0x11C. Both states set the work record's recv tick (R+0x668) to -1.

So `R+0x1D4 <= 1` means "at most one real (layer-changing) update since the player came back into the shooter's PVS
or respawned". It is not a per-choke counter: once it reaches 2 it stays above 1 until the next dormancy or death.

**The mask bit** is set when the player is in the newest snapshot's transmit bits but not in the snapshot at the
acked tick. That is exactly a player who **entered the shooter's PVS** less than the fake-latency delay ago (up to
80 ticks of acked-tick rewind, ~1.25 s).

So, with fake latency on, false requires all of these:
1. the target came into the shooter's PVS within the fake-latency window (mask), **and**
2. its current simtime is >= 2 ticks behind the arrival tick of its last real update (`k < R+0x168 - 1`), **and**
3. either it has had <= 1 real update since entering PVS / respawning (R+0x1D4 <= 1, resets via NotifyShouldTransmit
   END / m_lifeState (?)), or the ring is non-empty and the simtime is **older than the newest stored record**
   (simtime went backwards).

Then the newest record's tick is used and `lagcomp_extrapolate_record` 0x43387BCE predicts with `extrap_tick_count`
(1.5), with `target.flags |= 4`.

For the target:
- Without shooter fake latency: nothing the target does matters for this path.
- With shooter fake latency: the trigger is to **peek from outside the shooter's PVS** (be dormant to them, then
  appear) **while the simtime lags**. Sending the first update(s) after appearing with a lagging simtime satisfies
  2 + 3 within <= 1 real update. A tickbase shift back (defensive) at the same time satisfies "simtime older than the
  newest record" for as long as the shift lasts. Plain choking does not satisfy 2: a sent packet's simtime is about
  1 tick behind its arrival, so `k >= R+0x168 - 1` returns true. Packet loss or a late snapshot can give a 2-tick lag
  by chance (low reliability).
- Cost: you need to be out of the shooter's PVS shortly before. Whether CS:GO culls players by PVS depends on the
  server (sv_force_transmit_players, occlusion) (?). The effect only lasts for the fake-latency window (<= ~1.25 s)
  after appearing. Reliability: situational (peeks from far behind cover), and zero against a shooter without fake
  latency.

## 3. Record creation side

Checked in `player_anim_update_resolver` 0x4340C971 (record block 0x43415FF9..0x43416836) and the two networkable
hooks. Names in the per-update flow follow skeet_resolver_re.md section 2.

**Ring housekeeping (every frame, per player)**
- Records whose `|rec.recv(+8) - server_tick| >= 1/ivl + 0.5` are dropped (1 s ageing, 0x4340CEC3).
- Not present / not alive (VM) / dormant: the ring and resolver state are **kept** (0x43416981). Only the 1 s ageing
  clears them.
- m_lifeState (?) (netvar 0x9D920E35) or netvar 0xCDE290D2 non-zero: origin ring and lag ring cleared (0x4341695A).
- Teammate / local player / `[esp+0x131] == 0`: ring cleared, R+0xA1 = 0 (0x4341680F).
- `player_notify_should_transmit_hook` 0x4339CFA8: on END, R+0x1D4 = 0. On both END and START, the work record is
  invalidated (R+0x668 = -1). The ring is not touched.

**Record fill** (`loc_433FD690`): `rec+0x4C = round(m_flSimulationTime / ivl)`,
`rec+0x08 = round(GetLastTimeStamp / ivl)` (arrival tick of the snapshot), `rec+0x5C = 0x100` if the sim tick equals
`round(netvar 0xD3D4230D / ivl)` (?), origin +0x30, etc.

**Creation rule** (0x43416015..0x43416043):
```
if ring.count == 0 || sim_tick > newest.sim:   push a new record (0x4334C657), fill, flags (below)    // 0x43416497
elif real (layers changed):                     fill the WORK record R+0x660 instead; set "work refreshed" = 1
merge check (0x43416749), every update:
    if ring.count && work.recv(R+0x668) > newest.recv && !work_refreshed_this_update
       && (float)(int)(lastSnapshotTick*ivl - 0.2) > newest.sim*ivl:      // whole-second dead floor
          newest = work (memcpy 0x10A0); R+0x668 = -1
    else R.flags |= 0x100
```
(0x4341648E sets the "refreshed" byte to 1 right after the work record is filled, and 0x43416783 tests it.) So a
lagging-sim update is merged into the newest record **only on a later update in which the work record was not
refreshed** (a snapshot without new data from the target, i.e. while it chokes), and only once the whole-second dead
floor has passed the current newest record.

**Record flags** (0x434160D6..0x43416188, from the update state):
- `0x400` LBY changed, `8` shot in this update (`0x800` with byte_43468D7C), `2` / `0x20` / `0x10` from state bits
  0x10 / 0x20 / 8;
- `0x200` = **state bit 1**: EF_NOINTERP, the reset tick, or a differing byte netvar (skeet_resolver_re.md 4.5). It
  blocks the selection extrapolation branch and `lagcomp_restore_record`'s LC-break predictor, ends the choke-pattern
  sample walk, and is the "ref" stop of the caller fallback.
- `R.flags 0x200` (the player state, not the record) is set at 0x4340D62E only when choked (`sim - oldsim`,
  clamped >= 0) **> 0** and `sim < R+0x168 - 1` and `sim < newest.sim`. So the first update whose sim goes backwards
  (choked = 0) does not set it. The next one that advances from the lower base while still behind the newest does.
  R+0x1D8 = arrival tick.

What selection sees, per target behaviour:

| target update | ring effect | what selection sees |
|---|---|---|
| normal send after choking N (sim advances) | new record, recv = now, sim ~ arrival - 1 | fresh valid newest; backtrack |
| snapshot while choking (no new data) | nothing (merge check only) | newest ages 1 tick per tick |
| sim goes backwards / does not advance (tickbase shift back) | **no record**; work record = this update | newest = the old pre-shift record, still valid for ~0.2 s, then too old and stale (fallback skips a moving target) |
| a later choked snapshot after the dead floor passed the newest | newest **replaced** by the work record (lagging sim, its own recv) | newest has an old sim with a recent recv. If recv is <= 2 ticks old and sim < earliest: fallback **extrapolates** |
| EF_NOINTERP / reset tick (teleport by the server, respawn) | record flagged 0x200 | no selection extrapolation, pattern walk stops |
| > 64 u between records (break LC) | normal records | walk stops at the jump, older records are unusable, newest forced |
| dormant (out of PVS) | ring kept, ages out after 1 s; R+0x1D4 = 0 | after re-entry, R+0x1D4 <= 1 until 2 real updates (section 2) |
| death | ring cleared | nothing until new records |

For the target:
- The only update that turns into an "old sim but fresh recv" newest record is a **sim that does not advance past the
  previous maximum**, followed by a merge. That needs a tickbase shift back (defensive / force-defensive (?), or the
  shift on a DT / hide-shots shot). Then, while still behind, at least one choked tick lands the merge
  (`work_refreshed == 0`) when the whole-second dead floor passes the pre-shift record. With 1-2 tick chokes between
  sends, the merged record is fresh enough (<= 2 ticks) for the fallback.
- Cost: a tickbase shift needs a charged DT / shift budget; each defensive costs the charge (recharge = no shooting
  with DT for that time) and pins the sim behind for ~shift ticks. The merge timing depends on a whole-second floor,
  so per shift the chance to land it is roughly proportional to how long the sim stays behind (~0.2 s of 1 s, i.e.
  ~20 % per shift (?)).
- Pure choking (any N, any pattern) always advances sim, so it always creates a fresh, valid record. It can never put
  an old-sim/fresh-recv record into the ring.

## 4. Ranked target behaviours that force extrapolation

### Why extrapolated shots miss (what to exploit)
- **Fallback (1.4), the common "extrapolated" path.** It simulates `n = max(A', dead) - newest.sim` ticks, which
  reaches only the **oldest tick the window allows**. That is not the server time when the shot lands. The server
  cannot backtrack this record either: its own track drops records older than the deadtime and adds none while the
  simtime is not increasing. So it hits the target at its **current** position. The miss grows with the target's
  speed times (shooter latency + time since the update - n ticks), and with any change of direction or speed after
  the record. `extrap_simulate_record` runs the movement sim with the record's velocity and flags, so strafing,
  stopping or jumping after the record break it.
- **Selection branch / lagcomp_extrapolate_record (1.3, 1.7)** step with the 10-sample pattern (1.5). Sample 0 is the
  second-newest interval and the newest comes last. So constant or A,B-alternating chokes are predicted right.
  Period >= 3 sequences (e.g. 3,9,14,3,9,14) are cycled backwards, and random lengths in 1..15 are unpredictable. If
  any of the last 6 real updates had a sim lag >= 2 ticks, the samples collapse to {2} (a 2-tick step guess).
- **Standing** (layer 6 rate < 0.0015): extrapolated without a freshness check but accurately. Never stand still to
  bait it.

### Ranked list

1. **Defensive tickbase shift while moving and strafing, with 1-2 tick chokes between sends.**
   - Condition met: the sim goes back past the newest record, so no new record is made (3). The pre-shift newest is
     still backtracked for up to ~0.2 s; the server keeps the same record, so those shots hit (?). After it ages out,
     a moving target is **skipped** (fallback freshness check). Once the whole-second dead floor passes it, a choked
     snapshot merges the lagging-sim work record into the newest record. That record is fresh (<= 2 ticks) and too
     old (`sim < max(A, dead)`), so it **must** be extrapolated (fallback, flag 0x20), or the selection branch steps
     it when it fails only `dead`.
   - Parameters: shift ~14 ticks at 64 tick (the sim must be >= ~13-14 ticks behind the snapshot to fail A; less
     only fails the random whole-second `dead`). Send every 1-2 ticks while behind, so the merged record's recv is
     <= 2 ticks old. Speed >= ~200 u/s with a direction change right after each send.
   - Side effects: needs a charged DT / shift budget (sv_maxusrcmdprocessticks 16 -> up to 14); each shift uses it and
     recharging blocks DT. The gamesense Lua API exposes this only through the DT / hide-shots / force-defensive
     features (`cmd.force_defensive` (?)), not through `allow_send_packet`. Desync is unchanged; frequent shifts can
     cause prediction errors on the target itself.
   - Reliability: medium (?). The merge lands only when the whole-second dead floor crosses the old record while the
     sim is still behind, roughly ~20 % per shift (?). The "skip" window (no shots at all) after the old record ages out
     is reliable.

2. **Against a shooter using fake latency: peek out of their PVS with a lagging sim (defensive at the peek).**
   - Condition met: mask bit (not in the acked snapshot) + `sim < R+0x168-1` + (`R+0x1D4 <= 1` right after coming out of
     dormancy, or sim older than the newest record). Then `lagcomp_is_active` is false and only
     `lagcomp_extrapolate_record` runs, with the 10-sample prediction.
   - Parameters: be dormant to the shooter (outside PVS), appear, and shift tickbase within the first real update.
     Choke with a period-3+ or random sequence so `extrap_tick_count` guesses wrong.
   - Side effects: situational (PVS culling depends on the server (?)); lasts only the fake-latency window (<= ~1.25 s).
     Does nothing against a shooter without fake latency.
   - Reliability: low-medium, situational.

3. **Long chokes (14-15) at full speed, with irregular lengths.**
   - Condition met: the newest record ages past A only in the last ~1-2 ticks of each choke cycle. Then it is not fresh,
     so a moving target is **skipped**: no shot and no extrapolation. It never forces extrapolation (pure choking
     always advances sim, see 3).
   - Value: small "no shot" windows. If the shooter has high real latency (lat close to 0.2) the dead floor also
     makes the newest invalid more often, but the result is still a skip, not extrapolation.
   - Side effects: rubberbanding for nobody (server-side is fine), but desync on choke cycles changes (see
     skeet_resolver_re.md G15). Valve DS: max_choke 7 / limit 8, so this does not apply there.
   - Reliability: high for the skip effect, low value.

4. **Break lag compensation in the air** (choke so that two consecutive records are > 64 u apart: speed >
   64 / (ticks x ivl), e.g. > 273 u/s at 15 ticks, > 256 u/s at 16; on ground only the SSG08 at 260 u/s with 16 ticks
   reaches it).
   - Condition met: the selection walk stops at the jump, older records are unusable, and restore drops ticks behind
     the jump. In the air with the target current, `0x4333D6D9` predicts (flag 0x40, "teleported" (?)), **not**
     "extrapolated".
   - Side effects: needs bhop / air strafe; on landing (both newest and rec1 on ground) the predictor turns off.
   - Reliability: high for "no backtrack"; it does not produce extrapolation.

5. **Irregular choke-length patterns alone** (period >= 3 or random 1..15).
   - They do not trigger anything by themselves. They only lower the accuracy of the selection-branch and
     `lagcomp_extrapolate_record` predictions once 1 or 2 has triggered them. They do not affect the fallback, which
     does not use the pattern. Cost: none beyond normal fake lag.

Not useful: a simtime jumping forward (skipped, and impossible past the server's tickbase correction), teleport via
EF_NOINTERP (flags 0x200, which disables extrapolation), and standing still (accurate extrapolation).

**Reading the live test.** With a normal-ping shooter and a target that only chokes and changes yaw, a moving target
cannot be extrapolated (sections 1, 3). "extrap true" then means one of these:
- the shooter's latency or fake latency was high (lat near 0.2, or the mask path);
- the target was standing or very slow (layer 6 rate < 0.0015) during a 14-15 choke;
- the target's AA used a tickbase shift (DT / hide shots / defensive).
The misses then come from the fallback stopping at the window edge (above), not from the choke prediction.
