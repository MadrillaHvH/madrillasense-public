# skeet grenade throw setup: start position, delay extrapolation, auto release

IDA on `skeet.bin.i64` (base `0x43310000`). Follows `skeet_grenades_re.md`. Static only.
**C** = confirmed from code, **I** = inferred (meaning of a runtime-filled slot, or intent).

## Objects

| thing | what it is |
|---|---|
| `G` | grenade feature object (ctor `0x4348675E`). `G+0x124 = G` (C, `0x434868E1`), so `[this+0x11C]` in createmove (`[esp+7C]`) is `G` itself. |
| createmove `this` | `G+8` (vtable `0x4346F0AC`). Draw `this` = `G+0x18`. Offsets below are given as `G+x` where both sides use them. |
| `ctx` | per-usercmd context on the CreateMove hook's stack (`esp+0x58` in the hook), passed in `edx` to every feature slot. Fields below. |
| movement sim `M` | stack object, `movement_sim_init` `0x433B0D5C` / `movement_sim_tick` `0x433D7606`. |

### ctx fields (filled by the CreateMove hook, C unless marked)

| ctx | written at | value |
|---|---|---|
| `+0x00` | hook | flag dword (`|=1` after prediction; bit `0x40000` = FL_ONGROUND after prediction) |
| `+0x04` | other features | flag dword. Bit 0 latched into `G+0x50`; bits 0/1 gate the exploit send-packet path (meaning I: tickbase-shift / exploit state). Grenade code sets bit 2 (`|=4`) and bit 3 (`|=8`, throw tick). |
| `+0x08` | `0x433D34C1` | `bool* bSendPacket` |
| `+0x0C` | | local player |
| `+0x14..+0x77` | `0x433D34E0` | **raw usercmd copy** (0x64 bytes) taken right after slot 1, before any skeet change (anti-aim, movement fix). `+0x20` = its viewangles. |
| `+0x7C` | `0x433D4749` | `m_fFlags` after prediction |
| `+0x98` | `0x433D4730` | `m_flDuckAmount` after prediction |
| `+0xC0` | `0x433D482E` | `|m_vecVelocity|` after prediction |
| `+0xC8` | `0x433D3848` | `m_nTickBase` before prediction (slot `0x434693D8`; `int * interval` = curtime, C at `0x4339369B`) |
| `+0xD8` | | weapon item definition index |
| `+0xFC` | | choke limit (written by grenade code = choked count) |
| `+0x10C` | `0x433D478E` | `GetAbsOrigin()` **after engine prediction of the current cmd** (block follows `pred_scope_end` `0x433D4704`) |
| `+0x124` | | weapon type (9 = grenade) |
| `+0x150` | `0x433D47DD` | `m_vecVelocity` after prediction |
| `+0x15C` | `0x433D34E7` | `clientstate->chokedcommands` (`*0x434757DC`) |
| `+0x164` | `0x433D47C2` | `m_vecViewOffset.z` after prediction |

Feature slots of `G+8` (vtable `0x4346F0AC`) involved: slot 1 `grenade_cm_save_raw_cmd` `0x433B7F7E`
(memcpy cmd -> `G+0x1E4`, start of CreateMove), slot 2 `grenade_cm_hold_release_cmd` `0x43383139` (before
prediction), slot 4 `grenade_createmove` `0x4338AD80` (after prediction), slot 7
`grenade_cm_store_player_state` `0x4339C567` (copies `ctx+0x150` -> `G+0x118`, `ctx+0x10C` -> `G+0x10C`;
on a big jump also resets the smoothed velocity `G+0x100`). Renamed in the IDB.

### Field slots identified here

| slot | field | evidence |
|---|---|---|
| `0x434679F8` | `m_flDuckAmount` | smoothstep into eye height (`0x43367CB4`) |
| `0x434670EC` | `m_bPinPulled` (weapon byte) | required to release; must be 0 with `m_fThrowTime > 0` on the throw tick (I, strong) |
| `0x43467AA4` | `m_fThrowTime` (weapon float) | compared with `m_nTickBase * interval` (C) |
| `0x43467D1C` | `m_flThrowStrength` (weapon float) | approached by the button target, feeds `*0.7 + 0.3` and `*12 - 12` (C) |
| `0x434693D8` | `m_nTickBase` | `int * interval` (C) |
| `0x434688D0` | `m_fFlags` | `<< 18 & 0x40000` into ctx flags, passed to movement sim |
| `0x43468BD4` | `m_MoveType` | byte, `== 10` (observer) skip; `M+0xCC`, `== 2` walk |
| `0x43468BF8` | player byte, true for the local (predicted) player | picks real eye vs duck estimate; local player is skipped as an HE target when it is set (I: `IsLocalPlayer` / predictable flag) |
| `0x43467908` | `m_ArmorValue` | HE `* 0.6`, min-damage cap 50 vs 80 |

## 1. Throw start position

### Eye position

- `eye_pos_duck_estimate` (`sub_43367C8B`, renamed): **not** abs origin + view offset. It returns
  `GetAbsOrigin()` (vfunc `0x28`) with `z += 46 + 18 * (1 - smoothstep(m_flDuckAmount))`,
  `smoothstep(d) = 3d^2 - 2d^3` (constants 3, 1, 18, 46 at `0x4346FAF4 / 0x43470514 / 0x43470430 /
  0x4346FD94`). 64 standing, 46 fully ducked. C.
- It is only used for **non-local** players (spectated target in the draw, flash / HE targets). The
  draw picks the path with the byte at slot `0x43468BF8` (`0x433BA8B1`): set (local) -> real
  `GetAbsOrigin() + m_vecViewOffset` (`0x433BA8BD..0x433BA8FC`); clear -> `sub_43367C8B` with
  velocity = `m_vecVelocity` and sim start time 0. C.
- createmove local throw (`0x4338EA6B..0x4338EAD2`): eye = `ctx+0x10C` + `(0, 0, ctx+0x164)` =
  **predicted** abs origin + view offset z after the current (release) command has been run through
  engine prediction. Not interpolated. C.
- The eye is taken **after** extrapolation: when the delay sim runs, the start becomes
  `M.origin + (0, 0, M.view_offset_z)` (`M+0x04..+0x0C`, `M+0x30`), i.e. the eye at the throw tick
  including any duck change the sim made. createmove `0x4338ECA5..0x4338ECDB`, draw
  `0x433BAA37..0x433BAA64`. C.

### Order of operations (createmove, same in the draw)

```
src    = eye (extrapolated, see 2)
vel    = player velocity (extrapolated, see 2)
target = (IN_ATTACK ? 1.0 : 0.5); if (IN_ATTACK2) target -= 0.5     // buttons of the current cmd
str    = approach(m_flThrowStrength, target, 1.3 * interval)          // one step, 0x4338ED20..
str    = clamp(str, 0, 1)
ang    = raw cmd viewangles (ctx+0x20)                                 // draw: engine->GetViewAngles
if (local_flag && G+0x68) {                                            // "compensate / super toss" option (I name)
    ang -= aim_punch * weapon_recoil_scale                             // get_aim_punch_scaled
    if (|vel|^2 > 4) grenade_supertoss_solve(&vel, &ang, speed)        // G vfunc 9, 0x433E76A9
}
speed  = clamp(throw_velocity * 0.9, 15, 750) * (str * 0.7 + 0.3)
if (ang.pitch > 90) pitch -= 360; else if (pitch < -90) pitch += 360
pitch -= (90 - |pitch|) * 10 / 90
src.z += str * 12 - 12                                                 // 0x4338EF72..0x4338EFBE
fwd    = AngleVectors(pitch, yaw)
tr     = TraceHull(src, src + fwd * 22, mins (-2,-2,-2), maxs (2,2,2),
                   mask 0x208400B, filter = grenade sim object's filter)
src    = tr.endpos - fwd * 6
v0     = fwd * speed + vel * 1.25                                      // no speed threshold here
grenade_sim_init(id, time 0, start 0, src, v0); grenade_sim_run()
```

- Hull bounds come from `G+0x250` / `G+0x25C`, initialised from `0x434745E4` = (-2,-2,-2) and
  `0x4347468C` = (2,2,2) (ctor `0x4348695A`). Ray built as extents = (max-min)/2, start offset =
  -(max+min)/2. C.
- Mask `0x208400B` = MASK_SOLID | CONTENTS_CURRENT_90. Trace = `G+0x38` vfunc 5 (TraceRay). Filter =
  `sim_obj+8` (vtable `0x4346DCEC`, skip = owner, collision group `0x0D`). C. The engine uses
  `CTraceFilterSimple(player, COLLISION_GROUP_NONE)`; skeet's uses group 13 (I: minor).
- Back-off `0x43472708` = 6.0, length `0x434724F4` = 22.0, 1.25 at `0x4347268C`. C.
- `str * 12 - 12`: 0 for a full left-click throw, -6 at half strength, -12 for right click. C.

## 2. Movement extrapolation for the throw delay

### createmove (local throw, `0x4338EB07..0x4338ECEE`) - yes, it extrapolates

```
if (ctx->speed (ctx+0xC0) > 0) {
    M.init(player, origin = ctx+0x10C, velocity = ctx+0x150, flags = m_fFlags, tickbase = ctx+0xC8)
    save movement-assist state (dword_434759B0+0x1AC, sub_43384CFA)                  // I
    t0 = *dword_43467EB8 (I: globals->curtime); limit = t0 + 0.1; t = t0 + interval
    cmdnum = cmd->command_number; n = 0
    loop {
        c = copy of raw cmd (ctx+0x14); c.command_number = ++cmdnum
        movement_assist_on_cmd_inferred(player, ctx+0xC, &c, &M, ...)   // 0x433A194E, I: bhop/strafe pass
        movement_sim_tick(&M, player, &c)
        if (t > limit) break
        if ((ctx+4 & 2) && n == 0) break                                 // exploit state: 1 tick only
        n++; t += interval
    }
    restore movement-assist state
    eye = M.origin + (0,0,M.view_z);  vel = M.velocity
}
```

- Tick count = smallest n with `n * interval > 0.1` = `floor(0.1 / interval) + 1`: 7 at 64 tick, 13 at
  128 tick. Fixed 0.1 s (the engine's `m_fThrowTime = curtime + 0.1`), not read from `m_fThrowTime`,
  no latency term. C.
- If ctx speed is exactly 0 nothing is simulated (start = predicted eye, vel = 0). C.
- Every simulated tick reuses the **raw user command** of the release tick (`forwardmove`,
  `sidemove`, `upmove` at `cmd+0x24..+0x2C`, `buttons` `cmd+0x30`). This matches what really
  happens because skeet then forces those same inputs on the following commands (see 4). C.

### draw (tracer, `0x433BA89D..0x433BAA9E`)

- Local: origin = `GetAbsOrigin()` (render origin), velocity = `G+0x100`, a per-frame smoothed copy of
  the post-prediction velocity (`G+0x100 += (G+0x118 - G+0x100) * 0.2` each frame, `0x433BA600`).
- Extrapolates only when `|vel|^2 >= 80` **and** the cmd saved at `G+0x1E4` is the latest one
  (`G+0x1E8 == last_outgoing_command + chokedcommands`). Ticks = `ceil(0.1 / interval)` (same count
  except at exact multiples), or 2 when `G+0x50` (`ctx+4 & 1`) is set. Uses `movement_sim_tick` with
  the saved latest cmd `G+0x1E4`; tickbase arg 0. Sim time passed to `grenade_sim_init` = interval
  (local) / 0 (spectated). C.
- Draw only: if `|vel| < 10` the inherited velocity is zeroed (`0x433BAB29`). C.

### What `movement_sim` simulates

`movement_sim_init` stores the player, 11 convars (I: sv_gravity, sv_friction, sv_accelerate,
sv_airaccelerate, sv_maxspeed, sv_stopspeed, ... at `M+0xD4..+0xFC`), interval (`M+0x100`), origin
`M+4`, velocity `M+0x10`, flags `M+0x1C`, tickbase `M+0x20`, and from the player: duck amount
`M+0x2C`, view offset z `M+0x30`, stamina (I) `M+0x34`, hull mins/maxs `M+0x38/+0x44`, ducking byte
`M+0xC0`, ground entity `M+0xC8`, movetype `M+0xCC`. `movement_sim_tick` (very large) is a port of CS:GO
`CCSGameMovement`: max speed = `min(weapon max speed, m_flMaxspeed)`, `* 0.52` with IN_SPEED (walk),
`* duck factor` when ducked, stamina scaling `(1 - stamina/100)^2` and decay, wishmove clamped to max
speed, then ground / air movement with repeated `TraceRay` calls (vfunc 5) for collision, stepping and
ground checks. C for the parts listed, I for the exact friction / accelerate details (not traced).

## 3. Inherited velocity

`v0 = fwd * speed + vel * 1.25` (C, `0x4338F303..0x4338F368` / draw `0x433BB0D3..0x433BB15E`).
`vel` is the **extrapolated velocity at the throw tick** (output of movement_sim), not the velocity
at release. createmove has **no** low-speed cut-off; only the draw zeroes it below 10 u/s. The same
`vel` feeds the super-toss solver.

## 4. Auto release and follow-up

### Release conditions (`grenade_createmove`, slot 4, after prediction)

1. local player (`ctx+0xC`) valid; option `G+0x138` on and its hotkey `G+0x14C` active
   (`0x4338E529..0x4338E556`, stored in `[esp+47]`);
2. weapon id < 64 and its bit set in `G+0x1DC` (default `0x17800 << 32`: flash, HE, smoke, molotov,
   incendiary; decoy off; `0x43486942`);
3. `cmd->buttons & (IN_ATTACK | IN_ATTACK2)` on the **current** cmd (`0x4338EA05`);
4. if `ctx+4 & 1`: `chokedcommands != 0` and `ctx+4 & 2`;
5. `m_bPinPulled != 0` (`0x4338EA46`).

The previous command is **not** checked, and `m_fThrowTime` is not checked here.

### Good conditions per type (value in `[esp+D4]`, good in `[esp+57]`, release needs value > 0 and good)

| id | rule |
|---|---|
| HE `0x2C` | landing z + 1. For every enemy (`sub_4339EF8C`, alive, not local-flag, not dormant-skipped; dormant uses the ESP last-known position): if `dist^2 < 122500` (350 u): `dmg = 99 * exp(-d^2 / 27222.22) * visible_fraction`, `* 0.6` with armor. Good if `int(dmg - 3) >= health` (lethal) or (`health >= min_dmg` and `int(dmg) >= min_dmg`), `min_dmg = min(G+0x174, armor ? 50 : 80)`. Value = max dmg. |
| flash `0x2B` | target = nearest valid player within 3000 u of landing + (0,0,1) (eye via `sub_43367C8B`). Visibility from traces (mask `0x6004001`, +0.167 per clear sample). `base = 3.55 - dist * 0.0011833`; factor by view dot: >= 0.6 -> 2.5, >= 0.3 -> 1.75, >= -0.2 -> 1, else 0.5. `pct = clamp(base * factor * vis * 0.6 / 5.1, 0, 1) * 100`. Good if `pct > 75`. |
| molotov `0x2E` / inc `0x30` | `molotov_target_eval` (`0x4338385A`, renamed; the old doc called it he_damage_eval): nearest valid player within 175 u (3D, origin). Not good if a burst smoke (`m_bDidSmokeEffect`) covers the point. Value = int(dist). Good if fire landed (`sim+0x58`) and dist < 150 and `-20 <= landing.z - target.z < 128`. |
| smoke `0x2D` | good (value 1) when the sim set `sim+0x59` (set when the smoke comes to rest, `0x4336E045`; I). No target check. |

### On release (`0x433934AD..0x433934E0`)

```
cmd->buttons &= ~(IN_ATTACK | IN_ATTACK2)        // this cmd is the release cmd
G+0x178 = raw cmd copy (ctx+0x14, 0x64 bytes)    // viewangles at G+0x184/+0x188, moves +0x19C/+0x1A0, buttons +0x1A8
G+0x180 = tick (*(dword_43475A60 + 4); I: tick counter)   // overwrites the copy's tick_count field
```

The view angles of this cmd are **not** changed: the throw was evaluated with the raw user angles,
and the sent release cmd keeps whatever anti-aim / the user set (the engine only needs the angles on
the throw tick).

### Following commands

- **Slot 2, before prediction** (`grenade_cm_hold_release_cmd` `0x43383139`), same option / hotkey /
  weapon-mask gates, while `|G+0x180 - tick| < int(0.25 / interval + 0.5)` (16 ticks at 64):
  - if pin released and `m_fThrowTime > 0`: compute `throw_tick = int(m_fThrowTime / interval + 0.5)`
    (+1 if `m_fThrowTime >= throw_tick * interval`); while `m_nTickBase <= throw_tick` apply;
  - else: apply on the cmd whose number is `[G+0x54]` or on any cmd with pin released, `m_fThrowTime > 0`
    and `tickbase * interval > m_fThrowTime`;
  - **apply** = `cmd->viewangles = saved.viewangles`, `cmd->forwardmove = saved.forwardmove`,
    `cmd->sidemove = saved.sidemove`, `cmd->buttons = saved.buttons & ~(IN_ATTACK|IN_ATTACK2)`, then
    `sub_433B8974`: NaN-zero, normalize, roll = 0, `engine->SetViewAngles(angles)`. upmove is not
    copied.
  So every command between release and throw replays the release command's inputs, which is exactly
  what the 7-tick extrapolation assumed.
- **Slot 4, after prediction** (`0x433934F8..0x43393919`), weapon type 9:
  - exploit path (`byte_43467560 && ctx+4 & 1 && m_bPinPulled`): if the previous cmd
    (`input->commands[(n-1) % 150]`, checked by number) held attack and this one does not, and
    `ctx+4 & 2 && choked != 0`: `G+0x54 = n + 1`, `*bSendPacket = 1`, `ctx+0xFC = choked`;
  - `n == G+0x54` -> `*bSendPacket = 0`, `ctx+4 |= 4`; `n == G+0x54 + 1` -> `*bSendPacket = 1`,
    `ctx+0xFC = choked`;
  - **throw tick** (`n == G+0x54`, or pin released, `m_fThrowTime > 0` and `tickbase * interval >
    m_fThrowTime`): `ctx+4 |= 8`; if the option / hotkey / weapon mask pass and the tick window holds,
    `cmd->pitch/yaw = G+0x184/+0x188` again (anti-aim ran in between); then if `G+0x68`:
    `cmd->viewangles -= aim_punch_scaled` and, when `|m_vecVelocity|^2 > 4`,
    `grenade_supertoss_solve(m_vecVelocity (live), &cmd->viewangles, speed from live
    m_flThrowStrength)`.
- The old note "attack bits carried from the previous command" was wrong: the previous command is
  only read to detect the release edge for the send-packet path.

## 5. Other differences in the local throw path

- `grenade_sim_init` gets time 0 / start 0 in createmove, interval / 0 in the draw (local).
- Throw strength is derived from the **current cmd buttons** (approached one step from
  `m_flThrowStrength` at 1.3 / s); the draw uses `m_flThrowStrength` directly.
- Angles: createmove uses the raw cmd angles (`ctx+0x20`), the draw uses `engine->GetViewAngles()`.
  Neither uses the last sent command's angles.
- Super toss (`grenade_supertoss_solve` `0x433E76A9`, G vfunc 9, constants `G+0x3C..+0x4C` = 0.25, 25,
  16, 5, 1.25): with `d` = view forward, `u = -vel / |vel|`, `k = u.d`:
  `t = 0.25 * (sqrt(25 |v|^2 k^2 + 16 s^2 - 25 |v|^2) - 5 |v| k)`, new direction
  `(t * d - 1.25 * vel) / s` (normalised), converted back to pitch / yaw with `atan2` (pitch = +-90
  when horizontal is 0). It picks the aim so that `dir * s + 1.25 * vel` points along the view. Applied
  in the evaluation, in the draw, and on the real throw tick, so all three agree. This is the super
  toss the earlier write-up could not find.
- Sim filter collision group 13 instead of NONE (I: rarely matters).
