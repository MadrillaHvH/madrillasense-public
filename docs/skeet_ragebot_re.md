# skeet ragebot and resolver: reverse-engineering notes

Static only (IDA Pro 9.4 on `skeet/Binary/skeet.bin`, raw x86, base `0x43310000`). Names below are
applied in the shared IDA database (rename / comment only). "(?)" marks guesses.

## Method and obstacles

- **Undefined functions.** The shared database has almost no functions in this area, and IDA's
  instructions follow the junk. Hex-Rays was run on a private idalib copy of `skeet.bin`
  (scratchpad, 32-bit, segment rwx so netvar slots are not constant-folded). A custom
  recursive-descent pass decides which branch is real:
  - `jcc A ; jncc B` pairs;
  - short `jcc` whose fall-through decodes into junk (`icebp`, `into`, `bound`, `les`, `arpl`,
    privileged or string ops, mid-instruction targets);
  - `test r,r ; jnz T` where T starts a netvar decode.
- **Netvars** as in the grenade notes: `*(*slot) ^ key ^ k`. Fields below are identified by use and
  named by the key constant when the meaning is unclear (e.g. netvar `0xA9EE6062` = origin).
- **VM'd helpers.** `sub_433E533F` and `sub_4339FB19` (900+ instructions, `alloca(256)` then a
  dispatch loop) are called with an obfuscated vtable or netvar offset in a scratch variable and
  return health, `GetSequenceCycleRate`, weapon info fields, etc. Their results are named by
  context only.
- **Menu labels** are not stored as plain or stack-XOR strings; items are created by hash
  (`sub_434903D1(hash, ...)`). FNV-1a, FNV-1, DJB2, SDBM and CRC32 of the Lua names do not match.
  The plist fields were anchored by behaviour instead (see `g_plist`).
- Decoded strings that do anchor this code:
  - miss reasons `"?"`, `"spread"`, `"prediction error"`, `"death"`, `"unregistered shot"`
    (`miss_reason_strings_ctor` 0x43486D1A, indices 0..4);
  - `"Missed shot due to spread"`, `"hit_chance"`, `"Hit %s in the %s for %d damage (%d health
    remaining)"`;
  - aim_fire fields `"target"`, `"interpolated"`, `"extrapolated"`, `"teleported"`, `"backtrac.."`
    (0x4336A85F).

## Functions

| address | name | role |
|---|---|---|
| `0x4334F55F` | `rage_createmove` | ragebot main (8.2k insns), slot 4 of vtable `0x43472A00` (this = object+8). Builds the per-weapon config, spread tables, target list, sorts, fires, auto scope, quick stop, tickbase. |
| `0x4335CD37` | `rage_scan_record` | per (target, lag record): hitbox build (and 3 safe-point variants), hitscan order, multipoint, autowall, hitchance, point scoring. `this = rage-8`. |
| `0x433AEBA8` | `lagcomp_select_records` | picks which lag records (ticks) to scan, plus extrapolation. |
| `0x43329D2B` | `autowall_fire_bullet` | FireBullet / penetration simulation, returns damage. |
| `0x433ADB4F` | `get_spread_offset` | spread (x, y) for a seed (table or shotgun pattern callback). |
| `0x433C0041` | `spread_curve_density` | revolver / negev radius curve. |
| `0x43402E74` (mid-insn in GUI DB) | `init_spread_seed_tables` | builds `g_spread_tbl_a/b` (256 seeds each). |
| `0x43358962` | `rage_is_valid_target` | alive, health > 0, not dormant, not immune, not whitelisted, enemy. |
| `0x433E9ECD` | `scale_damage_bullets` | `bullets * (int)(dmg * ScaleDamage(hitgroup))`. |
| `0x433A12BD` | `zeus_bot` | auto taser: weapon id 31, trace damage >= 110 -> `IN_ATTACK`. |
| `0x4340C971` | `player_anim_update_resolver` | per-player network update (8.6k insns, vtable `0x43471D70` slot 2): lag record ring, animation fix, **resolver**, plist force pitch / body yaw. |
| `0x433FAC08` | `build_desync_variants` | re-implements animstate goal-feet-yaw for 3 eye offsets {+120, 0, -120} -> 3 bone/hitbox sets (safe point). |
| `0x4336A5B3` | `safepoint_build_if_needed` | calls `build_desync_variants` when safe point is wanted for the player. |
| `0x433866BD` | `shot_miss_analyze` | classifies a miss, updates resolver miss stats. |
| `0x4337CB8A` | `resolver_next_mode` | picks the next resolver mode after a resolver miss. |
| `0x4334D33C` | `player_is_choking_sim` | true when the newest simulation tick is older than arrival tick - 1. |
| `0x433EAEEB` (`animstate_desync_range`, named by another agent), `0x43383F8B` | max desync | stock `(stop_to_full * -0.3 - 0.2) * clamp(speed_fwd) + 1`, duck lerp to 0.5, `* max_body_yaw (+0x338)`. |
| `0x4337EA43` / `0x4339438E` / `0x4337F00E` | `lc_latest_tick` / `lc_earliest_tick` / `lc_dead_tick` | lag-comp window. |
| `0x4331FF20` | `doubletap_mode` | `byte_434684E0 ? 1 + (byte_43468D7C != 0) : 0`. |

## Data

| address | name | content |
|---|---|---|
| `0x4347BE00` | `g_plist` | per-player plist, 32 bytes x 65, indexed `idx << 5` (layout below). |
| `0x43474540` | `g_hitgroup_dmg_mult` | float[16]: generic 1, head 4, chest 1, stomach 1.25, arms 1, legs 0.75, rest 1. |
| `0x43474970` | `g_hitgroup_rank` | int[16]: generic 5, head 0, chest 2, stomach 1, arms 4, legs 6, gear 3. |
| `0x434749B0` | `g_hc_hitbox_order` | hitchance ray-test order (15): 0, 2, 3, 4, 6, 15, 16, 17, 18, 7, 8, 9, 10, 11, 12. |
| `0x434749F0` | `g_hitscan_order` | hitscan order: 3, 4, 0, 6, 8, 7, 10, 9, 17, 15, 18, 16, 11, 12 (stomach and lower chest before head). |
| `0x4346FC50` | `g_hitchance_seed_order` | 128 distinct seeds out of 0..137, in 4 sorted groups of 32 (stratified (?)). |
| `0x43478C60` / `0x43478C64` | `g_spread_tbl_a` / `_b` | heap pointers, 256 x 24 bytes. |
| `0x4347223C` | `g_resolver_modes_per_side` | byte[4] = {0, 3, 3, 3}. |
| `0x43474944` | `g_resolver_mode_to_variant` | int[3] = {1, 2, 0}. |
| `0x434745E0` | `g_layer_cand_to_mode` | byte[3] = {2, 0, 1}. |
| `0x43474950` | `g_lc_record_budget` | int[5] = {1, 1, 3, 2, 5}: max records scanned per mode (?). |

### `g_plist` layout (anchored by behaviour)

| off | type | meaning | evidence |
|---|---|---|---|
| `+0x08` | byte | Add to whitelist | autowall and target validity skip players with it set. |
| `+0x0B` | byte | High priority | sets bit `0x20000` of the target sort key. |
| `+0x0C` / `+0x14` | byte / int | Force pitch / value | `eye_angles.x = (float)value`. |
| `+0x0D` / `+0x10` | byte / int | Force body yaw / value | `animstate.goal_feet_yaw (+0x80) = eye_yaw - (float)value`. |
| `+0x0E` | byte | Correction active | gates the resolver. Skeet sets it to 1 on detection and on a resolver miss. |
| `+0x18` | int | Override prefer body aim | 0 "-", 1 off, 2 on, 3 force (hitbox mask &= stomach and chest). |
| `+0x1C` | int | Override safe point | 0 "-" (use global), 1 off, 2 on (all hitboxes need safe point). |
| `+0x00` / `+0x04` / `+0x09` / `+0x0A` | | Allow shared ESP updates, Disable visuals (?) | not traced. |

## Hitchance (recovered)

**Seed tables** (`init_spread_seed_tables`, 0x43402E74). Each table has 256 records, record
`k - 1` for `RandomSeed(k)`, k = 1..256:
- table A: `r0 = RF(0,1); t0 = RF(0, 2pi); r1 = RF(0,1); t1 = RF(0, 2pi)`;
- table B: `r0 = RF(0,1); t0 = RF(0, 2pi); t1 = RF(0, 2pi); r1 = RF(0,1)` (different call order);
- record: `{cos t0, sin t0, cos t1, sin t1, r0, r1}`. `RandomSeed` / `RandomFloat` are vstdlib
  imports (`0x63C2FF20` / `0x63C2FF40`), sin / cos at `0x7750C6D0` / `0x7750A770`.

**`get_spread_offset`** (0x433ADB4F): `ecx` = item id, `edx` = weapon mode, `xmm0` = spread,
`xmm1` = inaccuracy, `xmm2` = recoil index; stack: seed, pellet index, bullets.
```
inacc = min(1.0, xmm1)
cvar = convar dword_43468520 (int == 0 check; likely weapon_accuracy_shotgun_spread_patterns (?))
if cvar == 0:                       tbl = g_spread_tbl_a
elif !g_shotgun_cb || bullets <= 1:  tbl = g_spread_tbl_b
else:   // shotgun pattern: average of all pellets
    RandomSeed(seed + 1); sum = 0
    for k in 0..bullets-1:
        r0 = RF(0,1); t0 = RF(0, 2pi)
        g_shotgun_cb(id, mode, index*bullets + k, &r1, &t1)  // game fn ptr dword_43467DDC
        sum += cos/sin(t0) * curve(r0) * inacc + cos/sin(t1) * curve(r1) * spread
    return sum * (1 / bullets)
rec = tbl[seed]
a = curve(id, mode, recoil, rec.r0) * inacc
b = curve(id, mode, recoil, rec.r1) * spread
return (rec.cos_t0 * a + rec.cos_t1 * b, rec.sin_t0 * a + rec.sin_t1 * b)

curve (0x433C0041):
    revolver (64) && mode == 1: r = 1 - r*r
    negev (28) && recoil < 3:   for (j = 3; j > recoil; --j) r *= r;  r = 1 - r
```

**Per-tick tables** (in `rage_createmove`, 0x433500A1). Rebuilt when the weapon-state key
`ws+0xAC` changes and hitchance is on (`rage+0x170 & 0x10`). For `i` in 0..127,
`seed = g_hitchance_seed_order[i]`:
- `T1[i] = spread_offset(seed, inacc = ws+0xC4, spread = ws+0xD0, recoil = ws+0x100)` at `rage+0xD14`;
- `T2[i] = spread_offset(seed, inacc = ws+0x160 - ws+0xD0, spread = ws+0xD0)` at `rage+0x1114`.

Shotguns (weapon type `ws+0x124 == 4`, bullets `ws+0x19C > 1`) use the pattern path with pellet
`(i / 4) % bullets`. `ws+0x160` is probably the predicted total cone (inaccuracy + spread) (?).
`T2` is the one read by the scan (`(rage-8)+0x111C`); no reader of `T1` was found.

**Test** (`rage_scan_record`, loops at 0x4335FAEF (safe-point path) and 0x433600F9 (normal path),
both `lea/add eax, 0x111C` with 32 iterations):
```
need_mult = (weapon == taser) ? 0 : min_dmg / (point_dmg / g_hitgroup_dmg_mult[point_hg])
fwd, right, up = basis of (aim point - eye)
hits = 0
for s in 0..31:                         // T2[0], T2[4], ... T2[124]: 32 samples, stride 32 bytes
    (x, y) = T2[4*s]
    dir = normalize(fwd + right*x + up*y) * weapon_range
    best = none; rank_limit = INT_MAX
    for hb in g_hc_hitbox_order (15 entries, only the target's hitboxes from this record):
        if g_hitgroup_rank[hb.group] > rank_limit: break
        t = hb.radius > 0 ? ray_capsule(eye, dir, hb) : ray_obb(eye, dir, hb)  // 0x4339FA8E / 0x433F8E09
        if hit and t < best.t:
            best = hb
            if hb.group != HEAD: break
            rank_limit = 2          // after a head hit, only stomach and chest can still win
    if best and (bullets > 1 or best.group == point_hg or g_hitgroup_dmg_mult[best.group] >= need_mult):
        hits++
target.hitchance (+0x38) = hits * 0.03125        // 1/32
```
- **Safe-point variant** (when the point requires safe point): each sample is traced against all
  3 desync hitbox sets (stride 2752 bytes = 19 x 144 + 16). It counts only when it connects in
  every set. There is an extra chest / stomach occlusion check whose exact rule is uncertain.
- The point is accepted when `damage >= target+0xD0` (min damage) and
  `hitchance >= target+0xD4` (required hitchance), as fractions.

## Multipoint (recovered, `rage_scan_record` 0x4335CF..0x4335F1)

**Hitbox data.** The record bones are transformed into 19 entries of 144 bytes:
- 3x4 matrix;
- world bbmin `[18..20]` and bbmax `[21..23]`;
- a copy of `mstudiobbox_t` (bone, group, ..., radius at float index 28).

Records with flag `rec+0x14C & 0x80` also get the 3 safe-point sets from `rec+0x6E0` (stride 928).

**Hitbox loop.** For each hitbox `h` in `g_hitscan_order`:
- mask bit = `h in {11, 12} ? 0x200 : 1 << group`; skipped unless `mask & target+0xC0` (enabled hitboxes);
- `center = (bbmin + bbmax) / 2`;
- head (group 1): the ray eye -> center - (0,0,1) is tested against the head capsule. When it is
  inside, center moves toward the upper capsule end by factor 0.6 (`0x4346FF04`);
- multipoint only when `mask & target+0xCC`. The basis is built from the eye -> center direction:
  - `right = normalize(cross(dir, up_world))`;
  - `up' = normalize(cross(right, dir))`.

**Points by hitbox type:**
- **OBB (radius <= 0, feet):** 4 corners at mid height, `z = (min.z + max.z) / 2`, transformed by
  the hitbox matrix. Keep the corner with the largest and the smallest dot with `right`.
- **Capsule, group 4..7 (arms, legs):** 1 point from `0x4337EC37` (center offset by the radius) (?).
- **Capsule, group 3 (stomach):** 1 point, the capsule end along `-right` (?), `+ dir * radius`.
- **Capsule, other (head, chest):** 3 directions {up', right, -right}. For each direction `d`:
  `p = (end chosen by sign(dot(d, bbmax - bbmin))) + normalize(d) * radius`. For the head the up
  point is re-checked against the head capsule and may be blended with the right vector.

**Scale:**
- **Static scale** (`cfg flags & 4`): `p = center + (p - center) * scale`, `scale = slider% * 0.01`.
- **Dynamic ("Auto", slider 24 (?)):** per point, a trace / penetration probe (`0x4338590E`)
  toward the extended point. When it passes, `scale = clamp(f(dist, radius), 0.25, 0.9)` and the
  point moves to `center + (p - center) * scale`. Otherwise the point is dropped. `f` is uncertain.
- **Chest / stomach group 3** extra point: `0x43341D1C` between the hitbox and the neighbouring
  hitbox (`v1194[81..86]`) (?).

**Point record** (56 bytes): position, damage, hitgroup at `+0x24`, flags at `+0x28` (bit 1 = not
safe), score key at `+0x34`:
- `(~shots_to_kill & 0xF) << 16`;
- `0x100000` if prefer-body and the hitgroup is chest or stomach;
- `0x200000` if hitchance >= required;
- `0x400000` if damage >= min damage.

**Choice:** the best point is the max key.
- If prefer body aim (`target+0xDD`) and the best is the head: take the best chest / stomach point
  (copied to `target+0x44`, flag 8).
- If prefer safe point (`target+0xDC`) and the best is unsafe: take the best safe point (stored at
  `+0x44` or `+0x7C`, flags 8 / 0x10).

## Autowall (`autowall_fire_bullet` 0x43329D2B)

Stock `FireBullet` / `HandleBulletPenetration`:
```
dmg = weapon dmg; pen_count = 4 (target+0x28); traveled = 0
if distance(start, target_point) > range + 16: return 0
loop:
    trace(start, start + dir * (range - traveled), MASK 0x4600400B-style filter)
    if hit is a player (CONTENTS_HITBOX bit 0x40000000): clip ray to players (0x433F1FA6)
    traveled += frac * remaining; dmg *= pow(range_modifier, traveled / 500)   // pow at 0x7750B3D0
    if hit_player:
        if g_plist[idx].whitelist or not enemy: return 0
        dmg = ScaleDamage(hitgroup) * dmg   (0x4338A519, armor and heavy-armor aware)
        return dmg
    surf = physprops->GetSurfaceData(...)
    if (traveled > 3000 && penetration > 0) || surf.pen_modifier < 0.1: pen_count = 0
    if pen_count <= 0 or HandleBulletPenetration(...) fails (0x4339E047): return 0
```
Constants: 3000 (`0x434724A0`), 0.1 (`0x434721D8`, double), +16 range slack (`0x4346F1F0`).

## Min damage (in `rage_createmove`)

Per-weapon config copy (40 bytes) holds the value. A hotkey override (`rage+0x74` enable,
`rage+0x88` key, `rage+0xB0` value) replaces it.
```
if v >= 100:  min = health + (v - 100)        // "HP + n"
elif v != 0:  min = min(v, health + 5)
else (0, auto): uses weapon damage (wpn +0x6C4) and health:
    shots = ceil(health / dmg_scaled), at least 10 for something (?), *1.25 unless flag 4 (?)
```
Taser: min damage forced to at least 105 (?).

## Target selection and priority (`rage_createmove` 0x4334F55F)

1. **Player loop**, i = 1..maxClients (`dword_43469300`). Skip if:
   - not `rage_is_valid_target`;
   - netvar `0x7501CB91` (byte, 8 or 10; observer / life state);
   - flags `0xE2FBE695 & 0x40` (likely `FL_FROZEN`);
   - outside the FOV: `dot(aim_dir, normalize(target - eye)) < cfg.fov_cos`. The test is skipped
     when the FOV setting is 180.
2. **Records** per player via `lagcomp_select_records`. Health is clamped to 1..100 and reduced
   by damage already in flight (`0x4341F16E`, pending hit; <= 0 becomes 1000). Each record then
   goes through `rage_scan_record`.
3. **Sort key** (`target+0xE4`, sorted descending with qsort and comparator `0x433FF5C7`). From
   most significant to least:
   - bits 19..22: `~shots_to_kill & 0xF` (fewer shots wins);
   - `0x40000`: record flag `rec+0x14C & 0x1800`;
   - `0x20000`: plist High priority;
   - `0x10000`: `target+0xDC && target+0x34 & 1`;
   - bits 9..15: hitchance * 127;
   - `0x100`: body hitgroup and prefer body;
   - `0x80`: target's weapon is not a taser;
   - bits 0..6: `min(damage, health + 5, 127)`.
4. **Fire loop.** The first target in order that passes `0x4341B4C2` (final checks: hitchance,
   stop state) is used. Revolver (64) with `rage+0x170 & 0x10` takes the first target, hitchance 1.0.

## Lag compensation (`lagcomp_select_records` 0x433AEBA8)

Window:
- `latest = TIME_TO_TICKS(curtime - lat + 0.2) - 1`, capped at `tickbase + shift`;
- `earliest = max(TIME_TO_TICKS(curtime - lat - 0.2) + 1, dead_tick)`;
- `dead_tick = TIME_TO_TICKS((tickbase + shift) * interval - 0.2)` (`dword_43468230 = 200` ms);
- `lat` = `sub_43367633` (latency or lerp, VM'd).

Record ring: per player `rec+0x5D4` (32 pointers, count `rec+0x5D8`), each record 4256 bytes with
simulation tick at `+0x4C`.
- **Walk** newest -> oldest. Stop at a teleport: origin delta^2 > 4096 (64 u). Records with tick
  in [earliest, latest] are valid.
- **Knife (weapon type 0) or taser:** only the record closest to the local player.
- **Budget** `n = g_lc_record_budget[mode]`:
  - n >= 5: if valid <= n, all of them. Otherwise the 2 newest, then the oldest up to 4, then one
    record with flag 8 and one with flag 0x20 (shot / LBY-update style flags (?)), then the middle one;
  - n == 1: re-use last frame's tick when still valid, else the newest;
  - else newest, then oldest, and so on.
- **Extrapolation** (no valid record, the newest is too new, >= 2 records, not flagged 0x200):
  - collect up to 10 recent choke lengths (tick deltas, clamped by `0x433A13ED`);
  - step the simulation tick forward by cycling through them until it falls in the window;
  - push the predicted tick, scanned as "extrapolated" (`target flag 4`).
- When the chosen tick is not a stored record, the record is extrapolated (`0x43387BCE`).
  Otherwise it is restored (`0x4336C53B`, flags 1 / 4 / 8 by state).

## Safe point

- **Variants:** `build_desync_variants` (0x433FAC08) runs the stock goal-feet-yaw update twice per
  variant, with eye offsets `{+120, 0, -120}` for variants 0..2.
  - First pass: eye yaw = eye + offset. It is clamped by max desync, then approaches LBY when still
    (100 deg/s) or the eye when moving (`(f*20 + 30)` deg/s).
  - Second pass: real eye yaw.
  - Result: feet ends at eye + max, eye, or eye - max.
  - Each variant stores goal feet yaw (`+0x5C0`), body yaw clamped to [-60, 60] (`+0x5C4`), and
    sets pose params body_yaw (`(by + 60) / 120`) and move_yaw (`(my + 180) / 360`).
  - Bones and hitboxes are written at `+0x5D0 + 928*v`. Flag `0x80` is set when all 3 succeed.
- **When built:** `safepoint_build_if_needed` and the anim update call it when plist Override safe
  point = 2, or plist = 0 and one of these holds:
  - the force-safe-point hotkey (`unk_434678E0`);
  - the hitgroup multiselect `dword_43467030`;
  - "Avoid unsafe hitboxes" style options (`byte_43467D70 && byte_4346A8D0 & 8`).
- **Hitbox split:** the per-weapon config has a "no safe point needed" set and a "safe point
  required" set. Prefer safe point (`byte_43468F78`) copies all hitboxes into the required set; the
  hotkey moves everything into it. A point that needs safe point must satisfy hitchance in all 3
  variants (see Hitchance).

## Body aim

- plist Override prefer body aim: 1 off, 2 on, 3 force (hitbox mask &= 0xC, i.e. chest | stomach).
- Prefer body (`target+0xDD`) is set from the record restore result (`flags & 0x40`, likely lethal
  or "body is enough"). It makes chest / stomach win over head in the point choice and sets bit
  `0x100000`.
- When the correction is active, prefer safe point is on, the mask has both chest and stomach, and
  the time `> rec+0x51C`: stomach is dropped if the player is on ground with m_iMoveState == 2 and
  netvar `0x3309C0CF` >= 0.8 (?).

## Auto scope / quick stop / double tap

- **Auto scope** (`byte_434693D4`), when a target was found, the local player is not already
  scoping (flags `0x4000`), and `IN_ATTACK` is not set: if the weapon has a scope (`ws flags
  0x40000`), or is the SSG 08 (40) on the ground with speed^2 below `0x4346FD98`, and it has zoom
  levels and is not scoped / resuming zoom: `cmd->buttons |= IN_ATTACK2`.
- **Quick stop** (`dword_43467E40` options, plus `dword_4346A674` for weapon class 1): needs mode
  `ws+0x104 == 2` and a target. It sets global flag `dword_434759C0 |= 8` (stop) when:
  - the weapon is not a taser (unless option `0x40`);
  - option 8 (early): also when the next attack is within `0x43470228` s of curtime.
  
  Extra bits:
  - option 2: if a trace from the predicted eye already does min damage, `|= 0x11000` (the stop
    can be skipped);
  - option 0x40 (scoped weapons): `|= 0x10` when inaccuracy is at its minimum (< 1e-4 off);
  - option 0x20: `|= 0x100` for a visible target (duck (?)).
  
  Movement: `cmd.forward / side = -velocity direction * 450` (atan2 / cos at `0x77509EE0` /
  `0x7750A400`), or a predicted stop via `0x433D7606` (movement simulation, also used by grenades).
- **Fire:** `cmd->buttons |= (weapon flags & 0x800) ? IN_ATTACK2 : IN_ATTACK`. Angles = aim point
  angles minus recoil (`aim_punch` at `ws+0x9C..0xA4`, flag 0x10; skipped for some weapon classes
  via `byte_43467144`). Shot record ring of 150 (`0x4340C8C4`), stats (`0x4341D449`),
  `dword_434759C4` = command tick.
- **Double tap / tickbase:** `doubletap_mode` (enable `byte_434684E0`; sub mode `byte_43468D7C`).
  - DT hit chance: when the shift is active (`ws flags 0x8000000`) the hitchance threshold is
    `dword_4346A4B0` instead of the weapon value.
  - Shift: `ws+0xC8` (tickbase) is set to `ws+0x1D8` and globals curtime =
    `(float)tickbase * interval` (`dword_43467EB8`), when charged ticks `ws+0x15C >= ws+0xFC` and
    the next-attack time fits within 0.2 s (`0x4346F868`).
  - Mode 2 adds conditions: no `0x102000` flags, weapon class != 2, ws+0x15C == 0, and so on. This
    part is only partly understood.

## Resolver (recovered, `player_anim_update_resolver` 0x4340C971)

Per-player state `R = sub_433B8A2B(idx)`:

| off | meaning |
|---|---|
| `+0x00` | flags. bit 4 = side bucket A/B; 0x40 = round-start init done; 0x200 = shifting. |
| `+0x10 + 0x24*s` | side bucket s = 0..3: `+0` mode byte, `+8` reference eye yaw, `+0xC + 8*m` last miss time and `+0x10 + 8*m` miss count for mode m (0..2). |
| `+0xA0` | lock / source: 1 = freestanding, 2 = layer match, 3 = round-start, 0 = brute. |
| `+0xA1` / `+0xA2` / `+0xA3` | last side / mode / choke. |
| `+0xA8` | resolver miss counter. |
| `+0x118` | yaw compared with the eye (LBY (?)). |
| `+0x178` / `+0x1C0` | timers. |
| `+0x1A0` | last miss time. |
| `+0x1AC` | eye yaw. |
| `+0x180` | last applied goal feet yaw. |
| `+0x4FC..` | copy of the server movement layer (seq `+0x514`, weight `+0x51C`, rate `+0x524`). |
| `+0x5D4` | lag records. |

Constants are loaded into stack slots at entry (40, 70, 1.2, -30, 64, 48, 16, 165, 20, -20, 15,
120, 0.75, ...); see `0x4340CA33`.

### 1. Detection: "Correction active" (0x4340D665)

```
if !plist.correction:
    if player_is_choking_sim(R):                       // simtime tick < arrival tick - 1 (fakelag)
        plist.correction = 1
    elif choked > 1:
        d = |norm(R+0x118 - eye_yaw)|
        R+0x1C0 = (d > 40) ? R+0x1C0 + choked*interval : 0
        R+0x178 = (pitch > 70) ? R+0x178 + choked*interval : 0
        if R+0x1C0 > 1.2 or R+0x178 > 1.2:
            plist.correction = 1
            if R+0xA6 (word) == 0:
                m = (norm(R+0x118 - eye) < -30) ? 2 : 1
                bucket[1].mode = bucket[2].mode = m; R+0xA0 = 0
```
A resolver miss also sets `plist.correction = 1` (`shot_miss_analyze`). Only players with it set
are resolved.

### 2. Side bucket: jitter phase (0x4340E854)

Needs `byte_4346754C` (a menu toggle (?)) and no tick shift.
```
eye = R.eye_yaw; prev = newest record eye yaw (or the 2nd record when the newest is flagged 8)
if prev != eye:
    if |norm(eye - bucket[1].ref)| < 15:  flags |= 4
    elif |norm(eye - bucket[2].ref)| < 15: flags &= ~4
    else:
        d = norm(eye - prev)
        if |d| > 165: flags ^= 4      // 180 flip
        elif d > 20:  flags |= 4
        elif d < -20: flags &= ~4
side = (choked > 1 or R+0xA3 > 1) ? ((shift && byte_43468D7C) ? 3 : (flags & 4 ? 1 : 2)) : 0
```
Each jitter phase (left / right yaw) keeps its own mode and miss stats. Bucket 3 is the
shifting / fakelag case.

### 3. Mode sources

Mode 0 = no desync (feet = eye), 1 = negative desync, 2 = positive desync.

- **a. Round start** (`!(flags & 0x40) && R+4 == gamerules float`, probably round start time):
  `d = norm(eye - R+8)`. If `|d| < 60`: `mode = d < -20 ? 2 : d > 20 ? 1 : 0`. Then R+0xA0 = 3
  (locked).
- **b. Freestanding / exposure** (0x43411E0A..0x434137A7). Only for the current aimbot target
  (`dword_4346DB1C`), when not locked and shots are possible:
  - traces from the local eye (`unk_43475BD4`) left / right of the target (+-48 u, 16x16x2 hull);
  - the target's head and chest hitboxes are rotated for the candidate yaws;
  - dot products against the view score how exposed they are;
  - `mode = (x < -20) ? 2 : (x > 20 ? 1 : 0)`; R+0xA0 = 1;
  - records whose (side, old mode) match are re-tagged (`0x433AB612`, flag 2).
  - A first, simpler pass (0x4340D89F) stores the yaw toward the closest wall in `R+0xF0`
    (FLT_MAX if none) and its change time in `R+0xF4`.
- **c. Animation-layer match** (0x43415534..0x43416370), when moving:
  - The candidate feet yaws are `{-max, 0, +max}`, where `max` comes from the animstate
    (`+0x338 * speed factor`, same formula as get_max_desync).
  - Each candidate goes through the stock approach `(f*20 + 30) * interval`.
  - The target speed is `animstate+0xEC` (speed 2D). If the server movement layer rate
    `R+0x524 > 0`, it is replaced by the speed implied by that rate:
    `target = speed / ((rate / interval) / (1 - f * C) / cycle_rate) / cycle_rate`. Here
    `cycle_rate = GetSequenceCycleRate(seq R+0x514)` (VM'd) (?).
  - Per candidate and per move-yaw offset (1 offset, or 2 = +-asin(...) when strafing (?)):
    - set pose move_yaw = `(norm(eye - feet - off) + 180) / 360`;
    - `pred = |Studio_SeqLinearVelocity(seq, poses)|` (`0x43347018` -> `0x433E065C`);
    - `err = |pred - target|`.
  - Keep the minimum error. Hysteresis: when R+0xA0 == 2, the same candidate as last time
    (`R+0xE8`) is accepted at err < 3.
  - If best err < 10: apply that candidate's poses and goal feet yaw;
    `bucket[R.A1].mode = {2, 0, 1}[cand]`; R+0xA0 = 2; save origin (`R+0xC0`) and tick.
  - Else `R+0xE8 = -1`.
  - This is skeet's "playback-rate" resolver: it matches the movement layer to the speed implied
    by the feet yaw, not to several animstate re-simulations.
- **d. Miss brute force:** see Miss handling.

### 4. Apply (0x434138D9)

```
m = bucket[side].mode % g_resolver_modes_per_side[side]     // % 3
side 1/2:
    m == 1: animstate.goal_feet = eye - max_desync; eye_angles.y = norm(eye - 120)
    m == 2: animstate.goal_feet = eye + max_desync; eye_angles.y = norm(eye + 120)
    m == 0: if plist.correction or bucket.misses[0] >= 2 or |curtime - bucket.miss_t[0]| <= C:
                goal_feet = eye
            elif not (unchanged side and R+0xA2 == 0): goal_feet = R+0x180 (last)
side 3:
    if choked == 1 or (shift and ticks line up):
        if |norm(eye - R+0x114)| < 120: m = 0
    d = norm(eye - R+0x180); m = bucket[3].mode % 3
    m 0: sign(d) side, m 1: opposite side, m 2: feet = eye
R+0xA2 = m; R+0xA3 = choked; R+0xA1 = side
max_desync = animstate_desync_range(animstate) (58 if none)
```
- The eye yaw is pushed +-120 so that the stock clamp in the following animstate update leaves
  the feet exactly at the max desync on that side. This is the same trick as
  `build_desync_variants`.
- plist Force body yaw then overrides: `goal_feet = eye - value`.

### 5. Miss handling (`shot_miss_analyze` 0x433866BD -> `resolver_next_mode` 0x4337CB8A)

```
reason = 2 ("prediction error") if |shoot_pos_now - shot.shoot_pos| > 0.5
else trace eye -> eye + dir*range (mask 0x600400B), rebuild the target hitboxes from the shot's
     stored matrix (shot+0x3B0) and ray-test them:
     intersects -> reason 0 ("?" = resolver);  no -> reason 1 ("spread")
log / aim_miss once (0x43342FA6)
if reason == 0:
    plist.correction = 1; R+0xA8++; R+0x1A0 = curtime; R+0xA4 = 0
    side = shot+0x1D8; m = shot+0x1D9 % 3
    bucket[side].miss_t[m] = curtime; bucket[side].misses[m]++
    if !(shot.flags & 0x40):
        new = resolver_next_mode(shot, R, impact, dir); bucket[side].mode = new
        if new != old: R+0xA0 = 0
    shot+0x1DA == 1: R+0xB8++, R+0xB4 = curtime;  == 2: R+0xCC = curtime
    if (shot+0xC4 & 5) == 4: tag lag records with the same (side, mode) as bad (flag 0x40)

resolver_next_mode:
    step = (shot+0xC4 & 1) ? 0 : 1
    if side in {1, 2} and byte_4346754C and ray info and the player is valid:
        n = (m + step) % 3
        if the miss ray hits variant g_resolver_mode_to_variant[n]'s hitboxes (shot+0x750 + 928*v):
            step++                  // that mode would have been hit too, skip it
    elif side == 3 and m % 3 == 1 and curtime - R+0x88 > 10: step = 2
    elif side == 0 and curtime - R+0x1A0 in [0, 0.5): animstate.goal_feet += 2 * f(...) (?)
    return m + step
```
So the brute force cycles 0 -> 1 -> 2 per jitter phase. It skips the modes that the missed ray
proves wrong, using the 3 stored safe-point hitbox sets from the shot.

### Where layers and playback rates are used

- Only the movement layer copy (`R+0x4FC..0x528`) is used for resolving (step 3c).
- No three-animstate-simulation comparison of layer 6 playback rates (the common public method)
  was found. The 3 animstate solutions exist (`build_desync_variants`) but are used for safe point
  and miss filtering, not for picking the side.
- Layer 3 / 979 adjust or LBY-flick checks were not located in this function (R+0x1A4 / 979 timer
  checks exist near 0x4340D2B2 (?)).

## Uncertain / left

- Exact meaning of the weapon-state fields (`ws+0xC4`, `+0x160`) and of `T1`.
- Dynamic multipoint scale formula (`0x4338590E`, `0x4337EC37`).
- Auto min damage, taser 105.
- `0x4341B4C2` (per-target final check, 1.2k insns: hitchance-or-stop gating, likely the place for
  "Delay shot" / accuracy boost).
- Double-tap shift details (`ws+0x15C`, `+0x1D8`, `byte_43468D7C`).
- The round-start mode source (what `R+4` and `R+8` hold).
- Menu item names (hashed). Global toggles named by behaviour only: `byte_4346754C`,
  `byte_43468D7C`, `byte_43467D70`, `byte_43468F78`, `byte_4346A8D0`, `dword_43467030`,
  `dword_43467E40`.
- `0x433320D4` (3.5k insns, also reads `T2`) is a second scan path (knife / taser or "Accuracy
  boost" (?)). Not analysed.
