# Persistence (Neverlose Lua) feature specs

Source: `C:\Users\user\Downloads\Persistence_opensource.lua` (decompiled, CFF-obfuscated).
Most `capture_N[3][capture_N[2]] = <int>` / `error"invalid instruction position"` / `while true do value[x]=nil end`
blocks are opaque-predicate junk (state ints never match) and are ignored below.

## Global event wiring (module dispatcher, ~line 22070-23900)

| Event (NL `events.*`) | Calls |
|---|---|
| `createmove` | `hs_priority:setup`, `predict:setup`, `jumpscout:setup`, `force_shot:setup` (in this order, after `rage_tweaker:setup`), then later `hs_priority:enforce` (after `aa_pipeline`), `no_fall_damage:createmove` |
| `render` | `discord_rpc:update`, `shaders:render`, `smooth_scope:render`, `custom_scope:render` |
| `shutdown` | `discord_rpc:shutdown`, `hs_priority/jumpscout/force_shot/predict/smooth_scope/custom_scope:shutdown` |

So every "setup" is actually a per-createmove tick function.

---

## 1. persistence/features/rage/force_shot  (lines 40567-41600; menu 160788-161155)

### Menu (`rage.force_shot`, feature w/ gear)
- `Force Shot` switch. Tooltip: "Forces a shot when currently held weapon's accuracy is at its maximum".
- `Weapon Group` combo: `SSG-08, AWP, AutoSnipers, R8 Revolver, Desert Eagle, Pistols, Other` (UI-only selector; each group's sliders are shown when selected).
- `Disable FC On` multiselect: same list minus SSG-08 (built as `{unpack(names, 2)}`) (?) — groups in it are skipped.
- Per group key `k` in `ssg08, awp, autosnipers, r8, deagle, pistols, other`:
  - `fs_<k>_hc` "Hit Chance" slider 0..100, default 0, step 1. Desc: "Hit Chance value to set when the accuracy threshold is reached. PROTIP: Makes sense at 10-40%".
  - `fs_<k>_accuracy` "Accuracy" slider 80..100, default 95, step 1, display `%.2f` of v*0.01 (so 0.95). Desc "Required accuracy threshold for Force Shot".

### Callbacks
`createmove` -> `setup()`: if switch on -> `update()`, else `restore_jump_hc()` or `shutdown()`. `shutdown` event -> `shutdown()`.
`disable_on` change and config `after_apply` -> `sync_disabled()` (rebuilds `disabled_groups[key]=true`).

### Algorithm (`update`, per tick)
1. `lp = entity.get_local_player()`, `wpn = lp:get_player_weapon()`.
2. `hc_ref = rage_weapons:hc_ref(wpn)` = `ui.find("Aimbot","Ragebot","Selection", <tab>, "Hit Chance")` where tab is NL weapon tab name from def-index map (40 SSG-08, 9 AWP, 11/38 AutoSnipers, 64 R8, 1 Deagle, 2/3/4/30/32/36/61/63 Pistols, rifles/SMGs/etc.).
3. `group` = `{40=ssg08, 9=awp, 11/38=autosnipers, 64=r8, 1=deagle}[defidx]`, else `pistols` if rage tab == "Pistols", else `other`.
4. `acc_t = calc_accuracy(lp, wpn)`:
   - `cur = wpn:get_inaccuracy()` (NL weapon method; includes spread? no — inaccuracy only).
   - `best = min_inaccuracy(lp, wpn)`: `crouch = lp.m_flDuckAmount > 0.5`; `scoped = lp.m_bIsScoped or wpn.m_zoomLevel > 0`; field = `inaccuracy_crouch`/`inaccuracy_stand` + `_alt` if scoped, from `wpn:get_weapon_info()`. If missing/<=0, falls back to the minimum positive of the four fields. Cached per `defidx*4 + crouch*2 + scoped`.
   - `acc_t = min(1, best / max(cur, best))`  (1.0 = at the weapon's floor inaccuracy).
5. If `hc_ref`, lp alive, group not disabled, `rage_weapons:can_shoot(lp, wpn)` (not `m_bInReload`, clip>0, `m_nTickBase*tickinterval >= max(m_flNextAttack, m_flNextPrimaryAttack)`), and `acc_t >= fs_<g>_accuracy*0.01`:
   - if a different ref was overridden earlier, `active_ref:override()` (clear) first;
   - `hc_ref:override(fs_<g>_hc)` (skip if same ref+value already active). `active=true`.
6. Else: `restore_jump_hc()` (if jumpscout is active and owns SSG HC, re-apply `ragebot.ssg_hc:override(jumpscout_hc)` and return) else `shutdown(keep_acc)` -> `active_ref:override()` (nil = remove override).
- `acc_t` is also shown in an indicator (line 121163): fill = `clamp(acc_t / max(0.01, accuracy_slider*0.01), 0, 1)`.

### Game state
Reads `m_flDuckAmount, m_bIsScoped, m_zoomLevel, m_iItemDefinitionIndex, m_bInReload, m_iClip1, m_nTickBase, m_flNextAttack, m_flNextPrimaryAttack`, weapon-info inaccuracy fields, `weapon:get_inaccuracy()`. Writes only the NL ragebot HC override.

### Verdict
Sound and simple: "drop hitchance to X% once the weapon has settled to its min inaccuracy". Since at min inaccuracy the real hit-probability is what it is, lowering HC just lets ragebot fire immediately instead of waiting for a hitchance it may never reach at range. Useful for scout/AWP. Note it doesn't account for movement inaccuracy explicitly — `get_inaccuracy()` already includes it, so `acc_t` drops when moving; fine.

### Skeet mapping
- `hc_ref:override(v)` -> `ui.set(ui.reference("RAGE","Aimbot","Minimum hit chance"), v)` with save/restore (skeet has one HC per config unless using weapon-config lua).
- `weapon:get_inaccuracy()` -> no direct skeet API; use `csgo_weapons` + C++ / madrillasense native (`C_WeaponCSBase::GetInaccuracy` vfunc). Weapon-info fields: `csgo_weapons[idx].inaccuracy_stand` etc.

---

## 2. persistence/features/rage/predict  (lines 48214-48895; menu 161370)

### Menu
- `Predict *` single switch (`rage.predict`), no sub-options. Tooltip: "Allow to ignore lagcompensation break and predict Airlag or Defensive DT. PROTIP: It does not work for 'fakelag' predict since 'fakelag' is not a lagcompensation break. Dont work on every server".
- (The "Predicted Ticks 8..12 def 12" slider at line 149252 belongs to the AA airlag page, and "Skip Unsafe Prediction" to the rage "frame/resolving" tweaks — NOT this module.)

### Callbacks
- Switch `set_callback` -> `set_latency(on)` then `process_lagcomp(on and 0 or 1)`.
- `createmove` -> `setup()` = `set_latency(values.predict)` each tick.
- `shutdown` -> `shutdown()`.

### Algorithm — it is just the `cl_lagcompensation 0` toggle automated
State: `in_process, pending_target, active_token, ping_locked, return_team`.
- `set_latency(on)`: on -> `ui.find(... "Fake Latency"):override(0)` (fake ping is useless/harmful without lagcomp); off -> `:override()` (restore).
- `net_settings(target)`: runs `console_exec` for each of
  - target 0 (`net_enabled`): `rate 786432, cl_cmdrate 128, cl_updaterate 128, cl_interp 0, cl_interp_ratio 1, cl_interpolate 1, cl_predict 1, cl_predictweapons 1`
  - target 1 (`net_default`): `rate 196608, cl_cmdrate 64, cl_updaterate 64, cl_interp 0.031, cl_interp_ratio 2, cl_interpolate 1, cl_predict 1, cl_predictweapons 1`
  - then `cl_lagcompensation <target>`.
- `process_lagcomp(target)`:
  1. if `in_process` -> `pending_target = target`, return. If `cl_lagcompensation:int() == target` return.
  2. Not in game / no local player / team not 2|3 -> just `net_settings(target)` (cvar can be changed freely when not on a team).
  3. Else: `return_team = m_iTeamNum`, `in_process=true`, `active_token++`, `console_exec("jointeam 1")` (go spectator — the server only accepts a cl_lagcompensation change while spectating/unassigned).
  4. `utils.execute_after(0.35, step2)`: (token must match) if local `m_iTeamNum == 1` -> `net_settings(pending_target or target)`; then `execute_after(0.2, step3)`; if not yet spectator, retry after 0.35 s (?).
  5. step3: if team already == return_team -> `finish_process`; else `console_exec("jointeam <return_team> 1")` and re-check (execute_after) until rejoined, then `finish_process` (which replays a queued `pending_target` if it differs).
- `shutdown`: `active_token++` (cancels timers), if mid-process rejoin `return_team`, restore fake latency, and if `cl_lagcompensation != 1` -> `net_settings(1)`.

### Game state
Cvars: `cl_lagcompensation, rate, cl_cmdrate, cl_updaterate, cl_interp, cl_interp_ratio, cl_interpolate, cl_predict, cl_predictweapons`; `m_iTeamNum`; console `jointeam`. NL UI ref Misc "Fake Latency".

### Verdict
Nothing is predicted by the script itself. It relies on **Neverlose's ragebot behaviour when `cl_lagcompensation 0`**: with server lag compensation off for your shots, the server tests hits against the *current* server position, so NL switches to extrapolating targets forward (and LC-break teleports — airlag / defensive DT — no longer matter because there's no backtrack record to break). The script's value = automating the spectate -> set cvar -> rejoin dance + 128 tick / interp 0 net settings + killing fake ping. Real effect in HvH on servers that allow it, but:
- costs a team switch (on valve/most community servers: dies, loses spot, blocked by `mp_*` team limits / autobalance; "Dont work on every server");
- without lagcomp every shot needs a ping-compensated extrapolation; against non-LC-breaking targets it's strictly worse than backtrack.
So: legit trick, thin wrapper. For skeet: skeet's ragebot doesn't have an "lagcomp off" extrapolation mode natively (?) — the toggle would only help if madrillasense's C++ aimbot extrapolates targets by `latency` ticks when `cl_lagcompensation == 0`. Lua port is trivial: `client.exec("jointeam 1")`, `client.delay_call(0.35, ...)`, `cvar.cl_lagcompensation:set_int(0)` etc.

---

## 3. persistence/features/rage/hs_priority  (lines 41602-41808; menu 160774)

### Menu
- `Hide Shots Priority` switch (`rage.hs_priority`, no options). Tooltip: "Disables Double Tap only while Hide Shots is active".

### Callbacks
- `createmove` -> `setup()` (early, before AA) and `enforce()` (after `aa_pipeline`, so it wins over anything else that touched DT this tick). `shutdown` -> `shutdown()`.

### Algorithm
- `dt = ui.find("Aimbot","Ragebot","Main","Double Tap")`, `hs = ui.find(..."Hide Shots")` (refs `ragebot.dt`, `ragebot.on_shot`).
- `setup`: `want = values.hs_priority and hs:get()`. If `want` and not `active` -> `dt:override(false)`; if not `want` and `active` -> `dt:override()` (release). `active = want`.
- `enforce`: if `active` and `dt:get_override() ~= false` -> `dt:override(false)` (re-assert, in case another feature reset it).
- `shutdown`: if active -> `dt:override()`, `active=false`.

### Verdict
Trivial but correct: when both DT and HS keybinds are on, NL would run DT; this makes HS win. Useful only as a convenience bind policy. Skeet: `ui.set(dt_ref, false)` while `ui.get(onshot_hotkey)`, with restore; skeet already lets hide-shots and DT coexist with DT priority, so same semantics.

---

## 4. persistence/features/rage/jumpscout  (lines 41810-43165; menu 160499-160622)

### Menu (`rage.jumpscout` feature "Jumpscout")
- switch `jumpscout`.
- `Enable from` slider 0..1500, default 1000, step 1, shown as `<v>un` (units) -> `jumpscout_range`.
- `Air Hitchance` slider 20..65, default 59 -> `jumpscout_hc`.
- `Disable On Exploit` switch (default off) -> `jumpscout_exploits`: "Pause Jump Scout while Air Lag or Teleporter is enabled."
- `Stop on Land` switch (default off) -> `jumpscout_stop_jump`: "Stops the jump attempt after a failed jumpscout".

### NL refs used
- `autostop_ref = ui.find("Aimbot","Ragebot","Accuracy","SSG-08","Auto Stop","Options")`
- movement refs (locked during the shot): `Miscellaneous/Main/Movement/{Strafe Assist, Air Strafe, Bunny Hop, Air Duck, Quick Stop}`
- `ragebot.ssg_hc` (SSG HC), `ragebot.ssg_min_damage`.

### Callbacks
`createmove` -> `setup(cmd)`: enabled ? `update(cmd)` : `shutdown()`. `shutdown` event -> `shutdown()`.

### Helpers
- `on_ground(p) = band(p.m_fFlags, 1) == 1`
- `at_apex(p) = sv_gravity > 0 and |m_vecVelocity.z| <= sv_gravity * tickinterval` (i.e. vertical speed within one tick of gravity -> top of jump).
- `target_ok(lp)`: `t = entity.get_threat()`; must be alive, not dormant, and `|t.origin - lp.origin| < jumpscout_range` (3D). `md = ssg_min_damage:get()`; `dmg_ok(d) = d and (d >= md or d >= t.m_iHealth)`.
  1. `d = utils.trace_bullet(lp, lp:get_eye_position(), t:get_hitbox_position(0), lp)` (head). ok -> true.
  2. if `t.m_iHealth >= 93 and md >= 93` -> false (body can't kill/meet md).
  3. body point = mid of hitboxes 2 and 4 (pelvis/chest? NL indices) or `origin + (0,0,42)` fallback; trace and `dmg_ok`.
- `air_stop(lp, cmd)`: `v = m_vecVelocity`; if `v:length2d() <= 2` -> `cmd.forwardmove = 0` else `cmd.move_yaw = deg(atan2(-v.y, -v.x))`, `cmd.forwardmove = 450`; always `cmd.sidemove = 0`. (Full counter-strafe opposite to horizontal velocity.)
- `set_autostop(on)`: on -> `autostop_ref:override({})` (empties the SSG Auto Stop options so NL's own stop doesn't fight it) (?: table literal shown empty in decompile); off -> `:override()`.
- `set_movement(lock)`: every movement ref `:override(false)` / `:override()`.
- `set_hit_chance(v)`: nil -> `ssg_hc:override()`, `hc_active=false`; else `ssg_hc:override(v)`, `hc_active=true`.
- `force_shot_ready(lp)`: force_shot enabled, has HC ref for weapon, and `force_shot:is_max_accuracy(lp, wpn)`.

### update(cmd)
1. Shutdown unless: local alive; `rage_weapons` present; not (`jumpscout_exploits` and (`airlag` or `teleporter` enabled)); **scoped** (`m_bIsScoped` or `m_zoomLevel>0`); weapon defidx == 40 (SSG-08); `can_shoot`.
2. `ground = on_ground`, `jump = cmd.in_jump`, `landing = jump_active and jump and ground`.
3. `ground and not landing` -> clear `jump_blocked` (if not holding jump) and `shutdown`.
4. In air and not yet `movement_locked`: require `at_apex` else `shutdown` (only engages at the apex).
5. `ok = target_ok(lp)`.
   - In air and ok -> `apply`: `jump_active=active=true`, `set_autostop(true)`, `set_movement(true)`; if `!can_shoot` -> HC restore; elif `force_shot_ready` -> leave HC to force_shot (`hc_active=false`); else `ssg_hc:override(jumpscout_hc)`; then `air_stop(lp, cmd)`.
   - `landing and ok` -> `block_jump`: release autostop/movement; if `Stop on Land`: `cmd.in_jump=false` (don't re-bhop, land and shoot from ground), `jump_blocked=true`, restore HC; return.
   - otherwise `shutdown` (releases movement, HC, autostop, flags).
- force_shot interplay: force_shot's `restore_jump_hc` re-applies `jumpscout_hc` when it releases its own override while jumpscout owns the SSG HC.

### Verdict
Genuinely useful and sound for scout HvH: only fires at apex (min vertical speed -> SSG `inaccuracy_jump_apex`-ish), actively kills horizontal speed with a full 450 counter-move, disables strafe/air-duck helpers that would add velocity, lowers HC to a sane air value, and only does it when a head/body trace already meets min-damage. Limitations: single threat (`get_threat`), range is 3D distance, apex window is one tick of gravity (~800*1/64 = 12.5 u/s).
Skeet mapping: `cmd.move_yaw` is NL-only -> compute `fwd/side` from `yaw_diff = vel_yaw+180 - view_yaw` (`forwardmove = 450*cos`, `sidemove = -450*sin`) (skeet: `cmd.forwardmove/sidemove`). `utils.trace_bullet` -> `client.trace_bullet(lp, x1,y1,z1, x2,y2,z2)`; `get_threat` -> `client.current_threat()`; HC/autostop/movement refs -> `ui.reference` + save/restore.

---

## 5. persistence/features/misc/no_fall_damage  (lines 30250-30712; menu 158221, 159372)

### Menu (`misc.no_fall`, "No Fall Damage")
- switch. Tooltip: "Help avoid damaging drops with automatic edge and landing adjustments where the landing and server allow it."
- `When you lose` slider 1..100, default 1, step 1, shown `<v>hp` -> `enable_on` (damage threshold). Tooltip: "Set the predicted damage threshold, with lower values also covering smaller drops."

### Callbacks
`createmove(cmd)` only (NL `events.createmove`). Uses NL-only `entity:simulate_movement()` (returns a sim object with `:think()`, `.velocity`, `.origin`, `.trace{fraction, plane.normal}`) and NL `cmd.block_movement`.

### Constants
- `fall_damage(vz) = clamp(max(0, |vz| - 580) * 100 / (1024 - 580) * sv_falldamage_scale, 0, 100)` (580 = PLAYER_MAX_SAFE_FALL_SPEED, 1024 = PLAYER_FATAL_FALL_SPEED — matches CGameMovement).
- `FLOOR_Z = 0.7`, `MAX_SIM_TICKS = 128`, `REPREDICT_EVERY = 4` cmds, `EDGE_MIN_SPEED = 5` (?) (capture index mangled), `block_movement = 2`.

### landing_sim(sim, start=1) -> ticks, damage
Loop `i = start..128`: `vz = sim.velocity.z` (pre-tick), `sim:think()`; if `vz < 0` and `trace.fraction < 1` and `trace.plane.normal.z > 0.7` -> return `i, fall_damage(vz)`. No landing within 128 -> `nil, 0`.

### cached_landing(lp, cmd)
Re-simulates `landing_sim(lp:simulate_movement(), 1)` only when `cmd.command_number >= next_predict` or the cached landing is <= 2 cmds away; sets `next_predict = cmd# + 4`, `landing_command = cmd# + ticks`. Returns `ticks_remaining, landing_damage`.

### createmove(cmd)
1. Disabled / dead -> reset state.
2. **On ground** (`m_fFlags & 1`): clear landing cache, run `check_edge(lp, cmd, thr)`:
   - if `speed2d < EDGE_MIN_SPEED` -> clear `release_command`, return.
   - if `release_command` pending: while `cmd# < release_command` -> `block(cmd)`; else clear.
   - else `s = lp:simulate_movement(); s:think()` (one tick with current input). If `s.velocity.z < -1 and s.origin.z < origin.z - 0.01` (we'd walk off a ledge): `_, dmg = landing_sim(s, 2)`; if `dmg >= thr` -> `release_command = cmd# + 1`, `block(cmd)`.
   - `block(cmd)`: `cmd.block_movement = 2; forwardmove=sidemove=upmove=0; in_forward=in_back=in_moveleft=in_moveright=in_jump=false`.
3. **In air**, `m_vecVelocity.z < 0` (falling): save `in_duck,in_jump`; set `in_jump=false, in_duck=true` (hold crouch while falling; the sim is run with this input); `ticks, dmg = cached_landing`.
   - no landing or `dmg < thr` -> restore original duck/jump.
   - `dmg >= thr` and `ticks == 1` (landing next tick) -> `in_jump=true, in_duck=false` (**jumpbug**: un-duck + jump on the landing tick; un-ducking in air drops the hull bottom onto the ground and the jump fires in the same move, so the fall velocity is replaced and no damage applies).
   - `dmg >= thr` and `ticks > 1` -> keep ducking.

### Verdict
Real: it's an automated jumpbug + an edge guard that refuses to walk off lethal/damaging ledges. Damage formula is exact. Jumpbug success depends on server tick alignment and prediction accuracy (1-tick window) — hence "where the landing and server allow it". Edge-block will stop you at ledges while moving (can be annoying; only when predicted damage >= threshold).
Skeet mapping: no `simulate_movement` in skeet Lua -> needs a C++ helper (madrillasense has engine prediction; run `CGameMovement` sim on a copy, or a simple ballistic + `client.trace_line` hull approximation: `vz -= sv_gravity*ti` per tick, hull trace down). `block_movement` -> zero `cmd.forwardmove/sidemove`, `cmd.in_jump=0`.

---

## 6. persistence/features/misc/discord_rpc  (lines 25372-27470; menu 157690)

### Menu
- `Discord RPC` switch (`misc.discord_rpc`), **default ON**, no sub-options. Tooltip: "Show persistence activity on your Discord profile through Rich Presence."
- Switch callback -> `sync_enabled()`: on -> `option_enabled=true, retry_at=0, next_update=0`; off -> `option_enabled=false, close()`.

### Callbacks
`render` -> `update()`; `level_init` -> `level_init()` (clears `map_name, map_started_at`); `shutdown` -> `shutdown()` (close pipe).

### Transport (raw Discord IPC over named pipe, via FFI into kernel32)
- FFI procs (`ffi_defs.proc("kernel32.dll", name, sig)`): `CreateFileA`, `ReadFile`, `WriteFile`, `PeekNamedPipe`, `CloseHandle`, `GetCurrentProcessId`.
- Pipes tried in order: `\.\pipe\discord-ipc-0` .. `discord-ipc-9` with `CreateFileA(name, 0xC0000000 /*GENERIC_READ|WRITE*/, 0, NULL, 3 /*OPEN_EXISTING*/, 0, NULL)`; first handle != `(intptr_t)-1` wins.
- Frame = `uint32 opcode, uint32 length` (LE, 8 bytes) + UTF-8 JSON (`send(op, json)`: write header, then body; `WriteFile` must report full length else close).
- Opcodes used: 0 HANDSHAKE, 1 FRAME, 2 CLOSE (receiving op 2 in `drain` -> close).
- Read: `PeekNamedPipe` 8 bytes; frame ready when `avail >= 8 + header.len`; `len > 65536` -> close (64 KiB rx buffer).
- **Client ID: `1527759022307147806`** (string was RC4-encrypted; key = LE bytes of int32 `-564974071` + first 4 ciphertext bytes; decrypted offline).

### Connect state machine (`connect()`, called from update)
1. `connected` -> `drain()` (consume pending frames; close on op 2), return pipe alive.
2. Pipe open, waiting for READY: if `realtime - handshake_at > 2.0` -> close. If a frame is ready: must be opcode 1 and contain `"evt":"READY"` -> `connected=true`; else close.
3. No pipe: only if `realtime >= retry_at`; `retry_at = realtime + 2`. Open pipe, send op 0 `{"v":1,"client_id":"1527759022307147806"}`, `handshake_at = realtime`.

### Activity (`update()`, every render frame but throttled)
- Return unless `option_enabled`; throttle: `next_update = realtime + (connected ? 0.5 : 0.1)`.
- `details`:
  - not in game: `"Menu"`, start = `started_at` (unix time when script loaded).
  - in game: map name = basename of `common.get_map_data().shortname` (pattern `[^/\]+$`), sanitized with `gsub('[%c"\]', '')`; `"Loading map"` until known. `map_started_at = common.get_unixtime()` when first seen (reset on `level_init`).
  - `state` (in game only): `K/D: <kills>/<deaths>` from `entity.get_player_resource().m_iKills[idx]`, `m_iDeaths[idx]` of local player.
- Only sends when any of (in_game, details, kills, deaths, start) changed vs last sent.
- JSON (op 1), `nonce` = incrementing int, `pid = GetCurrentProcessId()`:
  `{"cmd":"SET_ACTIVITY","nonce":"%d","args":{"pid":%d,"activity":{"type":0,"details":"%s"[,"state":"K/D: k/d"],"timestamps":{"start":%d}}}}`
- **No `assets`/large_image/small_image, no `buttons`, no `party`.** App name/icon come from the Discord application itself (client id above).

### Verdict
Clean, dependency-free IPC RPC; correct protocol. Cosmetic only.
Skeet mapping: skeet Lua has FFI (`ffi.C` not allowed for kernel32 directly in some builds; use `ffi.load("kernel32")` or `client.find_signature`/`GetProcAddress` trick) — same frames. Use own Discord application ID (don't reuse Persistence's). `common.get_map_data` -> `globals.mapname()`; player resource -> `entity.get_player_resource()` + `entity.get_prop(pr, "m_iKills", idx)`; realtime -> `globals.realtime()`; unixtime -> `client.unix_time()`.

---

## 7. persistence/features/visual/shaders  (lines 58034-58640; menu 162744-162820)

**No HLSL, no custom materials, no packed asset.** Despite the name it is a tonemap/bloom/exposure/ambient tweaker (the gamesense "Bloom / Exposure / Model brightness" trio) plus a mode switch to the separate `visual/motion_blur` module. The extracted packed assets (font.ttf, glass_hud.dll/.js, a PowerShell pack installer, an `LGI1` archive) belong to other modules (glass_hud, asset_jobs), not this one.

### Menu (`visual.shaders`, label feature "Shaders")
- `Mode` combo: `Native`, `Override` -> `shader_mode`.
- Visible when Mode = Native:
  - `Bloom Scale` slider 0..500, default 0, display scale 0.01 -> `shader_bloom`.
  - `Auto Exposure` slider 0..2000, default 0, display scale 0.001 -> `shader_exposure`.
  - `Model Brightness` slider 0..100, default 0, display scale 10 (?: 5th arg 10) -> `shader_brightness`.
- Visible when Mode = Override:
  - `Motion Blur` switch, `Intensity` 1..100 default 35 `%` (only when Motion Blur on) -> handled by `visual/motion_blur` (pre_render), not here.
  - `Adaptive Exposure` switch -> `shader_adaptive`.

### Callbacks
`render` -> `render()`; `shutdown` -> `shutdown()` (= `set_adaptive_exposure(false)` + `restore_native()`).

### Convars touched
`mat_postprocess_enable, mat_disable_bloom, mat_force_bloom, mat_bloomscale, mat_bloom_scalefactor_scalar, mat_non_hdr_bloom_scalefactor, r_modelAmbientMin, mat_autoexposure_min, mat_autoexposure_max, mat_hdr_uncapexposure`.

### Entity props (`CEnvTonemapController`, scanned with `entity.get_entities("CEnvTonemapController")` every 5 s)
`m_bUseCustomBloomScale, m_flCustomBloomScale, m_bUseCustomAutoExposureMin/Max, m_flCustomAutoExposureMin/Max`.

### render() algorithm
1. Mode change: switching *to* Override from a previous mode -> `restore_native()`.
2. `set_adaptive_exposure(mode ~= "Native" and shader_adaptive)`:
   - on (first time): save `{min,max,uncap}`, set `mat_autoexposure_min 0.5`, `mat_autoexposure_max 2`, `mat_hdr_uncapexposure 0`;
   - off: restore saved values.
3. Not in game -> forget cached controllers/defaults, return. Mode ~= Native -> return.
4. Brightness: `r_modelAmbientMin = shader_brightness * 0.05` (set when >0, or once to restore when going back to 0). (Range 0..5.)
5. `apply_bloom_cvars(bloom)` (only when value changed): `s = bloom>0 ? bloom*0.01 : 0.01`; `mat_postprocess_enable 1, mat_disable_bloom 0, mat_force_bloom 1, mat_bloomscale s, mat_bloom_scalefactor_scalar s, mat_non_hdr_bloom_scalefactor s`.
6. `apply_controllers(realtime, bloom, exposure)` when values changed, or every 1.0 s while either > 0 (re-apply because the map/entity may reset them), for each tonemap controller:
   - save original bloom (`m_flCustomBloomScale` if `m_bUseCustomBloomScale` else sentinel -1) once;
   - `m_bUseCustomBloomScale = 1`, `m_flCustomBloomScale = bloom>0 ? bloom*0.01 : 0.01`;
   - if exposure > 0: save originals once, `m_bUseCustomAutoExposureMin = Max = 1`, `m_flCustomAutoExposureMin = Max = exposure*0.001`; else restore exposure originals.
7. `restore_native()`: `mat_force_bloom -1, mat_bloomscale 1, mat_bloom_scalefactor_scalar 1, mat_non_hdr_bloom_scalefactor 0.3, r_modelAmbientMin 0`, restore every controller's saved bloom/exposure (sentinel -1 -> `m_bUse*=0`, value 0), forget.

### Verdict
Standard, correct world-tonemap tweak (same as skeet's own "Bloom/Exposure/Model ambient" in Visuals > Effects, which already exists natively — low value to port). Restore logic is careful. Skeet mapping: `entity.get_all("CEnvTonemapController")`, `entity.set_prop(ent, "m_bUseCustomBloomScale", 1)` etc., `cvar.mat_force_bloom:set_int(1)`, `cvar.r_modelAmbientMin:set_float(v)`.

---

## 8a. persistence/features/visual/smooth_scope  (lines 59370-59830; menu 162247, 163095-163125)

### Menu (`visual.smooth_scope`, "Smooth Scope")
- switch -> `smooth_scope`.
- `Zoom Scope` slider 0..100 %, default = current value of an NL ref captured as `up[3]` (?: most likely NL Visuals "Override Zoom"/scope-zoom value; 0 if unset) -> `smooth_zoom`.
- `Duration` slider 0..100, default 0, displayed `%.2fs` of v*0.01 (0.00-1.00 s) -> `smooth_amount`.

### Callbacks
- `persistence/core/view_setup` dispatcher (wraps NL `override_view`): `view_setup.on("smooth_scope", apply_view(view))`; `render` -> `view_setup.need("smooth_scope", in_game and enabled)` (tells the dispatcher to hook override_view only when needed).
- switch / Zoom Scope change and config `after_apply` -> `sync()`; `shutdown` -> `shutdown()`.
- `sync()`: state = off 0 / on 1 / on+zoom_scope!=0 2; calls a loader-provided hidden global `h984f8058a3c491ad744aad35b2(menu, state, enabled, self)` (not in the file; if absent the module marks itself excluded). From `shutdown()` we know it overrides NL refs `visuals.override_zoom` (and sets it disabled), `visuals.instant_scope`, `visuals.force_second_zoom` (?: exact override values unknown — presumably Override Zoom off/disabled so the script owns FOV, Instant Scope on so the engine doesn't animate, Force Second Zoom per state).
- `shutdown()`: if synced, `override_zoom:disabled(false)`, `:override()` on all three.

### Zoom FOV table (by `weapon_info.console_name` minus `^weapon_`, indexed by `m_zoomLevel`)
| weapon | zoom 1 | zoom 2 |
|---|---|---|
| ssg08, scar20, g3sg1 | 40 | 15 |
| awp | 40 | 10 |
| sg556, aug | 54.5 | 54.5 |
| other / zoom fov >= base | fallback 40 | 10 |

### apply_view(view)  (NL view setup, `view.fov`)
1. Requires enabled, local alive. `zoom = (m_bIsScoped) ? m_zoomLevel : 0`. Reset spring (`value=nil, velocity=0`) on respawn (`m_flSpawnTime` change) or weapon entity index change.
2. `fov = view.fov`; ignore NaN or outside [5,170].
3. If `zoom == 0`: `base_fov = fov` (tracks unscoped FOV incl. other FOV mods).
4. `target = fov` if unscoped, else `base + (zoom_fov(weapon, zoom, base) - base) * smooth_zoom * 0.01` (Zoom Scope = % of the real zoom applied; 100 % = vanilla zoom FOVs, 0 % = no zoom).
5. Spring: `T = smooth_amount*0.01` (s); if `smooth_zoom == 0` or `T <= 0` -> snap. Else **critically-damped spring**, `w = 8 / T`, `dt = clamp(realtime - time, 0, 0.1)`:
   ```
   x0 = value - target
   k  = (velocity + w*x0) * dt
   e  = exp(-w*dt)
   value    = target + (x0 + k) * e
   velocity = (velocity - w*k) * e
   ```
   Snap to target when `|value-target| < 0.01` and `|velocity| < 0.1`. `time = realtime`, `view.fov = value`.
- Frame-rate independent (exact solution), ~98 % settled after `T*0.73` (w*t ~ 5.8).

### Verdict
Good, mathematically correct FOV easing. Only touches `view.fov` (render FOV); it does **not** touch `m_iFOV`, `zoom_sensitivity_ratio_mouse`, or weapon zoom netvars, so mouse sensitivity follows the game's zoom level, not the eased FOV (with Zoom Scope != 100 % sens and FOV mismatch).
Skeet mapping: skeet Lua has no `override_view`; FOV must be done in C++ (madrillasense `OverrideView` hook: `setup->fov`) or via `client.set_event_callback("override_view", ...)` if madrillasense exposes it. Disable skeet's "Override zoom FOV"/"Instant scope" while active.

---

## 8b. persistence/features/visual/custom_scope  (lines 54908-55160; menu 162700-162730, builder `visual_function_1112`)

### Menu (`visual.cust_scope`, "Custom Scope")
- switch -> `custom_scope`.
- `Color` color picker, default `255,255,255,255` -> `scope_color`.
- `Edge Color` color picker, default `0,0,0,255` -> `scope_edge`.
- `Distance` slider -15..300, default 100 (?: arg order min,max,default) -> `scope_distance`.
- `Length` slider 0..300, default 100 -> `scope_length`.
- `Invert` switch -> `scope_invert` (swaps the two colors).

### Callbacks
`render` -> `render()`; `shutdown` -> `shutdown()` (release `rem_zoom` override).

### Algorithm
- `render()`: disabled -> `shutdown()`. Local alive: first activation `ui.find(Visuals ... "Remove Scope"):override("Remove All")` (`refs.visuals.rem_zoom`) so NL removes both the overlay and the black lines; `active=true`; then `draw(lp)`.
- `draw(lp)`:
  - `alpha += ((m_bIsScoped and 1 or 0) - alpha) * 0.05` per **frame** (frame-rate dependent lerp; ~1.4 s to 95 % at 64 fps, ~0.3 s at 300 fps); if unscoped and `alpha < 0.002` -> 0 and skip.
  - `c_in = scope_color` with `a = floor(color.a*alpha + 0.5)`, `c_out = scope_edge` likewise; `Invert` swaps them.
  - `cx = screen.x*0.5 + 0.5`, `cy = screen.y*0.5 + 0.5`; `d = scope_distance`, `L = scope_length`, `G = 12` (fixed extra gap).
  - Four 1-px-thick gradient rects (`render.gradient(a, b, tl, tr, bl, br)`):
    - top:    `(cx-0.5, cy-0.5-d-G) -> (cx+0.5, cy-0.5-d-L)`, colors `c_in,c_in,c_out,c_out`
    - bottom: `(cx-0.5, cy-0.5+d+G) -> (cx+0.5, cy-0.5+d+L)`, colors `c_in,c_in,c_out,c_out`
    - left:   `(cx-0.5-d-L, cy-0.5) -> (cx-0.5-d-G, cy+0.5)`, colors `c_out,c_in,c_out,c_in`
    - right:  `(cx-0.5+d+G, cy-0.5) -> (cx-0.5+d+L, cy+0.5)`, colors `c_in,c_out,c_in,c_out`
  - i.e. each arm spans from `d+12` to `d+L` px from center, fading from inner color (near crosshair) to edge color (outer end). Note inner start is `d+12` but outer end is `d+L` (not `d+12+L`), so `L <= 12` draws nothing / inverted (quirk).
- No zoom easing here; no convars.

### Verdict
Standard skeet-style gradient scope lines; fine. Port: skeet `renderer.gradient(x, y, w, h, r1,g1,b1,a1, r2,g2,b2,a2, horizontal)` with `w=1`; set skeet "Remove scope overlay" on; use `globals.frametime()` for alpha (`alpha += (t-alpha) * (1 - 0.95^(ft*60))` or similar) to make it fps-independent.
