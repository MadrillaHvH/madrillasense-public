# "Massive fake" anti-aim: research notes (2026-12-01)

Status: research only, nothing implemented. Builds on `riptide_desync_beyond_max_re.md` (server animstate, tickbase-jump
overshoot, null cmds), `server_aa_methods_re.md` §5 (budget, AdjustPlayerTimeBase), `skeet_antiaim_re.md` (body yaw, fake lag).
Marks: confirmed = read in code; inferred = derived; (?) = not verified.

## 1. Where it exists locally

- **Implementation: jago-yaw (Neverlose Lua)**, `CS:GO\nl\scripts\jago-yaw_324.lua`:
  - L900 menu switch "Massive Fake Exploit"; changelog L633 "Fixed massive fake exploit".
  - L1409 `local ticks = cvar.sv_maxusrcmdprocessticks` (client-side copy of the replicated cvar).
  - L1476-1494, each createmove while on, and DT and hide-shots both off:
    ```lua
    side = get_best_side("Freestanding")
    body_yaw:set(false); fakelag:set(false)     -- NL's own desync and fakelag are turned off
    e.send_packet = false                         -- always choke; NL forces the send at its limit
    ticks:int(17)                                 -- raise the client's cvar 16 -> 17 so NL allows 16 choked
    yaw.offset:override(nil)                      -- cmd 0, cmd 1 and the sent cmd: plain backward (at target)
    if e.choked_commands > 1 and e.choked_commands < 17 then
        yaw.offset:override(side and 90 or -90)   -- choked cmds 2..16: yaw +-90 toward the freestand side
    end
    set_values{ side and -15 or 15, ... }         -- small static yaw add
    ```
  - L1500: the cvar goes back to 16 when the feature is off. L1657: body yaw and fakelag come back on when it is off.
  (confirmed: script read)
- **Detection (resolver side): `CS:GO\divinity_ac.lua`**, L1497-1506 config, L6865 `detect_massive_fake`:
  the last 6 records are flagged when choke >= 8 (>= 12 counts as "strong"), |eye - LBY| >= 0.72 * max desync, there is
  a streak of >= 2 such records, and the anim layers are stable. Confidence is smoothed, with hysteresis between 0.75
  and 0.55, and it is damped while moving. Side = sign(eye - LBY), or pose 11 when the LBY delta is small.
  So its picture is: long choke, networked LBY held far from the eye, and the real feet on the LBY side. (confirmed)
- `lua\emberlash gs.lua` (obfuscated) also has `massive_fake_active/side` state and the string "blocked: massive fake"
  (~L47855, L89594-90060). It is a detector too. Not read in depth.
- Not found in the workspace, the other cheat folders or `madrillasense\docs`. The web search turned up nothing specific
  either: it is an NL-scene label, not a documented technique.

## 2. How it works (server truth)

The server runs the animstate once per cmd (riptide Q3, confirmed). Each cmd clamps the foot to eye +- 58*width, then,
while standing, approaches LBY by up to 100 deg/s * dt, with dt = 1 tick normally.

Per packet of up to 17 cmds:
1. The choked cmds 2..16 have eye = base + 90 (say). The foot is dragged to within 58 of +90, and while standing it
   also creeps toward LBY. The LBY timer (1.1 s, |foot - eye| > 35) re-targets LBY to the eye of whatever cmd it fires on,
   which is ~14/17 of the time a +90 cmd. So the **networked LBY sits ~90 deg off the networked eye** most of the time. (inferred from confirmed order)
2. The last cmd (the sent one) has eye = base. Clamp: foot = base + 58, then the approach toward LBY (+90) adds
   +1.56 deg (64 tick).
3. Networked eye = base, real foot ~= base + 58..60. This is the **same server-side delta as skeet's own body yaw**
   (which drags the choked cmds by -/+118, `skeet_antiaim_re.md` "Applying it"). It is not wider.

Why it is called "massive":
- **On other clients it looks bigger than it is.** A client that animates an enemy once per network update with
  dt = choke ticks (the stock game, NL's local fake chams, many resolver animfixes) runs the LBY approach once with
  dt = 16 ticks after the clamp: 58 + 100*0.25 = ~83 deg, capped at LBY (~90). That is the "client mirror" effect in
  riptide Q3. The ~85-90 deg fake is mostly a client-side artefact. (confirmed code fact, inferred link)
- **LBY bait.** The networked LBY is flicked ~90 deg away and held there. Resolvers that trust LBY or "LBY flick"
  logic pick the wrong angle, or apply a ~90 deg hypothesis the server never had.
- **16-tick choke** (by raising the client's cvar) instead of the usual 14: more break-LC while moving and fewer records.
- True >58 deg only happens with a tickbase jump (riptide Q4: standing, gap > 16 ticks, single cmd after the gap).
  Plain 16-choke keeps tickbase in the AdjustPlayerTimeBase window, so it does not cause one. A packet that arrives late
  makes the server run null cmds (budget > 16), and those re-clamp. So jago's version is NOT a true extended desync. (inferred)

Risks on default servers (sv_maxusrcmdprocessticks 16):
- 17 cmds per 17 ticks: the budget reaches 17 > 16 just before the packet, so any jitter means a null cmd runs, then
  the newest cmds of the packet get dropped (budget exhausted) -> rubberband/prediction errors. `rage_hooks.cpp:495`
  already caps our held choke at 14 for this reason. Servers with a higher or 0 `sv_maxusrcmdprocessticks` don't have this problem.
- DT/hide-shots are incompatible (jago turns it off with either on): the tick shift needs choke headroom and the budget.

## 3. madrillasense mapping

What already exists:
- Skeet body yaw = a choke-driven desync: the sent cmd has the real yaw, the choked cmds have yaw -/+118 (up to ~222).
  There is no LBY break. Fake lag limit slider 1..15 (`FL+0x44`). (skeet_antiaim_re.md)
- Lua: `setup_command` with `cmd.allow_send_packet` / `cmd.chokedcommands` (used by desync_fakewalk.lua, peek_lag.lua);
  `ui.set` on the AA yaw offset slider is read by `aa_createmove` in the same tick (it reads the cfg var live).
- C++: `hold_choke` / `max_held_choke = 14` (rage_hooks.cpp:74-110, 495), wrappers for fakelag slots 4 and 6, and the
  exploit state for Lua (`skeetsdk.exploit_state`: choked, charged, defensive).
- Enemy side: rage_aimbot.cpp:~499 already tests the tickbase-jump overshoot hypothesis (gap > 16, standing,
  LBY == eye now, outer variant on the old LBY side).
- Skeet resolver: side comes from the choke only (choked > 1). LBY is only used in detection (|LBY - eye| > 40 for 1.2 s
  turns on correction). It pushes the eye +-120 and re-sims every choked tick (skeet_resolver_re.md §2/§4.2). Because it
  re-sims per tick it does not invent the ~85 deg client artefact. Against massive fake it sees a constant big
  LBY-eye delta, so detection probably fires and it brute-forces sides. The side is a coin flip at the 58 clamp.

What is missing for a jago-style version:
- A yaw override on choked cmds that skeet's AA won't overwrite (Lua `ui.set` on the yaw offset each tick does it).
- Choke 16: skeet's limit maxes at 15 and our hold caps at 14. Going to 16 needs the client cvar raised (Lua `cvar`
  set_int, if skeet's CL_Move limit reads it (?)) or a C++ patch of the limit clamp. Default servers then rubberband (§2).

## 4. Build options

A. **Lua script `massive_fake.lua`** (smallest): hotkey; while on and DT/hide-shots off, body yaw is set to Off,
   fake lag is left on Maximum, choke = min(slider, sv_maxusrcmdprocessticks - 2) (14 on default servers),
   and the yaw offset is ui.set to +-90 on choked cmds 2..N-1 and to base on the rest; the side comes from
   skeet's freestanding body yaw or a hotkey. The UI is restored when it is turned off. No rebuild.
   Trade-off: 14 choke, not 16. Skeet's AA ordering edge cases (shot tick, on-shot AA) still apply.
B. **C++ option in rage_hooks** (`skeetsdk.massive_fake(side, choke)`): set the choked cmd's yaw after aa_createmove
   in the fakelag wrapper, and optionally allow choke 16 when the server's cvar allows it (read the server value,
   never assume). Trade-off: more code, needs a rebuild. Its only real gain over A is 16-tick choke on servers that allow it.

Interaction with our other work:
- DT / tick shift / discharge quick stop: mutually exclusive, as jago does. The shift needs budget and choke headroom,
  and a 14-16 choke delays the discharge until the send. Turn it off while DT is charged/active and on any shot tick
  (let skeet's shot path send).
- Fake lag hooks: the feature IS the choke, so `hold_choke` (fake duck) must win or the feature must be off then.
  Keep the 14 cap on default servers.
- desync_fakewalk.lua: overlaps (both own allow_send_packet). Use one at a time.

## 5. Open questions
- What the user's servers set for sv_maxusrcmdprocessticks (decides 14 vs 16 choke).
- Whether skeet's client chokes beyond 15 when the client cvar is raised (CL_Move limit source not checked).
- How often the server LBY timer actually lands on a side cmd vs the base cmd (inferred ~14/17, not measured).
  Can be checked live with `madrillasense-mcp players` (networked LBY vs eye) while it runs.

## 6. Implemented (option B, 2026-12-01)
- `rage_hooks.cpp`: `ApplyMassiveChoke` runs in FakelagHook (after skeet's fake lag #26). It forces a choke up to
  min(choke, ws->choke_limit = sv_maxusrcmdprocessticks - 1) and clears the 0x200 "send" flag. `AaHook` wraps
  aa_createmove (vtable 0x4346F2E0 slot 4, #28). It zeroes Body yaw (0x434685B8) for that call and turns choked
  cmds 2.. by side * offset. The sent cmd and cmds 0/1 keep the AA yaw.
- It skips: DT/hide shots on (ws->exploit_mode or E+0xF4), shot ticks (ws flag 0x1000 or IN_ATTACK while able to fire),
  the fake duck hold, non-walk movetypes, choke_limit < 3.
- Native `skeetsdk.massive_fake(side, choke, offset)` is one-shot per tick. UI: `lua/massive_fake.lua`
  (AA > Other: hotkey, invert, choke, offset, indicator).
- Not handled: skeet's micro-move (aa_micromove_roll, slot 2) still runs when Body yaw is set in the menu.
  Its ~1 u/s standing movement makes the server update LBY as if moving, which weakens the LBY bait
  (the desync itself is unaffected). Set Body yaw to Off in the menu while using it if that matters.
