# Server-side anti-aim methods (legacy CS:GO server.dll 1.38.8.1) - RE notes

Status: in progress. Static analysis, headless IDA 9.4 on a copy of server.dll. Image base 0x10000000.

Builds on `riptide_desync_beyond_max_re.md` (feet clamp, LBY approach, tickbase-jump overshoot, ClampBonesInBBox,
null cmd, lag-comp records). Those facts are not repeated here, only referenced.

Labels: confirmed = read from code. likely = read from decompile with some inference. (?) = guess.


## 1. Pitch and eye angles

Notes appended as found (pitch agent).
- `0x10339890` CPlayerMove::RunCommand: `pl.v_angle (player+0xC64) = ucmd->viewangles` (cmd+0x0C) as raw floats when
  fixangle (+0xC74) == 0. No clamp, no normalize, no NaN check on this path. (confirmed)
  (fixangle == 2: v_angle = anglechange(+0xC78) + cmd angles; also raw.)
- `0x1032B620` (CCSPlayer pre-RunCommand): if +0xC74 == 0 the same raw cmd angles are also copied to player+0xC64 before
  RunCommand. Frozen/paused players get cmd angles overwritten with the stored ones. No clamp. (confirmed)
- Hold-aim: in RunCommand after FinishMove, `if (tickcount - player[+0x1038] < cvar off_10A4D650)
  v_angle = player+0x103C` (stored shot angles). cvar is very likely sv_maxusrcmdprocessticks_holdaim (string at
  `0x108B26B8`). So for N ticks after a shot the server eye angles are held at the shot's angles, ignoring the cmd
  angles. (mechanism confirmed, cvar name likely)
- `0x1046A330` CCSPlayer::PostThink, `0x1046AE74..0x1046AF29`: `m_angEyeAngles (+0x2CD4/+0x2CD8/+0x2CDC) = *vfunc[0x20C]()`
  (EyeAngles, `0x10214FB0`, returns v_angle +0xC64 when not parented). Plain float copy + network-changed mark.
  No clamp, no normalize. So the networked m_angEyeAngles[0] is the raw cmd pitch (180, 540, 991, NaN all kept). (confirmed)
- Same place, `0x1046AF31..0x1046AF98`: `player+0x2D00 = vfunc[0x790](&tmp)[0]` (pitch of a returned QAngle; very likely
  aim punch -> m_flThirdpersonRecoil). Then `Update(xmm2 = +0x2CD4 pitch, xmm1 = +0x2CD8 yaw)` at `0x1046AFBE`. (confirmed;
  name of +0x2D00 likely)
- Update `0x104B04B0` head (`0x104B0501..0x104B05CE`), confirmed:
  - eye yaw +0x68 = AngleNormalize(yaw) (`0x1069EE50`: fmod 360, >180 -> -360, < -180 -> +360).
  - eye pitch +0x6C = AngleNormalize(AngleNormalize-inline(pitch + player[+0x2D00])). Same fmod formula, done twice.
  - No clamp to +-89 or +-90 anywhere here. Only the 360 wrap.
  - Values: 89.x -> 89.x; 180 -> 180 (not > 180, kept); -180 -> -180; 540 -> 180; 991 -> fmod 271 -> -89;
    -991 -> -271 -> +89; 360 -> 0; NaN -> NaN (fmod NaN, all compares false). Inf -> fmod = NaN. (derived from code)
- Hold-aim cvar confirmed: `0x10018680` registers "sv_maxusrcmdprocessticks_holdaim" (default string at `0x1082B3F0`,
  flag 0x80000): "Hold client aim for multiple server sim ticks when client-issued usrcmd contains multiple actions".
  Shot angles written in `0x10478950` and `0x1049B370` (+0x1038 tick, +0x103C angles). (confirmed)
- Network encoding, `0x104575C0..0x1045760F`: m_angEyeAngles[0] and [1] are sent with flags 0x40004
  (SPROP_NOSCALE | SPROP_CHANGES_OFTEN), nBits -1, proxy `0x10222F50`. NOSCALE = full 32-bit float, no bit
  quantization. (confirmed flags; proxy checked next)
- No +-89 clamp found in the player path. Float 89.0 (`0x1098A240`) / -89.0 (`0x1098A648`) are only used in
  `0x103B1390`, `0x104FBC70`, `0x104FFED0` (not in RunCommand / PostThink / animstate). (confirmed by xref scan; what those
  three are: checked next)
- EyePositionAndVectors `0x10215390` (used by ClampBonesInBBox): not in a vehicle -> eyePos = vfunc[0x208] (EyePosition),
  angles = vfunc[0x20C] (EyeAngles = v_angle, raw cmd angles), then AngleVectors (`0x1069B840`). (confirmed)
  With roll 0, AngleVectors' right vector = (sin yaw, -cos yaw, 0): it does not depend on pitch. So in ClampBonesInBBox
  the 3-unit lateral clamp, the maxs.z - 4 head cap and the 11-unit 2D radius are all pitch-independent.
  Pitch 180 / 991 / -89 give the same clamp plane as pitch 0 at the same yaw. (math derived, call confirmed)
  NaN pitch: sp/cp = NaN -> right = NaN -> `|lat| > 3` is false -> lateral clamp skipped (z cap and 11 radius use
  eyePos only, still apply). (likely; depends on NaN not being caught earlier)
- Send proxy `0x10222F50` (SendProxy_AngleToFloat) for m_angEyeAngles[0]/[1]: (confirmed)
  `out = (float)(uint16)(int)(in * 182.04445) * 0.0054931641`  (anglemod: 65536 steps, result in [0, 360)).
  So the wire value is the raw server angle wrapped to [0,360), precision 0.0055 deg. NOSCALE float carries it exactly.
  - -89 -> 271.0; 991 -> 271.0; 89.9 -> 89.9; 180 / -180 / 540 -> 180.0. Client normalizing 271 -> -89 gets the same
    pitch the server animstate uses (server normalizes 991 -> -89 too). So for any finite pitch, server and client
    agree on the pitch up to 0.0055 deg. No encoding desync. (derived from confirmed code)
  - NaN or |pitch| > ~11.8M: `(int)` gives 0x80000000 -> low 16 bits 0 -> wire value 0.0. Server keeps NaN / the huge
    value (huge -> fmod wrap); client sees pitch 0. This is the only server/client pitch mismatch from encoding. (confirmed
    for the proxy; effect on server below)
- `0x10250280` is the SendPropAngle-style ctor (sets +0x14 high = 360, NOSCALE skips bit quantization). (confirmed)
- `0x103B1390` (uses +-89 / -90): wraps 3 angles to [0,360) with loops, reads +0x3D8; not a player/usercmd path
  (looks like a prop/NPC turret helper). Not relevant. (likely)
- body_pitch pose, end of SetUpVelocity `0x104B5CE3..0x104B5D73` (confirmed):
  ```
  p = fmod(eyePitch(+0x6C), 360);
  if (eyePitch > 0) { if (p >= 180) p -= 360; } else { if (p <= -180) p += 360; }   // note >= / <=, not > / <
  pose = (p > 0) ? p / aimPitchMax(+0x2BC) * 90 : p / aimPitchMin(+0x2B8) * -90;
  SetValue(body_pitch)  -> SetPoseParameter 0x1014A6B0 -> studio clamp to the model's pose range
  ```
  Edge: +0x6C = 180 -> p = -180 -> pose -180; +0x6C = -180 -> p = +180 -> pose +180. Then the studio range clamps.
- Aim pitch limits, SetUpAimMatrix `0x104B4A4B..0x104B4BCD` (confirmed): +0x2B8/+0x2BC are blended (walk-to-run +0x24,
  duck +0x94) from "%s_aim" anim tags 19..26 (0x13..0x1A). Defaults: idle min -90, idle max +90, walk = idle,
  crouch idle min -90, max +90, crouch walk = crouch idle. With defaults pose = p exactly (degrees).
  The pose range itself comes from the model (body_pitch is usually -90..90 in the CS:GO player models (?), not in code).
- So with default tags: pitch in [-90,90] -> same pose as the angle; pitch 89.x is legit-equivalent;
  180 / 540 -> pose -180 -> clamped to the min = fully UP; -180 / -540 -> +180 -> clamped to max = fully DOWN;
  991 -> -89 (up); -991 -> +89 (down); 270 -> -90 (up); 90.5 -> 90.5 -> clamp 90 (down). (derived from confirmed code)
- NaN in body_pitch math: all compares unordered -> else branch -> pose = NaN / min * -90 = NaN -> SetPoseParameter. (derived)
- Next: check whether ProcessUsercmds validates cmd angles before RunCommand (Source 2013 has IsUserCmdDataValid with
  viewangles.IsValid() + IsEntityQAngleReasonable(|a| < 360000) -> MakeInert). Searching for 360000.0 / 2.5 consts.
- Dead end: no float 360000.0 and no float 2.5 in server.dll rdata, so the Source-2013 style IsEntityQAngleReasonable /
  tick-delta check (IsUserCmdDataValid) is not present in that form. (confirmed for the constants)
- Correction to the dead end above: the check exists. `0x102A6E80` CBasePlayer::ProcessUsercmds (string "CBasePlayer::
  ProcessUsercmds: too many cmds %i sent for player %s", > 62 cmds -> kick flag). Per cmd, before buffering (confirmed):
  ```
  if (!IsValid(cmd.viewangles))            // 0x1017AE00, finite check
      viewangles = 0,0,0;
  if (any |viewangles[i]| >= 360000)        // compared as double
      viewangles = 0,0,0;
  if (any move (+0x18..) has exponent 0x7F800000) forward/side/up = 0;
  |forwardmove|, |sidemove| > cvar -> (checked next)
  ```
  So NaN / Inf pitch is NOT accepted raw: the whole cmd angle (pitch AND yaw) becomes 0,0,0. |pitch| >= 360000 same.
  Any finite pitch in (-360000, 360000) passes untouched: 89.x, 180, -180, 540, 991 all reach v_angle raw.
- Move magnitude check in the same loop uses cvar "sv_max_usercmd_move_magnitude" (`0x10012500`); over it -> moves zeroed.
  Not pitch related. (confirmed string; cvar link likely)

### 1. Verdict (pitch)
- Server path: ProcessUsercmds `0x102A6E80` zeroes non-finite or |a| >= 360000 angles; otherwise the cmd pitch goes raw
  into v_angle (RunCommand `0x10339890`) and m_angEyeAngles (PostThink `0x1046AF0D`). No +-89 clamp anywhere. (confirmed)
- Animstate: pitch wrapped to (-180,180] (`0x104B0501..`), body_pitch pose = wrapped pitch (default tags -90/+90 -> 1:1),
  then the model pose range clamps it. Edge 180 -> -180 (up), -180 -> +180 (down). (confirmed code; model range (?))
- Network: anglemod to [0,360), 0.0055 deg precision, NOSCALE float. A client that normalizes and runs the same
  animstate gets the same body_pitch. The only possible mismatch (NaN / huge) is blocked by ProcessUsercmds. (confirmed)
- ClampBonesInBBox: lateral clamp plane, head z cap and 11-unit radius do not depend on pitch. (derived)
- Result: no pitch-based desync works on this server. "Fake up/down", 180/540/991 pitches only pick an ordinary pose
  in the normal up..down range, and the networked m_angEyeAngles[0] tells a resolver exactly which one. Pitch flips
  just alternate between legit up and down poses per cmd; last cmd of the tick wins, and it is networked. A resolver
  only needs: p = normalize(networked pitch + thirdperson recoil), with the 180 -> -180 / -180 -> 180 edge rule.
  Side note: hold-aim (sv_maxusrcmdprocessticks_holdaim) can keep the server eye at the shot angles for N ticks after
  a shot. (confirmed mechanism)
Status for section 1: done.


## 2. Roll and lean

Notes appended as found (roll/lean agent). Same build, same labels.

- m_angEyeAngles send table `0x10457190`: only "m_angEyeAngles[0]" (`0x104575D1`) and "m_angEyeAngles[1]" (`0x104575F3`)
  are registered. There is no "m_angEyeAngles[2]" string in server.dll. So eye roll is NOT networked. (confirmed)
- Animstate Update `0x104B04B0` takes only pitch (xmm1/arg) and yaw (xmm2). Roll is never passed in. At the end it calls
  SetAbsAngles(`0x101FDCD0`) with `{0, footYaw(+0x70), 0}` (`v30[0]=0, v30[2]=0`). So the player's abs angles always have
  pitch 0 and roll 0, whatever the cmd roll is. Lag records (+0x10 abs angles) therefore never hold a roll. (confirmed)
- Only pose param name with "lean" is "lean_yaw" (`0x10907E9C`, set up in `0x104B6740`). No "head_roll"-style pose on the
  player animstate ("head_roll" `0x1082BAFC` is used by `0x10144DC0`, a generic flex/head controller, not the animstate). (likely)


## 3. Duck amount and desync width

Notes appended as found (duck/width agent). Same build, same labels. Width formula already summarized in riptide doc Q1 step 3; here it is re-read from disasm with field offsets.

### 3.1 Width formula in SetUpVelocity (`0x104B4C10`)

- Speed fractions, written at `0x104B4ED7..0x104B4F0A` (confirmed). `max` = active weapon GetMaxSpeed (vfunc +0x6A0), floored at 0.001; 260 if no weapon. `spd` = animstate +0xDC.
  - +0xE4 = clamp(spd / max, 0, 1)  (run fraction).
  - +0xE8 = spd * (1.923077 / max) = spd / (max*0.52)  (walk fraction, stored UNclamped). Const `0x10989D64`.
  - +0xEC = spd * (2.9411764 / max) = spd / (max*0.34)  (crouch fraction, stored UNclamped). Const `0x10989E9C`.
  - Correction to the riptide doc field list: +0xE4 is the /max fraction and +0xE8 the /(max*0.52) one (that doc had them swapped). The width formula there was already right.
- Width, `0x104B525D..0x104B52D9` (confirmed, disasm):
  ```
  w  = (walkToRun[+0x114] * -0.3 - 0.2) * clamp(+0xE8, 0, 1) + 1.0      ; -0.3 @0x1098A52C, 0.2 @0x109898FC, 1.0 @0x10989AA8
  if (duck[+0x94] > 0)
      w += clamp(+0xEC, 0, 1) * duck[+0x94] * (0.5 - w)                  ; 0.5 @0x109899A0
  maxY = aimYawMax[+0x2B4] * w ;  minY = aimYawMin[+0x2B0] * w           ; 0x104B52DD
  ```
- Blend order: speed/walk term first, then the duck term pulls w toward 0.5 by (crouchFraction * duck). The duck term is
  multiplied by the crouch speed fraction, so a stationary crouch (spd = 0) adds nothing: w = 1.0 standing still, crouched or not. (confirmed)
- `spd` (+0xDC) is not the raw velocity: it is |anim velocity| clamped to 260, where anim velocity (+0xB8/+0xBC/+0xC0) =
  `0x104B6BE0`(absVel.xy with z=0, previous anim velocity, ...) - a vector Approach. See 3.3. (call confirmed, rate (?) )

### 3.2 Where the anim duck amount comes from

- Player netprops: m_flDuckAmount = player+0x9C0, m_flDuckSpeed = player+0x9C4 (datamap `0x103246AF`/`0x103246F5`, send table
  `0x10335287`/`0x103352F2`, both networked, flags 0x40004 - likely no-scale full float). (confirmed offsets; flag meaning likely)
- Animstate Update `0x104B04B0`, `0x104B0679..0x104B06E5` (confirmed):
  ```
  target = clamp(player.m_flDuckAmount[+0x9C0] + anim.duckAdditional[+0x98], 0, 1)
  anim.duck[+0x94] = clamp(Approach(target, anim.duck, dt[+0x64] * 6.0), 0, 1)
  ```
  So the width uses the anim duck (+0x94), which lags m_flDuckAmount by at most 6/s (0.094 per 64-tick cmd). +0x98 is a
  landing "duck additional" written in `0x104B1C00` (`0x104B2B26`, `0x104B2B71`). (confirmed write sites; landing role likely)
- Player duck write sites (game movement): `0x103FCE10` (main Duck, reads m_flDuckSpeed), `0x103FCB30` (sets 1.0 =
  FinishDuck), `0x103FC870` (sets 0 = FinishUnDuck), `0x103F87E0` / `0x103FD0D3..` (duck speed update), `0x103F9C60`
  (sets 1.0). m_flDuckSpeed reset to 8.0 (0x41000000) in `0x10324B00`/`0x1032D0A0` (spawn/reset). (confirmed sites; roles likely)
- Game movement Duck `0x103FCE10` (CCSGameMovement::Duck, confirmed from decompile; frametime = gpGlobals+0x14):
  - Duck speed recovery every tick: `duckSpeed = Approach(8.0, duckSpeed, frametime * 3.0)`. Extra recovery
    `Approach(8.0, .., frametime * 6.0)` only when duckAmount is 0 or 1 AND the player moved > 64 units (dist^2 > 4096) from the
    xy stored at player+0x9C8/+0x9CC (stored every tick while duckSpeed >= 8). (confirmed)
  - IN_DUCK held: `duckAmount = Approach(1.0, duckAmount, frametime * duckSpeed * 0.8)` (x0.4 more if player byte +0x1693 is set (?)).
    At full duckSpeed 8: 6.4/s = 0.1 per 64-tick cmd, 10 ticks to full crouch. (confirmed)
  - IN_DUCK released and room to stand: `duckAmount = Approach(0, duckAmount, frametime * max(duckSpeed, 1.5))` (x0.4 same flag).
    At 8: 0.125 per 64-tick cmd, 8 ticks. If blocked overhead: duckAmount forced to 1.0. (confirmed)
  - View offset is set from duckAmount each tick (vfunc +0x108 with duckAmount); FL_DUCKING set at duckAmount >= 0.1 on the way
    down, cleared at <= 0.75 on the way up / at 0. (confirmed, names likely)
- Duck spam penalty, CheckParameters `0x103F87E0` (string "CCSGameMovement::CheckParameters" in it; confirmed):
  - `if (buttons & IN_DUCK) buttons |= 0x400000; if ((buttons ^ oldbuttons) & 0x400000) duckSpeed = max(duckSpeed - 2.0, 0)`.
    So every IN_DUCK press AND every release costs 2.0 duck speed. (confirmed)
  - CanDuck `0x103F8700`: false if duckSpeed < 1.5; then IN_DUCK is stripped from the cmd. Otherwise true if already FL_DUCKING,
    else needs `lastDuckTime(+0xA28) + cvar <= curtime` (cvar likely sv_timebetweenducks 0.4, registered `0x10024F80`). (confirmed / cvar name (?))
  - Same function: IN_SPEED (walk) caps maxspeed to `maxspeed * 0.52` when speed+25 > current velocity, sets a walking byte +0x1691. (confirmed)
- Per-tick limits that follow: m_flDuckAmount moves at most 0.1/tick down and 0.125/tick up (64 tick), and the anim duck
  +0x94 follows it at most 0.094/tick. Toggling IN_DUCK every tick drains duckSpeed by 2 per edge: from 8 it hits < 1.5 after
  4 edges, then IN_DUCK is ignored and the player rises at 1.5/s until duckSpeed recovers (3/s -> 0.5 s to get back to 1.5).
  So a client cannot park m_flDuckAmount at an arbitrary value for long; it always drifts at the rates above. (confirmed rates; drift conclusion likely)
- Hitbox height vs width: the "stand" pose in SetUpVelocity (`0x104B5E4B`) = `1 - inAirSmooth(+0x11C) * animDuck(+0x94)`, and the crouch layers blend on
  the same +0x94. Width uses the same +0x94. So the crouched model and the duck term of the width come from one value; there is no
  separate "duck for width" vs "duck for hitboxes" on the server. Fake duck can only desync the client eye height / view offset from
  what others predict, not the server width from the server hitboxes. (stand pose confirmed; layer blend likely)

### 3.3 Speed fraction, walk-to-run and width vs speed

- `spd` source, SetUpVelocity head `0x104B4C10..0x104B4D07` (confirmed):
  ```
  absVel = player+0x17C (m_vecAbsVelocity, after this cmd's movement); velZ(+0xE0) = absVel.z; absVel.z = 0
  animVel(+0xB8..+0xC0) = Approach(absVel, animVel, dt * 2000.0)      ; 0x104B6BE0, 2000 @0x1098A38C
  spd(+0xDC) = min(|animVel|, 260)                                     ; 2D only
  ```
  So spd is the server's real 2D velocity for the cmd being animated, smoothed by at most 2000 u/s per second
  (31.25 u/s per 64-tick cmd). Update runs once per simulated cmd from PostThink, so every cmd in a choke gets its own spd. (formula confirmed; per-cmd likely, from section 1)
- `max` = active weapon vfunc +0x6A0 (GetMaxSpeed, likely the current one, so scoped snipers return the lower zoomed speed (?)), floor 0.001, 260 without weapon.
- Walk-to-run +0x114, SetUpMovement `0x104B1C00..0x104B1CEB` (confirmed):
  - state byte +0x12C: 0 = going to run, 1 = going to walk. While 0 < w2r < 1: w2r += 2*dt (state 0) or -= 2*dt (state 1), clamp 0..1.
  - `spd > 135.2` (absolute, 260*0.52, const `0x1098A280`, NOT weapon-relative) and state 1 -> state 0, w2r = max(w2r, 0.01).
  - `spd < 135.2` and state 0 -> state 1, w2r = min(w2r, 0.99).
  - So w2r goes 0 -> 1 in 0.5 s of running above 135.2 u/s and back down in 0.5 s below it.
  - Note: SetUpMovement runs after SetUpVelocity in Update, so the width of a cmd uses last cmd's w2r. (order confirmed)
- Width vs speed, M = weapon max speed, standing (duck 0), w2r = 0 below 135.2 (confirmed from formula):
  - spd = 0: w = 1.0 exactly. ANY spd > 0 shrinks it: `w = 1 - 0.2 * spd / (0.52 M)`. There is no speed > 0 that keeps 1.0.
  - Micro-movement 1.1 u/s, M = 250: w = 0.9983 (limit 57.9 instead of 58). Width cost is nil; the real cost of moving is the
    other branch (spd > 0.1 -> foot approaches eye at 30 deg/s, LBY = eye; riptide doc Q1 step 6).
  - Slow walk (IN_SPEED caps at 0.52 M): f = 1 -> w = 0.8 (46.4 deg). For M <= 260 slow walk is <= 135.2, so w2r stays 0 and
    slow walk never goes below 0.8. Any spd >= 0.52 M already gives the full 0.8 (e.g. M 250: 130 u/s).
  - Running above 135.2 for 0.5 s: w2r -> 1, w = 0.5 (29 deg). Between, w = 1 - (0.2 + 0.3 * w2r) * f.
  - Low max speed weapons (scoped sniper (?), heavy): 0.52 M is small, so even slow speeds reach f = 1 (w 0.8); w can only drop
    below 0.8 if spd > 135.2, which such weapons cannot reach on the ground.
- Crouched (duck d, crouch fraction c = clamp(spd / (0.34 M), 0, 1)): `w = base + c * d * (0.5 - base)`.
  - Stationary crouch: c = 0 -> w = 1.0, same as standing. (confirmed)
  - M 250 (0.34 M = 85): spd 1.1 -> w 0.992 (57.5 deg); spd 42.5 -> base 0.935, w 0.717 (41.6 deg; standing at 42.5 would be 54.2);
    full crouch-walk 85 -> base 0.869, w 0.5 (29 deg). So crouch-walking shrinks the width to the running value at only 85 u/s.
  - Mid-duck (d = 0.5) at full crouch speed: w ~ 0.68.

### 3. Verdict (duck / width)

- Widest desync: anim speed exactly 0 (standing OR crouched still): w = 1.0 -> limit = aimYawMax (58 by default). Duck does not
  cost width when not moving, so a still crouch keeps the full 58 with lower hitboxes. (confirmed)
- Near-widest: micro-movement (~1.1 u/s) keeps w ~ 0.998 standing / ~ 0.992 crouched; the loss comes from the moving branch
  (foot pulled toward eye 30 deg/s, LBY = eye), not from width. (confirmed)
- Shrinks: slow walk -> 0.8 (46 deg); running > 135.2 u/s for 0.5 s -> 0.5 (29 deg); crouch-walking at >= 0.34 M with full duck
  -> 0.5 even at 85 u/s. Crouch + movement is the worst state per u/s. (confirmed)
- Duck manipulation: m_flDuckAmount moves at fixed rates (0.1/tick down, 0.125/tick up, 64 tick) and spamming IN_DUCK drains
  duck speed (2 per edge) until IN_DUCK is ignored. Width and crouch pose both read the same anim duck +0x94, so there is no way
  to have crouched server hitboxes with a non-crouched width or the reverse. Fake duck does not open extra desync. (rates confirmed, coupling confirmed for the stand pose)
- Resolver needs, to compute the same width per cmd:
  1. Velocity: 2D speed for the cmd, then the anim approach (2000 u/s^2 per update) and clamp 260. With choke, the networked
     m_vecVelocity / origin delta is only the last cmd; the intermediate cmds must be re-simulated or assumed constant. (likely)
  2. Active weapon max speed (current GetMaxSpeed, incl. scope) for the 0.52 / 0.34 fractions. (confirmed use; scope (?))
  3. walk-to-run state (+0x114, +0x12C) carried across updates: 135.2 absolute threshold, 2/s ramp. (confirmed)
  4. Networked m_flDuckAmount (+0x9C0) -> anim duck Approach at 6/s (+ landing duckAdditional +0x98). (confirmed)
  5. aimYawMin/Max from the weapon aim sequence tags (riptide doc), multiplied by w.
  Practical: if speed ~ 0 assume full 58; if moving, w drops fast, so the resolver's max-delta brute should shrink to
  58*w (46 slow walk, 29 run / crouch-walk).
Status for section 3: done.


## 4. Movement and landing layers

Notes appended as found (layers agent). Same build, same labels.

### 4.1 Functions

- Update `0x104B04B0` calls, in order: SetUpVelocity `0x104B4C10`, `0x104B4470` (aim matrix), `0x104B16F0` (weapon),
  SetUpMovement `0x104B1C00` (layers 4/5/6/7 + landing), `0x104B1400`, `0x104B1110`, `0x104B0F50`, `0x104B0C80`, `0x104B0990`,
  then SetAbsAngles. (call list confirmed; names of the last five not needed here)
- Layer helpers used below (thiscall on animstate, first arg = layer index; names from the public 2018 source, roles likely):
  `0x104B3A70` SetLayerSequence(layer, seq), `0x104B5EE0` SelectSequenceFromActivity(act), `0x104B35C0` GetLayerActivity,
  `0x104B3940` IncrementLayerCycle(layer, loop), `0x104B3C50` GetLayerIdealWeightFromSeqCycle, `0x104B3E60` SetLayerWeight,
  `0x104B3F30` SetLayerWeightRate, `0x104B37E0` SetLayerCycle, `0x104B4000` UpdateLayer(layer, seq, weight, cycle),
  `0x104B6B50`/`0x1014A6B0` pose-param lookup / SetPoseParameter.
- Animstate fields seen in this section (float offsets from the decompile, confirmed): +0x74 foot yaw last (copied from +0x70 at
  the start of SetUpVelocity), +0x78 move yaw, +0x7C move yaw ideal, +0x80 move yaw current-to-ideal, +0x88 primary (layer 6)
  cycle, +0x8C move weight, +0xD0..+0xD8 velocity normalized non-zero, +0xF0 duration moving, +0xF4 duration still,
  +0xF8 on ground, +0xF9 jumping (?), +0x100 (jump flag, ?), +0x101 landing active, +0x108 duration in air, +0x10C left-ground
  height, +0x110 land anim multiplier, +0x118 landed this update, +0x119 left ground this update, +0x11C in-air smooth (ground fuzz),
  +0x120 on ladder, +0x124 ladder weight, +0x128 ladder speed, +0x130 adjust (layer 3) started, +0x188 strafe change weight,
  +0x190 strafe change cycle, +0x194 strafe sequence, +0x19C strafe change target time, +0x2A4 last move state, +0x2A8 stutter step.

### 4.2 Layer 6 (movement, ACT_CSGO_MOVE)

Source: SetUpMovement `0x104B1C00` (layer 6 block ends at `sub_104B4000(6, seq, weight, cycle)`), move yaw in SetUpVelocity `0x104B4C10`.

- Sequence: name `"move_%s"` with the weapon move suffix (`0x104B65D0`), looked up by name (`0x101CD770`); falls back to `"move"`.
  Depends only on the weapon. Direction is NOT in the layer 6 sequence: it is blended by the move_yaw pose param (pose
  "move_yaw", set up in `0x104B6740`). (confirmed)
- Move yaw (SetUpVelocity, confirmed):
  ```
  if spd > 0: moveYawIdeal(+0x7C) = AngleDiff(atan2deg(vel) [0..360), footYaw)      ; vel = anim velocity, sign as source (-vel) (?)
  curToIdeal(+0x80) = AngleNormalize(AngleDiff(moveYawIdeal, moveYaw))
  if (just started moving: durationMoving was <= 0) && moveWeight(+0x8C) <= 0:
      moveYaw = moveYawIdeal; primaryCycle(+0x88) = start-cycle anim tag of the layer 6 sequence for the 45 deg sector of
      moveYawIdeal (8 tags, |AngleDiff| <= 22.5 test, `0x101CD6A0(seq, 1..8)`)
  else if layer7.weight >= 1: moveYaw = moveYawIdeal
  else: moveYaw = AngleNormalize(moveYaw + curToIdeal * (Bias(moveWeightTarget, 0.18) + 0.1))  ; powf exp 2.47394 = Bias 0.18
  ```
  Move yaw is foot-relative: it is the angle of the velocity measured from the FOOT yaw, not the eye. (confirmed)
- Move weight +0x8C (confirmed):
  ```
  target = Lerp(duck +0x94, clamp(walkFrac +0xE8), clamp(crouchFrac +0xEC))
  if target < moveWeight: moveWeight = Approach(target, moveWeight, dt * (2 + 18 * clamp(stutter +0x2A8 * 0.01)))
  else moveWeight = target                                       ; rises instantly
  stutter(+0x2A8) += 10 when player move state (player+0x1BB4) changes; decays 40/s; clamp 0..100
  moveWeight *= Bias(|dot(velNormNonZero +0xD0, dir(foot + moveYaw + 180))|, 0.2)      ; powf exp 2.321936 = Bias 0.2
  ```
  foot + moveYaw + 180 is the velocity direction once moveYaw has caught up with moveYawIdeal, so the dot is |cos(moveYaw -
  moveYawIdeal)|. The Bias term only bites while moveYaw lags behind its ideal, i.e. right after the foot yaw (or the velocity
  direction) changed. (formula confirmed; dot operands read from the cos/sin setup at `+0x70`/`+0x78`, likely)
- Layer 6 weight = clamp(moveWeight * inAirSmooth(+0x11C) * max(0.55, 1 - layer5.weight), 0, 1). (confirmed)
- Layer 6 cycle = primaryCycle(+0x88) += dt * (1 - 0.15 * walkToRun) * spd / seqGroundSpeed * seqDuration, wrapped to [0,1).
  Ground speed from the sequence linear motion (`0x101C7310`), floored at 0.001. Depends on speed, weapon, walk-to-run; not on
  foot yaw (except the start cycle above). (confirmed shape; exact rate-vs-duration factor likely)
- So in layer 6 only two things depend on the foot yaw: (a) the start cycle chosen from the 45 deg sector of (velocity - foot)
  on the first moving update, (b) the weight dip Bias(|cos(moveYaw lag)|, 0.2) after a foot (or velocity) yaw change. Sequence,
  steady-state weight and playback are foot-independent. (confirmed)

### 4.3 Layer 7 (strafe change)

SetUpMovement `0x104B1C00`, after layer 6. (all confirmed from the decompile unless marked)

- Strafing flag, written to player+0x2C60 (byte, with network-dirty marking -> a netvar, likely m_bStrafing):
  ```
  fwd/right = foot-yaw axes (angle = footYaw +0x70, pitch 0)
  sideDot = dot(velNormNonZero +0xD0, right) ; fwdDot = dot(velNormNonZero, fwd)
  buttons = player+0xC9C (IN_FORWARD 0x8, IN_BACK 0x10, IN_MOVELEFT 0x200, IN_MOVERIGHT 0x400)
  strafing = walkFrac(+0xE8) >= 0.73 && MOVERIGHT && !MOVELEFT && sideDot < -0.63
          || walkFrac >= 0.73 && MOVELEFT && !MOVERIGHT && sideDot >  0.63
          || walkFrac >= 0.65 && FORWARD && !BACK   && fwdDot  < -0.55
          || walkFrac >= 0.65 && BACK    && !FORWARD && fwdDot >  0.55
  ```
  So "strafing" = a held move key points against the current velocity, measured in the FOOT frame. It depends on the foot yaw
  (the 0.63 / 0.55 dot thresholds are about 51 / 57 deg, the same size as the desync). (formula confirmed; axis sign convention likely)
- Weight +0x188 / cycle +0x190 / sequence +0x194:
  - strafing: on entry timer +0x19C = 0; weight = Approach(1, w, 20 dt); cycle = Approach(0, c, 10 dt); pose "strafe_yaw" =
    AngleNormalize(moveYaw +0x78).
  - not strafing and weight > 0: timer += dt; after 0.08 s weight = Approach(0, w, 5 dt); seq = "strafe"; cycle += dt at the
    sequence rate, clamp 0..1.
  - every update: inAirSmooth(+0x11C) = Approach(onGround, s, (duck + 1) * 8 * dt); weight = clamp(inAirSmooth * (1 - duck) * weight).
    The (1 - duck) factor is applied to the stored weight every update, so crouching kills layer 7 within a few ticks.
  - `UpdateLayer(7, seq, weight, cycle)` only once seq != -1.
- When layer 7 weight >= 1 the move yaw snaps to its ideal (4.2).
- Foot dependence: only the trigger (strafing flag) and the strafe_yaw pose (not networked as a layer field). Weight/cycle
  curves are fixed time functions after the trigger. Buttons are not networked, so a resolver sees "weight rising from 0" = "some
  held key opposed the velocity by > ~51-57 deg in the foot frame", without knowing which key. (confirmed logic; usefulness likely low)

### 4.4 Server layer struct and helpers (confirmed from `0x104B4000`, `0x104B3A70`, `0x104B3940`, `0x104B3C50`, `0x104B3F30`)

- Server CAnimationLayer = 0x5C bytes, array at player+0x4D4 (+1236), count player+0x4E0 (+1248). Fields: +0x00 flags (|1 =
  active), +0x08 sequence, +0x0C cycle, +0x10 playback rate, +0x18 weight, +0x1C weight delta rate, +0x58 owner (network-dirty
  marking on every changed field). (confirmed)
- SetLayerSequence `0x104B3A70(layer, seq)`: seq, playback = owner vfunc +0x340 (sequence cycle rate), cycle = 0, weight = 0.
  It resets cycle and weight EVERY time it is called, even with the same seq. (confirmed)
- IncrementLayerCycle `0x104B3940(layer, loop)`: cycle += dt(+0x64) * playback; no loop -> capped at 0.999. (confirmed)
- GetLayerIdealWeightFromSeqCycle `0x104B3C50`: smoothstep fade-in / fade-out from the sequence fade fractions (seqdesc +0x68 /
  +0x6C) at the current cycle; < 0.0015 -> 0. (confirmed)
- SetLayerWeightRate `0x104B3F30(layer, prevWeight)`: rate = (weight - prev) / dt. (confirmed)
- UpdateLayer `0x104B4000(layer, seq, playback(xmm3), weight, cycle)`: writes seq, playback, clamp(cycle), clamp(weight). For
  layer 6 the playback is the move cycle rate from 4.2 (the same value that advances +0x88). (confirmed writes; xmm3 = move rate likely)

### 4.5 Layer 3 (ACT_CSGO_IDLE_TURN_BALANCEADJUST 979 / IDLE_ADJUST_STOPPEDMOVING 980)

All in SetUpVelocity `0x104B4C10`. 979 and 980 are only used here in the animstate (immediate search; other hits are activity
name tables). (confirmed)

- 980 trigger (`0x104B5008`): !adjustStarted(+0x130) && first still update (spd <= 0 and durationStill +0xF4 was <= 0) &&
  onGround(+0xF8) && !onLadder(+0x120) && !landing(+0x101) && stutter(+0x2A8) < 50 -> SetLayerSequence(3, 980), started = 1. (confirmed)
- 979 trigger (`0x104B55F7..0x104B566B`, disasm confirmed):
  ```
  if (spd(+0xDC) <= 1.0 && onGround && !onLadder && !landing && dt > 0
      && |AngleDiff(foot +0x70, footLast +0x74)| / dt > 120.0)       ; 120 @0x1098A264
      SetLayerSequence(3, Select(979)); adjustStarted(+0x130) = 1
  ```
  footLast is copied from foot at the START of SetUpVelocity, so the rate is the total foot change of this update: eye clamp +
  the standing ApproachAngle(LBY, 100 deg/s) / moving approach. (confirmed)
- Per-update while layer 3 activity is 979/980 (runs BEFORE the triggers in the same update, `0x104B503E`):
  - started && crouchFrac(+0xEC) <= 0.25: IncrementLayerCycle(3, no loop), weight = ideal weight from cycle (fade curve),
    weight rate; started stays 1 while cycle + rate*dt < 1. (confirmed)
  - else: started = 0, weight 0 (written with SetLayerWeight), weight rate. crouchFrac > 0.25 = spd > 0.085 * maxspeed (~21 u/s
    at 250): any real movement kills layer 3. (confirmed)
- Consequences (derived from the above, confirmed logic):
  - 100 deg/s < 120: the standing foot -> LBY approach alone can never fire 979 (max 1.5625 deg/tick vs 1.875 needed at 64 tick).
    An LBY flick (LBY = eye after > 35 deg for 1.1 s) therefore does not start 979 by itself. The moving approach (30-50 deg/s)
    cannot either.
  - 979 fires only when the eye clamp drags the foot: AngleDiff(eye, foot) left [minY*w, maxY*w] and the foot was snapped to
    eye -/+ limit, moving it by > 1.875 deg in one tick (64 tick). On the trigger update the foot is at the clamp edge (then
    +/- <= 1.56 deg from the LBY approach): foot = eye - maxY*w if the eye went past the left limit, eye + |minY|*w if past the right.
  - Spd 1.0 cut-off: micro-movement at 1.1 u/s (spd > 1.0) never fires 979, while spd 0.1..1.0 is already the moving foot
    branch but still 979-eligible.
  - Networked footprint of the trigger tick: layer 3 seq = 979 sequence, cycle 0, weight 0 (SetLayerSequence ran last). Next
    update: cycle = rate*dt, weight rising on the fade-in. A re-trigger every tick pins cycle and weight at 0.
- Layer 3 never writes foot yaw, LBY or abs angles; it is output only. (confirmed, no stores to +0x70 in that block)

### 4.6 Landing / jump layers 4 and 5, duration in air, land duck (+0x98)

SetUpMovement `0x104B1C00`, after layer 7. Activities from the immediates: 986 ACT_CSGO_FALL (`0x104B33BB`), 987 CLIMB_LADDER,
988 LAND_LIGHT, 989 LAND_HEAVY, 992 (PARACHUTE by the activity order, (?)). ACT_CSGO_JUMP (985) is not set in SetUpMovement;
it comes from the jump anim event (not traced, (?)).

- Ground state (confirmed):
  ```
  onGround(+0xF8) = (player.m_fFlags +0xD8 & FL_ONGROUND) || player byte +0x163 (?)
  landed(+0x118)  = !animstate byte +0x4 && changed && onGround ; leftGround(+0x119) = changed && !onGround
  on leftGround: leftGroundHeight(+0x10C) = +0xA8 (current position z, likely)
  on landed:  landMult(+0x110) = clamp(Bias(durationInAir +0x108, 0.3), 0.1, 1)           ; powf exp 1.736971 = Bias 0.3
              duckAdditional(+0x98) = max(landMult, Bias(remap(fall height), ?))           ; second powf, exponent not read (?)
  otherwise:  duckAdditional = Approach(0, duckAdditional, 2 * dt)
  ```
  So every landing sets duckAdditional to at least 0.1, up to 1.0 after ~1 s in air or a long fall, then it decays at 2/s.
  (formula confirmed; fall remap 12..72 units / Bias 0.4 from the public source, (?))
- Ladder: onLadder(+0x120) = !onGround && movetype(player+0xE6) == 9; entering -> SetLayerSequence(5, 987); ladder weight +0x124
  approaches 1 at 5 dt on the ladder, 0 at 10 dt off it; ladder speed +0x128 approaches 1 / 0 at 10 dt depending on |velZ| > 100.
  (confirmed)
- On ground:
  - !landing(+0x101) && (landed || left ladder): SetLayerSequence(5, durationInAir > 1.0 ? 989 HEAVY : 988 LIGHT), SetLayerCycle,
    landing = 1. durationInAir = 0 every grounded update. (confirmed)
  - landing && layer5 activity != 987: jumping(+0xF9) = 0; IncrementLayerCycle(5) and (4), jump_fall pose. If layer5 cycle +
    rate*dt >= 1: landing = 0, weight5 = weight4 = 0, landMult = 1. Else weight5 = ideal weight from the land cycle (times landMult
    per source, (?)), and weight4 is reduced while it is > 0. (confirmed calls; exact weight product likely)
  - !landing && !+0xF9 && ladder weight <= 0: weight5 = 0. (confirmed)
- In air (not on ladder): landing = 0; on leftGround/ladder exit: if not already jumping SetLayerSequence(4, 986 FALL),
  durationInAir = 0; 992 on layer 4 when player+0x1508 == 4 or player byte +0x16DC (parachute, (?)). durationInAir += dt;
  IncrementLayerCycle(4, no loop); weight4 only rises to the ideal fade weight; weight5 fades; pose jump_fall. (confirmed)
- Layer 6 during landing: weight *= max(0.55, 1 - layer5.weight) (4.2). (confirmed)
- Effect on desync width and feet clamp (confirmed from the formulas in 3.1 and SetUpVelocity):
  - The width formula has no air or landing term. Only the duck term sees landing: anim duck +0x94 targets
    clamp(m_flDuckAmount + duckAdditional) at 6/s, and the duck term is multiplied by the crouch speed fraction. Standing still,
    a heavy landing adds crouch pose (lower hitboxes for ~0.5 s) but zero width change. Landing while moving shrinks the width
    (toward 0.5 by crouchFrac * animDuck). It never widens it.
  - Feet clamp is the same in air and on ground (no onGround test in the clamp). But the foot branch is: moving if spd > 0.1 OR
    |velZ +0xE0| > 100. So in air (|vz| > 100 for most of a jump) the foot always runs the moving branch: foot approaches eye at
    (30 + 20 * walkToRun) deg/s and LBY = eye every update, even with zero horizontal speed. (confirmed: `fabs(+0xE0) > 100.0`)
  - 979 and 980 require onGround && !landing: a foot jump during the whole land animation (and in air) never shows on layer 3.
    (confirmed)
- Using landing for pose: a heavy landing gives anim duck up to 1.0 without m_flDuckAmount, i.e. crouched server hitboxes for a
  short time without any IN_DUCK; it decays at 2/s (duckAdditional) and the anim duck follows at 6/s. It does not change the
  desync limit when standing. No other width/clamp hook. (confirmed formulas; hitbox effect likely, via the same +0x94 as 3.2)

### 4.7 Networking of the layers and lag-comp storage

- Send table "DT_Animationlayer" built in `0x101D4440` (confirmed; SendProp fields read as type/nBits/low/high/flags/offset):
  | prop | layer offset | encoding |
  |---|---|---|
  | m_nSequence | +0x08 | int, 12 bits, unsigned |
  | m_flCycle | +0x0C | float, 15 bits, [0, ~1), ROUNDDOWN (step ~3.05e-5) |
  | m_flPlaybackRate | +0x10 | float, NOSCALE (full 32-bit) |
  | m_flPrevCycle | +0x14 | float, 15 bits, same as cycle |
  | m_flWeight | +0x18 | float, 8 bits, [0, 1] (step 1/255 = 0.0039) |
  | m_flWeightDeltaRate | +0x1C | float, NOSCALE |
  | m_nOrder | +0x4C | int, 4 bits, unsigned |
- "DT_OverlayVars" `0x101D4840`: m_AnimOverlay = array of 15 elements, stride 92, at entity +0x4D4 (1236). So all 15 server
  layers (incl. 3, 4, 5, 6, 7) go to every client that gets the player entity. (confirmed table; that CCSPlayer does not
  exclude it: see 4.8)
- The datamap for CAnimationLayer (`0x101D4090`) also has m_nPriority +0x48, m_flLastEventCheck +0x50, m_flLastAccess +0x54,
  m_flLayerAnimtime +0x30, m_flLayerFadeOuttime +0x34: save/restore only, not sent. (confirmed)
- Lag-comp record (`0x1033C2D0`, confirmed): per layer, up to the player's layer count (15), 16 bytes from record +0x38:
  {seq +0x8, cycle +0xC, weight +0x18, order +0x4C}. Playback rate and weight rate are NOT stored. Then master sequence
  (player+0x3F8) and master cycle (+0x3F4) at record +0x128/+0x12C, then pose params from +0x130.
  (Correction: the record holds up to 15 layers, not 13: 0x38 + 15*16 = 0x128 where the master seq follows.)
- BacktrackPlayer `0x1033B120` saves the current {seq, cycle, order, weight} of each layer and writes the record's values into
  the player's layers (only fields that differ), next to SetAbsAngles / pose params. So hit registration uses the stored
  layer cycles and weights of the record, i.e. the layers from the end of the last simulated cmd of that tick. (confirmed)

### 4.8 What CCSPlayer sends besides the layers (DT_CSPlayer, `0x10457190`)

- Excluded from DT_CSPlayer (SendProp flag 0x40 = EXCLUDE): DT_BaseAnimating m_flPoseParameter (`0x1045726C`),
  m_flPlaybackRate, m_nSequence, m_nNewSequenceParity, m_nResetEventsParity (`0x10457294..0x1045730C`), and
  DT_ServerAnimationData m_flCycle (`0x1045744C`). So pose params (move_yaw, strafe_yaw, body_yaw, ...) and the base sequence /
  cycle are NOT networked for players. This settles the "(?)" in riptide doc Q4: foot yaw and move_yaw cannot be read directly. (confirmed)
- DT_BaseAnimatingOverlay is not excluded in that function (no xref to its name there), so m_AnimOverlay (4.7) is networked. (likely, from absence)
- m_bStrafing is a DT_CSPlayer prop at player+0x2C60, 1-bit unsigned int (`0x10459738`). It is exactly the foot-frame
  strafing flag of 4.3, sent to all clients. (confirmed)
- Abs angles: not a separate prop beyond the base entity m_angRotation (not checked here); the foot yaw is not sent (riptide doc).

### 4. Verdict (layers)

- Layer 6 (move): sequence, steady weight and playback rate depend on speed, duck, walk-to-run and weapon only. Foot yaw
  leaks in two transient places: (a) the start cycle (one of 8 anim tags for the 45 deg sector of velocity minus foot yaw)
  on the first moving update after standing (moveWeight 0), (b) a weight dip of Bias(|cos(moveYaw lag)|, 0.2) for a few ticks
  after the foot or velocity direction jumps. The networked weight is only 8 bits (1/255), so small dips are lost; the cycle is
  15 bits. A resolver can, on movement start, compare layer 6 cycle with the per-sector start tags of the weapon move sequence
  to get the foot sector (45 deg wide, so it separates +58 from -58 desync when the velocity sits near a sector boundary).
  Direction itself is in the move_yaw pose, which is not networked. (confirmed logic; practical precision likely low-medium)
- Layer 7 (strafe) + m_bStrafing: trigger is foot-frame (held key opposing velocity by > ~51-57 deg). m_bStrafing is networked.
  Without buttons it only bounds the foot loosely. Low value. (confirmed)
- Layer 3 (979): the best foot leak among these layers. It is set (cycle 0, weight 0, seq of 979) exactly on the updates where
  the foot moved > 120 deg/s while spd <= 1.0, on ground, not landing. Since the LBY approach (100 deg/s) and moving approach
  (30-50 deg/s) can't reach 120, a 979 restart means the eye clamp dragged the foot: foot = eye -+ limit (58 * w) on the side the
  eye moved away from. With the networked eye yaw, a fresh 979 (cycle ~0) in a record gives the foot to within ~1.6 deg.
  No 979 means only "foot not dragged this tick". (confirmed)
- Layers 4/5 (jump/fall/land): no width or clamp change. In air (|vz| > 100) the foot runs the moving branch (approaches eye,
  LBY = eye). Landing sets duckAdditional >= 0.1 (up to 1) -> crouch pose for ~0.5 s; width only shrinks if moving. Landing and
  air block 979/980, so foot jumps there leave no layer 3 trace. (confirmed)
- Networking: all 15 layers go to clients (cycle 15 bits, weight 8 bits, playback full float, seq 12 bits); pose params, base
  cycle/sequence are excluded. Lag records store seq/cycle/weight/order for all 15 layers (not playback) and restore them in
  BacktrackPlayer. (confirmed)
- Anti-aim use:
  - Hide: avoid 979 by keeping spd > 1.0 (micro-move at 1.1 u/s already does), or by never letting the eye clamp drag the foot
    faster than 1.875 deg/tick (64 tick): move the eye so the foot stays inside the limit or is dragged slowly. Flicks done in air or
    during the land animation also leave no 979. For layer 6, start moving with the velocity in the middle of a 45 deg sector of the
    foot so the start cycle doesn't separate the two desync sides, and avoid sudden foot jumps while moving.
  - Exaggerate / fake: an AA can deliberately trigger 979 on the opposite side (one fast eye swing that drags the foot, then swing
    back) to plant a false "foot at clamp edge" signal. But the trigger is real, so the foot really is at that edge on that tick; a
    resolver that reads only the restart tick (cycle 0) and then tracks the 100 deg/s approach to LBY stays correct. (logic; likely)
  - No layer behaviour widens the desync or loosens the foot clamp: width depends only on speed, duck and walk-to-run; landing can
    only add duck (shrinking width while moving). (confirmed)
Status for section 4: done.

## 5. Command processing and tickbase

Headless IDA 9.4 on a copy of server.dll (1.38.8.1). Addresses image base 0x10000000. Builds on riptide doc LC1/LC2.

### 5.1 Functions and cvars

- `0x102A6E80` CBasePlayer::ProcessUsercmds (string "CBasePlayer::ProcessUsercmds: too many cmds %i sent for player %s"). (confirmed by string)
- `0x1032A630` CBasePlayer::PhysicsSimulate, `0x1032A1A0` sum of queued ticks, `0x1032A1F0` AdjustPlayerTimeBase,
  `0x10339890` CPlayerMove::RunCommand, `0x1032B620` CBasePlayer::PlayerRunCommand (pre-RunCommand). (confirmed)
- Cvars (registration funcs): sv_maxusrcmdprocessticks `0x10017DF0`, sv_clockcorrection_msecs `0x10018170`,
  sv_maxusrcmdprocessticks_holdaim `0x10018680`, sv_maxusrcmdprocessticks_warning `0x10018640`,
  sv_max_usercmd_future_ticks `0x1002DB70` (desc "Prevents clients from running usercmds too far in the future"),
  sv_max_usercmd_move_magnitude `0x10012500`. (confirmed)

### 5.2 PhysicsSimulate: which commands run (`0x1032A630`)

- Command contexts: CUtlVector at player+0xDEC (count +0xDF8), 36 bytes each. Fields used: +0x0 cmds ptr (CUserCmd, 104 bytes
  each), +0xC needsprocessing, +0x14 numcmds, +0x18 totalcmds, +0x1C dropped_packets. (confirmed from offsets)
- Runs once per server tick (player+0xCC != gpGlobals->tickcount guard). Budget `++player+0x126C`. (confirmed)
- `0x1032A1A0`: ticks = sum over contexts of (numcmds + dropped_packets), capped at budget +0x126C. That value goes to
  AdjustPlayerTimeBase. Note: dropped_packets is counted even when >= 24 (where no backup cmds run). (confirmed)
- Per context, in order (matches Valve source, confirmed):
  ```
  numbackup = totalcmds - numcmds;
  if (dropped < 24) {
      if (dropped > numbackup) {                 // not enough backup cmds sent
          repeat (dropped - numbackup): { ++m_LastCmd.tick_count (+0xFD4); queue copy of m_LastCmd (+0xFCC) }
          dropped = numbackup;
      }
      for (d = dropped; d > 0; d--) queue cmds[numcmds + d - 1];   // CL_Move backup cmds, oldest first
  }
  for (j = numcmds-1; j >= 0; j--) queue cmds[j];                  // new cmds, oldest first
  m_LastCmd = cmds[0];                                              // newest
  ```
  So a client that claims dropped packets gets its backup cmds replayed, or, if it sent none, copies of its last cmd
  (same angles/buttons/moves, tick_count +1 each). (confirmed)
- Roll-over: commandLimit = 1 (sv_alternateticks only checked when maxclients == 1). If simTicksThisFrame > 1 and more than
  one cmd is queued, the last min(count, simTicks-1) cmds are kept for the next tick (`0x1032A080`/`0x1032A0E0`); otherwise all
  contexts are cleared (`0x10338190`). On a normal MP server (1 tick per frame) ALL queued cmds run in this one tick. (confirmed)
- Each queued cmd -> PlayerRunCommand (vtable +0x778). Each RunCommand costs 1 budget (5.3). (confirmed)
- Null cmd afterwards (budget > sv_maxusrcmdprocessticks) as in riptide LC2; it also clears player+0xC74 (the
  "use cmd angles" flag of `0x1032B620`) before running. (confirmed)

### 5.3 RunCommand budget (`0x10339890`)

- `budget = player+0x126C; if (budget <= 1) budget' = 0 else budget' = budget-1; allowed = (budget >= 1)`. Cmd runs if
  allowed, or the player is a bot (+0xC84), or vtable+0x7F4 returns true (likely IsHLTV/replay). Else dropped with the
  "sv_maxusrcmdprocessticks_warning ... Ignored client %s usrcmd" warning. (confirmed)
- Budget grows +1 per server tick and is clamped to sv_maxusrcmdprocessticks (16) only after a null cmd. So a client can run at
  most budget cmds per tick; a burst of N cmds needs N-1 silent ticks before it. Extra cmds are dropped, not queued. (confirmed)
- curtime = tickbase(+0x10C8) * interval for the cmd; tickbase += 1 at the end only if frametime > 0. (confirmed)
- `if (gpGlobals->tickcount - player+0x1038 < cvar off_10A4D650)` the view angles (+0xC64) are restored from
  +0x103C after the move. This is the holdaim already described in section 1 (shot tick/angles); nothing new here. (confirmed)

### 5.4 Packet entry: CServerGameClients::ProcessUsercmds (`0x102A6E80`)

- Cvar defaults (confirmed from registration): sv_maxusrcmdprocessticks "16", sv_clockcorrection_msecs "30",
  sv_maxusrcmdprocessticks_holdaim "1" (shared "1" string `0x1082B3F0`), sv_maxusrcmdprocessticks_warning "-1",
  sv_max_usercmd_future_ticks "8", sv_max_usercmd_move_magnitude "1000", sv_unlag "1", sv_maxunlag "0.200".
- Args (from, buf, numcmds, totalcmds, dropped_packets, ignore/paused, ...). `if (totalcmds > 62 || numcmds < 0 ||
  numcmds > totalcmds)` -> "too many cmds" Msg, the packet is flagged bad (+4 = 1) and nothing runs. (confirmed)
  62 = 16 (MAX_NEW) + backup slots of the 64-cmd array in this build; the client limit (CL_Move sends at most
  numcmds+backup) is normally 16 new + 2 backup; this function only enforces 62. (confirmed for 62; client side not checked)
- Each cmd is delta-read (`0x103C6C40`) then sanitized (confirmed):
  - viewangles not finite (`0x1017AE00`) or any |component| >= 360000 -> all three zeroed. No other clamp or
    normalization here (pitch handling is section 1).
  - forward/side/upmove (+0x24/+0x28/+0x2C): any NaN/inf, or any |move| > sv_max_usercmd_move_magnitude (1000),
    -> all three moves zeroed. So a "huge move" cmd turns into a 0-move cmd (not clamped to 450).
- If not paused and the player exists: player vtable +0x774 (CBasePlayer::ProcessUsercmds, queues a context) with
  (cmds, numcmds, totalcmds, dropped_packets, ...). Commands are NOT run here; they run in PhysicsSimulate. (confirmed)

### 5.5 AdjustPlayerTimeBase (`0x1032A1F0`), formula

Called from PhysicsSimulate with simTicks = min(sum(numcmds + dropped_packets), budget). Skipped if simTicks <= 0.
tickbase = player+0x10C8, gpGlobals: +0x18 maxClients, +0x1C tickcount, +0x20 interval, +0x28 simTicksThisFrame. (confirmed)
```
if (!player->byte[0xCC2] || maxClients == 1)
    tickbase = tickcount + simTicksThisFrame - simTicks;            // hard reset, every time
else {
    corr      = TIME_TO_TICKS(clamp(sv_clockcorrection_msecs * 0.001, 0, 1));   // 30 ms -> 2 ticks at 64 tick
    ideal     = tickcount + corr;
    estimated = tickbase + simTicks;
    if (estimated > ideal + corr || estimated < tickcount)          // outside [tickcount, tickcount + 2*corr]
        tickbase = ideal + simTicksThisFrame - simTicks;
}
```
(confirmed; the slow limit is ideal - corr = tickcount)
- At 64 tick with defaults, the window is estimated in [tc, tc+4]. Inside it, tickbase is left alone; outside it is set
  to tc + 2 + 1 - simTicks (simTicksThisFrame = 1). (confirmed)
- Perf history (sv_playerperfhistorycount `dword_10A4D474`, ring at +0x13F8): records the correction ticks and the final sim
  time; debug only. (likely)
- Byte player+0xCC2: when 0 the server always hard-resets the tickbase (no tolerance window). Meaning not checked yet (?).
