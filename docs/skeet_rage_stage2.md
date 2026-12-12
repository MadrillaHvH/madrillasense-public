# skeet rage stage 2 (lag record / autostop / double tap)

Base 0x43310000, raw 32-bit dump. Built on skeet_rage_modding.md, skeet_ragebot_re.md, skeet_prediction_re.md.
Scratch: rage3\out\*.c decompiles.

## 1. Lag record layout (0x10A0 bytes)

Sources (decompiles in rage2\out / rage3\out):
- `record_fill` **0x433FD690** `(ecx = rec, edx = player)`: fills the scalar header from netvars.
- `record_layers_poses` **0x4341D38E** `(this = rec+0x60, player)`: anim layers and pose params.
- `record_build_hitbox_matrices` **0x433FF63C** `(ecx = player, edx = rec+0x230)`: skeet's own
  SetupBones **0x43388720** into a 256-bone stack buffer (mask `0x80300`, time -1), then
  **0x433899B3** copies `bones[hitbox[i].bone]` for the first `min(numhitboxes, 19)` hitboxes of
  the active hitbox set into `rec+0x230 + 48*i`. It returns the count; non-zero sets `rec.flags |= 4`.
- The record is built in `player_anim_update_resolver` 0x4340C971 into the work record `R+0x660`
  (`memset 0` -> fill -> flags -> bones -> optional `build_desync_variants` 0x433FAC08), then pushed
  into the ring (`0x4334C657` = push slot; `0x433B04F3` = pop oldest).
- Ring at `R+0x5D4`: `{int head; int count; rec* ptr[32]}`; newest = `ptr[head & 31]`, i-th older =
  `ptr[(head + i) & 31]`.

### Bone matrix: NOT matrix3x4_t[128]
The record stores **19 inline matrix3x4_t, one per hitbox** (already indexed by hitbox, i.e.
`bones[studio_hitbox[i].bone]`), at `+0x230` (19*48 = 0x390, ends at 0x5C0). There is no pointer
and no full skeleton. The 3 safe-point (desync) variants use the same per-hitbox layout at
`+0x5C0 + 0x3A0*v` (v = 0..2; block = 16-byte header + 19 matrices at `+0x10`):
`0x5C0 + 3*0x3A0 == 0x10A0` exactly.

### 144-byte hitbox entries: built at SCAN time, not stored
`rage_scan_record` 0x4335CD37 builds them on its own stack (`v1193`: `{int count; pad[12];
entry[19]}` = 2752 B; the 3 variants follow, 2752 B each) from the record matrices:
```
entry (144 B):
 +0x00 int   hitbox index i
 +0x04 mstudiobbox_t* bbox            (studiohdr + hitboxset(m_nHitboxSet).hitboxindex + 68*i)
 +0x10 matrix3x4_t  M = rec.mat[i] * AngleMatrix(bbox->angOffsetOrientation)   (rotation only)
 +0x40 mstudiobbox_t copy (68 B), radius at +0x70 (float idx 28),
       with +0x48 / +0x54 overwritten by world bbmin / bbmax = M * bbox->bbmin / bbmax
```
Main set: matrices read from `target+0x320` (= rec+0x230). Variants: from `target+0x6B0+928*v`
(= rec+0x5C0+0x10+928*v). Variants are only built when `rec+0x5C` bit 0x80 is set.

### Scalar header (record_fill 0x433FD690)
| off | type | value |
|---|---|---|
| 0x04 | int | `R+0x180` (?) |
| 0x08 | int | tick received: `(int)(engine->vfunc14 (GetLastTimeStamp) / interval + 0.5)` |
| 0x0C | vec3 | velocity (netvar 0x36375C23, m_vecVelocity (?)) |
| 0x18 | float | collideable OBBMaxs().z (duck height). Mins / maxs are not stored otherwise |
| 0x1C | int | m_fFlags |
| 0x20 | float | m_flDuckSpeed |
| 0x24 | float | m_flLowerBodyYawTarget |
| 0x28 | float | animstate goal feet yaw (`animstate+0x80`): the record's abs yaw |
| 0x2C | float | `R+0x1AC` (resolved / eye yaw (?)) |
| 0x30 | vec3 | origin (0xA9EE6062 = m_vecOrigin, network origin) |
| 0x3C | float | m_flDuckAmount |
| 0x40 | float | animstate-derived value, 1.0 without animstate (?) |
| 0x44 | float | m_angEyeAngles.x (eye pitch, hash 0xE23A9BE1) |
| 0x48 | int | `0x4340C3FA()` = server tick estimate (`*(0x43475A60+4)` + small correction) |
| 0x4C | int | **sim tick** = `(int)(m_flSimulationTime / interval + 0.5)`; sim time = tick * interval |
| 0x54 | float | active weapon m_flRecoilIndex (?) (hash 0x6777C9CE via m_hActiveWeapon) |
| 0x58..0x5A | u8 | resolver side / mode bytes (from a VM table at 0x5403D6xx) |
| 0x5C | u32 | flags (below) |
| 0x60 | int | anim layer count (<= 13) |
| 0x64 | 13 x 28 B | anim layers (7 dwords per layer, copied from CAnimationLayer+0x14..) |
| 0x1D0 | float[24] | m_flPoseParameter |
| 0x230 | matrix3x4_t[19] | per-hitbox bone matrices |
| 0x5C0 | 3 x 0x3A0 | desync variants {+0 goal feet yaw, +4 body yaw [-60, 60], +8 pad, +0x10 matrix3x4_t[19]} |

Eye yaw is not stored as its own field; the record carries goal feet yaw (+0x28), LBY (+0x24) and
the resolved value (+0x2C (?)).

`flags (+0x5C)`:
- 0x100: WRONG guess "sim tick == old-sim tick". Live (lag_records tool) it is set on every record of a moving bot with distinct ticks; meaning unknown;
- 4: matrices valid;
- 8 / 0x10 / 2 / 0x20 / 0x200: from the anim-update state bits (`v855` &4 / &8 / &0x10 / &0x20 / &1);
  0x200 = "do not extrapolate";
- 0x800 (DT mode-2 sort bit): when &4 and DT mode 2;
- 0x400: set when the previous record had the same LBY but this one changed;
- 0x40: bad side (resolver);
- 0x80: the 3 variants are valid.

### Restore before the autowall: there is none
The ragebot never writes a record onto the entity for its scan.
- Skeet's autowall 0x43329D2B is called with mask `0x0600400B` (no CONTENTS_HITBOX), so its
  traces never hit players. It walks world penetration from the eye to the aim point. Once the
  trace reaches the point (`dist_traveled >= dist_to_point`), it returns the distance-attenuated
  damage, and the caller applies hitgroup scaling (`0x433E9ECD`).
- Hitbox hits are decided only from the record's own matrices (the hitbox entries above, and the
  hitchance ray-vs-capsule test). Scans run on worker threads, which is why.

`lagcomp_restore` **0x4336C53B** `(ecx = ?, edx = player, tick a6, flags a7, target_rec a8 =
target+0xF0, out a9)` only copies the chosen ring record into `target+0xF0` (memcpy 0x10A0):
1. Walk newest -> oldest. Abort (return 0, `target.tick = -1`) if consecutive origins differ by
   `dist^2 > *0x43472B60` (teleport, 4096 = 64 u). Stop at the first record with
   `rec.tick * interval <= a6 * interval`.
2. If `a7 & 4` and `(rec.flags & 0xC0) == 0xC0`: clear 0x40 and retag (`0x433AB612`).
3. memcpy. If `a6` lies between this record and the next newer one (different ticks, no teleport):
   - `frac = clamp((a6*ivl - older.tick*ivl) / (newer.tick*ivl - older.tick*ivl), 0, 1)`;
   - lerp origin (+0x30) and velocity (+0x0C), copy flags (+0x1C), set `tick = a6`;
   - when `rec.flags & 4`, rotate all 19 matrices by the goal-feet-yaw delta about the new origin.
4. If `a7 & 1` and this is the newest record: compute the choke length (`0x433A13ED`) for
   extrapolation.

Extrapolation `0x43387BCE`:
- It copies the newest record (or runs `record_fill` on the live entity).
- `0x43322B09` then simulates the **entity itself** forward: it sets m_fFlags,
  m_flSimulationTime, origin, velocity and OBB maxs.z, then runs movement.
- `0x43365DB2` puts the entity back from a backup `{+4 handle, +8 simtime, +0xC flags, +0x10
  maxs.z, +0x14 origin, +0x3C velocity, +0x218 bone count, +0x240 bone cache}`. Abs recomputation
  is enabled around it via 0x433F27C3.
- Then the record is rebuilt (`0x4339C8E2`, `0x433FAC08` variants, `0x43327659`).

**For the rebuild:**
- Store the 19 hitbox matrices per record (or the full 128 from SetupBones), and run your hitbox
  and hitchance tests against those.
- Skeet's autowall needs no entity restore.
- If you trace against players with the game's TraceRay instead, back up and set origin / abs
  origin, mins / maxs and the bone cache (`m_CachedBoneData`) before the trace, and restore them
  after.

### Validity window (lagcomp_select_records 0x433AEBA8)
```
lat      = min(ws+0x198 lerp + net latency 0x43476928, unlag)   // corrected, see skeet_rage_stage2_answers.md 1
shift_tb = tickbase + exploit shift          // ws+0x1D8 when charged
dead     = TIME_TO_TICKS(shift_tb * ivl - 0.2)         // 0.2 = dword_43468230 (200 ms) / 1000
latest   = min(TIME_TO_TICKS(curtime - lat + 0.2) - 1, shift_tb)
earliest = max(TIME_TO_TICKS(curtime - lat - 0.2) + 1, dead)
valid(rec) = earliest <= rec.tick <= latest, walking newest->oldest and stopping at a teleport
```
TIME_TO_TICKS(t) = `(int)(t / ivl + 0.5)`.

```cpp
#pragma pack(push, 1)
struct sk_layer_t { uint32_t d[7]; };                      // 28 B (CAnimationLayer +0x14.. copy)
struct sk_variant_t {                                      // 0x3A0
    float goal_feet_yaw;     // 0x00
    float body_yaw;          // 0x04 [-60, 60]
    uint8_t _08[8];
    matrix3x4_t hb_mat[19];  // 0x10 per hitbox
};
struct sk_lag_record_t {                                   // 0x10A0
    uint8_t  _00[4];
    int32_t  r180;           // 0x004 (?)
    int32_t  recv_tick;      // 0x008
    vec3     velocity;       // 0x00C
    float    maxs_z;         // 0x018
    int32_t  flags_ent;      // 0x01C m_fFlags
    float    duck_speed;     // 0x020
    float    lby;            // 0x024
    float    goal_feet_yaw;  // 0x028
    float    r1ac;           // 0x02C (?)
    vec3     origin;         // 0x030
    float    duck_amount;    // 0x03C
    float    f40;            // 0x040 (?)
    float    eye_pitch;      // 0x044
    int32_t  server_tick;    // 0x048
    int32_t  sim_tick;       // 0x04C
    uint8_t  _50[4];
    float    recoil_index;   // 0x054 (?)
    uint8_t  side, mode, b5a, _5b;   // 0x058
    uint32_t flags;          // 0x05C
    int32_t  layer_count;    // 0x060
    sk_layer_t layers[13];   // 0x064
    float    poses[24];      // 0x1D0
    matrix3x4_t hb_mat[19];  // 0x230
    sk_variant_t variant[3]; // 0x5C0
};
struct sk_lag_ring_t { int32_t head; uint32_t count; sk_lag_record_t* ptr[32]; };
#pragma pack(pop)
static_assert(sizeof(sk_layer_t) == 28);
static_assert(sizeof(sk_variant_t) == 0x3A0);
static_assert(offsetof(sk_lag_record_t, sim_tick) == 0x4C);
static_assert(offsetof(sk_lag_record_t, flags) == 0x5C);
static_assert(offsetof(sk_lag_record_t, poses) == 0x1D0);
static_assert(offsetof(sk_lag_record_t, hb_mat) == 0x230);
static_assert(offsetof(sk_lag_record_t, variant) == 0x5C0);
static_assert(sizeof(sk_lag_record_t) == 0x10A0);
```

## 2. Autostop / quick stop

Order inside one createmove: feature slot 4 runs `rage_createmove` (feature #13) **before**
`movement` slot 4 0x433D1F99 -> `movement_main` 0x4336F912 (feature #25). The ragebot only
raises bits in the global `g_move_flags` **0x434759C0**; the movement feature writes the cmd in
the same tick. All cmd writes are on the real `CUserCmd` (`+0x24` forwardmove, `+0x28` sidemove,
`+0x30` buttons).

### Config
- `0x434671E0` Quick stop checkbox, hotkey `0x43469318`.
- `0x43467E40` options bitmask (`cfg`). Bits by behaviour (names (?), bits certain):

  | bit | behaviour | likely name |
  |---|---|---|
  | 0x01 | predicted stop scan (below) | Early |
  | 0x02 | if the shot from the crouched eye (`origin.z + 46`) still does min damage: hold IN_DUCK instead of stopping | Duck |
  | 0x04 | stop to the accurate walk speed instead of a full stop | Slow motion |
  | 0x08 | while the weapon cannot fire, only stop when `m_flNextAttack - curtime <= 0.4`; otherwise keep moving at `max-1` | Move between shots |
  | 0x10 | stop even within 1 s of `m_fMolotovDamageTime` | Ignore molotov |
  | 0x20 | sets `g_move_flags 0x100`, which movement treats like the fake-duck key | Fake duck (?) |
  | 0x40 | allow the taser (item 31) | Taser |
  | 0x80 | SSG 08 (item 40) in-air stop when `vel.z >= -80` | Jump scout (?) |
- `0x4346A674` "Double tap quick stop" bitmask. In rage it is OR-ed in when `ws+0x1D4 == 1`. In
  movement, `0x43359E37` (exploit slot 7) writes `0x43468488 = 0x4346A674 & ~ws+0x1DC` (and clears
  bit 4 while a shift is running), else -1. Movement uses `opts = dt | (cfg & 0xF1)`, so DT
  replaces the Duck, Slow motion and Move-between-shots bits.

### `g_move_flags` 0x434759C0 bits used here
| bit | set by | meaning |
|---|---|---|
| 0x8 | rage | **stop requested** |
| 0x10 | rage | already at minimum inaccuracy (`|ws+0xC4 - min_inacc| < 1e-4`) -> slow-motion stop instead of a full stop |
| 0x1000 / 0x10000 | rage (opt 2) | crouched shot is enough -> duck; movement sets 0x10000 when it ducks |
| 0x100 | rage (opt 0x20) | force fake duck |
| 0x4000 | rage, tick start | "stop was requested last tick" (`(flags & 8) << 11`) |
| 0x40 / 0x80 / 0x2000 | movement | fake duck active / slow motion active / slow motion overrode a stop |

Reset: rage start `flags = flags & 0xFFFEAFE7 | ((flags & 8) << 11)` (clears 8, 0x10, 0x1000,
0x10000 and sets 0x4000). Movement start `flags &= 0xFFFD5F3C`.

### Rage side (`rage_createmove` 0x4334F55F, ~0x433563xx..0x433570xx)
`obj` = the rage object (`v11` = obj+8 in the decompile). `obj+0x170` is a per-tick status:
- 0x80: a target is hittable (now, or once stopped);
- 0x100: auto-scope / stop wanted;
- 8: "evaluate as stopped" (temporary);
- 0x40: hitchance failed this tick.

```
// (a) standard: would the best target be hittable once we stop?
if qs_on && qs_key && !(obj+0x170 & 0x80) && have_target:
    obj+0x170 |= 8                         // final check uses the stopped / min-inaccuracy spread table
    if final_check(0x4341B4C2, target): obj+0x170 |= 0x180
    obj+0x170 &= ~8

// (b) Early (cfg & 1): only when still not hittable, on ground (ws.flags & 0x40000),
//     not the taser, !(obj+0x170 & 3), and a current target exists (g_rage_current_target 0x4346DB1C,
//     else the target with the highest +0xE8 key)
    sim = movement_sim_init(0x433B0D5C)(ws origin +0x10C, ws velocity +0x150, ws m_fFlags +0x7C,
                                        ws tickbase+1, duck +0x98)
    acc = accurate_speed(weapon)           // 0x433F0C03 = weapon.GetMaxSpeed() * 0.34 - 1   (250 if 0)
    for i in 0..13:
        if |sim.vel.xy|^2 <= acc^2: break
        cmd' = copy of ws cmd (ws+0x14, 0x64 B)
        if sim.flags & FL_ONGROUND: full_stop(cmd', sim.vel)   // 0x433CE0FE -> 0x43388405
        movement_sim_tick(0x433D7606)(&sim, cmd')
    if i > 0 and the predicted origin moved:
        temporarily set ws tickbase(+0xC8) = sim.tick, eye(+0xDC) = sim.origin + view offset,
        abs origin(+0x10C), velocity(+0x150), duck(+0x98), m_fFlags(+0x7C), FL_ONGROUND bit, curtime
        rage_scan_record(target) ; if final_check(target, hc = 1.0):
            obj+0x170 |= 0x180; ws.flags |= 0x10000
        restore all ws fields and curtime

// (c) decide
if (obj+0x170 & 0x80) && qs_on && qs_key && ws.movetype(+0x104, byte) == 2 /*MOVETYPE_WALK*/:
    opts = cfg | (ws+0x1D4 == 1 ? dt_cfg : 0)
    if ws.item_id(+0xD8) != 31 || (opts & 0x40):
        if !(opts & 8) || (ws.flags & 0x400 /*can fire*/)
           || weapon.m_flNextAttack - curtime <= 0.4 /*0x43470228*/:
            g_move_flags |= 8                                         // STOP
            if opts & 2:                                              // Duck
                eye' = ws.abs_origin + (0,0,46)                       // 0x4346FD94
                dmg = autowall(eye' -> best point) * hitgroup scale
                if dmg >= target.min_damage: g_move_flags |= 0x11000
            if (obj+0x170 & 0x40) && on ground:
                if |ws.inaccuracy(+0xC4) - min_inaccuracy| < 1e-4 /*0x434723EC*/: g_move_flags |= 0x10
if (cfg & 0x20) && weapon class ok && item != 31 && walking && on ground
   && !(cmd.buttons & (IN_JUMP|IN_DUCK)) && current target not dormant && 0x433C8BD6():
    g_move_flags |= 0x100
```
The same block is repeated after the second fire attempt (0x43356xxx, lines ~5310..5400 of the
decompile).

### Movement side (`movement_main` 0x4336F912, 0x43371E8F..0x43372C76 and the tail)
```
if (slow_motion_on && slow_motion_key) || (g_move_flags & 0x40 /*fake duck*/):
    if !(g_move_flags & 8) || dt_opts == -1 || (dt_opts & 4):
        g_move_flags = g_move_flags & ~0x12018 | ((g_move_flags & 8) << 10) | 0x80
        if weapon.m_bInReload (?) (hash 0xB8969256): return
        return slow_walk(speed = (maxspeed - 1) * 0.34 - wave7(cmd))     // see below
if weapon reloading (?) || !(g_move_flags & 8): return              // no stop
opts = cfg; if dt_opts != -1: opts = dt_opts | (cfg & 0xF1)
if (opts & 2) && (g_move_flags & 0x1000) && !(g_move_flags & 0x40):
    g_move_flags |= 0x10000; cmd.buttons |= IN_DUCK                  // duck instead
if !(opts & 0x10) && local.m_fMolotovDamageTime != 0
   && |curtime - m_fMolotovDamageTime| < 1.0: return                 // burning: do not stop
if (g_move_flags & 0x10) && on ground:
    if (g_move_flags & 0x10040) == 0x10000: cmd.buttons |= IN_DUCK
    opts |= 4                                                        // already accurate: slow-walk
if opts & 8:                                                         // Move between shots
    if dt_opts != -1: return slow_walk(speed = maxspeed - 1 - wave10(cmd))
    if item != <special id>:
        ticks = TIME_TO_TICKS(next_attack) - TIME_TO_TICKS(curtime)
        if ticks >= 1:
            simulate a full stop (cmd copy with move scaled to 260, movement_sim 0x433D7606) and
            check whether speed reaches the accurate speed within `ticks`;
            if there is time: return slow_walk(speed = maxspeed - 1 - wave10(cmd))   // keep moving
if opts & 4: return slow_walk(speed = (maxspeed - 1) * 0.34 - wave7(cmd))  // Slow motion
if local on ground: return full_stop(player, cmd, local.velocity, &move_angles)   // 0x43388405
```
- `maxspeed = fminf(local.m_flMaxspeed (0x3EB71843), weapon max speed)`.
- `wave7 = |frac(cmd.command_number % 1000 * ivl * 7) - 0.5| * 2 * 4` (0..4 u/s). `wave10` is the
  same with 10 Hz.

### `full_stop` 0x43388405
`__usercall(ecx = player, edx = cmd, xmm0..2 = velocity, [esp+4] = out move angles)`.
```
cmd.buttons &= ~(IN_JUMP|IN_FORWARD|IN_BACK|IN_MOVELEFT|IN_MOVERIGHT)   // &= ~0x61A
cmd.forwardmove = cmd.sidemove = 0
speed = |vel.xy|;               if speed < 0.1: return false
drop  = max(sv_stopspeed, speed) * sv_friction * ivl
newspeed = max(speed - drop, 0); if newspeed < 0.1: return false       // friction alone stops us
move_angles = VectorAngles(-vel.xy, z = 0)                               // pitch 0, yaw = atan2(-vy, -vx)
cmd.forwardmove = 450
movement_fix 0x433AC9C0(player, cmd, move_angles -> cmd view, out &accelspeed)
    // CS:GO Accelerate maths: wishspeed 250 * (duck / IN_SPEED 0.34 / 0.52 / heavy armour / weapon speed)
    // accelspeed = min(ivl * sv_accelerate * wishspeed * surface_friction, addspeed)
if accelspeed > newspeed: cmd.forwardmove = 0.001                       // do not overshoot through 0
return true   // caller sets g_move_flags |= 1 on the quick-peek path
```
`forwardmove` / `sidemove` end up as the 450 vector rotated from `move_angles` into the cmd view
yaw (0x433AC9C0 is skeet's movement fix). So the written values are
`fwd = 450 * cos(dy)`, `side = -450 * sin(dy)` (dy = cmd yaw - move yaw), or 0.001 forward on
the final tick.

### `slow_walk` 0x43340ACB (jump at 0x4337CA9F)
`(edx = cmd, xmm0 = target speed, xmm1..3 = velocity, out angles, flag)`.
```
if cmd.buttons & IN_JUMP: return
wish = |cmd.fwd, side, up|; if wish < 38: return                 // 0x4346DC5C
v = |vel.xy|;               if v < 28: return                    // 0x434706C0 (already slow)
if |target - v| < 0.5: return                                    // 0x43472240
if v > target:              // too fast: brake
    forwardmove = 450 opposite to the velocity (same as full_stop, with no friction test)
else:                       // too slow: accelerate toward the wish direction
    accel = movement_fix accel (0x433AC9C0) clamped
    if accel > target_add + 0.5: scale (fwd, side, up) so that |move| = target + v_proj
       (/0.34 when ducked with m_flDuckAmount == 1)
```

### Movement sim 0x433D7606
A rebuilt `CGameMovement` single tick on a 0x104+ byte state built by `movement_sim_init`
0x433B0D5C:
- `+0x00` flags, `+0x98` = 1.0 (surface friction);
- cvars sv_gravity, sv_jump_impulse, ..., sv_stopspeed `+0xF0`, sv_friction `+0xF4`,
  sv_accelerate `+0xF8`, interval `+0x100`;
- origin / velocity / flags / tick / duck set by 0x4337D3C8.

It is used by the ragebot (Early), by Move-between-shots, by the DT stop prediction (0x43359E37),
by enemy extrapolation (0x43322B09) and by grenades. A rebuild can replace it with the engine's
own prediction, or with friction + accelerate maths on the local velocity.

### ws fields read
`+0x00` flags (0x400 can fire, 0x40000 on ground, 0x4000 nospread, 0x8000000 recent exploit
shot, 0x102000), `+0x0C` weapon, `+0x14` cmd copy, `+0x44` cmd buttons, `+0x7C` m_fFlags,
`+0x98` duck amount, `+0xC0` speed (`>= 20` gate), `+0xC4` inaccuracy, `+0xC8` tickbase,
`+0xD8` item id (31 taser, 40 SSG 08, 64 revolver), `+0xDC` eye, `+0x104` movetype byte (2),
`+0x10C` abs origin, `+0x150` velocity, `+0x1D4` exploit mode, `+0x1DC` DT stop mask.

### Rebuild pseudocode (minimal, matches skeet's default options)
```cpp
// in the ragebot, after scanning:
bool stop = qs_enabled && local_on_ground && movetype == MOVETYPE_WALK
         && target_hittable_if_stopped           // hitchance with min-inaccuracy spread passes
         && (item != WEAPON_TASER || opt_taser)
         && (!opt_move_between_shots || can_fire || next_attack - curtime <= 0.4f);
// in the movement step (same tick, before the engine runs the cmd):
if (stop && !(opt_molotov == false && burning_last_1s)) {
    if (already_min_inaccuracy || opt_slow_motion)
        slow_walk(cmd, (min(local.m_flMaxspeed, wpn.GetMaxSpeed()) - 1.f) * 0.34f);
    else
        full_stop(cmd, local.velocity);          // 450 opposite to velocity, 0.001 on the last tick
}
```
## 3. Double tap

Exploit feature #4, vtable 0x4346EDD4. `E` = feature `this` (= exploit object `O+0x18`). Slots
run in feature order inside player_createmove_hook:
- slot 1 **0x433ABC86** (pre-prediction): mode selection and **charging**;
- slot 4 **0x433CE4BC** `exploit_createmove`: fills ws before the ragebot;
- slot 5 **0x4336663F** (after the ragebot): **schedules the shift** when a shot went out;
- slot 7 **0x43359E37** (last): **executes the shift**, i.e. the cmd duplication + PhysicsSimulate
  loop. 0x4335B4F0 is a block inside it.

### E fields
| off | meaning |
|---|---|
| +0x14 | flags: 1 active, 2, 8 shift scheduled, 0x10, 0x20 shift requested (-> ws.flags 0x40000000), 0x40, 0x80 |
| +0x64 | cfg "shift amount" int (default 2) |
| +0xF4 | mode: 0 none, 1 double tap, 2 on-shot AA (hide shots), 3 fake peek (priority 3 > 1 > 2) |
| +0xF8 | `max(1, cfg+0x64)` ticks kept for fake lag |
| +0xFC | **needed** = `clamp(maxproc - cfg+0x64 - 1, 1, 15)` (13 at 16 / 2) |
| +0x100 | maxproc = `sv_maxusrcmdprocessticks` (`0x433A13ED`); modes need >= 7 |
| +0x104 | **charged** ticks |
| +0x108 | cmd number of the last charge tick |
| +0x10C | last value of `*0x43475BA4` (server ack counter (?)) |
| +0x114 | tick window for flag 0x20 |
| +0x11C | first cmd number after a full charge (INT_MAX after a shift) |
| +0x124 | float post-shift block, set to 0.5 on a shift; charging needs `<= 0` |
| +0x128 | last exploit cmd number = `shot cmd + n - 1` (ws.flags 0x8000000 when within 10) |
| +0x1C0 / +0x1C4 / +0x1C8 | ring of 8 server-confirmed charge samples {head, count, int[8]} |

### Charge accumulation (slot 1, 0x433ABC86)
`__fastcall(E /*ecx*/, local /*edx*/, cmd, bool* sendpacket, ?)`, `ret 0xC`, no return value.
`choked` = `*(int*)*0x434757DC`; `g_move_flags` = `*0x434759C0`; "set choke" below always means
`g_move_flags = (g_move_flags & ~0x400) | 0x200` (the same 3 instructions at 0x433ABEAB,
0x433ABEF7 and 0x433AC260).
```
if choked == 0: E.flags = (E.flags & ~0x54) | ((E.flags & 2) << 1) | 3     // 0x433ABC9B
g_move_flags &= ~0x800; E.flags &= ~0x20                                     // 0x433ABCB4
E.maxproc = sv_maxusrcmdprocessticks (0x433A13ED); E.mode = 0; E+0xF8 = maxproc - 1
if in game (vfunc 0x68 of *0x4346A514) && *0x43467C48 && maxproc >= 7
   && (!0x433DF22C() || !*0x43475B74 || (*0x43475B74)+0x20 <= 1)            // (?) gate
   && local alive (byte at a decrypted offset == 0, 0x433ABD4F) && !0x433305FB():
    mode = fake_peek (E+0x78 && key E+0x8C) ? 3 : dt (E+0xB4 && key E+0xC8) ? 1
         : onshot (E+0x28 && key E+0x3C) ? 2 : 0        // mode 2 also clears E.flags bit 1
    if mode: E+0xF8 = max(1, E+0x64); E.needed = clamp(maxproc - E+0x64 - 1, 1, 15)
if mode == 0:                                                                 // 0x433ABE72
    if charged > 0: E+0xF8 = max(1, E+0x64)
    E+0x124 = 0; if charged > 0: set choke; return
t = (int)(*(float*)*0x43467EB8 / *(float*)*0x4346A338 + 0.5)                 // 0x433ABEC4
if t < E+0x114 && E+0x114 - t < 16: E.flags |= 0x20; set choke
if charged >= needed: charged = min(charged, max(maxproc - choked, 0))       // 0x433ABF23
if choked != 0: return                                                        // 0x433ABF4A
if g_move_flags & 0x200000: g_move_flags &= ~0x200000; E+0x124 = 0
if cmd.buttons (+0x30) & 0x801 /* IN_ATTACK | IN_ATTACK2 */:                 // 0x433ABF77
    local's active weapon must resolve and be type 9 (grenade, 0x433E533F), else return
if 0x433B888D(): return                                                       // 0x433AC017
if *0x43467224 (rage on) && rage key (0x43467F34):                            // 0x433AC024
    if g_move_flags & 0x2008: return
    if *0x4346DB2C:                       // entity handle *0x4346DB1C is set (?)
        that entity and its active weapon must resolve, weapon type must be 0, else return
        dist^2(local origin, *0x4346DB20..28) must be > 14400 (*0x4346FF88, 120 u), else return
if E+0x124 > 0.0f: return                                                     // 0x433AC16D
if *(int*)*0x43475BA4 != E+0x10C:                                             // 0x433AC182
    E+0x10C = *0x43475BA4                       // updated before the checks below
    if charged >= needed && *0x43475BA4 >= E+0x11C && E+0x1C4 == 8 && !(E.flags & 8):
        m = max(0, ring[(E+0x1C0 + i) & 7] for i < E+0x1C4)
        if charged - m >= 2:                    // signed int compare (jle, jl)
            E+0x1C4 = 0; E+0x1C0 = 0; charged = m; E+0x11C = INT_MAX        // 0x433AC1F8
if charged >= needed: return                                                  // 0x433AC21C
cmd.tick_count (+8) = 0x7F7FFFFF      // server drops the cmd -> tickbase does not advance
charged++; E+0x1C4 = 0; E+0x1C0 = 0
if charged >= needed: E+0x11C = cmd.command_number (+4) + 1; E+0x108 = cmd.command_number
set choke; *sendpacket = true                                                 // 0x433AC260
for l in vector [*0x43475784, *0x43475788): l->vfunc1(cmd.command_number) (edx = local)
```
So a charge tick is a sent command whose `tick_count` is `0x7F7FFFFF`. The local createmove hook
skips prediction for it (prediction doc: the `tick_count == 0x7F7FFFFF` early-out). `*0x43475BA4`
is a counter that changes when the server acknowledges (?); the correction drops `charged` back to
the highest of the last 8 samples when it ran >= 2 ahead, then disables itself until the next full
charge (`E+0x11C = INT_MAX`). Every gate failure is a plain `return` (nothing is charged that tick).

**Verified against a third-party reconstruction (2026-10-20).** Confirmed: cooldown `E+0x124 > 0`
blocks; `*0x43475BA4` vs `E+0x10C` with `E+0x10C` updated first; the correction gates
(`charged >= needed`, `seq >= E+0x11C`, count == 8, `!(E.flags & 8)`), max over the 8 entries,
`charged - max >= 2`, then head/count = 0, `charged = max`, `E+0x11C = INT_MAX`; the charge step
(`tick_count = 0x7F7FFFFF`, `++charged`, ring reset, `E+0x11C = cmd# + 1` and `E+0x108 = cmd#`
when full); `g_move_flags & ~0x400 | 0x200`; `*sendpacket = true`; listener notify with cmd#.
Differed: the function returns nothing (no `return false`); order is gates -> cooldown ->
correction -> charge, the outer gates (choked == 0, buttons, 0x433B888D, ragebot) all come
before the cooldown check; the compare is 32-bit signed, not int64; max starts at 0. Our old
notes were wrong on: the `& ~0x400` (was only `|= 0x200`), the missing `!(E.flags & 8)` gate
and the INT_MAX / ring reset after a correction, the IN_ATTACK case (a non-grenade attack is a
return, not just "not allowed"), and the ragebot distance (local origin, not the target's).
Still (?): what `*0x43475BA4` counts, the 0x433DF22C / `*0x43475B74` gate, the meaning of
`*0x4346DB1C` / `*0x4346DB2C` and of weapon type 0, the 3rd stack arg.

### ws fields written for the ragebot (slot 4, 0x433CE4BC)
```
ws+0x1E0 = charged + 1 + choked
ws+0x1D4 = charged >= needed ? mode : 0
ws+0xCC  = ws+0x1D8 = ws.tickbase
ws.flags = (ws.flags & ~0x40000000) | ((E.flags & 0x20) << 25)
if |ws.cmd_number - E+0x128| < 10: ws.flags |= 0x8000000            // recent exploit shot
if mode != 0:
    lead = TIME_TO_TICKS(clamp(*0x43468290 /*30*/ / 1000.0, 0, 1))  // 2 ticks @64
    ws+0x1D8 = lead + server_tick_est(0x4340C3FA) + avg_latency_ticks(0x43385D57)  // shifted tickbase
    if charged >= needed && weapon:
        fire_tick = lead - 1 + server_tick_est + latency
        if player.m_flNextAttack in [ (lead - needed + latency + server + 1) * ivl, fire_tick * ivl ]
           && weapon.m_flNextPrimaryAttack <= fire_tick * ivl: ws.flags |= 0x4000000
    mode 2 / 3 handling (hide shots: may drop IN_ATTACK and choke; fake peek)
if ws+0x1D4 == 2 && (not charged || ws.flags & 0x20000000 || item 49 / 64 || weapon type 9): ws+0x1D4 = 0
```
`avg_latency_ticks` 0x43385D57 = average of the last <= 16 samples at 0x43478C78 (ring head
0x43478C70, count 0x43478C74), 1 when empty. `server_tick_est` 0x4340C3FA = `*(0x43475A60+4)`
plus `(*0x434670A8 - *0x43468F9C)` when that delta is 1..9 (?).

### What the ragebot does with it (`rage_createmove` 0x4334F55F)
- **Hitchance:** `ws.flags & 0x8000000` -> `obj+0x170 = 0x20`, so the target config uses the DT
  hitchance `0x4346A4B0` (when > 0) instead of the normal one.
- **Tickbase swap for the shot** (0x433550xx):
  - all of: not the revolver, `ws+0x1D4 != 0`, `cl_lagcompensation` on,
    `ws.tickbase (+0xC8) < ws+0x1D8`, `t->tick > 0`, the record is **outside** the lag window at
    the current tickbase and **inside** it at `ws+0x1D8`
    (`|lat - (tb*ivl - t.tick*ivl)| <= 0.2 (?)`);
  - then `ws.tickbase = ws+0x1D8; curtime = ws+0x1D8 * ivl`, restored at the end of
    rage_createmove when no shot went out.
- **DT mode 1:** `*ws->sendpacket && doubletap_mode() == 1` -> `ws+0x18C = 1`.
- **Lag-comp tick:** on fire, `cmd.tick_count = TIME_TO_TICKS(lerp) + t->tick` when that is
  `<= ws+0x144 + ws+0x18C`.
- **After a non-lethal DT shot** (`ws+0x1D4 == 1 && t.best.damage < t.health`): it builds the
  eye -> aim ray. If another player is closer to that ray than a threshold, `ws+0x1DC = 12`, which
  removes Slow motion and Move-between-shots from the DT quick stop of the shifted commands (?).
- **Mode 2** (`byte_43468D7C`, "DT mode" second option) allows an immediate second shot in the
  same tick (rules in skeet_rage_modding.md 1.4). In mode 1 the second shot is simply the
  **next tick's normal ragebot shot**: the shifted commands advanced the local tickbase by n, so
  `can_fire` is true again.

### Shift scheduling (slot 5, 0x4336663F)
```
if E.mode == 1 && charged >= needed && maxproc_ok:
    can_fire(0x4333D377)(player, cmd, weapon) -> (primary, secondary, burst)
    if shot this tick (IN_ATTACK with can fire, or burst) && !(ws.flags & 0x100000) && item != 31:
        n = min(charged, maxproc - choked - 1, min(server samples))
        E+0x128 = n - 1 + ws.cmd_number
        E.flags |= 8                                   // shift this tick
        if ws.flags & 0x20000000: E.flags &= ~1; g_move_flags |= 0x200 (choke)
        else if (revolver && IN_ATTACK) || (E+0xF0 == 1 && the E+0x114 window is open):
            E.flags &= ~1; *sendpacket = true; g_move_flags = (g_move_flags & ~0x200) | 0x400
        E+0x124 = 0.5f
```

### Shift execution (slot 7, 0x43359E37; loop 0x4335A61B..0x4335B68D)
Runs when `*ws->sendpacket` is true, the player is alive, and `(E.flags & 9) == 9`.
```
n = min(charged, maxproc - choked - 1, min(server samples)); if n <= 0: return
E.flags &= ~8; E+0x124 = 0.5
saved_tb = player.m_nTickBase; saved_curtime = curtime
// tickbase swap
if cmd.tick_count != 0x7F7FFFFF && E+0x108 != *0x43475B2C:
    player.m_nTickBase = server_tick_est + avg_latency_ticks + TIME_TO_TICKS(0.03) - n + 1
curtime = m_nTickBase * ivl; restore weapon m_fAccuracyPenalty / m_flRecoilIndex from ws; buttons bookkeeping
// DT quick stop prediction: if the real cmd has IN_ATTACK, mask = 0x4346A674 & ~ws+0x1DC;
// simulate up to 14 stop ticks (0x433CE0FE / 0x433D7606) and trace (0x433CC0F2, mask 0x600400B)
// to the target to decide whether the extra cmds should stop (sets 0x43468488 |= 4, g_move_flags |= 8)
seq = ws.cmd_number (ws+0x18)
for i in 0..n-1:
    seq++
    c = &input->m_pCommands[seq % 150]              // CInput+0xF0, stride 0x64
    *c = ws cmd copy (ws+0x14, the shot cmd)        // same angles and moves
    c.command_number = seq; c.tick_count = real_cmd.tick_count
    c.buttons |= real_cmd.buttons & IN_BULLRUSH (0x400000); c.hasbeenpredicted = 1
    player.m_pCurrentCommand (0xF58E6118) = c
    c.random_seed = MD5_PseudoRandom(seq) & 0x7FFFFFFF; *prediction_random_seed = same
    curtime = m_nTickBase * ivl
    rebuild a ws for c (fill_ctx, can_fire 0x4333D377): IN_ATTACK is set ONLY for burst fire
    (Glock / FAMAS burst); otherwise no attack in the extra cmds
    DT stop: if stopping, full_stop / movement sim on c; movement fix 0x43320B61
    c.headangles(+0x4C) = c.viewangles; c+0x58 = c.buttons; c.hasbeenpredicted = 0
    player.m_CommandContext (0x5DF1A4BC) = {needsprocessing = 1, cmd = *c, command_number = seq}
    player.(0xA249061A) = -1                         // m_nSimulationTick (?): force a simulate
    abs recomputation on (0x433F27C3); player->PhysicsSimulate() (decoded vfunc); restore
    input->m_pVerifiedCommands[seq % 150] = {*c, CRC (0x43467C48 = CUserCmd::GetChecksum)}
    choked++  (*0x434757DC)
    local_anim_update via 0x43326621(player, c, &sp, 0)
    player.m_nTickBase++
0x43468488 = -1; notify listeners
charged = E.mode ? max(charged - n, 0) : 0
restore curtime and player.m_nTickBase = saved_tb
*sendpacket = true; sample ring cleared; E+0x11C = INT_MAX
g_move_flags = (g_move_flags & ~0x400) | 0x200
```
The engine then sends the shot cmd plus the n extra cmds in one packet (the choke counter now
covers them), and the server runs all n+1, catching up the n ticks banked while charging.

### Recharge rules (summary)
- Only on ticks with `choked == 0`, without IN_ATTACK / IN_ATTACK2 (grenades excepted), and not
  while the ragebot has a stop request (0x2008) or a nearby target (with rage key held).
- One tick per command: the cmd is sent with `tick_count = 0x7F7FFFFF`.
- Blocked while `E+0x124 > 0`. It is set to 0.5 on every shift and cleared to 0 when the exploit
  mode is off or `g_move_flags & 0x200000` (?). The time-based decrement was not found (?).
- Capped at `needed` and at `maxproc - choked`, and corrected down to the server-confirmed count.

### Rebuild contract (what to implement)
1. Charge: while not shooting, send `tick_count = 0x7F7FFFFF` cmds until `charged == maxproc - shift_cfg - 1`.
2. Ragebot: when `charged >= needed`, use the DT hitchance for 10 cmds after a shift. Evaluate
   lag comp at the shifted tickbase `server_tick + latency + 2`.
3. On a shot tick: force send. Then append n copies of the shot cmd (no IN_ATTACK) with
   consecutive command numbers into `CInput::m_pCommands` / `m_pVerifiedCommands`, and run each
   through local prediction (PhysicsSimulate / RunCommand) with tickbase stepping from
   `server_tick + latency + 2 - n + 1`. Bump `chokedcommands` by n, and restore the tickbase after.
4. Next tick: normal ragebot fire (the weapon is ready on the shifted clock). That is the second
   shot.

## Open points (?)
- Record header fields +0x04, +0x2C, +0x40, +0x54 and the exact source of the +0x58..0x5A bytes.
- Quick stop option names (the bits are certain; the names are inferred from behaviour).
- How `E+0x124` (0.5 post-shift block) counts down.
- `server_tick_est` 0x4340C3FA globals (0x43475A60, 0x434670A8, 0x43468F9C) are not named.
- `ws+0x1DC = 12` trigger (another player near the shot ray) was read only from the decompile.
- 0x4335B4F0's decoded vfunc is assumed to be PhysicsSimulate (the context and the
  m_CommandContext writes match). Hash 0xA249061A = m_nSimulationTick is assumed.

## Rebuild status (rage_aimbot.cpp)
Done, reusing skeet wherever its own feature already runs after the ragebot (details: skeet_rage_stage2_answers.md):
- **Backtrack:** `ValidRecords` = skeet's exact window (lat = lerp `ws+0x198` + net latency, ceil / floor, int-second
  dead time, latest capped at `ws+0x144 + ws+0x18C`), records with matrices and not duplicates; `ChooseRecords` takes
  newest, oldest, then between, up to `{1,1,3,2,5}[accuracy boost]`. On fire `cmd.tick_count = tick + lerp ticks`
  when `<= ws+0x144 + ws+0x18C` (0x433560C9).
- **Extrapolation:** skeet's trigger, `lagcomp_is_active` 0x43383E62 ported (`LagcompActive`, answers2 1): when false,
  skeet's `lagcomp_extrapolate_record` 0x43387BCE fills a per-player 0x10A0 record (used when it reports flag 0x20).
  Lag comp active but no valid record, or nothing at all -> live SetupBones, no tick_count.
- **Resolver retag:** chosen records flagged 0x40 with variants (0x80) are re-posed to the next mode with
  `record_set_resolver_mode` 0x433AB612, as lagcomp_restore does (answers2 5).
- **Shot entry:** on fire, a zero-filled target_t (index, health, best point, tick, the exact record) goes to
  `rage_aim_fire_event` 0x4340C8C4 and `rage_record_shot` 0x4341D449 with slot = `obj+0x170` counter % 150, so
  aim_fire / aim_miss, the miss analysis and resolver_next_mode work. Plus skeet's fire-block writes (0x1000,
  0x20000000 if swapped, 0x2000000 if extrapolated, sendpacket on spread servers, g_move_flags `& ~0x400 | 0x200`).
  Point flags carry only the safe bit; skeet's bit 4 (gates its mismatch prediction) is not reproduced (?).
- **Safe point:** plist 2 or the force key -> a hitchance ray counts only if it also connects in all 3 variants; no
  variants -> pose skipped. Prefer safe -> a point passing in all variants outranks every unsafe one.
- **Quick stop:** rage side only (skeet's movement brakes): flag reset as at skeet's rage start; 8 when hittable now,
  at the stopped inaccuracy, or (Early, opt 1) from where skeet's movement sim brakes to; Duck (opt 2) -> 0x11000;
  0x10 vs the weapon's GetInaccuracyStand / Crouch (vtable +0x6CC / +0x6D0). Taser and move-between-shots gates.
  Early rescan: ws gets the sim's tickbase / eye (view offset +0x30) / duck / flags, curtime = sim tickbase * ivl,
  restored after. Force fake duck (0x20): skeet's gate 0x43357320 + `fakeduck_force_check` 0x433C8BD6 -> 0x100.
- **Double tap / hide shots:** DT hitchance within 10 cmds of an exploit shot; tickbase swaps A / B to `ws+0x1D8`
  with curtime, kept on fire (+ ws.flags 0x20000000), restored otherwise. Hide shots (mode 2, window not open):
  can-fire off, only swap A fires. No new shot while the last shot cmd is unsent (0x4334FB9E). Charging and the
  shift stay skeet's.
