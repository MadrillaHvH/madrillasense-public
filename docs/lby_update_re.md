# Server LBY update per cmd while standing (server.dll 1.38.8.1): RE notes

Status: done. Static analysis only.

## Summary: standing per-cmd pseudocode (server, one Update per usercmd)

```
dt = max(curtime - last_update_time, 0); last_update_time = curtime            // 1 tick for consecutive cmds
eye = AngleNormalize(m_angEyeAngles.y); foot = clamp(foot, -360, 360); d = AngleDiff(eye, foot)
w = 1 (speed 0); if d > aimYawMax*w: foot = eye - |aimYawMax*w| elif d < aimYawMin*w: foot = eye + |aimYawMin*w|; foot = Normalize180(foot)   // aimYaw* = previous Update's values, default +-58
if speed2D_smoothed <= 0.1 and |velZ| <= 100:  foot = ApproachAngle(LBY, foot, dt*100)   // 65536-step quantized, result in [0,360)
    if curtime > lby_timer and |AngleDiff(foot, eye)| > 35: lby_timer = curtime + 1.1; LBY(netvar) = eye   // foot AFTER the approach
```
Moving instead: `foot = ApproachAngle(eye, foot, (walkToRun*20+30)*dt); lby_timer = curtime + 0.22; LBY = eye` every cmd.

## Setup

- ida-pro-mcp only has skeet.bin open (`skeet\Binary\skeet.bin.i64`, base 0x0), so I did not use it. Another agent is on it.
- Copied `csgo\bin\server.dll` to the scratchpad `serverdll\` folder and analysed the copy with headless IDA 9.4
  (`idat.exe -A -S dump.py`). Scripts and dumps live in the scratchpad `scripts\` folder.
- Version: `csgo\steam.inf` says PatchVersion=1.38.8.1, Oct 12 2023 (confirmed). The PE has no version resource.
  Image base 0x10000000 (confirmed, `get_imagebase`). SetUpVelocity is at 0x104B4C10 and the approach call at 0x104B53BC,
  same as the riptide doc (confirmed).

Fields (animstate `this`, server): +0x50 player, +0x5C last update time, +0x64 dt, +0x68 eye yaw, +0x6C eye pitch,
+0x70 foot yaw, +0x74 foot yaw last, +0x94 duck amount, +0xB8 smoothed velocity (vec3), +0xDC speed (clamped 260),
+0xE0 vel z, +0xE8 speed/(maxspeed*0.52), +0xEC speed/(maxspeed*0.34), +0xFC LBY timer, +0x114 walk-to-run,
+0x2B0/+0x2B4 aim yaw min/max. Player: +0x2C5C m_flLowerBodyYawTarget, +0x2CD4/+0x2CD8 m_angEyeAngles pitch/yaw.
curtime = `[dword_10A968E0]+0x10` (gpGlobals->curtime).

## Q4. dt, and where eye yaw comes from (Update 0x104B04B0)

- `+0x64 dt = fmaxf(curtime - [+0x5C], 0)` (decompile line 47). At the end of Update, `[+0x5C] = curtime` (line 169). No cap
  and no same-tick early return. (confirmed)
- Update is called from CCSPlayer::PostThink at `0x1046AFBE` with xmm1 = [player+0x2CD8] (eye yaw) and
  xmm2 = [player+0x2CD4] (eye pitch). `0x1046AF0D/0x1046AF1B` copy EyeAngles into m_angEyeAngles just before the call. (confirmed)
- Eye yaw: `+0x68 = AngleNormalize(yaw)` (call `0x1069EE50`). Eye pitch: `+0x6C = Normalize(pitch + [player+0x2D00])`.
  +0x2D00 is a networked float copied from a vfunc (+0x790) just before the call. It is most likely m_flThirdpersonRecoil.
  It only affects pitch, not yaw. (yaw/pitch split: confirmed; the field name: likely)
- PostThink runs once per usercmd (riptide doc, confirmed there). curtime = that cmd's tickbase time, so consecutive cmds
  give dt = 1 tick (0.015625 s at 64 tick). (confirmed)
- Call order in Update: SetUpVelocity `0x104B4C10`, then SetUpAimMatrix `0x104B4470` and the layer functions,
  then SetAbsAngles(0, foot, 0) `0x101FDCD0`. (confirmed)
  - So the foot clamp uses the aim yaw min/max written by the PREVIOUS Update's SetUpAimMatrix. With a fixed weapon
    and stance those values do not change (default +-58). (confirmed order; default value from the riptide doc)

## Q1. Order inside SetUpVelocity 0x104B4C10 (all confirmed from disasm)

Before the clamp (`0x104B4C4E`..`0x104B4E26`):
- velZ: `+0xE0 = absVel.z` (`0x104B4C66`).
- Smoothed velocity: `+0xB8 = Approach((absVel.x, absVel.y, 0), +0xB8, dt * 2000)` (sub_104B6BE0; the 2000 is at
  `0x1098A38C`, used at `0x104B4CB7`).
- `speed = min(|+0xB8|, 260)` (260 at `0x1098A2E8`), stored at `+0xDC` (`0x104B4E26`). Z is zeroed, so this is a 2D speed.
- Then the move/stop timers, the ADJUST_STOPPEDMOVING (980) layer start and layer 3 cleanup. None of these touch the foot yaw or LBY.

(a) The clamp (`0x104B51CD`..`0x104B5375`):
- `foot_last(+0x74) = foot`; `foot = clamp(foot, -360 (0x1098A66C), 360 (0x1098A314))`.
- `d = fmod(eye - foot, 360)`, wrapped by +-360 on one side (acts as AngleDiff(eye, foot)).
- `w = ((walkToRun * -0.3 (0x1098A52C)) - 0.2 (0x109898FC)) * clamp(+0xE8, 0, 1) + 1.0` (`0x104B5273..0x104B52A1`).
  If duck > 0: `w += clamp(+0xEC,0,1) * duck * (0.5 - w)`.
  - Standing still: +0xE8 = 0 and +0xEC = 0, so **w = 1.0 exactly, crouched or not**.
  - At speed <= 0.1, w >= 1 - 0.5*0.1/(0.52*maxspeed), which is about 0.9996. Effectively 1.
- `maxY = [+0x2B4]*w`, `minY = [+0x2B0]*w` (`0x104B52DD..0x104B52F9`).
  - `if d > maxY: foot = eye - |maxY|` (`0x104B52FD..0x104B530C`).
  - `else if minY > d: foot = eye + |minY|` (`0x104B5313..0x104B531F`).
  - Comparisons are strict.
- `foot = fmod(foot, 360)`, then -360 if > 180 and +360 if < -180 (`0x104B5324..0x104B5375`).

Standing check (`0x104B5366..0x104B539A`):
- `if speed(+0xDC) > 0.1 (0x109898B0) -> moving branch (0x104B54D0)`.
- `if |velZ(+0xE0)| > 100 (0x1098A250) -> moving branch`.
- Otherwise standing. Nothing else happens between the clamp and the approach.

(b) Standing approach (`0x104B53A0..0x104B53C6`):
- `xmm0 = [player+0x2C5C]` (LBY, target), `xmm1 = foot` (after the clamp), `xmm2 = dt * 100.0`.
  It reuses the same 100.0 constant at `0x1098A250` (`mulss xmm2, xmm1` at `0x104B53AD`).
  `call 0x1016C830` (ApproachAngle) at `0x104B53BC`, result stored to +0x70 at `0x104B53C6`.
- So yes: it approaches the **LBY**, at a rate of **100 deg/s**: 1.5625 deg per cmd at 64 tick, 0.78125 at 128 tick.
- ApproachAngle `0x1016C830`:
  ```
  t = u16(int(target*182.04445)) * 0.0054931641;   c = u16(int(cur*182.04445)) * 0.0054931641   // anglemod, [0,360)
  delta = t - c wrapped to [-180,180]; rate = |rate|
  if delta > rate: return c + rate; if delta < -rate: return c - rate; return t
  ```
  - The result is quantized to 360/65536 steps and lies in [0, 360+rate).
  - If the LBY is within reach, foot becomes the quantized LBY exactly.
  - `int()` truncates toward zero and the u16 cast wraps negatives, so negative angles map to [0,360).
  - For a bit-exact simulation, copy this quantization. (confirmed)

(c) LBY update (`0x104B53C1..0x104B54CB`). It runs right after (b). Nothing runs between them: store foot, then read curtime.
- `if curtime > [+0xFC]` (strict, `comiss` + `jbe` at `0x104B53D6/0x104B53E3`).
- Then `diff = AngleDiff(foot_after_approach, eye)` (fmod(foot - eye, 360) plus a one-sided wrap; correct for these ranges).
- `if |diff| > 35.0` (strict; 35.0 at `0x1098A1B0`, `0x104B5448`):
  - `[+0xFC] = curtime + 1.1` (1.1f = 1.10000002 at `0x10989AC4`, `0x104B545B`).
  - `if bits(LBY) != bits(eye): LBY = eye`, with NetworkStateChanged (`sub_10143820`) or the edict change flag.
  - The value assigned is the eye yaw at +0x68, i.e. AngleNormalize(m_angEyeAngles.y).
- The foot value compared is the one AFTER (b). (confirmed: xmm0 from the call is reused at `0x104B53CB` / `0x104B53E9`)
- The timer only changes when both conditions hold. When curtime <= timer, nothing happens and the timer is not touched.
- After (c): the layer-3 979 balance-adjust trigger (`speed <= 1.0`, on ground, `|AngleDiff(foot, foot_last)|/dt > 120`).
  Then move yaw and the pose params. These do not change foot or LBY. (confirmed)

## Q2. Standing condition and the moving branch

- Standing = `speed2D_smoothed(+0xDC) <= 0.1 && |velZ| <= 100`. There is **no on-ground test** in this condition.
  The ground flag (+0xF8) is only used by the layer-3 / 980 triggers. (confirmed)
- speed2D is the length of the smoothed 2D velocity (`Approach(absVel.xy, prev, dt*2000)`).
  - 2000*dt is 31.25 u/s per tick at 64 tick, so at small speeds it follows the real abs velocity within the same cmd.
  - Any cmd whose post-move 2D abs velocity is > 0.1 u/s counts as **moving**. A ~1 u/s micro-movement is moving. (confirmed)
  - Whether forwardmove 1.01 actually leaves the abs velocity above 0.1 u/s after friction and accel is decided by
    CGameMovement, which I did not check. It is commonly about 1.1 u/s. (?)
- Moving branch (`0x104B54D0..0x104B55F2`):
  - `foot = ApproachAngle(eye, foot, |(walkToRun*20 (0x1098A164) + 30 (0x1098A190)) * dt|)`. It is inlined with the same
    182.04445 / 0.0054931641 quantization.
  - `[+0xFC] = curtime + 0.22` (0.22f at `0x10989918`, `0x104B5597`).
  - `LBY = eye` (if the bits differ), on **every** moving cmd. There is no 35-degree test and no timer test. (confirmed)
- Consequence for micro-movement (derived): each moving cmd sets LBY = eye and the timer to curtime + 0.22.
  On the first standing cmd after that, the LBY flick can only happen once curtime > timer.

## Q3. Netvar write

- The LBY is written straight into the player's `m_flLowerBodyYawTarget` (player+0x2C5C) inside SetUpVelocity
  (`0x104B54A8` / `0x104B54C9`, moving branch `0x104B55F2`).
  - Before the write it sets the network change flag: `byte [edx-0x2C04]` (edict full-check), `or [ecx+0x5C],1`,
    or `sub_10143820(0x2C5C)`.
  - The animstate has no separate copy: the standing approach reads the netvar directly (`0x104B53B8`).
- So the networked LBY equals the value after the last cmd processed before the snapshot.
  Within one tick each cmd sees the LBY written by the previous cmd. (confirmed)
