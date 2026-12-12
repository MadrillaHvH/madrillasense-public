# Extrapolation / prediction review + fun-trick list (2026-12-01)

Status: research, nothing built. Marks: **proven** = shown by code or log; **suspected** = plausible, not shown.
IDA answers: `choke_limit_re.md` (choke limit, enemy extrapolation physics), `lby_update_re.md` (server LBY order, confirmed).

## 1. Where we extrapolate / predict

| place | what | ours or skeet's |
|---|---|---|
| `rage_aimbot.cpp:~813` `Extrapolate` | when `LagcompActive` is false: skeet `lagcomp_extrapolate_record` 0x43387BCE (choke-pattern ticks, then `extrap_simulate_record` 0x43322B09 = skeet movement sim n ticks) | skeet's sim, our trigger port |
| `rage_aimbot.cpp:~820` `FallbackTick` + `RestoreRecord` | no valid record: tick = clamp(newest.sim, max(earliest, dead), latest); restore 0x4336C53B extrapolates when tick > newest.sim (flag 0x20) and runs the in-air LC-break predictor 0x4333D6D9 (flag 0x40) | skeet's |
| `ExtrapolationPredictable` | our confidence filter | ours, **off** (`use_extrapolation_filter = false`) |
| `ObserveOvershoot` | tickbase-jump overshoot pose | ours, **off** (`use_overshoot = false`) |
| `SimulateBrake` / `HittableOnceBraked` | local brake prediction with skeet's movement sim | local, not enemy |
| `anti_fakeduck_bypass.lua:103-130`, `peek_lag.lua:20-40` | linear `pos + vel * ahead` for us and enemy hitboxes | ours (Lua) |

The C++ ragebot never extrapolates by its own maths. Correctness = skeet's functions + our port of when to call them.

## 2. Findings, ranked

### F1. Extrapolation, interpolation, teleport and backtrack can't be measured: the log fields are never filled (proven)
`shot_log.jsonl`: 1717 shots (1443 cpp, 200 skeet, 74 no label). **Every** row has `backtrack 0` and `interpolated` /
`extrapolated` / `teleported` false, skeet's own ragebot included. Backtrack 0 on 1717 shots is impossible in real play,
so the `aim_fire` event in this build doesn't fill those fields (`shot_logger.lua:153-154` reads `e.backtrack`,
`e.interpolated`, ...). We can't tell whether extrapolated shots miss more.
- Fix: log from C++. `rage_last_shot` already returns target/cmd/damage; add `best.extrapolated`, `point_flags`
  (8 interp / 0x10 extrap / 0x20 in-air LC break), `ticks back = now_tick - best.tick`, and the record's sim gap.
  shot_logger then writes those instead of the event fields. Small C++ + Lua change.

### F2. The fallback extrapolates only to the window edge, not to where the server will be (proven by RE, impact suspected small)
`skeet_extrapolation_triggers.md` §1.4: n = max(A', dead) - newest.sim ticks, i.e. to the oldest tick the window allows.
The server can't backtrack a record it never made, so it hits the target at its current position. Error ~ speed x
(latency + time since update - n ticks). Our `FallbackTick` copies this exactly.
- How often: rare. Without our fake latency, moving targets with no valid record are skipped, not extrapolated
  (§1.4 freshness check). The common case is a standing target, which is extrapolated with no error.
- Fix (if F1 shows it matters): for a moving target in the fallback, call `lagcomp_extrapolate_record` (it steps to the
  shot's arrival tick) instead of restoring at the window edge.

### F3. Choke-pattern prediction runs backwards for period >= 3 (proven by RE, used only when F2/F5 fire)
`extrap_tick_count` 0x433F94AA (§1.5): sample 0 is the second-newest interval and the newest comes last. Right for constant
or A,B choke; wrong for 3+ periods or random. Random fakelag (very common) makes the tick count a guess.
- Fix: predict the next interval as the median of the last N, or test the cycle hypothesis on history. Only worth it
  together with F2.

### F4. Enemy movement sim input: speed held, strafes not modelled (checked in IDA, choke_limit_re.md §5)
`extrap_simulate_record` 0x43322B09 builds ONE CUserCmd and runs `movement_sim_tick` n times on it. Wish yaw = velocity
direction, forwardmove only: current speed on ground (held, no friction loss), 0 in air. For choking players
0x4334D3FF fits the last two records: steady -> hold, friction-like slowdown -> coast to stop, accelerating -> max speed.
The sim is a full CS:GO movement port (weapon max speed, walk 0.52, ~30 traces/tick, half-step gravity, duck).
- Not a bug. Ceiling: no sidemove, so a strafing or turning enemy is extrapolated in a straight line. Matters only where
  extrapolation runs at all (F2), which is rare.
- In-air predictor 0x4333D6D9: separate simple sim (holds speed, turns at recent rate, assumes re-jump on landing, air
  strafe constant 845.5, real hull traces), steps the choke pattern packet by packet and stops before a > 64 u jump.

### F5. In-air LC-break predictor (0x4333D6D9) never confirmed working (suspected)
Fast airborne targets: 54 shots, "?" misses 11 (20%). Fast ground targets 24/193 (12%), standing 27/1043 (2.6%).
Moving and especially airborne targets miss far more for unknown reasons. Because of F1 we can't see whether those shots
used the 0x40 predictor, extrapolation or a plain record. Fix F1 first, then compare.

### F6. Lua linear predictors ignore gravity and use rendered positions (proven, minor)
`peek_lag.lua` / `anti_fakeduck_bypass.lua` move enemy hitboxes by `vel * ahead` including vz with no gravity (in air:
0.5*800*t^2 = 4 u short at 0.1 s), and start from `entity.hitbox_position`, the interpolated render pose (~lerp +
latency behind the server). They only decide "start peeking / duck now", so a few units don't matter. No fix needed.

### Not bugs (checked)
- `LagWindow` whole-second dead floor: deliberate, matches the server's integer `flDeadtime` (comment at
  `rage_aimbot.cpp:386`).
- Teleport / break LC: `ValidRecords` stops at > 64 u (4096 squared), same as the server's BacktrackPlayer. Correct.
- Extrapolating through walls: skeet's movement sim traces ~30 times per tick (F4). Not ours.

## 3. The 04:32:14 "prediction error" miss (12-01)
- Shot tick 66322, target 2 at ~620 u, SSG 08, fired from eye (862.8, 986.9, -38.1). **Bullet impact (858.6, 960, -40.9)
  is ~27 u from our eye**: the bullet hit geometry right beside us.
- Rage log 04:32:14.664: `fired at 2 ... extrap 0 ... dmg 77`. The no-target lines just before have autowall
  `hit any 1 frac 0.02`: a wall ~0.02 of the trace in front of our eye. We were peeking out of cover (eye x 883 -> 865
  -> 862 over ~11 ticks), with local DT `shift_window 1`.
- Verdict: **not enemy extrapolation**. The server's shoot position (or penetration result) differed from ours at the
  cover edge. 3 of the 6 "prediction error" misses in the whole log had `shift_window 1`, against 4% of all shots having
  it: shots fired inside the DT shift window are strongly over-represented. Suspect: shoot position / tickbase during the
  shift (see `rage_hooks.cpp:265` per-cmd eye drift note). Worth a look by the discharge / prediction sessions.
  Two of the six had miss distance 1-3 u (went past the aim point): probably mislabelled resolver misses.

## 4. Fun tricks, ranked (regular CS:GO, default cvars: sv_maxusrcmdprocessticks 16 read live)

1. **Recharge-timed overshoot: a real >58 deg desync on the server** (riptide Q4). Standing, with jitter or massive fake
   so the LBY sits far from the eye, make a tickbase jump: send fewer cmds than ticks passed (G >= 16 ticks), then a
   single cmd. The server runs that cmd with dt = G ticks after the clamp, so the feet go to
   min(|LBY - eye|, 58 + 100*G/64): ~80-86 deg for one record. A DT recharge is exactly such a gap, so time recharges
   to standing moments with the LBY on the far side. C++ (exploit object recharge timing). Default servers: yes (the gap
   is capped ~16+2 ticks by null cmds). Conflicts: DT / discharge stop own the recharge; fake duck. Resolvers: skeet doesn't
   model it (our own `use_overshoot` does, and is off). Unsure: whether skeet's recharge sends 0 cmds then 1 (the
   single-cmd-after-gap condition), and how often a shooter lands on that one record (<= ~16 ticks, LC4).
2. **Massive fake tuning** (built). The simulation (`$TEMP\claude\lbysim\sim.py`, riptide formulas) says offset 90 lets the
   LBY timer snap back to the real eye half the time and the feet average only ~45 deg; offset >= 120 holds ~59 deg with the
   LBY on the fake side ~82% of the time. Persistence's "extended" yaw also uses 120. Default changed to 120; `lby_update_re.md` confirmed
   the formulas (clamp -> approach 100 deg/s -> LBY check > 35, 1.1 s). Micro-move (> 0.1 u/s = moving branch, LBY = eye
   every cmd) is now paused while massive fake runs.
3. **Lagging-simtime peek (defensive shift) against skeet-like ragebots** (`skeet_extrapolation_triggers.md` §4 rank 1).
   A tickbase shift back on the peek means no new record is made, the old one ages out, and a moving target is skipped
   (no shot) for a window, then extrapolated badly by the F2 fallback. C++, we already drive shifts (discharge). Default
   servers: yes (shift up to 14). Conflicts: uses the DT charge, so no DT shot right after; discharge stop. Unsure:
   the merge timing (~20% per shift), and other cheats' lag-comp logic.
4. **Period-3 / random choke pattern** (F3). Breaks skeet's choke-pattern tick count whenever it extrapolates you
   (fallback / fake-latency shooters). Lua (`allow_send_packet` sequence like 3,9,14). Default servers: yes. Conflicts:
   desync_fakewalk, massive fake (both own the choke). Low value alone, free to add to peek_lag.
5. **Air LC break helper**. Max choke while airborne at > 273 u/s (15 ticks) puts records > 64 u apart: no backtrack, and
   enemies fall back to the in-air predictor (which may be bad, F5). Skeet's fake lag "breaks LC" trigger mostly does this
   already. Lua. Low value.

Not worth it (proven dead ends in our RE): pitch desync (raw pitch networked, no clamp gap), roll (not networked, abs angles
roll 0), duck/width tricks (duck and width coupled), layer 979 false signals (the trigger is real, so the feet really are there).
