# Skeet choke limit (ctx+0xFC) and forced sends

## Summary

1. `choke_limit = min(max_choke_ticks() - 1, FL Limit slider, DT/HS ? max(1, dt_fl_limit) : inf)`.
   `max_choke_ticks` 0x433A13ED returns skeet's **menu slider `sv_maxusrcmdprocessticks2`** (`*0x43469274`,
   4..62, default 16) on community servers, 7 (or 3) on Valve DS. The replicated ConVar is **not** read.
   Hard cap **15** from the fake lag Limit slider (1..15), applied even with fake lag off. DT / hide shots set
   the limit to `max(1, E+0x64)`. (confirmed)
2. Yes: four `if !*sp && choked >= ctx+0xFC: *sp = 1` checks (0x433D4158, 0x433D4F3D, 0x433D4F8A, 0x433D52D8),
   all before slot 6. No constant or ConVar comparison; nothing forces a send after slot 6. (confirmed)
3. engine.dll is not open in IDA: unanswered. (missing binary)
4. Skeet sends at most 15 choked + 1 = 16 commands per packet. Raising the client ConVar to 17/18 does nothing;
   raising `sv_maxusrcmdprocessticks2` does nothing either while the FL Limit cap of 15 stays. (confirmed)
5. Enemy extrapolation (§5): `extrap_simulate_record` builds one CUserCmd (0x43385AFD) and holds it for all n
   ticks. It has yaw = velocity direction and forwardmove = the current speed (steady), max speed
   (accelerating), or 0 (friction-like decel, in air, or simtime mismatch). Strafing is never modelled. The
   sim is a full CGameMovement port with traces every tick, half-step gravity, CS:GO duck, and the enemy
   weapon's max speed. The in-air predictor 0x4333D6D9 is a separate bhop/air-strafe sim that runs packet
   by packet and stops on the 64 u teleport rule. (confirmed / likely as marked)

## Setup

- ida-pro-mcp has one IDB open: `madrillasense\skeet\Binary\skeet.bin.i64` (module `skeet.bin`, one segment
  `seg000` 0x43310000..0x4360C000, so addresses are skeet's runtime addresses). (confirmed, server_health)
- engine.dll is **not** open, so Q3 cannot be answered from IDA (see Q3).

## 1. Where ctx+0xFC (choke_limit) comes from

Built in `player_createmove_hook` 0x433D2E40 (ctx = `esp+0x58`, so ctx+0xFC = `esp+0x154`):

```
0x433D3522  call max_choke_ticks           // eax = base
0x433D352D  ctx.choke_limit = eax - 1       // lea edx,[eax-1]; mov [esp+154h],edx
0x433D3542  for f in g_cmove_features:      // vtable +0x24 = slot 9, __fastcall(ecx=f, edx=limit) -> eax
                ctx.choke_limit = f->slot9(edx = ctx.choke_limit)
```
(confirmed, disasm)

Those are the only two writes to `esp+0x154` in the hook (linear scan of 0x433D2E40..+0x2C00). The grenade
code also writes `ctx+0xFC = choked` on a throw (skeet_grenade_throw_setup_re.md, not re-checked here) (likely).

### max_choke_ticks 0x433A13ED (confirmed, disasm)

```
if !gamerules || !*gamerules:          return 7
if !gamerules->m_bIsValveDS (enc off): return *(int*)0x43469274      // <- community servers
if gamerules->field2 && gamerules->field3 == 1: return 3            // queued matchmaking mode (?)
return 7
```

`0x43469274` is **not** the ConVar. Its only other xref is 0x4348BD8B, a menu slider registration in the misc
settings init: `push 1; push offset 0x43469274; push 3Eh; push 4; push 485Ch; call <string table>`, i.e. the same
`(label id, min, max, &value, scale)` shape as the neighbouring sliders (e.g. 0x4348BD26 is `200..1000` with
suffix `L"ms"`). So it is a **skeet menu slider, range 4..62**. (confirmed: registration shape; label is a
runtime string id, not decryptable statically)

Live (madrillasense-mcp): `ui.reference("MISC", "Settings", "sv_maxusrcmdprocessticks2")` exists and reads 16,
`ui.reference(..., "sv_maxusrcmdprocessticks")` does not exist, and `*0x43469274 = 16`. So the slider is
gamesense's **`sv_maxusrcmdprocessticks2`** menu setting (likely; the write test that would prove the mapping
was blocked, so the match is value + registration + name only). The replicated client ConVar
`sv_maxusrcmdprocessticks` (also 16 live) is **not read** by this function, and nothing else in skeet writes
`0x43469274` (no code xrefs). So on a community server the base is **the user's menu slider, not the server's
value**; skeet does not track the server cvar. (confirmed for the code; likely for "no other writer", since
runtime-patched pointers would not show as xrefs)

Valve DS: base 7 (or 3), so limit 6 (or 2).

### Slot-9 handlers (confirmed, disasm of every feature vtable)

40 feature vtables share slot 0 `0x433C95B7`. Their slot 9 (+0x24):

| slot 9 | count | code | meaning |
|---|---|---|---|
| 0x433D2AAC | 24 | `mov eax,edx; ret` | identity |
| 0x433CCE8E (and a few others) | | not features / `retn` | n/a |
| **0x4340354C** fake lag (vt 0x43470390, object+8) | 1 | `cmp [ecx+3Ch],edx; cmovl edx,[ecx+3Ch]; mov eax,edx` | `limit = min(limit, FL Limit slider)` (FL+0x44 in object terms, cfg hash F17FEF11, default 13, slider **1..15**) |
| **0x4340165F** exploits E (vt 0x4346EDD4) | 1 | see below | DT / hide shots |

```
// 0x4340165F exploit slot 9
if E.mode(+0xF4) != 0 || E.charged(+0x104) > 0:
    limit = min(limit, E+0xF8)
return limit
```
`E+0xF8` = `max(1, E+0x64)` when DT / hide shots / fake peek is active, or while charged ticks remain
(slot 1 0x433ABC86, skeet_rage_stage2.md "Charge accumulation"); `E+0x64` is the DT "fake lag limit" int
(live 3). With no mode and no charge it is `maxproc - 1` and the min does nothing.

The fake lag clamp has **no enabled check**: it applies even with fake lag off. (confirmed)

### Result

```
choke_limit = min( slider_sv_maxusrcmdprocessticks2 - 1,    // 4..62 -> 3..61; Valve DS: 6 (or 2)
                   FL Limit slider,                         // 1..15  <- the hard cap
                   DT/HS/fake peek active or charged ? max(1, dt_fl_limit) : inf )
```

- Hard clamp independent of any cvar: **15**, from the fake lag Limit slider's max (1..15), applied
  unconditionally. (confirmed for the code; the 1..15 range is from skeet_antiaim_re.md's menu table)
- Fake duck does **not** go through slot 9: it uses its own `n = min(max_choke_ticks() - 1, FL Limit)`
  (skeet_antiaim_re.md), i.e. the same numbers. (likely)
- DT / hide shots: limit = `max(1, E+0x64)` (live 3); DT does not subtract from the limit, it replaces it.
  The charge budget is a separate value: `needed = clamp(maxproc - E+0x64 - 1, 1, 15)`. (confirmed)

## 2. Does skeet force a send when choked >= limit?

Yes, four times, all **before** feature slot 6. `ws->choked` (ctx+0x15C = `esp+0x1B4`) is set at 0x433D34E7 from
`*(int*)*0x434757DC` = clientstate `chokedcommands`. `esp+0x60` = ctx+8 = `&sp_local`. (confirmed, disasm)

| addr | where | code |
|---|---|---|
| 0x433D4148..0x433D4158 | pre-prediction, after fill_ctx | `if !*sp && choked >= limit: *sp = 1` |
| 0x433D4F24..0x433D4F3D | after slot 4 (and after the DT block, which runs only when `choked < limit`, 0x433D4E5A) | same |
| 0x433D4F71..0x433D4F8A | after slot 5 | same |
| 0x433D52C8..0x433D52D8 | after the 2nd movement fix, right before slot 6 | same |

There is no comparison of `choked` with a constant (14/15/16) or with the ConVar in the hook: every check uses
ctx+0xFC. Nothing after slot 6 sets `*sp = 1` (skeet_prediction_re.md "Final sendpacket after fake lag": the
finalize 0x433D5888 copies `sp_local` into BL unchanged, and its keep-alive SendDatagram branch does not
send a clc_Move). Other send forcing at hook start: `0x433D300D` sets `sp = 1` when BH (bFinalTick (?)) is
set and the next command time is within 0.25 * interval. (confirmed, previous doc)

So a choke written in slot 6 (madrillasense `ApplyHold`) or later survives skeet, even at `choked >= limit`.
Only the engine can still force the packet out (Q3).

## 3. engine.dll CL_Move

**Not answerable from IDA: engine.dll is not open** (only `skeet.bin.i64` is loaded). Needed: an IDB of the
user's legacy CS:GO `engine.dll` (the `-game migi/csgo` install's `bin\engine.dll`), then `CL_Move` (string
xrefs near "CL_Move" / the `cl_cmdrate` / `net_maxroutable` users, or the `bSendPacket` BL setup before the
`ClientDLL->CreateMove` call) and `CL_SendMove` (the `clc_Move` builder).

What to check there (from the public Source SDK, **unverified for this build (?)**): `CL_SendMove` clamps
`newcmds = chokedcommands + 1` to `MAX_NEW_COMMANDS` = 15 (4 bits) and backup to `MAX_BACKUP_COMMANDS` = 7;
`CL_Move` forces a send when the netchannel overflows / `chokedcommands` hits the command buffer. If the 15 cap
holds in this build, 15 choked + 1 = 16 commands only carry 15 as "new", and the oldest is lost.

## 4. Bottom line

- With the default slider (16) and FL Limit 15, skeet chokes at most **15** and sends on the 16th command:
  one packet of 15 choked + 1 = 16 commands. (confirmed for skeet's side)
- How many of those 16 the server actually gets as new commands depends on engine `CL_SendMove`'s new-command
  cap (15 in the SDK (?), Q3 unverified), and how many it runs on the server budget (server_aa_methods_re.md §5).
- **Raising the client ConVar `sv_maxusrcmdprocessticks` to 17/18 changes nothing in skeet**: skeet never reads
  it. (confirmed)
- Raising skeet's **`sv_maxusrcmdprocessticks2`** slider to 17/18 raises the base to 16/17, but the fake lag
  Limit slider (max 15) still caps `choke_limit` at 15, unconditionally. So no, skeet will not choke more than
  15 through its own logic. (confirmed) To go past 15 inside skeet, the fake lag slot-9 clamp `0x4340354C`
  (or FL+0x44) would have to change, and skeet's four forced sends would then fire at the new limit.
- madrillasense's slot-6 hold is past all four forced sends, so it can already choke past 15; only the engine
  (Q3) and the server limit it.

## 5. Enemy extrapolation physics

### extrap_simulate_record 0x43322B09 (confirmed, disasm)

`int (edx = player, [esp+4] R = per-player lag state, [esp+8] out = lag record, [esp+C] n)`, `retn 0Ch`.

```
if n > 32 || !player->animstate (enc off): return 0
backup entity (0x4341D38E into esp+0x5AC), layers; copy the animstate into a local one (0x433F526C) and memcpy
    0x348 bytes, swap the entity's animstate pointer to the local copy
memset(cmd, 0, 0x64)                                   // 0x43322BD2, local CUserCmd at esp+0x1F8
if !extrap_build_cmd(ecx = player, edx = &cmd):  goto restore   // 0x43385AFD, returns bool
movement_sim_init(&S, player, out.origin(+0x30), out.velocity(+0x0C), out.flags(+0x1C), out.tick(+0x4C) + 1)
eye = player eye angles (+0x1A8/+0x1AC); if R.flags & 0x20 && ring >= 2: eye/yaw from the previous record
for i in 0..n-1:                                       // 0x43322CB2
    *curtime = S.tickbase(+0x20) * interval
    movement_sim_tick(&S, player, &cmd)                // 0x433D7606, SAME cmd every tick (never rebuilt)
    write S origin / velocity / flags / duck into the entity (temporarily), normalise the feet yaw step
        (360 / 180), run skeet's animstate update on the local copy (0x433A0F80)
out.tick(+0x4C) += n; out.sim(+0x08) += n
out.origin = S.origin; out.velocity = S.velocity; out.flags = S.flags; out.duck(+0x3C) = S.duck(+0x2C)
out.maxs_z(+0x18) = (S.flags & FL_DUCKING) ? 54 : 72
out+0x40 = 0x43383F8B(local animstate); out+0x5C &= ~0x84; restore the layers (0x4331ED0B), the entity, the
    abs origin (dword_434688C8 if set), the animstate pointer
return n
```

So the wish-move is built **once** from the newest data and held for all n ticks.

### extrap_build_cmd 0x43385AFD: the wish-move (confirmed, disasm)

`bool __fastcall(ecx = player, edx = CUserCmd*)`. CUserCmd offsets: +0x10 viewangles.y, +0x24 forwardmove,
+0x30 buttons. sidemove / upmove stay 0.

```
R = per-player state of player (via entindex)
memset(cmd, 0, 0x64)
if R.ring_count(+0x5D8) >= 2 && (round(R+0x110 / ivl) >= R+0x168 - 1 || that tick >= newest.tick(+0x4C)):
    return extrap_build_cmd_records(ecx = player, edx = R, cmd)          // 0x4334D3FF, below
// live-entity path
cmd.viewangles.y = vel.xy != 0 ? atan2(vel.y, vel.x) * 57.2958 : 0      // wish direction = velocity direction
if m_flDuckAmount (enc off) >= 1.0:             cmd.buttons |= IN_DUCK (4)
if m_fFlags & FL_ONGROUND:
    if walking byte (enc off) != 0 || int (enc off) == 1:   cmd.buttons |= IN_SPEED (0x20000)   // walk (likely)
    if round(m_flSimulationTime / ivl) == round(R+0x110 / ivl):
        cmd.forwardmove = |vel.xy|                                       // hold the current speed
return 1
```

In air the live path leaves forwardmove = 0 (only gravity / air move). On ground forwardmove = current speed, so
**the speed is held** (the sim clamps it to max speed); friction does not slow a running enemy, because
`Friction` then `Accelerate` with wishspeed = current speed brings it back. If the simtime check fails,
forwardmove stays 0 and friction slows him. (confirmed for the code; the "held" result assumes the sim's
CS:GO Friction/Accelerate order (likely))

### extrap_build_cmd_records 0x4334D3FF: when the player is choking (confirmed, disasm; field names likely)

`bool __fastcall(ecx = player, edx = R, [esp+4] cmd)`, `ret 4`. `new` = newest ring record, `prev` = the one
before (records: +0x0C velocity, +0x1C flags, +0x3C duck amount, +0x4C tick).

```
if ring < 1: return 0
cmd.viewangles.y = atan2(new.vel.y, new.vel.x) * 57.2958 (0 if vel.xy == 0)
if ring < 2: return 0
if new.duck >= 1.0 || new.duck > prev.duck:  cmd.buttons |= IN_DUCK    // ducking or fully ducked
if !(new.flags & FL_ONGROUND): return 1                                 // air: no wish-move
walking flags as above -> IN_SPEED
if round(player simtime / ivl) != round(R+0x110 / ivl): return 1        // forwardmove 0
s_new = |new.vel.xy|; s_prev = |prev.vel.xy|
if |s_new - s_prev| < 5:  cmd.forwardmove = s_new; return 1             // constant speed: hold it
// speed changed: replay friction on prev for k = min(new.tick - prev.tick, 16) ticks
f = ivl * cvar_A (enc, sv_friction (likely)); s = s_prev
repeat k: s = max(s - max(s, cvar_B (sv_stopspeed (likely))) * f, 0); if s < 0.1: s = 0
if s_new - s <= 5:  return 1                     // the decel is pure friction: keys released, forwardmove 0
// accelerating
dir = normalize(new.vel - prev.vel scaled to s); maxspd = min(weapon max speed, m_flMaxspeed)  // 0x43367633
gain = accelerate_amount(...) (0x433F3DC7, one-tick CS:GO Accelerate gain)
cmd.forwardmove = (s_new - s_prev >= 0.95 * gain) ? maxspd : s_new
return 1
```

Wish-move summary: direction = the velocity direction (yaw only, forwardmove only, no sidemove); speed =
current speed when steady, max speed when he is accelerating, **0 when his decel matches friction or he is in
the air**. IN_DUCK / IN_SPEED are copied from duck amount and the walk flag. (confirmed)

### movement_sim_tick 0x433D7606 (one CGameMovement tick on state S; partly confirmed)

The function is not defined in the IDB and has duplicated / unrolled blocks; read by linear capstone slices.
State S (from movement_sim_init 0x433B0D5C and the reads below): +0x04 origin, +0x10 velocity, +0x1C flags,
+0x20 tickbase, +0x24 speed modifier (likely m_flVelocityModifier), +0x28 duck speed, +0x2C duck amount,
+0x30 view offset z, +0x34 stamina, +0x38/+0x44 hull mins/maxs, +0xC0 ducking byte, +0xC4 fall velocity,
+0xCC movetype, +0xD4..+0xFC 11 cvar values (pointers runtime-patched, order from the reads: +0xD4 gravity,
+0xD8 jump impulse, +0xF0 stopspeed, +0xF4 friction, +0xF8 accelerate (likely)), +0x100 interval,
+0x10C max speed, +0x110 cmd buttons, +0x114 cmd forward/side/up.

```
// 0x433D7606.. setup (confirmed)
S.buttons = cmd.buttons; S.wish = cmd.forward/side/up; S+0x104 = vel.z
maxspd = min(weapon->GetMaxSpeed() (the ENEMY's active weapon, 0x433E533F), player m_flMaxspeed)  // 0x43367633
if IN_SPEED && 0.52 * maxspd + 25 > |vel|:  maxspd *= 0.52                                        // walk
if flags & FL_ONGROUND:                   maxspd *= S+0x24
if stamina > 0:                           maxspd *= clamp(1 - stamina / 100, 0, 1)^2
clamp |wish| to maxspd; stamina = max(stamina - ivl * S+0xE0, 0)
// ground categorize (0x433D7930..): hull trace origin -> origin.z - 2 through IEngineTrace (0x43468304, vfunc 5),
//   skipped when vel.z > 140 (in air) or on a ladder (movetype 9)                    (likely: block structure)
// duck (0x433D854D..): duck speed -> 8 by 3 * ivl per tick
//   no IN_DUCK: duck amount -> 0 at max(1.5, duck speed) * ivl (*0.4 with a player flag); when it reaches 0 in
//   the air: origin.z -= 9; flags &= ~(FL_DUCKING | FL_ANIMDUCKING); view z = 64          (confirmed)
//   IN_DUCK (0x433D9469..): duck amount -> 1, view z -> 46 at full duck                (confirmed for 46)
// walk (movetype 2, 0x433DA3A9..):
vel.z -= gravity * ivl * 0.5                                         // start gravity, half step (confirmed)
if IN_JUMP && on ground:                                             // 0x433DA3E4
    (gamerules check) cap |vel| to 1.1 * maxspd                      // bhop cap
    flags &= ~FL_ONGROUND; vel.z = jump_impulse (+ vel.z unless ducking); vel.z *= clamp(1 - stamina/100, 0, 1)
    vel.z -= gravity * ivl * 0.5; stamina = clamp(stamina + S+0xE8 * jump_impulse, 0, S+0xEC)
if on ground:                                                        // 0x433DA565
    vel.z = 0; fall velocity = 0
    speed = |vel|; if speed >= 0.1:                                  // Friction
        vel *= max(speed - max(speed, stopspeed) * friction * ivl, 0) / speed
    WalkMove (0x433DA63E): AngleVectors(cmd.viewangles), flatten, wishdir from forward/side,
        wishspeed = min(|wish|, maxspd), Accelerate, then the TryPlayerMove / StayOnGround traces
else: air move + full gravity (the second half step) (likely: not traced line by line)
```

- **Traces every tick: yes.** IEngineTrace `TraceRay` (vfunc 5 via `*0x43468304`) is called ~30 times
  inside the tick (ground categorize, step up / down, TryPlayerMove bumps), with hull mins/maxs from S.
  So walls, steps and ground are handled, not just integrated. (confirmed: the calls; likely: which is which)
- **Gravity: half steps**, `sv_gravity * ivl * 0.5` before and after the move, same as CS:GO. (confirmed for the
  first half)
- **Duck:** amount from IN_DUCK at duck speed (recovering to 8), hull via flags; `out.maxs_z` = 54 / 72 from
  FL_DUCKING. (confirmed)
- **Max speed / accelerate:** the enemy's own active weapon `GetMaxSpeed()`, min with his `m_flMaxspeed`,
  walk 0.52, stamina, modifier; accelerate = the sv_accelerate slot S+0xF8 (likely). (confirmed for max speed)

### In-air LC-break predictor 0x4333D6D9 (read with a recursive-descent pass; mostly likely)

`int (ecx = ws, edx = player, [esp+4] R, [esp+8] out, [esp+C] n)`, `retn 0Ch`. It does **not** use
movement_sim_tick: it is a separate, simpler hand-written sim with its own traces (`0x433CC0F2`, hull trace).

```
target = ws+0x18C + ws+0xD4                          // the tick to predict to (server tick estimate (?))
new = newest record; if |target - new.tick| >= 128: return 0                               (confirmed)
start = R.flags & 0x100 ? live entity origin / velocity / flags : new.origin / new.vel / new.flags
turn = (yaw(new.vel) - yaw(prev.vel)) normalised, / ((new.tick - prev.tick) * ivl) * ivl   // deg per tick
if |turn| > 6: turn = 0                                                                     (confirmed)
dir = yaw(start.vel); cos/sin of dir and of turn                                           (confirmed)
copy the animstate to a local one (0x433F526C), swap it in
steps = the enemy's choke pattern (a vector of packet lengths, cycled; the same pattern as
        extrap_tick_count (likely)); a packet whose ticks pass `target` ends the loop
for each packet (k ticks):
    save state
    for each tick:
        speed = |vel.xy|; vel.xy = speed * (cos dir, sin dir)        // speed held, direction turns
        duck amount -= cvar * ivl (clamped)                           // unduck (?)
        vel.z -= gravity * ivl * 0.5                                  // half step (confirmed: cvar * ivl * 0.5)
        if on ground:                                                 // assumes he bhops again
            (bhop cvar == 0) cap |vel| to 1.1 * m_flMaxspeed
            vel.z = FL_DUCKING ? jump_impulse : vel.z + jump_impulse; vel.z *= clamp(1 - stamina/100, 0, 1)
        else: air-strafe accel perpendicular to vel (constant 845.5 / |v|) (?)
        vel.z -= gravity * ivl * 0.5
        hull trace origin -> origin + vel * ivl (0x433CC0F2), up to 2 bumps, clip vel to the plane (confirmed)
        ground trace origin -> origin.z - 2; on ground = hit && normal.z >= 0.7          (confirmed)
        on landing: vel.z clamp, duck update; full unduck in air: origin.z += 9
        dir += turn (normalised to +-180); run the anim update 0x433A0F80 on the local animstate
    if |origin - saved origin|^2 < 4096 (moved < 64 u, LC not broken) && tick + n >= target:
        restore the saved state; stop                                   // 0x4333F3C5 (confirmed: 4096 = 64^2)
write out (origin, velocity, flags, ticks), restore the entity / animstate (0x4341D38E / 0x433CF41B)
```

So it predicts **where the server will place a bunny-hopping, air-strafing enemy who breaks lag compensation**,
packet by packet, holding his horizontal speed and turn rate, with real gravity / ground / wall traces. It is
not the movement_sim and it never takes keyboard input from the record. (likely: the loop structure; confirmed:
the constants 6 deg, 0.5 g, 2 u ground probe, 0.7 normal, 64 u)

