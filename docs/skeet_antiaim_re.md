# skeet anti-aim: reverse-engineering notes

Static only (IDA on the skeet dump, raw x86, base `0x43310000`). Names below are applied in the IDA
database (functions renamed, a few comments added). "(?)" marks guesses.

## Obstacles (in addition to the grenade notes)

- **Menu strings are not inline.** Item names come from a runtime string table:
  `push id; call loc_434938FE+1` (the target is `int3` padding in the dump, patched at load). Menu
  items were identified by structure instead (item type, number of options, slider ranges) and
  matched to the public Lua names.
- **Most AA code is not defined as functions in IDA.** It was read with a recursive-descent
  disassembler (capstone in `py_eval`). Every `test reg,reg / jne +N` where `reg` is the local
  player/weapon is an opaque predicate; the fall-through bytes are junk.
- **Runtime-resolved globals.** Many globals (`globals->interval_per_tick`, curtime, gamerules,
  engine trace) show up as `MEMORY[0x...]` with garbage addresses in Hex-Rays. Their meaning was
  inferred from use.

## Config variables

Every option is a "cfg var" object (ctor `sub_43385AE4` / `sub_43482470`):
`{+0 link, +4 link, +8 hash, +0xC word size, +0xE byte type, +0x10 value...}`. The menu builder
binds items to cfg vars by hash (`mov ecx, hash; call sub_433E7F74` → returns the var). Hotkeys
(`sub_434903D1`) keep their state at `var+0x10`, with the mode at `var+0x24`; they are tested with
`call [mode*4 + 0x434721C4]` with `ecx = var+0x10`.

### AA tab (menu builder `0x43487F81..0x43488841`)

| item (Lua name) | type / options (internal value) | hash | where the value lives |
|---|---|---|---|
| Enabled | checkbox | `96C0EF29` | global `0x4346A740` |
| Pitch | combo: Off 0, Default 1, Up **5**, Down 2, Minimal 3, Random 4, Custom 6 | `6D5F1172` | global `0x43467F60` |
| (pitch custom) | slider -89..89 | `01DE265E` | `A+0x128` |
| Yaw base | combo: Local view 0, At targets 1 | `1D43759B` | `A+0x2C` |
| Yaw | combo: Off 0, 180 1, Spin **3**, Static **5**, 180 Z **2**, Crosshair **4** | `F2D408F3` | global `0x434682FC` |
| (yaw offset) | slider -180..180, **one value per yaw mode** (int[6]) | `FE49974D` | `A+0xB0 + mode*4` |
| Yaw jitter | combo: Off 0, Offset 1, Center 2, Random 3, Skitter 4 | `177D7470` | `A+0x40` |
| (jitter offset) | slider -180..180 | `DCA4B692` | `A+0x54` |
| Body yaw | combo: Off 0, Opposite 1, Jitter 2, Static 3 | `4D6D88C6` | global `0x434685B8` |
| (body yaw offset) | slider -180..180, one value per body-yaw mode (int[4]) | `8DFD54BD` | `A+0x90 + mode*4` |
| Freestanding body yaw | checkbox | `2716923F` | `A+0x100` |
| Edge yaw | checkbox | `8C526C4F` | `A+0x68` |
| Freestanding | checkbox + hotkey | `86C04DC4` / `697E8050` | `A+0x7C` / hotkey `A+0xC8` |
| Roll | slider -45..45 | `A1DFC38D` | `A+0x114` |
| Fake lag: Enabled | checkbox + hotkey | `F9BBEC7B` / `27D21BD4` | `0x43468D64` / hotkey `0x43467E10` |
| Fake lag: Amount | combo: Dynamic 0, Maximum **2**, Fluctuate **3** | `2A71D5FC` | `FL+0x1C` |
| Fake lag: Variance | slider 0..100 % | `CA9768E6` | `FL+0x30` |
| Fake lag: Limit | slider 1..15 (default 13) | `F17FEF11` | `FL+0x44` |
| Slow motion | checkbox + hotkey | `4DF394FF` / `7293DE2A` | `M+0x180` / hotkey `0x434684AC` |
| Leg movement | combo: Off 0, Always slide 1, Never slide 2 | `8F8A4366` | global `0x434685F8` |
| On shot anti-aim | checkbox + hotkey | `B2467427` / `8F4F3C91` | `O+0x40` / hotkey `O+0x44` |
| Fake peek | checkbox + hotkey | `8494FC0D` / `AE772257` | `O+0x90` / hotkey `O+0x94` |

Fake duck is not in this tab: it is the Rage tab's "Duck peek assist" (hotkey `0x43467C8C`).

## Feature objects

| object | ctor (vtable writes) | createmove-style vtable (at `+8`) | notes |
|---|---|---|---|
| AA `A` | `0x43490440..` | `0x4346F2E0`: slot 2 `aa_micromove_roll` 0x4339F3BF, slot 4 `aa_createmove` 0x4332D1C6, slot 6 `aa_fake_animstate_update` 0x433470E4 | `this = A+8` |
| Fake lag `FL` | `0x434901F0..` | `0x43470390`: slot 4 `fakelag_createmove` 0x433A069B, slot 6 `fakelag_on_shot` 0x433A0EFE | vtable `FL+0` = `0x4347290C` holds the trigger predicates |
| Exploits `O` (on-shot / fake peek / double tap) | `0x4347DF2F..` | `O+0x18` = `0x4346EDD4`, slot 4 `exploit_createmove` 0x433CE4BC | |
| Movement `M` | `0x4348FA98..` | `0x43470770` | slow motion / fake duck run in `movement_main` 0x4336F912 |

`A` constants, written by the ctor (A-relative):
`+0x134` 60, `+0x138` 180, `+0x13C` 118, `+0x140` 58, `+0x144` 179, `+0x148` 90, `+0x14C` 20,
`+0x150` 89, `+0x154` 0.75, `+0x19C` 1.01 (micro-move), `+0x15C` skitter table (12 floats)
`{-1, 1, 0, -1, 1, -1, 0, 1, -1, 0, 1, 0}`. State: `+0x130` flags, `+0x190` choke-cycle counter,
`+0x198` spin accumulator, `+0x18C` frozen yaw, `+0x1A8` freestanding yaw (FLT_MAX = none),
`+0x1A0` opposite side cache, `+0x1D8` shadow ("fake") animstate copy (0x348 bytes), `+0x520` fake
bone matrix.

### createmove context (`edx` of every slot-4 call; `ctx`)

| offset | meaning (inferred) |
|---|---|
| `+0x00` | flags: `2` can secondary-attack, `8` jump/ground (?), `0x40` attacking this tick, `0x80` can-choke override, `0x400` can fire, `0x4000`, `0x40000` on ground (?), `0x80000` edge yaw applied, `0x100000` aimbot fired, `0x200000` near bomb (?) |
| `+0x08` | `bool* bSendPacket` |
| `+0x0C` | active weapon |
| `+0x20 / +0x24` | original view pitch / yaw |
| `+0xAC` | tick count stamp |
| `+0xC0` | speed (?) |
| `+0xD8` | weapon id (0x31 C4, 0x40 revolver) |
| `+0xDC..E4` | local origin |
| `+0xFC` | choke limit for this tick |
| `+0x104` | move type (8 noclip, 9 ladder) |
| `+0x10C / +0x168` | eye position / predicted eye position |
| `+0x124` | weapon type (0 knife, 7 C4, 9 grenade) |
| `+0x150 / +0x180` | velocity / previous velocity |
| `+0x15C` | choked commands |

Global `0x434759C0` = per-tick packet flags: `0x200` = "send this tick" (fake lag must not
choke), `0x400` = cleared together with it, `0x40` = fake duck active, `0x42` set by fake duck
(manual crouch / duck cooldown), `0x10000` = quick stop "duck" (skipped during fake duck),
`0x80` slow motion. `fl_can_choke` (0x433FFD63) refuses to choke while `& 0x600`.

## Pitch (`aa_createmove` 0x4332D6E2..0x4332D8DE)

Only if animstate exists (`local + slot 0x43467F4C`, the `CCSGOPlayerAnimState*`).

```
mode = pitch
if (ctx.flags & 0x200000 && cmd.buttons & IN_USE && team == CT) mode = 1   // (?) defusing
if (mode == 4) { RandomSeed(cmd.command_number); mode = RandomInt(1, 5); }  // 4 = "keep" if rolled
switch (mode) {
 case 1 Default: pitch = 89
 case 2 Down:    pitch = (A.flags & 8 && sub_433E533F(..) == 100) ? -180 - ctx[0x9C] : 89   // (?) extended
 case 3 Minimal: pitch = clamp(animstate[0x340], -89, 89)   // animstate aim-pitch limit (?)
 case 5 Up:      pitch = (A.flags & 8) ? 180 - ctx[0x9C] : -89                            // (?)
 case 6 Custom:  pitch = (float)pitch_custom
 default:        keep
}
cmd.viewangles.x = pitch
```

`A.flags & 8` is set when the local "defusing" byte (slot `0x4346A7E0`) is set, or IN_USE near the
bomb as CT. It also freezes yaw (see the end of yaw). The `±180 - x` pitches are only used on that
path; the meaning of `ctx+0x9C` is unknown.

## Yaw

### Base and modes (`aa_createmove` 0x4332E5BC..0x4332E837)

```
yaw = &cmd.viewangles.y
if (yaw_mode != 0) {
  if (yaw_base == At targets && target valid)
     *yaw = calc_yaw_xy(q(target.xy) - q(origin.xy))    // q() = snap to a 0.25 u grid
  if (!aa_freestanding_yaw(...))                         // 0x4338A172, see Freestanding
     *yaw = aa_yaw_mode(*yaw, yaw_off[yaw_mode], yaw_mode, &spin_acc)
}
```

`aa_yaw_mode` 0x433D2118 (`base` = current yaw, `off` = offset for this mode):

| mode | result |
|---|---|
| 0 Off | `base` |
| 1 180 | `base - 180 + off` |
| 2 180 Z | `t = clamp((ctx[0x158] + 300) / 600, 0, 1)`; `base - 90 - 180*t + off`. `ctx+0x158` is probably the vertical velocity, which makes the yaw sweep from -90 to -270 with z speed (?) |
| 3 Spin | `spin_acc` (absolute). Each new choke cycle (choked == 0): `spin_acc = normalize(spin_acc + off)` |
| 4 Crosshair | if a target exists: `base - 180 + clamp(normalize(calc_yaw(target - origin) - view_yaw) * 10, -90, 90)`; otherwise like 180 |
| 5 Static | `off` (absolute world yaw) |

### Jitter (0x4332E64A..0x4332E833), added to the yaw

`cycle` = `A+0x190`, +1 per choke cycle.

| mode | added |
|---|---|
| 1 Offset | `cycle & 1 ? off : 0` |
| 2 Center | `cycle & 1 ? off/2 : -off/2` |
| 3 Random | `RandomSeed(cmd.command_number); RandomFloat(-|off|/2, |off|/2)` |
| 4 Skitter | `skitter[cycle % 12] * clamp(|off|, 20, 90)` |

The final yaw is normalized to (-180, 180]. If `A.flags & 8` (defusing / using), the yaw is
replaced by the frozen yaw `A+0x18C` (the last yaw before the freeze).

### At-targets target (`aa_update_target` 0x4335BA8E)

Once per tick: picks the target (`0x433269C4` or `0x433CC1A8`, depending on a flag) and stores
handle `0x4346DB1C`, position `0x4346DB20..28`, a flag at `0x4346DB2C` and a time at `0x4346DB18`.
Freestanding, freestanding body yaw and the fake-lag peek trigger use the same target.

0x4346DB1C holds a handle (verified 2026-10-20): both pickers store `ent->GetRefEHandle()` (vfunc 2, then deref):
`0x433CC5EA mov eax,[ecx]; call [eax+8]; mov eax,[eax]; mov [0x4346DB1C],eax` (and the same at
`0x43422C57..6A`); `0x433269C4` does the same at `0x43327366 call [eax+8]; 0x4332737B mov eax,[eax];
mov [esp+0xA4],eax`, then rep-movsd of a 10-dword record into `0x4346DB14` (so +8 = DB1C).
Readers: the force-fake-duck gate `0x4335735D mov ecx,[DB1C]; cmp ecx,-1; ... call [entlist+0x10]`
(GetClientEntityFromHandle, vfunc 4); Early rescan `0x4335629A mov eax,[DB1C]; cmp eax,-1; movzx eax,ax`;
`0x4334841B` same `movzx ecx,ax` (else 0x1FFF); fake-lag trigger `0x4339474A cmp eax,[ecx+0x68]` (stored handle).
None = 0xFFFFFFFF (`or [0x4346DB1C],-1` at 0x4335BAFD / 0x433275E5; readers test `cmp ..,-1`).

## Edge yaw (`aa_createmove` 0x4332D90A..0x4332E5B4)

Runs when Edge yaw is on, `ctx+0xC0 < local field (slot 0x434685CC)` (speed < max speed?), and
move type != ladder.
- Eye = abs origin + (0, 0, 56). Sweep 20 directions (0..2π, step π/10 = 0.314159): trace
  (`sub_433CC0F2`, engine trace vfunc +4 with filter `0x43468304`) 48 units out from the eye
  (a second point at 30 units is also built). A hit counts when `fraction < 1` (or solid) and the
  plane normal is a wall (`normal.z < 0.1`): `walls++`, sum `-normal`; if
  `dot(-normal, dir) >= 0.5` also `facing++` and sum those normals separately.
- Need `walls >= 2` and `facing >= 1`. Wall yaw = `atan2(avg facing normal) * 57.2958`. Reject if
  `|normalize(view_yaw - wall_yaw)| > 120`.
- Confirm with a trace from the eye 30 u along the averaged normal, z + 8: if it hits
  (`fraction < 1`, not start-solid) a floor-like plane (`normal.z > 0.7`): `yaw = wall_yaw`,
  `ctx.flags |= 0x80000`, `A+0x1A8 = FLT_MAX` (the edge yaw wins over freestanding).
- Otherwise: `k = clamp(remainder(view_yaw - wall_yaw, 360) * 1.5, -90, 90)`; if `|k| > 20`,
  `wall_yaw -= k`; then the remainder vs the second average picks `wall_yaw ± 90` (?) and is
  applied the same way.

## Freestanding (yaw) (`aa_freestanding_yaw` 0x4338A172 → `freestand_eval_sides` 0x433F41AF)

```
if (!freestanding || !hotkey) return false
if (A.flags & 8) { use cached A+0x1A8 if != FLT_MAX }
need target
eye = ctx.eye (or ctx.predicted_eye when speed <= 2, |pitch| != 0, 0 < cmd.forwardmove < 10)
eye.z += ctx[0x164] + 4
enemy = target.pos + (0, 0, 64)
if (freestand_eval_sides(eye, enemy, ..., &dir, &total)) A+0x1A8 = atan2(dir.y, dir.x) * 57.2958
else if (total > 0) { A+0x1A8 = FLT_MAX; A+0x1AC = 0 }
yaw = A+0x1A8 (if set) → return true
```

`freestand_eval_sides`: f = 2D unit vector eye → enemy, r = f × up. Three candidates (struct
`{int max_pct, int sum_pct, int dmg, vec3 dir}`): `0` = +r side, `1` = -r side, `2` = back (-f).
`freestand_build_traces` (0x43381817) makes 12 segments, candidate = i % 3:
- 0..2: from eye + dir*12 (sides) / eye (back) to the enemy;
- 3..4: from eye + dir*22 to the enemy (5 disabled);
- 6..8: eye + dir*22 / eye → enemy + r*50; 9..11: → enemy - r*50.

Each segment runs a bullet simulation (`freestand_trace_side` 0x433D094E → `sub_43329D2B`, an
autowall with filter `off_4346EEBC`); `cand.dmg += damage`,
`pct = round(frac_travelled * 100 / 25) * 25`, `cand.sum_pct += pct`,
`cand.max_pct = max(...)`. Segments 6+ on the sides only run when the side already has damage, and
then start at eye + dir*10.

Decision (`freestand_is_decisive` 0x43407226, then `freestand_pick_side` 0x433B87F9):
- not decisive if both sides have the same dmg and max_pct; decisive if
  `(min_dmg == 0 && max_dmg != 0) || (min_max_pct < 50 && (dmg_range > 5 || pct_range > 25))`;
- if back has no damage: only +r damaged → pick -r; only -r damaged → pick +r;
- otherwise the candidate with the lowest damage, ties broken by the lower sum_pct.
- the result is the chosen candidate's direction → yaw. **This is damage-based (autowall), not just
  wall distance.**

## Body yaw / desync

### Desired body yaw `b` (`aa_body_yaw_value` 0x43365675, `ecx = A`)

```
if (fs_body_yaw) {
  if (rage_shot_tick != ctx.tick && aa_fs_body_yaw(..., &b)) return b          // 0x433EFAAA
  if (rage_shot_tick == ctx.tick == rage_target_tick && aa_fs_body_yaw_aimtarget(..., &b)) return b
}
mode = body_yaw
if (rage_shot_tick == ctx.tick && !(mode == Static && static_off == 0)) mode = Opposite
switch (mode) {
 Opposite: d = normalize(yaw - fake_animstate.goal_feet_yaw)       // A+0x258 = shadow animstate +0x80
           if (|d| > 5) A+0x1A0 = d > 0 ? -60 : 60
           return A+0x1A0
 Jitter:   if (jitter_mode == Skitter) return skitter[cycle % 12] * 60
           v = body_off[Jitter]
           pair = v == -180 ? {-179, 0} : v == 0 ? {-179, 179} : v == 180 ? {0, 179}
                : (RandomSeed(v), {RandomFloat(-max, 0), RandomFloat(0, 179)})   // fixed by seed v
           return pair[cycle & 1]
 Static:   return (float)body_off[Static]
}
```

`rage_shot_tick` / `rage_target_tick` / `rage_target_pos` are `0x434759C8` / `0x434759CC` /
`0x434759D0`, written by the ragebot (0x43354E00, 0x43355185) when it has an aim point / fires.
When the ragebot has a target this tick and the Rage checkbox `0x59BD212A` (cfg `0x43468410`,
name unknown) is on, the AA yaw is first turned to `calc_yaw(rage_target - origin) - ctx[0xA0]`
(0x4332E8BD).

### Max desync (`animstate_desync_range` 0x433EAEEB)

Stock server formula:
`m = (clamp(feet_speed_fwd_side @+0xF8, 0, 1) * (stop_to_full_run @+0x11C * -0.3 - 0.2)) + 1`;
if `duck @+0xA4 > 0`: `m += duck * clamp(@+0xFC, 0, 1) * (0.5 - m)`.
`min = animstate[0x334] * m`, `max = animstate[0x338] * m` (±58 * m).

### Applying it (`aa_createmove` 0x4332E837..0x4332EE8F)

Skipped when `ctx.flags & 0x40` (attacking), when the tick cannot choke (`ctx_can_choke`), on the
command the last shot was fired with (`0x434759F4`), or when Body yaw is Off.

```
bc   = clamp(b, min, max)
feet = animstate->goal_feet_yaw (+0x80)
d    = normalize(yaw - feet)
if ((int)b == 0) {                                        // 0x4332EC28: recentre
   e = normalize(yaw - bc - feet)
   if (|e| >= 5 && choked < limit) {
      *send = false
      e += sign(e) * max                                  // overshoot so the feet catch up
      yaw = |e| <= 180 ? feet + e : feet -/+ 179          // the closer of the two wraps
   }
   else if (!*send) yaw = yaw - bc
}
else if (!*send && choked < limit) {                      // choke tick: drag the feet
   t   = (clamp(|b|, 60, 180) - 60) / 120
   amt = 118 + t * ((0.75 * max + 179) - 118)
   if (b > 0) yaw -= (d > 0 ? amt : 118)
   else       yaw += (d < 0 ? amt : 118)
}
else {                                                    // about to send
   if (b > 0 && d < 0 && choked < limit) { yaw -= 118; *send = false }   // feet on the wrong side
   if (b < 0 && d > 0 && choked < limit) { yaw += 118; *send = false }
}
cmd.viewangles.y = normalize(yaw)
```

So the desync is a **choke/send cycle**: the sent command keeps the real yaw; every choked command
uses yaw ∓ 118° (up to ~222° for large body-yaw values) so the server's goal-feet yaw is pushed to
the clamp on the requested side. If the feet end up on the wrong side at send time, one more
command is choked. **There is no LBY-timer break in the AA**; the stock LBY update prediction
(`lby_update_predict` 0x4340BD50: +0.22 s while moving, +1.1 s after a >35° delta) is only called
from 0x433F7301 / 0x433F8AB6 (animation code, probably for the resolver).

### Fake animstate (`aa_fake_animstate_update` 0x433470E4, slot 6)

On every sent packet (when AA and Body yaw are on): copy the local animstate (0x348 bytes) to
`A+0x1D8`, swap it in, run `CCSGOPlayerAnimState::Update` (`sub_433A0F80`) with the sent angles,
run SetupBones into `A+0x520`, swap back. This is the server-side ("fake") state. Opposite uses its
goal feet yaw (`A+0x258`); the fake chams probably use the matrix.

### Freestanding body yaw (`aa_fs_body_yaw` 0x433EFAAA)

Needs a target, Yaw base = At targets, and the yaw within 90° of facing away from the target
(`|normalize(calc_yaw(origin - target) - yaw)| <= 90`).
For each of `{+max, 0, -max}`:
1. temporarily set the local eye angles (`slot 0x43467A60 +4/+8`) to (cmd pitch, yaw) and pose
   parameter 11 (`body_yaw`, `slot 0x43467D78 +0x2C`) to `clamp((b + 60) / 120, 0, 1)`;
2. SetupBones (`sub_43388720`, mask 0x300);
3. head hitbox centre, radius `r * 0.7`, 5 points on a half circle facing the enemy (offset tables
   `{-1, -0.5, 0, 0.5, ..}` × `{0.25, 0.75, 1, 0.75, ..}`);
4. for each point, a ray from the enemy eye (target + 64 z) through the point, 40 units past it:
   `ray_hits_body_before_head` (0x433375AC) is true when a hitbox of group 2 / 3 (chest / stomach)
   is hit before the head.

The side with the most covered points wins (`*out = b`); the call succeeds when best > worst.
Angles and pose parameters are restored afterwards. `aa_fs_body_yaw_aimtarget` (0x433B7773) does
the same against the ragebot's target point.

### Micro-movement and roll (`aa_micromove_roll` 0x4339F3BF, slot 2, before prediction)

Runs when AA is on, (Body yaw on or Roll != 0), not frozen, no buttons in `0x63A`, move type WALK,
and not in freeze time. The command is predicted (`sub_433B0D5C` + `sub_433D7606`); if the
predicted speed is < 2:
- if `[0x434757DC]` == 0 → `*send = false` (?)
- Body yaw on: `m = A+0x19C` (starts at 1.01, sign flipped every call). If ducking (IN_DUCK →
  `duck = min(1, duck + interval * 0.8 * duck_speed)`, else decayed), or `FL_DUCKING`:
  `m /= duck * 0.34 + 1 - duck` (undo the crouch speed scale). `cmd.forwardmove = fwd == 0 ? m :
  fwd ± |m|`.
- Roll != 0 and no attack (`0x801`) and `gamerules_flag_valve_ds_q()` false:
  `cmd.viewangles.z = roll`.

## Fake lag (`fakelag_createmove` 0x433A069B, `this = FL+8`)

```
if (choked == 0) { cycle++; target = 0 }
accel = vel - prev_vel
if (gamerules_freeze_period_q()) return
if (!fakelag_enabled()) { ...; return }                 // 0x4333FD0C: 0x43468D64 && hotkey
lim = ctx.limit (0xFC)
if (amount == Maximum) target = lim
else {
  var = ceil(lim * variance / 100); lo = max(lim - var, 0); hi = lim
  if (amount == Fluctuate && cycle & 1)
     rnd = var ? (RandomSeed(cycle), RandomInt(0, var) >> 1) : 0
  else {
     if (amount == Dynamic && speed2d^2 > 4) {
        // walk forward tick by tick: v += accel/2; p += v * interval
        // first tick where |p - cycle_start_pos| > 64 (sqrt 4096) → lo = n, hi = min(n + 1, lim)
     }
     if (lo != hi) { RandomSeed(cycle); rnd = RandomInt(lo, hi); if (rnd == prev) rnd ±= 1 }
     else rnd = lo
  }
  FL.rnd = rnd                                           // +0x50
  aa_update_target(...)
  // triggers (raise the target):
  if (!fakelag_target_trigger() && FL.flags & 4 && choked == 0) { FL.flags &= ~4; target = lim }
  if (moving 0.1 < speed < 260, on ground, not frozen, weapon type 0 (?)) {
     enemy = nearest player within 500 u (2D)
     if (dot(velocity, dir to enemy) > 0) target = rnd           // walking toward an enemy
     else if (< 0) flags = 0x200                                 // moving away: send
  }
  if ((valve_ds && choked + 1 >= 3 && engine vfunc 0x380 (voice?)) || last_on_shot_tick == tick)
     flags = 0x200
  if (fl_trig_peek_q()) { target = lim; t_peek = curtime }       // vtable +48
  else if (|curtime - t_peek| < 0.75) target = lim               // keep max for 0.75 s
  if (tick % 100 == 0 || fl_trig_weapon_switch() || fl_trig_zoom() || fl_trig_reload()
      || (speed > 2 && (fl_trig_velocity_changed() || fl_trig_breaks_lc())))
     target = max(target, rnd)
}
if (choked < lim && choked < target) *send = false
```

Triggers (vtable `0x4347290C`):

| slot | address | condition |
|---|---|---|
| 9 | `fl_can_choke` 0x433FFD63 | `!(flags & 0x600) && choked < limit && (FL+0x5C <= 0 \|\| choked < FL+0x5C)` |
| 10 (+40) | `fl_trig_velocity_changed` 0x433861F7 | `dot(n(vel), n(prev_vel)) < 0.999848` (1°) or the 2D speed changed by more than 2 |
| 11 (+44) | `fl_trig_breaks_lc` 0x4340B019 | speed >= 80, (limit > 7 or ctx flag 0x4000), IN_JUMP when on ground; simulate `pos += (vel + accel) * dt` with gravity for ticks choked + 1..limit; true when it leaves 64 u (4096) of the last sent position |
| 12 (+48) | `fl_trig_peek_q` 0x4332C670 | target-based check from the predicted eye (`ctx+0x168`): peek (?) |
| 13 (+52) | `fl_trig_reload` 0x433E3041 | IN_RELOAD with ammo in the clip |
| 14 (+56) | `fl_trig_weapon_switch` 0x433CCBA8 | `cmd.weaponselect != 0` (gun) or holding C4 / grenade |
| 15 (+60) | `fl_trig_zoom` 0x4333C7AC | IN_ATTACK2 on a zoom weapon, next secondary attack ready |

`fakelag_target_trigger` (0x43394735, `ecx = FL`): speed > 2, the AA target is the handle stored
in `FL+0x70` (?), `FL+0x50 & 2` clear, target flag `0x4346DB2C` set, and more than 0.2 s since the
last trigger (`FL+0x54`) → send this tick (`0x200` set, `0x400` cleared), `FL+0x50 |= 4`,
`FL+0x54 = curtime`, return true. When it returns false and `& 4` is set, the next cycle start
(choked == 0) clears the bit and uses the full limit.

**Summary:** Maximum always chokes up to the limit. Dynamic and Fluctuate choke `rnd` ticks only
when a trigger fires (movement change, will-break-LC, peeking toward an enemy, reload / switch /
zoom, every 100 ticks), otherwise they send every tick. Dynamic sizes `rnd` to the ticks needed to
move 64 u (randomised between n and n+1). Fluctuate uses small values (`RandomInt(0, var)/2`) on odd
cycles and the normal random range on even cycles. A shot sets "send" (`fakelag_on_shot`
0x433A0EFE stores the tick in `FL+0x84` and sets `0x200`).

## On shot (in `aa_createmove` 0x4332D407..0x4332D485)

On the tick a shot leaves (aimbot shot `0x100000`, or can-fire + IN_ATTACK, or IN_ATTACK2 with
revolver / knife) the AA is skipped completely (the shot goes out with real angles). With a knife
the command is also choked when possible and `0x434759C0 |= 0x200`. Grenades: during the throw
(`m_fThrowTime > 0` and due) the AA is skipped and the command choked.

**On shot anti-aim** itself is the exploit object (`exploit_createmove` 0x433CE4BC, mode
`this+0xF4`). Mode 2 (?): when charged (`+0x104 >= +0xFC`) and not C4 / revolver / grenade, it
sets the shift flag (`+0x14 |= 0x10`) and forces the packet to be sent around the shot, so the shot
command is sent with the AA angles and the tickbase shift hides it ("hide shots"). Mode 3 (?) sets
`pitch = 89`, `yaw = rand * 360 - 180`. Which mode is the menu's "On shot anti-aim" and which is
double tap is not confirmed.

## Use / "legit" AA (0x4332D5E2..0x4332D69A)

There is no separate manual or legit AA mode in native code (manual arrows are a Lua thing). With
IN_USE held:
- CT: AA stays on only if `sub_4340AEDA(local)` is true (?: defusing / near the bomb), else off;
- T: AA stays on only when holding C4 (id 0x31) inside a bomb zone, else off.

While it stays on, the yaw is frozen (`A.flags & 8`) and the pitch is forced to Default for CT.
AA is also off with Enabled unchecked, in noclip, on ladders (grenade / C4 paths), while the chat is
open (`sub_43384AE8`, `CCSGO_HudChat`) (?), and while frozen in freeze time.

## Slow motion (`movement_main` 0x4336F912, 0x43371E8F..)

Active when (Slow motion && hotkey) or fake duck (`0x434759C0 & 0x40`):

```
flags |= 0x80
max  = min_same_sign(local.m_flMaxspeed, weapon max speed)
base = (max - 1) * 0.34
wave = |frac((cmd.command_number % 1000) * interval * 7) - 0.5| * 2 * 4    // 0..4, 7 Hz triangle
speed = base - wave
→ movement clamp to `speed` (0x4337CA9F)
```

0.34 is the walk fraction (= shift-walk speed), minus a small 7 Hz oscillation (0..4 u/s) so the
speed is not constant.

## Fake duck (Rage "Duck peek assist", `movement_main` 0x4336FA5F..0x4336FE60)

Hotkey `0x43467C8C`, mode byte `0x43467CEC`; not while IN_JUMP.
- Standing (velocity^2 < 10): IN_DUCK is held; it is released when `curtime - X > duck time + 0.75`
  (stand-up timing).
- Main path (needs `m_flDuckSpeed >= 6`):
  `n = min(max_process_ticks - 1, fakelag_limit)` (`sub_433A13ED`, `*M+0x548` = fake lag limit);
  `n < 3` → off. `flags |= 0x40`. For n > 9:
  `IN_DUCK` on; `thr = clamp(n / ((8i + 6.4i) / (8i * 6.4i)), 0, 1)` (i = interval) is the duck
  amount reachable in n ticks; once `m_flDuckAmount >= thr`, mark "ready" (`M+0x544`). While
  choked < n: `*send = false`; unduck (`buttons &= ~IN_DUCK`) as long as the remaining ticks are
  enough to get back to `thr` before the send tick, or while the duck amount is above `thr`. The
  result: you stand up while choking and are fully ducked on the sent command.
- The fake duck also enables slow motion (`0x40`). Constants: 0.8 (`0x43472C90`), 8
  (`0x43472598`), 0.99 (`0x434701C8`), 6 (`0x43472708`).
Exact timing formula: see "Fake duck (complete)" at the end of this file.

## Leg movement (`leg_movement_buttons` 0x433F1594, `ecx = cmd`)

Rewrites `IN_FORWARD | IN_BACK | IN_MOVELEFT | IN_MOVERIGHT` (`0x618`) from forwardmove /
sidemove:
- Off (0): buttons matching the move direction (fwd > 0 → IN_FORWARD, side > 0 → IN_MOVERIGHT,
  ...);
- Always slide (1): reversed buttons (fwd > 0 → IN_BACK, ...); the legs slide because the
  animation reads the buttons;
- Never slide (2): all four bits cleared.
- A command found in the 150-entry ring `0x43476090` (`[cmd % 150] == command_number`) is forced to
  mode 1 (skipped while `[0x434757DC]` != 0 unless `dl`).
Which mode name maps to which branch: (?) (values follow the menu, branches read from code).

## Roll

See micro-movement: `cmd.viewangles.z = (float)roll` in slot 2 when not attacking and the
gamerules flag (`gamerules_flag_valve_ds_q`, probably `m_bIsValveDS`) is off.

## Uncertain / left

- `ctx` flag bits and several `ctx` offsets are inferred (marked above).
- Pitch Up / Down "extended" branch (`A.flags & 8`, `ctx+0x9C`, `sub_433E533F(..) == 100`).
- 180 Z input `ctx+0x158` (vertical velocity?).
- Edge yaw fallback branch details.
- `fl_trig_peek_q` (0x4332C670) only skimmed.
- On-shot AA vs double-tap mode numbers in `exploit_createmove`; the exploit object fields
  (`O+0x6C` int `2B56E048`, `O+0xBC` bool `0889939F`) are not named.
- Fake duck duck-speed timing; leg movement mode → branch mapping.
- Rage checkbox `0x59BD212A` that turns the AA towards the ragebot target.
- Slot 1 of `A` (0x4337D653, shared by many features) and the remaining `movement_main` paths
  (quick stop, ...) not read.

## AA after a choked shot

Question: madrillasense keeps a mid-choke shot command choked (fake duck, e.g. shot at choke 7 of 14:
`*ws->sendpacket = false`, `g_move_flags &= ~0x200` after rage slot 4 and fake lag slots 4 / 6).
Afterwards the model looks stuck on the shot angles, with SCAR-20 / G3SG1. Why?

### 1. `aa_createmove` has no "shot not sent yet" state

Every on-shot skip is decided from the current command only (0x4332D3D2..0x4332D485):

```
if (ctx.movetype == 8) return                                   // noclip
wt = ctx.weapon_type (+0x124)
if (wt == 9 || *g_p_last_outgoing_cmd == A.grenade_latch (this+0x150))  goto grenade_path   // 0x4332D48A
if (wt != 7 /*C4*/ &&
    ( ctx.flags & 0x100000                                       // burst refire (Glock / FAMAS), see below
   || (ctx.flags & 0x400 /*can fire*/ && cmd.buttons & IN_ATTACK)
   || (ctx.flags & 2 /*can attack2*/ && cmd.buttons & IN_ATTACK2 && (item == 64 revolver || wt == 0 knife)))) {
    if (wt == 0 && ctx.choked < ctx.limit) { *send = false; g_move_flags = (g_move_flags & ~0x400) | 0x200 }
    return                                                       // AA skipped for THIS command only
}
// 0x4332D5E2, only when ctx.flags & 0x40 (= sub_433E3CFB: "reduce aim step" / restricted mode, not "attacking"):
//   ws cmd copy buttons (ctx+0x44) & IN_ATTACK -> return
```

- The only command-number-keyed globals read by `aa_createmove` are `0x434759F4` (body yaw is skipped on
  `cmd# == 0x434759F4`; written at 0x4335B710 by the DT shift execution = the command after the shifted
  ones, so DT only) and the grenade latch `this+0x150` vs `*g_p_last_outgoing_cmd` (grenade throw only).
- `0x434759C4` / `0x434759CC` (last shot cmd / target tick), `FL+0x84`, ws flag `0x1000`, `obj+0x178 & 0x800`
  are **not** read by AA. `g_move_flags & 0x600` is only tested on the grenade path (0x4332D57F).
- ctx flag `0x100000` is not "aimbot fired": `fill_ctx` (0x433D3CA5 / 0x433D4A13, `can_fire` 0x4333D377)
  sets it when the third `can_fire` output is set. That output is true only for item 4 / 10
  (Glock / FAMAS) in burst mode, with burst shots left and burst time reached. It also does
  `cmd.buttons |= IN_ATTACK`.

**So statically AA runs again on the next command after a shot, sent or not.** If the *command*
viewangles of the held commands really stay on the aim angles, skeet's AA is not the cause. Either
the commands still fire (`can_fire` && IN_ATTACK), or something else writes the angles (madrillasense
`own_rage`, Lua). (?) This was not checked at runtime.

### 2. What does stay on the shot angles: the animation (`g_shot_angles_rec`)

| address | name | meaning |
|---|---|---|
| `0x434759DC` {int cmd, float pitch, float yaw} | `g_shot_angles_rec` | last shot command and its angles |
| `0x434759E8` (same layout) | `g_shot_angles_rec_prev` | the previous one (shifted in when a new cmd# is recorded) |
| `0x43475B2C` | `g_p_last_outgoing_cmd` | `int*` = clientstate `lastoutgoingcommand` (`cmd# = *p + choked + 1`, 0x433D53BB / 0x43401984) |
| `0x43468D7C` | `g_nospread_off` | 1 on normal (spread) servers (written from `weapon_accuracy_nospread`, 0x43384777) |

Writer: rage slot 6 0x4335CBFB. On a command that fires (same three conditions as AA), it calls
`shot_angles_record` 0x433DF660 with `(ctx+0xAC = cmd#, &cmd.viewangles)`. Reset: 0x433D6630 (-1).

Reader: `shot_angles_override_q` 0x43384C9E `(ecx = cmd#, edx = float angles[2])`:
```
if (!g_nospread_off) return false
for rec in {g_shot_angles_rec, g_shot_angles_rec_prev}:
    if (rec.cmd > *g_p_last_outgoing_cmd && rec.cmd <= cmd#) { angles = {rec.pitch, rec.yaw}; return true }
return false
```
It is called from:
- `local_anim_update` 0x433F5699, for every command (feature #1 slot 6). The local animstate is
  advanced with the shot angles instead of `cmd.viewangles`;
- `aa_fake_animstate_update` 0x433472D6 (AA slot 6, sent commands only). The fake / server animstate
  of the sent packet uses the shot angles.

skeet assumes the shot command is the last one of its packet: on a shot, `rage_createmove` forces
`*sendpacket = 1` when `g_nospread_off` is set (0x43355E81..0x43355E8D), and `fakelag_on_shot` requests a
send. When madrillasense keeps the packet choked, `rec.cmd > last_outgoing` stays true until the
packet really goes out. Until then, **every following choked command is animated with the shot
angles, and so is the sent command's fake animstate.** This is the "stuck on-shot angles". It is
visual / animation state only and does not change `cmd.viewangles`. Nothing in shot logging reads
these two records: their only xrefs are 0x43384C9E, 0x433D6630 and 0x433DF660. The shot ring and miss
logging use `0x434759C4` and the others.

Other per-shot state that lasts until the send (not AA):
- `fakelag_createmove` 0x433A0B78: `FL+0x84 == *g_p_last_outgoing_cmd` → `0x200` on **every** held tick
  until a send. `fakelag_on_shot` stored the value on the shot tick.
- `rage_createmove` 0x4334FBAE: `g_nospread_off && choked != 0 && 0x434759C4 in (*last_outgoing, ws.cmd#)`.
  Then can-fire = 0 (`[esp+98h]`), so skeet's ragebot does not fire again before the send.

### 3. Local model "pop" (sent vs choked in the local anim)

- Feature #1 slot 6 0x4339FB7C calls `local_anim_update(anim_ctx, player, cmd, ws->sendpacket,
  ring[cmd%150] == cmd#, 1)`. Then, at 0x4339FBE5, **if `*ws->sendpacket == 0`**, it calls
  `anim_record_restore` 0x433CAE9B(player, `*g_p_last_outgoing_cmd`). That copies back the anim record
  of the last sent command (anim_ctx+0x3C, 0x53C per cmd) and sets abs angles to `{0, rec+0x1E4 foot
  yaw, 0}`, so the visible model is the last sent pose. If `*sendpacket` is true there, nothing is
  restored and the model shows this command's own pose.
- The end of `local_anim_update` (0x433F8B82) also reads `*sendpacket`. When it is set, the abs origin
  is saved to 0x4347BD30.
- Slot 7 0x43406B4B: when `*sendpacket && ws.flags & 0x10000000`, it sets anim_ctx+0x44 = cmd# and
  +0x48 = `*last_outgoing`, and restores that record. Flag 0x10000000 is set at 0x4335B786: hide shots
  (`E+0xF4 == 2`) with the last shot in (last_outgoing, cmd#].
- The `ring[cmd%150]` at anim_ctx+0x1AC is **not** "last command of a packet". It is written only by
  the hook 0x433D18B0 on player vtable slot 350 (0x578), which also calls 0x434011C8 on the animstate.
  In client.dll 1.38.8.1, slot 350 = 0x101B3440, which plays "Default.WalkJump". So it marks a
  jump / landing event command (?).
- Slot order within one command: all slot 4 (rage #13 → FL #26 → AA #28), then slot 5 (#4 exploits),
  then slot 6 (**#1 local anim first**, then #13 rage 6 → shot record, #26 `fakelag_on_shot`, #28 fake
  animstate). So `*sendpacket` must already be false **before the slot 6 pass**. madrillasense's
  `FakelagOnShotHook` re-choke comes too late for the local anim. Its RageHook and FakelagHook
  (slot 4) are early enough, **if the hold is armed on that tick**. If they did not apply on the shot
  tick, `*sendpacket` is still 1 from 0x43355E8D at #1 slot 6. The model then shows the shot command's
  own pose (standing mid fake duck, aim yaw) for one tick. That is the pop seen in the video.
- Slot-5 writers of `*sendpacket = 1` (`exploit` 0x4336663F): 0x43366B50 (grenade + exploit),
  0x43366F0B (DT, `E+0xF0 == 1` window), 0x43367219 (exploit). Slot 7 DT shift execution also writes it.
  Without DT / hide shots, the only post-ragebot "send" writer is the ragebot's own 0x43355E8D.

### 4. Auto snipers

There is no item-38 / item-11 / sniper-type check in `aa_createmove`, `fakelag_createmove`,
`fakelag_on_shot`, rage slot 6, `exploit_createmove`, `aa_fake_animstate_update` or `movement_main`.
The auto snipers differ only through `can_fire` (0x400, `m_flNextPrimaryAttack <= curtime`), which
becomes true again 0.25 s after a shot (SSG: 1.25 s). Any command with IN_ATTACK while can-fire is set
counts as a shot for AA (skip), rage slot 6 (new `g_shot_angles_rec`) and `fakelag_on_shot` (send).
This holds whoever set IN_ATTACK (user holding mouse1, Lua, `own_rage`). The ragebot pending-shot
gate (0x4334FBAE) only stops skeet's ragebot. So with an auto sniper, a held IN_ATTACK can start a
new shot inside the same or the next choke cycle, which a bolt-action rifle cannot. (?) Not confirmed
at runtime. Check `cmd.buttons & IN_ATTACK` and can-fire on the held commands.

### 5. Recommended fix (madrillasense side, no skeet patch)

1. **Make the hold effective before the slot 6 pass on the shot tick.** Arm the hold for the shot
   command, and keep `ApplyHold` in the rage slot 4 and fake lag slot 4 hooks, which already run before
   feature #1 slot 6. Make sure it fires even when Lua arms it late. The `fakelag_on_shot` (slot 6)
   re-apply can stay, but by then the local anim has already taken the "sent" branch.
2. **Stop the shot angles leaking into the held commands.** Wrap rage vtable `0x43472A00` slot 6
   (0x4335CBFB, same convention `ecx = obj+8, edx = ws, (player, cmd)`, retn 8). After the original,
   when this command is held (`ApplyHold` applied, `*ws->sendpacket == false`):
   ```cpp
   int* rec = reinterpret_cast<int*>(0x434759DC);   // g_shot_angles_rec {cmd, pitch, yaw}
   if (rec[0] == ws->cmd_number) rec[0] = -1;      // -1 is never > lastoutgoingcommand
   ```
   Equivalent: at the start of each held command (RageHook pre-call), for both 0x434759DC and
   0x434759E8: `if (rec[0] > *last_out && rec[0] < ws->cmd_number) rec[0] = -1`, where `last_out` is
   `**(int**)0x43475B2C`. Effect: the shot command keeps its real angles (AA skipped that command, as
   before). The following choked commands and the sent command are animated with their own (AA)
   `cmd.viewangles`, matching what the server processes. The shot ring and miss logging (`0x434759C4`,
   `0x434759C8`, `0x434759CC`, `obj+0x178`) are untouched.
3. For the auto snipers: on held commands, clear `IN_ATTACK` (after the ragebot) unless you really
   want a second shot in the cycle. Otherwise a ready auto sniper counts as shooting again: AA is
   skipped, a new shot record is written, and fake lag requests a send.
4. Optional: the per-tick `0x200` from fake lag (`FL+0x84 == *last_outgoing`) keeps coming until the
   send. The existing per-tick `ApplyHold` covers it, but only on ticks where Lua re-arms the hold.

Uncertain: whether the CS:GO server animates choked commands with the shot angles (skeet's model
says the sent packet shows them only because skeet always sends on the shot). The meaning of the
player slot 350 hook. Whether the reported "stuck" includes `cmd.viewangles` or only the model.

## Fake duck (complete)

Static read of `movement_main` 0x4336F912 (not a defined function in the IDB; junk bytes follow every
`test reg,reg / jnz +N`), plus everything that tests the fake-duck state. Supersedes the partial
section above. (?) marks what is inferred rather than read.

### Where it runs, what it reads

- `movement_main(ecx = M, player, weapon, cmd, &angles, bool* sendpacket, M+0x1AC)` is called from
  movement slot 2 0x4334659B, i.e. the **pre-prediction** feature pass (0x433D3483). So
  `m_flDuckAmount`, `m_flDuckSpeed`, `m_fFlags`, `m_vecVelocity`, `m_flLastDuckTime` are the values
  **before** this command is predicted (= result of the previous command), the same moment as
  gamesense `setup_command`. Second caller: DT shift execution (0x43328F31) for shifted commands.
- `M` = `*0x434759B0`. Fields:

| field | meaning |
|---|---|
| `M+0x534` | choked commands (`*0x434757DC` = clientstate chokedcommands), written by slot 2 right before the call |
| `M+0x538` | `cmd.buttons` at entry of `movement_main` |
| `M+0x53C` | raw `cmd.buttons` saved by movement slot 1 (0x4333F746), which runs in the earlier slot-1 pass (0x433D3315) |
| `M+0x540` | key bound to `+duck` (engine binding lookup at 0x4337EBEF; 0x1B = unknown) |
| `M+0x544` | byte `ready` (long path) |
| `M+0x545` | byte manual-crouch latch |
| `M+0x548` | `int*` fake lag Limit slider (FL+0x44) |
| `M+0x51C` | byte phase of the short-path state machine (0..3) |
| `M+0x520 / 0x524 / 0x528` | short-path counters: pre-ticks (sent), unduck ticks (choked), duck ticks (choked) |
| `M+0x52C` | float: lowest duck amount of the cycle, read only by the camera fix (0 in the long path) |

Reset of `0x51C/0x52C/0x544` and `0x540 = 0x1B`: 0x433F4970. Every tick `movement_main` starts with
`g_move_flags &= 0xFFFD5F3C` (clears 0x1, 0x2, 0x40, 0x80, 0x2000, 0x8000, 0x20000).

Globals and constants:

| address | value / meaning |
|---|---|
| `0x43467C8C` | Duck peek assist hotkey (node hash D23ED2A7). `fakeduck_key_active` 0x4341D036 = hotkey active \|\| `g_move_flags & 0x100` (rage "force fake duck") |
| `0x43467CEC` `g_cfg_infinite_duck_q` | bool config node (hash D0CA5B87), bound right after a MISC > Movement checkbox (builder 0x4348B622). Movement slot 1 does `cmd.buttons \|= IN_BULLRUSH` on **every** command while it is set (0x4333F75A). Almost certainly **MISC > Movement > Infinite duck** (?) (label not decrypted). The real fake duck only runs with it on |
| `0x43467D7C` | ConVar `sv_timebetweenducks` |
| netvars | `m_flDuckAmount` (key 0x3309C0CF), `m_flDuckSpeed` (0xFB7E3404), `m_flLastDuckTime` (CBasePlayer, 0x4B798C6), `m_fLastShotTime` (weapon, 0x176A381), `m_vecVelocity` (0x36375C23), `m_fFlags` (0xE2FBE695) |
| floats | 10 `0x434724A8`, 0.75 `0x4346F014`, 6 `0x43472708`, 8 `0x43472598`, 0.8 `0x43472C90`, 0.99 `0x434701C8`, 1 `0x43470514`, 0.5 `0x43472240`, 0.001 `0x43470000`, 3 `0x4346FAF4`, 18 `0x43470430`, 46 `0x4346FD94` |
| `max_choke_ticks` 0x433A13ED | no gamerules: 7. Not Valve DS: `*0x43469274` (16 in the dump, runtime-patched at 0x4348BD89; server max process ticks (?)). Valve DS: 3 if queued matchmaking mode 1, else 7 |
| `duck_view_z(x)` 0x4331E7F5 | `46 + 18 * (1 - (3x^2 - 2x^3))`, eye height above origin for duck amount x |

Duck model (same as skeet's own duck simulation at 0x4339F614): holding `IN_DUCK`,
`d += 0.8 * duck_speed * interval` (cap 1); released, `d -= max(1.5, duck_speed) * interval` (floor 0).
The fake duck hardcodes `duck_speed = 8`: **a = 8i = unduck per tick, b = 6.4i = duck per tick**.

### Pseudo-code (0x4336FA59..0x43370191)

```
if !(m_fFlags & FL_ONGROUND)            goto INACTIVE
if cmd.buttons & IN_JUMP                goto INACTIVE
if !fakeduck_key_active()               goto INACTIVE         // hotkey || g_move_flags & 0x100

if !g_cfg_infinite_duck_q {                                     // ---- legacy "duck peek" ----
    if |m_vecVelocity|^2 > 10           goto END               // only when (almost) standing still
    cmd.buttons |= IN_DUCK
    if !weapon                          skip rest of movement_main
    if curtime - weapon.m_fLastShotTime > max(weapon->vfunc433(0) /*cycle time*/, sv_timebetweenducks) + 0.75
        cmd.buttons &= ~IN_DUCK
    goto END                                                   // net: crouch for cycle+0.75 s after a shot
}

// ---- user crouching with his own +duck key (not the FD key) ----
if (M.buttons & IN_DUCK) && M.duck_key != 0x1B && M.duck_key != fd_hotkey_vk {
    g_move_flags |= 0x42
    if !(M.raw_buttons & IN_DUCK)  M.latch = 1
    else if !M.latch               goto END
    if M.choked < 14 && m_flDuckAmount < 1  { *sendpacket = false; goto END }   // choke until fully down
    M.latch = 0; goto END
}
// ---- duck-key cooldown ----
if m_flLastDuckTime + sv_timebetweenducks > curtime {
    g_move_flags |= 0x42; cmd.buttons |= IN_DUCK; M.latch = 0; goto END
}
M.latch = 0
if m_flDuckSpeed < 6                    goto END               // gate: nothing forced, no 0x40
n = min(max_choke_ticks() - 1, *M.fl_limit)
if n < 3 { M.cam = 0; goto END }
g_move_flags |= 0x40                                            // "fake duck active"
d = m_flDuckAmount; i = interval; a = 8i; b = 6.4i

if n > 9 {                                                      // ---- long path (community servers) ----
    M.cam = 0
    cmd.buttons |= IN_DUCK
    thr = clamp(n / ((a + b) / (a * b)), 0, 1)                   // = n*a*b/(a+b): biggest amplitude whose
                                                                //   thr/a ticks down + thr/b ticks up fit in n
    if d >= thr  M.ready = 1
    if M.ready && M.choked < n {
        rem = n - M.choked
        k   = (int)(thr / b + 0.5)                              // ticks needed to duck 0 -> thr
        if rem >= k || d > thr   cmd.buttons &= ~IN_DUCK        // stand up first, duck for the last k
        *sendpacket = false
    }
} else {                                                        // ---- short path (n = 3..9; Valve: n = 6) ----
    cmd.buttons |= IN_DUCK
    top = 1 - a
    switch M.phase {
    case 0:
        if |d + b - top| <= 0.001          break                // one more duck tick reaches top
        if |d - top| > 0.001 { if d > top { *sendpacket = false; cmd.buttons &= ~IN_DUCK } break }
        // d == top: plan one cycle
        half = (n + 1) / 2; M.p2 = half; M.p3 = n + 1 - half
        best = 0; M.p1 = 0
        for j = 0; j < 10; j++ {
            x0   = 1 - a*(j + 1) - a*half                       // lowest duck amount after the releases
            diff = duck_view_z(x0) - duck_view_z(x0 + b*M.p3)   // eye at the bottom minus eye at the send
            if best >= diff  break
            M.p1 = j; best = diff; M.cam = x0
        }
        g_move_flags = (g_move_flags & ~0x400) | 0x200          // fake lag must not choke this tick
        M.phase = 1
        // fallthrough
    case 1:
        if M.p1 > 0 { M.p1--; cmd.buttons &= ~IN_DUCK; g_move_flags = (g_move_flags & ~0x400) | 0x200; break }
        M.phase = 2   // fallthrough
    case 2:
        if M.p2 > 0 { M.p2--; if M.choked < n { cmd.buttons &= ~IN_DUCK; *sendpacket = false }; break }
        M.phase = 3   // fallthrough
    case 3:
        if M.p3 != 0 { M.p3--; if M.choked < n  *sendpacket = false; break }   // IN_DUCK kept
        M.phase = 0
    }
}
if (cmd.buttons & IN_DUCK) && d + b > 0.99   cmd.buttons &= ~IN_DUCK    // never let it reach 1.0
goto END

INACTIVE:
    M.ready = 0; M.latch = 0; M.cam = 0                         // M.phase is NOT reset
    if (M.buttons & IN_DUCK) && M.duck_key != 0x1B && M.duck_key != fd_hotkey_vk   g_move_flags |= 2
END:
```

Sending: the fake duck never sets `*sendpacket = true`. It chokes while `choked < n`; at
`choked == n` it leaves the packet alone and fake lag sends. Fake lag slot 9 (0x4340354C) makes
`ws.limit = min(max_choke - 1, Limit)` = n even with fake lag off, and with fake lag off the default
`sendpacket = 1` sends. `ready` latches once per key hold; after that the cycle runs from whatever
`d` is.

Long path at 64 tick, n = 14, full duck speed (thr = 0.778, k = 8). `d` = value at the start of the
command:

| choked | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 | 13 | 14 (sent) |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| d | .80 | .675 | .55 | .425 | .30 | .175 | .05 | 0 | .1 | .2 | .3 | .4 | .5 | .6 | .7 -> .8 |
| IN_DUCK | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 1 | 1 | 1 | 1 | 1 | 1 | 1 | 1 |

So 7 release ticks (choked 0..n-k), 8 duck ticks, and the sent command ends at 0.8 (eye ~47.9,
visibly crouched). At 128 tick the same split gives thr = 0.389. Before `ready` it only holds
`IN_DUCK` (ducks down to thr) without choking.

### Everything else it touches

- **Slow motion**: `g_move_flags & 0x40` turns on slow motion (0x43371EAF), speed clamped to
  `(max - 1) * 0.34 - wave`. 0x42 (manual crouch / cooldown) also contains 0x40.
- **g_move_flags**: 0x40 = fake duck active, 0x02 = user crouching with his own key (also set on
  the inactive path), 0x200 / ~0x400 = short-path "send" ticks. **0x10000 is not fake duck**: it is
  quick stop's "duck" option (0x433720CA, also `IN_DUCK`), skipped while 0x40 is set.
- **IN_BULLRUSH**: only movement slot 1 sets it, on every command, while `g_cfg_infinite_duck_q`
  is on (independent of the FD key). The DT shift copies it from the real command. The fake duck code
  never touches it.
- **Ragebot shot timing** (`rage_createmove` 0x4334F7AE): with `g_move_flags & 0x40` the ragebot
  may fire only when `ws.choked >= ws.limit && choked > 0` (the send tick). It walks the commands
  choked in this packet (`input->m_pCommands[(cmd# - 1 - j) % 150]`, j < min(choked, history count
  `obj+0x1520`)), matches each with its ws snapshot (`obj+0x1524 + ((obj+0x151C + j) & 15) * 0x1F4`),
  and keeps the one with the **largest `ws+0x84` (eye.z - origin.z)**, i.e. the most standing choked
  command (choked = n - k = 6 in the table). It sets `obj+0x178 |= 2` ("ws from history"), sets
  curtime from that snapshot's tickbase, and scans targets from that eye. The shot (IN_ATTACK,
  angles, tick_count) is written into **that earlier choked command** (`[esp+0x28]`: 0x43355E04,
  0x433551C7, 0x43356120). That command is then re-finalized (movement fix, clamp, verified copy +
  checksum, 0x43358485..0x433584DD (?)). The sent command keeps its AA angles. Lua cannot edit
  earlier commands; the closest equivalent is to fire on `choked == n - k` and keep the packet held.
- **ctx**: `fill_ctx` 0x433D360F. When the FD key is active, `ws.flags |= 0x2000` (blocks the DT
  second shot) and, on ground, `ws+0x18C = limit - choked` (extra allowed tick_count, 0x4335610C).
- **Exploits**: `exploit_createmove` 0x43366751 / 0x433ABD59 skips its charge/arm block while
  `fakeduck_active()` (0x433305FB = `g_move_flags & 0x40 || key`). DT / hide shots are off during FD.
- **Freestanding** 0x4338A262: with FD active the trace height is `z + 68` instead of `eye + 4` (?).
- **Camera** `0x43384DE0`, called around two view calls (0x43329510, 0x433C847B; CalcView-like (?)).
  It runs only with `g_cfg_infinite_duck_q`, alive, `fakeduck_active()` and `!(g_move_flags & 2)`:
  `m_vecViewOffset.z = duck_view_z(M.cam)` temporarily (restored afterwards), and the duck amount is
  saved in `g_fd_cam_last_duck` 0x4346D654. Long path: M.cam = 0, so the **camera is forced to standing
  height 64**. Short path: eye height at the planned bottom. After release it keeps doing this while
  `0 < duck < 1` and the duck amount keeps falling, then resets to FLT_MAX.
- No move type, weapon or freeze time checks on the FD path (ground flag and IN_JUMP only).

### Why it breaks when duck speed drops

- All timing uses the ideal duck speed 8 (a = 8i, b = 6.4i). The real rates are `0.8 * s * i` down
  and `max(1.5, s) * i` up. With s < 8 every phase moves less: s = 7 sends at ~0.70, s = 6 at ~0.60,
  drifting lower each cycle (the ready latch keeps it running), so the head rises.
- Below 6 the whole path exits before setting anything: no `IN_DUCK`, no choke, no 0x40 (so no slow
  motion and normal ragebot timing). The player just stands; the camera fix is still applied. When
  duck speed recovers to 6 it restarts (`ready` is still latched).
- Each cycle is one fresh duck press. Without IN_BULLRUSH the server's duck-spam penalty drains
  `m_flDuckSpeed` per press and it recovers slowly (exact CS:GO numbers not checked here (?);
  verify in server.dll `CCSGameMovement::Duck`). That pushes it below 6 on servers that strip it.
- With Infinite duck off (`g_cfg_infinite_duck_q == 0`) skeet does not fake duck at all. It only runs
  the legacy duck-after-shot branch.

### Lua-ready version of one tick (gamesense `setup_command`)

Skeet-exact except the lines marked MOD. Inputs: `cmd.chokedcommands`, `m_flDuckAmount`,
`m_flDuckSpeed`, `m_fFlags`, `globals.tickinterval()`, `limit` (fake lag limit), `max_choke`
(16 community / 7 Valve). All are read pre-prediction.

```lua
local S = { ready = false, phase = 0, p1 = 0, p2 = 0, p3 = 0, cam = 0 }
local function on(v) return v == true or v == 1 end
local function eye(x) return 46 + 18 * (1 - (3*x*x - 2*x*x*x)) end
local function clamp(x, lo, hi) return math.max(lo, math.min(hi, x)) end

-- returns true when "fake duck active" (skeet g_move_flags 0x40)
local function fakeduck_tick(cmd, me, key_held, limit, max_choke)
    local flags = entity.get_prop(me, "m_fFlags")
    if bit.band(flags, 1) == 0 or on(cmd.in_jump) or not key_held then
        S.ready, S.cam = false, 0
        return false
    end
    -- (skeet also: own +duck key held -> no FD, see pseudo-code)
    local cd = entity.get_prop(me, "m_flLastDuckTime") + cvar.sv_timebetweenducks:get_float()
    if cd > globals.curtime() then cmd.in_duck = 1; return true end
    local s = entity.get_prop(me, "m_flDuckSpeed")
    if s < 6 then return false end                        -- MOD: lower / drop this gate
    local n = math.min(max_choke - 1, limit)
    if n < 3 then S.cam = 0; return false end
    local d, i, choked = entity.get_prop(me, "m_flDuckAmount"), globals.tickinterval(), cmd.chokedcommands
    local a, b = 8 * i, 0.8 * 8 * i                       -- MOD: a = math.max(1.5, s) * i, b = 0.8 * s * i
    cmd.in_duck = 1
    if n > 9 then
        S.cam = 0
        local thr = clamp(n / ((a + b) / (a * b)), 0, 1)
        if d >= thr then S.ready = true end
        if S.ready and choked < n then
            local k = math.floor(thr / b + 0.5)
            if n - choked >= k or d > thr then cmd.in_duck = 0 end
            cmd.allow_send_packet = false
        end
    else
        local top = 1 - a
        if S.phase == 0 then
            if math.abs(d + b - top) <= 0.001 then
                -- keep ducking
            elseif math.abs(d - top) > 0.001 then
                if d > top then cmd.allow_send_packet = false; cmd.in_duck = 0 end
            else
                local half = math.floor((n + 1) / 2)
                S.p2, S.p3, S.p1 = half, n + 1 - half, 0
                local best = 0
                for j = 0, 9 do
                    local x0 = 1 - a * (j + 1) - a * half
                    local diff = eye(x0) - eye(x0 + b * S.p3)
                    if best >= diff then break end
                    S.p1, best, S.cam = j, diff, x0
                end
                S.phase = 1                               -- skeet: fake lag may not choke this tick (0x200)
            end
        end
        if S.phase == 1 then
            if S.p1 > 0 then S.p1 = S.p1 - 1; cmd.in_duck = 0   -- sent tick (0x200)
            else S.phase = 2 end
        end
        if S.phase == 2 then
            if S.p2 > 0 then
                S.p2 = S.p2 - 1
                if choked < n then cmd.in_duck = 0; cmd.allow_send_packet = false end
            else S.phase = 3 end
        end
        if S.phase == 3 then
            if S.p3 ~= 0 then
                S.p3 = S.p3 - 1
                if choked < n then cmd.allow_send_packet = false end
            else S.phase = 0 end
        end
    end
    if on(cmd.in_duck) and d + b > 0.99 then cmd.in_duck = 0 end
    return true
end
```

Notes for the port:
- The short-path `if` chain matches the switch: a phase falls through only into the next phase in
  the same tick, a branch that consumes a tick leaves `S.phase` unchanged, and phase 3 ending goes
  back to 0 without re-planning that tick.
- Skeet's camera fix (`m_vecViewOffset.z = eye(S.cam)`, 64 in the long path) and the ragebot's
  "shoot from the highest choked command" cannot be reached from this callback. A Lua fake duck does
  not set 0x40, so skeet's ragebot keeps its normal timing and forces `sendpacket = 1` on its shot
  (0x43355E8D) unless madrillasense holds the packet.
- For IN_BULLRUSH-stripping servers, the two MOD lines (real rates instead of 8 / 6.4, and a lower
  gate) keep thr / k consistent with what the server simulates. That is a change, not skeet.
