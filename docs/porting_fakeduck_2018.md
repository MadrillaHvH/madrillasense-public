# Porting the fake duck to a 2018 CS:GO build

What we built for the final build (1.38.8.1) and what has to change to run it on a 2018 client / server.
Sources: `primordial_anti_fakeduck.md` (sections 2–5), `skeet_antiaim_re.md` ("Fake duck (complete)",
"AA after a choked shot"), `skeet_prediction_re.md` ("Animstate Update hook", "Final sendpacket after fake lag"),
`lua/anti_fakeduck_bypass.lua`, `skeet/rage_hooks.cpp`.

Facts marked **(verify)** were not checked against a 2018 binary.

---

## 1. What the current fake duck is made of

| Piece | Where | Depends on |
|---|---|---|
| Fake duck loop (primordial 1:1): start at duck speed 8 on a fresh packet, release on choked 0–6, duck on 7–14, send at 14, hold duck while waiting / during the duck cooldown | Lua `step()` | `m_flDuckAmount`, `m_flDuckSpeed`, `m_fFlags`, `m_MoveType`, `m_flLastDuckTime`, `sv_timebetweenducks`, choked count, `IN_DUCK` / `IN_JUMP` |
| Choke control | Lua `cmd.allow_send_packet` + C++ hold | the cheat's sendpacket path |
| Hold on shot (the cheat's ragebot / fake lag sends on a shot) | C++ `ApplyHold` after rage slot 4, fake lag slots 4 and 6 | skeet dump addresses |
| Per-command shoot position (primordial `local_build_cmd_bones`) | C++ `RebuildShootPosition` + shadow animstate | animstate / layer / pose offsets, Update wrapper, skeet `pred_compute_shoot_pos` |
| Shot-angle record clear (no twist after a held shot) | C++ `RageShotHook` (rage slot 6) | skeet `g_shot_angles_rec` |
| Shot timing (manual click queued to choked 7, grenade hold, revolver exempt) | Lua `shot_timing()` | `aim_fire`, `m_flNextAttack`, weapon props |
| Duck peek / fakelag lite (stand up only when hittable, predicted) | Lua | `client.trace_bullet`, hitbox positions, velocities, C++ probe |
| IN_BULLRUSH (infinite duck) | Lua `cmd.in_bullrush` | the server honouring it |
| Standing camera | Lua `override_view` | — |

The Lua parts use only the gamesense Lua API and netvar names, so they are portable if your 2018 cheat has a
comparable API. The C++ parts are tied to the final-build skeet dump (fixed addresses `0x433xxxxx`) and to final-build
`client.dll` offsets. Those are what has to be re-found.

---

## 2. The big difference in 2018: duck speed and IN_BULLRUSH

On the final build with the HvH.gg plugin, every duck release / press costs ~2 duck speed (measured live on primordial:
8 → 6.05 on release, → 4.4 on press, recovery ~3 / s), and the server strips IN_BULLRUSH. That is what limits the fake
duck to one shallow cycle a second.

The fake duck was born in the 2018 era because IN_BULLRUSH skipped that penalty ("infinite duck"). **(verify)** on the
exact build and server you target:

1. Is IN_BULLRUSH honoured by the game's duck code on that build? Test: send IN_BULLRUSH every command while cycling and
   watch `m_flDuckSpeed` (the debug file does this). Stays at 8 across cycles → honoured.
2. Does the server run a plugin that strips it (`hvh_restrict_fake_duck` or similar)? Same test: if the client predicts
   8 but the value gets corrected down after each packet, the server strips it (primordial's detector,
   `g_anti_fakeduck_active`, flags exactly that).
3. What are `sv_timebetweenducks` and `sv_maxusrcmdprocessticks` on that server? The loop needs choke 14
   (`sv_maxusrcmdprocessticks` >= 16; it shrinks to `max - 2` automatically) and the cooldown rule needs the cvar to exist.

If IN_BULLRUSH works there, the full fake duck works and most of the bypass machinery (duck speed waiting, lite mode)
becomes optional: set IN_BULLRUSH to On, keep the primordial loop, and duck speed stays at 8.

---

## 3. Porting the Lua parts

If the 2018 cheat is gamesense with Lua: **(verify)** that its API has `setup_command` with `cmd.chokedcommands`,
`cmd.allow_send_packet`, `cmd.in_duck`, `cmd.in_jump`, `cmd.in_attack`, `cmd.in_bullrush`, plus `override_view`,
`aim_fire` / `aim_hit` / `aim_miss`, `client.trace_bullet`, `entity.hitbox_position`, `writefile`. Early gamesense Lua was
smaller. Anything missing has to move to C++.

If it's another cheat, port `step()` 1:1 into its CreateMove, **before engine prediction** (gamesense's `setup_command`
runs pre-prediction; the loop reads duck amount / speed as they were before this command, like primordial's `pre`
snapshot):

```
n = min(14, sv_maxusrcmdprocessticks - 2)
if running and choked == 0: running = false
if not running and !user_ducking and duck_speed == 8 and on_ground and walking and !jump [and hittable_from_standing]:
    running = true; force_duck = false
if running and last_duck_time + sv_timebetweenducks > curtime: force_duck = true
if not running: if duck_speed < 8 [or duck_peek]: IN_DUCK
else:
    sendpacket = choked >= n
    IN_DUCK = choked >= 7 or force_duck            # lite: or "ragebot fired this cycle"
    IN_BULLRUSH if the server honours it
```

Netvar names are stable across builds; look them up by name (never hardcode `0x2FBC` / `0x2FC0` / `0x104`).
`m_flLastDuckTime`: **(verify)** that the 2018 `DT_CSPlayer` has it; if not, find the float primordial reads at
player `+0x3058` on the final build by xref in the 2018 `CCSGameMovement::Duck`.

---

## 4. Porting the C++ parts

### 4.1 Hold on shot

Problem it solves: the cheat's ragebot / fake lag forces a send on the shot tick, so a mid-cycle shot shows you standing.

For any cheat: find every writer of bSendPacket that runs **after** your fake duck code in the same command (ragebot
"send on shot", fake lag "on shot" trigger, exploit / double tap code), and re-force `sendpacket = false` after the last
one while a cycle is running and `choked < n`. On the final skeet that was rage slot 4, fake lag slots 4 and 6
(`skeet_prediction_re.md`, "Final sendpacket after fake lag"). The most robust version is a wrapper around the cheat's
CreateMove hook that forces the final bSendPacket (BL in the engine's `CL_Move`) to 0.

Arm it per command (command number + context pointer) so it can never stay stuck: a stuck hold chokes forever and the
server drops commands (rubberbanding).

### 4.2 Per-command shoot position

Problem it solves: while choking, the local animstate is only advanced on sent packets (skeet) but the server advances it
every command; mid-duck the eye is clamped to the head bone (`CCSGOPlayerAnimState::ModifyEyePosition`), so the eye the
ragebot aims from is > 0.5 u off the server's → "prediction error" misses.

Recipe (primordial `local_build_cmd_bones` 0x40485BE0):
1. Keep a shadow copy of animstate + anim layers + pose parameters, synced from the real ones on the first command of
   each packet.
2. Each command: swap the shadow in, set `animstate.last_update_time = curtime - interval`, call
   `CCSGOPlayerAnimState::Update(yaw, pitch)` with this command's view angles, build bones (mask 0x300), apply
   `ModifyEyePosition` against the head bone → the shoot position; copy the advanced state back to the shadow; restore
   the real state; invalidate the bone cache.
3. Don't let anti-aim pitch override the head pose for this (skeet poses the head with the AA pitch unless a shot was
   recent; we set its AA pitch combo to Off around the call).

What changes in 2018 — re-find all of these in the 2018 `client.dll` **(verify every value)**:

| Final build (1.38.8.1) | What it is | 2018 |
|---|---|---|
| player `+0x9960` | animstate pointer | different (classic value `+0x3900` / `+0x3914` era) |
| animstate size `0x348` | struct size | different |
| animstate `+0x6C` / `+0x70` | last update time / frame | different |
| player `+0x29A0` (13 × 0x38) | anim layers | different |
| player `+0x2778` (24 floats) | pose parameters | different |
| player `+0x2928` / `+0x2690` | last bone setup time / model bone counter | different |
| `client+0x43E9E0`, `55 8B EC 83 E4 F8 83 EC 18 56 57 8B F9 F3 0F 11 54 24` | `CCSGOPlayerAnimState::Update` (vectorcall: ecx, xmm1 yaw, xmm2 pitch, stack bForce) | different address, likely different signature |
| `0x433A0F80`, `0x433B5BC4`, `0x43467F60`, `0x43467B24` | skeet's Update wrapper, shoot position, AA pitch combo, bone-cache flag | only exist in this skeet dump |

Find Update in 2018 via its string-free shape: the function `C_CSPlayer::UpdateClientSideAnimation` calls; the animstate
pointer offset from `C_CSPlayer`'s ctor / `CreateAnimState`; layers / poses via `m_AnimOverlay` and `m_flPoseParameter`
netvar/datamap. If your cheat has no "shoot position" helper, build the eye yourself: `origin + m_vecViewOffset`, then
the ModifyEyePosition clamp (`head_z = head_bone.z + 1.7`; if `eye_z > head_z`:
`t = clamp((|eye_z - head_z| - 4) / 6, 0, 1)`, `eye_z += (head_z - eye_z) * (3t² - 2t³)`, applied when the animstate is
landing, its duck amount != 0, or you're in the air).

### 4.3 Shot-angle record (twist after a held shot)

Skeet-specific: skeet stores the shot's angles and animates every command until the next send with them. Other cheats
may do the same ("on-shot" pose). Symptom: the model twists toward the enemy for the rest of the cycle after a shot. Fix:
clear that record on held commands right after it's written. Check your cheat for an equivalent.

### 4.4 Ragebot behaviour during the cycle

Primordial's ragebot fires on any choked tick it can hit from that command's eye and never sends on a shot (its fake
lag holds the choke). Skeet's own Duck peek assist instead fires only on the send tick and rewrites the shot into the
highest-eye earlier command. Either works; what matters is that (a) the shot command is choked, (b) the eye used to aim
matches the server's for that command (4.2).

---

## 5. Order of work

1. Confirm the 2018 server rules (section 2). If IN_BULLRUSH works, you mostly need the loop + hold on shot.
2. Port the loop (section 3) and verify with a debug log: per packet the choked count reaches n, duck amount at the send
   is ~0.75+, duck speed behaves as expected.
3. Add the hold on shot (4.1). Verify: every shot logged "packet sent at choke n/n".
4. Add the per-command shoot position (4.2). Verify: no "prediction error" misses on mid-cycle shots.
5. Optional: shot-angle record fix (4.3), shot timing for manual shots, duck peek / lite mode, standing camera.

Verification tools we used and that carry over: the Lua debug file (`anti_fakeduck_debug.txt`), and the read-only memory
sampler (`ReadProcessMemory` once per command; local player via the `dwLocalPlayer` pattern, choked via
`dwClientState + m_nChokedCommands` — **(verify)** both patterns / offsets on 2018 `client.dll` / `engine.dll`).

## 6. Things that would surprise you

- `f32(x) or -1` in Lua/Python treats 0.0 as false — duck amount 0 (standing) is a valid value.
- An earlier gamesense-style registration that keeps an old `skeetsdk` table around silently drops new natives; always
  check the native exists and log it.
- The cheat's own strip detector (or ours) can switch IN_BULLRUSH off on a false positive; test with it forced on.
- Lag (fake lag) plugins like "Air Stuck Exploit Fix" / anti-DT plugins don't affect the duck, but a low
  `sv_maxusrcmdprocessticks` does: every command past the limit is dropped and you rubberband.
