# Riptide desync beyond max (58 deg) - RE notes

Status: done (see Q4). Static analysis, IDA only.

Method: the live ida-pro-mcp IDB is skeet.bin, so server.dll / client.dll (copies in scratchpad, game files untouched)
are analyzed with headless IDA 9.4 (`idat.exe -B`, then `idat -S script.py` dumps decompiles). Addresses below are
for image base 0x10000000 (IDA default for these DLLs); RVA = addr - 0x10000000.

## Q1. Server SetUpVelocity / foot yaw / body_yaw (server.dll)

Functions (confirmed by constants and pose-param strings):
- `0x104B04B0` CCSGOPlayerAnimState::Update(eyeYaw in xmm2, eyePitch). Calls, in order: SetUpVelocity `0x104B4C10`,
  SetUpAimMatrix `0x104B4470`, then `0x104B16F0, 0x104B1C00, 0x104B1400, 0x104B1110, 0x104B0F50, 0x104B0C80, 0x104B0990`
  (weapon/movement/alive/whole-body/flinch/flashed/lean layers), then `SetAbsAngles(0, footYaw, 0)` (`0x101FDCD0`).
- `0x104B6740` pose param mapping init ("lean_yaw", ..., "body_yaw", ...). Mapping array base = this+0x1A8, 12 bytes each.
- Animstate fields (server): +0x50 player, +0x64 m_flLastUpdateIncrement, +0x68 eye yaw, +0x6C eye pitch, +0x70 foot yaw,
  +0x74 foot yaw last, +0x94 anim duck amount, +0xDC speed2D (clamped 260), +0xE0 vel z, +0xE8 speed/walk-top (clamped 0..1),
  +0xE4 speed/(max*0.52), +0xEC speed/(max*0.34), +0xF8 on ground, +0xFC LBY realign timer, +0x114 walk-to-run,
  +0x2B0 aim yaw min, +0x2B4 aim yaw max, +0x2B8/+0x2BC aim pitch min/max. Player LBY (m_flLowerBodyYawTarget) = player+0x2C5C.

Update (`0x104B04B0`), confirmed:
- `m_flLastUpdateIncrement = max(curtime - m_flLastUpdateTime, 0)`. No upper cap on the server. No "same tick -> return" guard in this build.
- eye yaw = AngleNormalize(arg). Duck amount approaches target at 6/s.

SetUpVelocity (`0x104B4C10`), exact order, confirmed from disasm:
1. foot_last = foot; foot = clamp(foot, -360, 360).
2. d = AngleDiff(eye, foot).
3. width = ((walkToRun * -0.3) - 0.2) * clamp(speed/(max*0.52), 0, 1) + 1   (1.0 standing, 0.8 walk, 0.5 full run).
   If duck > 0: width += duck * clamp(speed/(max*0.34),0,1) * (0.5 - width).
4. maxY = aimYawMax(+0x2B4) * width; minY = aimYawMin(+0x2B0) * width.
5. if d > maxY: foot = eye - |maxY|; else if d < minY: foot = eye + |minY|. Then foot = NormalizeAngle(foot).
6. AFTER the clamp:
   - moving (speed2D > 0.1 or |velZ| > 100): foot = ApproachAngle(eye, foot, (walkToRun*20 + 30) * dt) (angles quantized
     with anglemod 65536). LBY realign timer = curtime + 0.22; player LBY = eye yaw.
   - standing: foot = ApproachAngle(LBY, foot, dt * 100)  (`call 0x1016C830` at `0x104B53BC`, target = [player+0x2C5C],
     rate = [this+0x64] * 100.0). If curtime > timer and |AngleDiff(foot, eye)| > 35: timer = curtime + 1.1; LBY = eye.
7. Balance adjust layer 3 (979 = ACT_CSGO_IDLE_TURN_BALANCEADJUST) starts when standing, on ground,
   |AngleDiff(foot, foot_last)| / dt > 120 deg/s. 980 = ADJUST_STOPPEDMOVING when stopping.
8. Move yaw stuff, then pose params set at the end of SetUpVelocity:
   move_yaw, **body_yaw**, body_pitch, speed, stand.
   - body_yaw value = d2 / aimYawMax * 58 if d2 >= 0, else d2 / aimYawMin * -58, where d2 = AngleDiff(eye, foot) using the
     FINAL foot (after the approach). Constants: 58 at `0x1098A208`, -58 at `0x1098A638`.
   - No extra clamp in code: the value goes to SetPoseParameter (`0x1014A6B0`), which clamps to the studio pose range.

Consequence: after step 5 the delta is <= max*width. Step 6 only moves foot toward eye (moving) or toward LBY (standing).
Standing, LBY can be on the far side, so foot can go past the clamp by at most 100*dt degrees in that update
(1.56 deg per 64-tick cmd). The next update re-clamps. So inside one update the overshoot is tiny unless dt is large.

## Q2. Riptide bone clamp on the server: ClampBonesInBBox

- `0x1048FA90` = CCSPlayer SetupBones-side override (vtable slot in 3 vtables at `0x108FCF7C`, `0x1091A21C`, `0x1091ACC0`):
  `CBaseAnimating::SetupBones(bones, mask)` (`0x101CF910`) then `ClampBonesInBBox(bones, mask)` (`0x104A19F0`). Confirmed.
  So every server bone setup (including the one used for lag-compensated hitbox traces) runs the clamp.
- No string names it; found via "head_0", "ankle_L", "ankle_R", "spine_3" lookups. No convar gates it.

What `0x104A19F0` does (confirmed from disasm):
1. headZMax = origin.z + collision maxs.z. For 0.2 s after a bbox height change it lerps from the old value
   (fields player+0x3AF0 old height, +0x3AF4 change time, factor (curtime - t) * 5).
2. `EyePositionAndVectors(&eyePos, &fwd, &right, &up)` (`0x10215390`). eyePos = player+0x11C0, angles = player+0x11CC
   (the server's current eye angles). This is the only eye-angle input. It is NOT the animstate foot yaw.
3. lat = dot(right, head) - dot(right, eyePos). If |lat| > 3: head = head - right*lat + right*3*sign(lat).
   So the head is kept within **3 units sideways** of the vertical plane through the eye along the aim direction.
   Nothing limits the forward/back component in this step.
4. if head.z > headZMax - 4: head.z = headZMax - 4.
5. 2D distance head -> eyePos > 11: head.xy = eyePos.xy + dir * 11.
6. shift = oldHead - newHead. Applied only if 0.001 < |shift| and |shift|^2 < 900 (30 units):
   every bone in the mask is moved by shift * w. Bones under spine_3 (head, neck, arms) get w = 1.
   Other bones get w by height: (bone.z - shift.z - minAnkleZ) / (head.z - minAnkleZ), clamped 0..1.
   On ground (`0x1030A400`), ankles are not moved; they are re-solved with IK (`0x1063DF60`) so feet stay planted.

Meaning: the clamp is a **translation**, not a rotation. It pulls the head (and the upper chest with it) sideways
back to within 3 units of the eye plane. Bone orientations are untouched. Pelvis/legs keep the foot-yaw rotation.
This is why the head hitbox can no longer be far off the eye line after Riptide: the visible "desync" in head
position is capped to ~3 units lateral, regardless of foot yaw. The body (pelvis, stomach, legs) is not capped by it.
The 30-unit guard: if the head would need to move 30+ units, nothing is moved (only happens with broken bones).

Aim matrix limits (SetUpAimMatrix `0x104B4470`, confirmed): aimYawMin/Max (+0x2B0/+0x2B4) are not constants. They are
read from the weapon's "%s_aim" sequence anim tags (`0x101CD700(seq, tag, default)`), tags 9..18 = yaw min/max for
idle, walk, run, crouch idle, crouch walk; defaults -58 / +58 (walk/run default to the idle value), blended by
walk-to-run, speed and duck. So "58" is only the default; a weapon whose aim sequence has other tags gets other limits. (Tag
values live in the models, not checked here.)

## Q3. Paths where server foot yaw can end up further than the clamp from eye yaw

Where Update is called (confirmed):
- `0x1046A330` CCSPlayer::PostThink: `m_angEyeAngles(+0x2CD4) = EyeAngles()`, then `Update(m_angEyeAngles.x, .y)`.
  PostThink runs once per usercmd (PlayerRunCommand), with gpGlobals->curtime = that cmd's tickbase time.
- `0x1045E0A0` CCSPlayer::Spawn (initial update).
So the server animstate runs **per cmd**, not per frame. Choked cmds each get their own Update with their own eye yaw
and dt = 1 tick. The networked m_angEyeAngles is the eye of the last cmd, and the last Update clamped the foot against
exactly that eye. So per-cmd eye vs networked eye mismatch does not exist on the server. (confirmed)

The only way past the clamp is step 6 (standing ApproachAngle toward LBY) with a large dt:
- dt = curtime - lastUpdateTime, no upper cap (confirmed). Overshoot past the clamp = up to 100 * dt degrees,
  but never past the LBY itself (ApproachAngle stops at the target).
- dt > 1 tick happens when the player's tickbase jumps forward. AdjustPlayerTimeBase `0x1032A1F0`
  (uses sv_clockcorrection_msecs, default 30): if tickbase + numCmdsInPacket falls outside
  [tickcount, tickcount + 2*corrTicks], tickbase is reset to tickcount + corrTicks - numCmds + 1. (likely; the reset
  formula is read from the decompile, the window check is confirmed.)
  So if a client sends FEWER cmds than ticks that passed (it stops sending for G ticks, then sends 1 cmd), the first
  cmd after the gap runs with dt = about G ticks.
- Normal fakelag (choke N, then send N+1 cmds) keeps tickbase in the window: dt stays 1 tick per cmd. No overshoot.
- Shifting tickbase backward (sending more cmds than ticks) gives dt = 0 for one cmd: no overshoot.

The overshoot survives into lag compensation only if it lands on the LAST cmd processed in that server frame:
the next cmd re-clamps (dt = 1 tick). Also at the end of that same update, if curtime > LBY timer and
|foot - eye| > 35, LBY = eye and timer = curtime + 1.1, so the next cmd pulls the foot back toward the eye. (confirmed order)

Lag compensation side: lag records store origin, abs angles (= foot yaw), pose params, layers at frame end.
When restored for a shot, SetupBones runs ClampBonesInBBox again with the victim's CURRENT eye angles
(player+0x11CC, not restored), not the record's eye. With yaw jitter, the head is pulled toward the current eye plane.
That is a translation of at most a few units on the head, not a yaw change. (record contents: likely, from the
leaked layout, not re-read here; eye angles use: confirmed in `0x10215390`.)

Things that do NOT break the limit (confirmed from code):
- Moving: ApproachAngle goes toward the eye, so it only shrinks the delta. Moving also shrinks the limit to 58*width
  (0.5 at full run, ~29 deg).
- Ducking/speed changes between cmds: each cmd recomputes width and re-clamps. A fast change just re-clamps next cmd.
- body_yaw pose: computed from the final foot, so it tracks the real delta; over the limit it saturates at the studio
  range (+-58 pose units), so the upper body cannot fully turn back to the eye. Feet/pelvis stay at the real foot yaw.
- Lean layer 12 and balance-adjust layer 3 do not change m_flFootYaw or abs angles. Layer 3 (979) is triggered when the
  foot moves faster than 120 deg/s while standing, so a large one-cmd foot jump also starts layer 3. (confirmed trigger)


Lag-comp restore (`0x1033B120` BacktrackPlayer, confirmed): calls SetAbsAngles and SetPoseParameter, and has no
access to eye-angle fields (+0x2CD4/+0x2CD8/+0x11CC). So eye angles are not part of the restore.

### Client mirror (client.dll)
- Update `0x1043E9E0`: same order (SetUpVelocity `0x10443410`, SetUpAimMatrix `0x10442BF0`, ...). Client adds the
  guard `lastUpdateTime != curtime && lastUpdateFrame != framecount`, then dt = max(curtime - last, 0), no upper cap. (confirmed)
- ClampBonesInBBox `0x10432E20`: same constants as the server (0.2 s / *5 blend, 3 units lateral, maxs.z - 4,
  11 units radius, 900 guard, head_0/ankle_L/ankle_R/spine_3), called from the C_CSPlayer setup-bones path `0x103E96E0`. (confirmed)
- Important for us: when a cheat re-runs an enemy's animstate on the client ONCE per network update with
  dt = choked ticks * interval, the standing ApproachAngle toward LBY runs once with a big dt after the clamp.
  That gives an overshoot of 100 * N * interval degrees (14 choked at 64 tick: +21.9 deg -> ~80 deg) that the SERVER
  never had, because the server ran the cmds one by one. With jitter this shows up almost every update, because LBY
  sits on the far jitter side. This is the most likely source of "~90 deg real desync" seen in client-side
  animfix / visualisations. (likely; the code fact is confirmed, the link to user reports is inference)

## Q4. Conclusion

Server truth (what the hitboxes use):
- Per cmd: foot is clamped to eye +- aimYawLimit * width (58 * width by default; width 1.0 standing, down to 0.5 running,
  0.5..1 crouched). Then, standing only, foot moves toward LBY by up to 100 * dt. dt is 1 tick normally.
- So normally |foot - eye| <= 58 + 1.56 (64 tick) / 58 + 0.78 (128 tick). Normal choke, jitter, crouch, speed changes do
  not break this on the server.
- It is exceeded only when ALL of these hold (confirmed mechanics, conditions derived):
  1. Standing: speed2D <= 0.1 and |vel z| <= 100.
  2. A tickbase jump: the enemy sent fewer cmds than ticks passed (stopped sending for G ticks: doubletap
     recharge, hide-shots / defensive tickbase shift, teleport/lag exploits, big packet loss), so
     AdjustPlayerTimeBase moved its tickbase forward and the next cmd runs with dt ~ G ticks.
  3. That big-dt cmd is the LAST cmd of the packet (single cmd after the gap). Otherwise the next cmd re-clamps.
  4. LBY is more than the limit away from the eye on one side. With jitter yaw this is the usual case: LBY was set
     to the eye at the last realign (every 1.1 s, or every tick while moving), and the jitter has since moved the eye
     to the other side.
- Max angle: |foot - eye| = min(|AngleDiff(LBY, eye)|, limit * width + 100 * dt).
  With G = 14..16 ticks at 64 tick: 58 + 22..25 = 80..83 deg. G = 20 ticks (0.31 s): ~89 deg. Bigger gaps go up to
  the LBY itself (anything up to 180 in theory).
  It lasts one server frame (one lag record). The same update then sets LBY = eye and the timer to +1.1 s.
- Which hitboxes move: abs angles = foot yaw, so the whole model (pelvis, stomach, legs, feet, chest base) turns by
  the full delta. body_yaw pose saturates at +-58 pose units, so the upper body can only turn back by the limit;
  the excess shows on chest/arms too. The head is then pulled sideways by ClampBonesInBBox to within 3 units of
  the eye plane (head, neck, arms and everything under spine_3 move with it), so the HEAD POSITION stays near the eye
  line; only its rotation and the body below it carry the extra angle. Head-only aim is barely affected
  (a few units); body/pelvis aim is.

Detection from networked data:
- Simtime delta in ticks > sv_maxusrcmdprocessticks (16) means the server could not have run one cmd per tick, so
  there was a tickbase jump (needed condition 2). (confirmed logic) A delta <= 16 can still hide a jump.
- LBY (m_flLowerBodyYawTarget) changes in this record to EXACTLY the networked eye yaw while standing, and the
  previous LBY was > 58 away from the new eye. In the gap case this is guaranteed (condition: curtime > timer and
  |foot - eye| > 35 after the overshoot). (confirmed order)
- Layer 3 (ACT_CSGO_IDLE_TURN_BALANCEADJUST, 979) restarted (cycle near 0, weight rising) in the same record:
  it fires when the foot moved > 120 deg/s in one update. (confirmed trigger; useful as supporting signal only)
- Layer 6 (movement) weight/playback ~0 and velocity ~0: standing (condition 1).
- Pose params and abs angles of players are not networked in CS:GO, so the foot cannot be read directly. (?)

Recommended resolver hypothesis for those ticks:
- prevLBY = LBY before this record, eye = networked m_angEyeAngles.y, dt = simtime delta in seconds (upper bound),
  lim = 58 * width (width = 1 standing).
- side = sign(AngleDiff(prevLBY, eye)).
- foot = eye + side * min(|AngleDiff(prevLBY, eye)|, lim + 100 * dt).
- Test this one first when: standing, LBY just flicked to eye, |prevLBY - eye| > lim, and simtime delta > 16 ticks
  (or the enemy is known to use DT/hide-shots). Otherwise keep the normal eye +- 58 hypotheses.
- Aim at the head as usual (it is clamped near the eye line); expect body/pelvis hitboxes rotated by the full delta.
- For our own animfix: run enemy animstate per tick (dt = 1 tick, N times) or cap the standing LBY approach to
  100 * 1 tick per sub-step. One update with dt = N ticks invents an 80+ deg desync the server does not have.

Status: done.

## Lag compensation during a no-command period

Static, headless IDA on a copy of server.dll (same build). Addresses image base 0x10000000.

### LC1. Where records are made and what they hold

- `0x1033A620` CLagCompensationManager::FrameUpdatePostEntityThink (VPROF string). Runs once per server frame if
  maxclients > 1 and sv_unlag (`off_10A4D6B8`) is on. For every player it calls `0x1033C2D0` (record one player). (confirmed)
- `0x1033C2D0` first prunes old records from the tail: `deadtime = (int)(curtime - sv_maxunlag)` (`cvttss2si` at
  `0x1033C36F`, so deadtime is truncated to whole seconds; sv_maxunlag default "0.200", `off_10A4D9F8`).
  A record is popped while `rec.simtime(+0x34) < deadtime`. So records live 0.2 .. 1.2 s. (confirmed)
- Then the push check (confirmed):
  ```
  if (count <= 0 || head->m_flSimulationTime(+0x34) < player->m_flSimulationTime(+0x6C))
      push new record
  ```
  So yes: no new record unless simulation time moved forward. Exception: if pruning emptied the list, a record is
  pushed again with the current state (same simtime).
- Record layout (LagRecord, from the stores in `0x1033C2D0`, confirmed):
  - +0x00 flags (bit 1 = alive)
  - +0x04 origin (player abs origin +0x1DC)
  - +0x10 abs angles (player +0x1E8; yaw = animstate foot yaw, set by SetAbsAngles in Update)
  - +0x1C mins, +0x28 maxs (collision OBB)
  - +0x34 simulation time (player +0x6C)
  - +0x38 13 anim layers, 16 bytes each (layer fields at +0x8, +0xC, +0x18, +0x4C: order/sequence/weight/cycle-type fields)
  - +0x128 master sequence (+0x3F8 of the animating), +0x12C master cycle (+0x3F4)
  - +0x130 pose parameters (one float per studio pose param, via GetPoseParameter `0x101CE8C0`)
  - No eye angles, no animstate foot-yaw field, no bone matrix. Foot yaw is only present as abs angles.

### LC2. What runs while a player sends no commands

- `0x1032A630` CBasePlayer::PhysicsSimulate, once per server tick per player (confirmed):
  1. `++player+0x126C` (movement tick budget) at `0x1032A6B6`.
  2. numTicks = sum of queued cmds, capped at the budget (`0x1032A1A0`). If > 0: AdjustPlayerTimeBase `0x1032A1F0`.
  3. Fake clients (byte +0xC84): `0x1032A520` runs a cmd every tick. Real clients: runs the queued cmds through
     CCSPlayer::PlayerRunCommand (vtable +0x778, `0x1045D7D0` -> `0x1032B620` -> CPlayerMove::RunCommand `0x10339890`).
  4. **Null command** (`0x1032ABD5`..`0x1032AC56`):
     ```
     if (sv_maxusrcmdprocessticks && budget(+0x126C) > sv_maxusrcmdprocessticks) {
         cmd = m_LastCmd (+0xFCC); cmd.tick_count = gpGlobals->tickcount; cmd.viewangles = EyeAngles();
         PlayerRunCommand(&cmd);                // full RunCommand -> PostThink -> animstate Update
         if (budget > max) budget = max;
     }
     ```
     sv_maxusrcmdprocessticks = `off_10A4D1C0`, default 16.
- RunCommand `0x10339890`: each cmd costs 1 budget tick (if budget is 0 the cmd is dropped with the
  "sv_maxusrcmdprocessticks_warning" message). curtime = tickbase(+0x10C8) * interval; tickbase += 1 at the end. (confirmed)
- CBasePlayer::PostThink `0x1032C6D0` (called from CCSPlayer::PostThink `0x1046A330`) sets
  `m_flSimulationTime(+0x6C) = gpGlobals->curtime` (store at `0x1032C9D7`). So simulation time only moves when a cmd
  (real or null) runs. (confirmed)
- No other path found that runs the player's animstate Update, SetAbsAngles, poses or layers without a cmd:
  PhysicsSimulate has no base-class think call, entity think (nextthinktick) is run inside RunCommand, and the
  animstate Update is only called from CCSPlayer::PostThink / Spawn. (likely; I did not check every SetAbsAngles caller)

So for a silent player (confirmed for the timing, derived from the code above):
- Silent ticks 1..~16: nothing runs. Simulation time is frozen, pose/layers/abs angles are frozen, no new record.
  The budget grows by 1 per tick.
- Once the budget passes 16 (about 16-17 silent ticks after the last processed cmd, less if the budget was already
  high), the server runs a null cmd EVERY tick: same eye angles (EyeAngles `0x10214FB0`), last buttons/moves,
  tickbase + 1 per tick. That is a normal Update with dt = 1 tick, so the foot is re-clamped
  (to limit + 1.56 deg, and approaches LBY, which the overshoot update already reset to the eye).
  Simulation time advances each tick, so a new record (normal clamp) is pushed every tick.
- Because null cmds advance tickbase only by 1 per tick from the old value, the next real cmd after a long silence
  still gets a tickbase jump from AdjustPlayerTimeBase, but the jump (and so its dt) is limited to about
  16 + clockcorrection ticks, not the whole silence. (likely; derived)

### LC3. StartLagCompensation / BacktrackPlayer

- `0x1033AA30` StartLagCompensation (confirmed):
  - correct = clamp(netchannel latency + m_fLerpTime(+0xCBC), 0, sv_maxunlag)
  - targettime = cmd->tick_count * interval - lerp
  - if |correct - (curtime - targettime)| > 0.2: targettime = curtime - correct
  - targettime += sv_lagpushticks (`off_10A4D928`, default 0) * interval
  - Each other player that passes the WantsLagCompensation vfunc (+0x5A0) is backtracked with `0x1033B120`.
- `0x1033B120` BacktrackPlayer, record pick (confirmed):
  ```
  for (rec = head; rec; prev = rec, rec = rec->older) {
      if (!(rec->flags & 1) || dist(rec->origin, lastOrigin) > 64) return;   // dead / teleport
      if (targettime >= rec->simtime) break;
  }
  ```
  - Target newer than the newest record: the loop stops at the head with no newer neighbour, so the HEAD record is
    used as is. No extrapolation.
  - Target between two records: origin, mins, maxs are lerped, abs angles are slerped (AngleQuaternion `0x1069D0A0`)
    between the older record and the newer one. Pose params, layers, sequence and cycle come from the OLDER record
    only (no blending).
- What it restores (confirmed):
  - abs angles via SetAbsAngles `0x101FDCD0` and origin via SetAbsOrigin `0x101FD960`, each only if it differs from the
    current value by more than 0.01; mins/maxs if different.
  - Always (flag 0x800, if the entity is animating): sequence + cycle (`0x101CE140`), every pose param via
    SetPoseParameter `0x1014A6B0`, every anim layer field.
  - Not restored: eye angles, animstate fields (foot yaw +0x70, LBY), tickbase.
  - Then, if sv_lagflushbonecache (`off_10A4D720`, default "1") and 0x800: InvalidateBoneCache (animating vfunc +0x384).
    So the hitbox trace rebuilds bones through the CCSPlayer SetupBones override `0x1048FA90`, which runs
    ClampBonesInBBox `0x104A19F0` with the CURRENT eye angles (+0x11CC), not the record's.
- FinishLagCompensation `0x1033C200` puts the current state back.

### LC4. Verdict on the claim

Mostly right, with three corrections.

Right (confirmed):
- While no cmd runs, simulation time, abs angles (foot yaw), poses and layers do not change, and
  `0x1033C2D0` pushes no record (`head.simtime < player.simtime` is false). The overshoot record R (simtime T) stays
  the head.
- A shot whose target time is >= T gets R exactly (head used as is, no extrapolation): abs yaw = overshoot foot yaw,
  R's poses and layers, bones rebuilt (bone cache flushed), ClampBonesInBBox with the current eye, which during the
  silence is still R's eye. So body/pelvis/legs are at the overshoot angle, head pulled to within 3 units of the eye plane.
- The next processed cmd sets simulation time and pushes a new record.

Corrections:
1. The silence cannot hold R for long. After about 16 silent ticks (budget > sv_maxusrcmdprocessticks = 16) the
   server runs a null cmd every tick (`0x1032ABD5`), which runs a normal Update with dt = 1 tick and pushes a new
   record each tick. So R is the newest record for at most ~16-17 ticks (0.25 s at 64 tick), then normal-clamp
   records follow even with no cmds from the client. (confirmed mechanism)
2. Shots do not hit R during the whole silence. AdjustPlayerTimeBase put the tickbase at about tickcount + clock
   correction, so T is about "now". A shooter's target time is tick_count*interval - lerp (about now - latency - lerp).
   For the first latency + lerp after T, target < T, so the shot lands between the previous record P (simtime about
   T - G ticks) and R: origin lerped, abs yaw slerped between P's foot and R's foot, and P's poses/layers. Only
   after that do shots get R exactly. (confirmed selection logic; timing derived)
3. "The next cmd makes a record with the normal clamp" holds only if that cmd runs with dt = 1 tick. If the client
   goes silent again and resumes with too few cmds, AdjustPlayerTimeBase jumps the tickbase again and the next record
   can overshoot again. After a null-cmd phase the jump is limited to about 16 + clock-correction ticks
   (about 58 + 100*18/64 = ~86 deg at most, and never past LBY). (likely)

Precisely, for an enemy shooting at a standing player during the no-cmd period after an overshoot cmd at time T:
- target < T (first ~latency + lerp): pose/layers of the record before the jump, yaw blended toward the overshoot.
- T <= target, silence <= ~16 ticks: exactly the overshoot record R.
- after ~16 silent ticks: null-cmd records, foot re-clamped to the eye +- limit (+1.56 deg), LBY already = eye.
- after the next real cmd: a new record; normal clamp if its dt is 1 tick, otherwise another overshoot.

Resolver note: the overshoot record is only "the" record for <= 16 ticks after the simtime jump. If the enemy's
simtime then advances by exactly 1 tick per tick with no choke pattern, those are server null cmds: use the normal
eye +- 58 hypothesis there.
