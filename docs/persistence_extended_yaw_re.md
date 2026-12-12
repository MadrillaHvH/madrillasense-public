# Persistence (Neverlose Lua) "Extended Yaw" / w_axis RE

Source: `C:\Users\user\Downloads\Persistence_opensource.lua` (VM-lifted Lua, 176011 lines). All `L####` are line numbers in that file.
Module: `persistence/features/w_axis/w_axis` = `functions.load_persistence_features_w_axis_w_axis` (L73631); helper closures `functions.persistence_features_w_axis_w_axis_function_NNNN` (L77085-L92970).

Status: written incrementally, sections in the requested order.

## 0. Config table (module state object, L73995-L76900)

Constants set on the module object (`vreg[111]`) at load (L73815-L76900):

| field | value | line |
|---|---|---|
| vclient_name | "VClient018" | L73820 |
| wudtb_index | 24 (IBaseClientDLL::WriteUsercmdDeltaToBuffer) | L73822 |
| write_stub_size | 32 | L73824 |
| command_backup | 150 (MULTIPLAYER_BACKUP) | L73826 |
| command_size | 100 (sizeof(CUserCmd)) | L73828 |
| command_offsets | {240, 264} (CInput::m_pCommands / m_pVerifiedCommands, see sec 2) | L73829-L73840 |
| command_margin | 1 | L73842 |
| outgoing_backup_limit | 7 | L73844 |
| processable_command_limit | 16 (sv_maxusrcmdprocessticks) | L73846 |
| serialized_command_limit | 61 | L73848 |
| max_choked_commands | 14 | L73850 |
| hide_shot_shift | 3 | L73852 |
| prediction_name | "VClientPrediction001" | L73972 |
| tickbase_offset | netvar DT_BasePlayer.m_nTickBase | L73992 |
| prediction_update_index / run_index / get_index | 3 / 19 / 8 | L73994-L73998 |
| prediction_get_signature | `A1 ? ? ? ? B9 ? ? ? ? 57 FF 75 08 FF 50 20 89 45 EC 85 C0 0F 84 ? ? ? ? 80 78 48 00`, return_offset 17, stub 40 | L74002-L74006 |
| prediction_globals_signature | `66 0F 6E 86 ? ? ? ? A1 ? ? ? ? 0F 5B C0 89 35 ? ? ? ? F3 0F 10 48 20`, operand +9 | L74007-L74012 |
| prediction_in_offset / previous_frame / first_time / commands | 8 / 12 / 24 / 28 | L74014-L74020 |
| prediction_curtime / frametime / tick_count offsets | 16 / 20 / 8 | L74022-L74026 |
| predicted_offset | 72 | L74028 |
| verified_command_size | 104 (CVerifiedUserCmd = CUserCmd + CRC32) | L74030 |
| cl_move_call_offset / stub_size | 31 / 64 | L74032-L74034 |
| cl_move_call_signature | `8A CB F2 0F 10 05 ? ? ? ? DD 5D F0 F2 0F 58 45 F0 F2 0F 11 05 ? ? ? ? F3 0F 10 45 FC E8 ? ? ? ?` | L74038 |
| standing_speed_sqr / standing_move / standing_duck_move | 5 / 1.1 / 3.3 | L74040-L74044 |
| body_yaw_limit | 60 | L74046 |
| opposite_choke | 11 | L74352 |
| back/forward/extended/forward_extended yaw offsets | 180 / 20 / 120 / 110 | L74135-L74141 |
| manual left/right/extended | 96 / -96 / 90 | L74143-L74147 |
| spin_extended_yaw / spin_body_yaw | 90 / 20 | L74149-L74151 |
| attack_mask | IN_ATTACK\|IN_ATTACK2 (1<<0 \| 1<<11) ; fire_attack_mask 2049 | L74153-L74208 |
| CUserCmd field offsets | buttons 48, forwardmove 36, sidemove 40, impulse 52, weaponselect 56, weaponsubtype 60, mousedx 68 | L74232-L74244 |
| write_signature | `55 8B EC 83 E4 F8 51 53 56 8B D9 8B 0D ? ? ? ?` | L74273 |
| hide_shot_charge_target | 14 | L74428 |
| pending command buffer | uint8_t[6100] (=61 x 100) | L74504 |

## 1. Per command: what extended yaw writes

Short answer: "w_axis" is NOT roll. It is an extra, fabricated usercmd appended to every outgoing packet whose yaw is
`command_yaw + extended_offset` (120 back / 110 forward / 90 manual+spin). Roll is passed through untouched
(`target_roll = command_roll = cmd.view_angles.z`, L90199-L90236). The name is a joke ("4th axis").

### 1.1 CreateMove side (prepare_cycle `function_0872`, L89921; called from createmove `function_0403` L80046)
- `manual_offsets` (`function_0696`, L87867) returns `(yaw_off, ext_off, body_frac)`: Back 180/120/-1, Forward 20/110/-1,
  Left 96/90/0, Right -96/90/0, SPIIIIIN `normalize(cmdnum*interval*spin_speed)`/90/(20/60), Custom = sliders, preset =
  `{yaw, extended, body/60}`. (confirmed)
- `base = yaw_base == "Local view" ? camera.y : yaw_target:get_target_yaw()` (`function_0526`, L81415). (confirmed)
- Per tick (L90180-L90245, confirmed):
  ```
  command_pitch = preset.pitch | custom_pitch (if "Custom") | 89
  command_yaw   = normalize(base + yaw_off)
  target_yaw    = normalize(command_yaw + ext_off)        // the "extended yaw"
  target_pitch  = command_pitch ; target_roll = cmd.view_angles.z
  target_body_yaw = normalize(command_yaw + 60*2*body_frac) // body_real_yaw function_0479 L81140: +-120 at full body
  cmd.view_angles = (command_pitch, command_yaw, roll unchanged)
  ```
- `apply_body_yaw` (`function_0682`, L87436), non-opposite path: only on the FIRST choked cmd of a cycle
  (`choked_commands == 0 && !send_packet`, and `native_body_packet_guard`) sets `view_angles.y = target_body_yaw`. (confirmed)
- When Hide Shots is on, the script does NOT write the body cmd itself; it hands the body yaw to Neverlose's own desync
  (`apply_refs` `function_0178` L78660: aa_tog/desync on, invert, l_lim=r_lim=|body|, yaw "Backward", base "Local view",
  offset = cmd.y - camera.y - 180; L90690-L90740). (confirmed)
- Choke: own fakelag cycle in `opposite.run` (`function_0138`, L78141): choke `min(opposite_choke 11, max_choked 14,
  max_commands-1)` cmds then send (12 cmds per packet); with HS runtime ready, capped further to
  `max_commands - hide_shot_shift(3) - 2` (L90560-L90600). (confirmed)

### 1.2 Wire side (serialize `function_0634`, L83200, the WriteUsercmdDeltaToBuffer hook)
Args `(this, slot, buf, from, to, isnew)`. Acts once per packet on the first call (`from == -1`, L83240) and only when
the packet's newest cmd == `cycle_command` (the cmd prepare_cycle ran on, L83440). Reads CLC_Move counters right before
the bf_write: `int* backup = buf-48`, `int* newcmds = buf-44` (L83325-L83335); requires `0 <= backup <= 7`, `1 <= new <= 62`.
- `total = serialized_commands(max_commands) = min(max_commands + command_margin(1), 61)` = **17** at
  sv_maxusrcmdprocessticks 16 (`function_0869` L89916, `function_0190` L79351). Needs `total > new`. (confirmed)
- It overwrites `*newcmds = total` (`backup` unchanged), sets `suppress_delta_writes` so the engine's own later calls write
  nothing, and writes the whole packet itself (L84140-L84170). (confirmed)
- Real cmds (backup + new, numbers `to .. last`), loop L85990-L86460, if body is active and the cmd has no attack bits:
  - first new cmd: yaw = `target_body_yaw` (= command_yaw + 2*body, i.e. -120 default) (step_167, confirmed)
  - other choked + the sent cmd: yaw = `command_yaw` (step_165/166, confirmed); movement re-corrected
    (`correct_command_movement`) for the new yaw.
  - cmds with attack bits: written unmodified (original_fn). (confirmed)
- Fabricated cmds k = 1 .. (total - new) (= 5 with choke 11), loop step_096 L85025-L85640, each a copy of the previous
  written cmd (`generated_command <- previous_command`) with (confirmed):
  ```
  command_number = last + k            // numbers the client has NOT created yet
  tick_count     = last.tick_count     // same tick (HS shift only: max(last, tickcount)+1 for k==1)
  impulse = weaponselect = weaponsubtype = mousedx/dy = 0 ; attack bits cleared (buttons &= ~attack_mask)
  yaw   = last.yaw (= command_yaw)          for k < E
  yaw   = target_yaw (= command_yaw + ext)  for k == E (the newest cmd of the packet)
  pitch = target_pitch, roll = target_roll  for k == E (others keep last's)
  moves = last's moves; standing micro-move: +-move by parity of (cmdnum - last); standing+idle last cmd: 0/0
  ```
  then `write_usercmd(buf, gen, previous)` and `previous = gen`. (confirmed)
- Count per packet (default, choke 11, no backup): 12 real (1 body cmd at cy+2*body, 11 at cy) + 4 fabricated at cy +
  1 fabricated at cy+120 = 17 "new" cmds. The newest cmd the server sees (m_LastCmd, networked eye) is the +120 one. (confirmed count; server effect see 2)

## 2. Hooks and the server-side mechanism

### 2.1 Which hooks do what (confirmed)
- **WriteUsercmdDeltaToBuffer** (VClient018 vtable 24, `install_hook` `function_0579` L81800, type
  `bool(__thiscall*)(void*, int slot, bf_write*, int from, int to, bool isnew)` L82008). This is the whole extended-yaw
  feature (sec 1.2). It writes cmds itself with the game's `WriteUsercmd(bf_write*, to, from)` found by
  `write_signature` (`55 8B EC 83 E4 F8 51 53 56 8B D9 8B 0D`). Later calls of the same packet return without writing
  (`suppress_delta_writes`, step_204 L86990). Fallback to the original (`write_native_delta`) when anything is off:
  `from != -1` with nothing pending, newest cmd != cycle_command, backup>7, new<1 or >62, `total <= new`,
  `last - commandack` not in (0,150), non-finite / |angle|>360 yaw/pitch/roll, bf_write overflow (byte +16). (L83240-L83600, L86900-L86990)
- **It overwrites `CLC_Move.m_nNewCommands`** (`*(int*)(buf-44) = total`, L84160) and restores it (`= new`) on any
  failure mid-write (step_095 L84940, step_156). `m_nBackupCommands` (`buf-48`) is written back unchanged. (confirmed)
- **No tickbase shift, no command_number change on real cmds, no numbackup change** for extended yaw. The fabricated cmds
  carry command_number `last+1..last+E` (numbers the client re-uses for its next real cmds) and tick_count = last's. (confirmed)
- **CL_Move hook** (cl_move_call_signature, `should_skip_cl_move` `function_0914` L91266) and the **prediction hooks**
  (VClientPrediction001 Update/RunCommand/Get): ONLY installed when "Hide Shots" (`w_axis_hide_shots`) is on
  (prepare_cycle L89990-L90060). They implement the script's own hide-shots: skip CL_Move for up to
  `hide_shot_charge_target` ticks (charge, keeping prediction alive via `Update(delta_tick, true, commandack,
  last_outgoing+choked)`), then on a shot pack `hide_shot_shift(3)` extra cmds with `hide_shot_invalid_tick` tick_count
  and `predicted=1` (byte +72) into the same packet (step_124). Not needed for extended yaw. (confirmed)

### 2.2 Server-side mechanism (inferred, from server_aa_methods_re.md sec 5 + riptide Q3)
- The server reads backup+new cmds (`numcmds <= 62` check passes with 17), queues the 17 "new" ones oldest first and
  runs all of them in ONE server tick, each through PlayerRunCommand -> PostThink -> animstate Update with its own eye.
  The newest cmd (fabricated, eye = command_yaw + 120, pitch = target) becomes m_LastCmd and the networked
  `m_angEyeAngles`. (inferred from confirmed server order)
- Per packet the eye sequence the server animates is: body cmd (cy + 2*body = cy-120), real cmds at cy, fabricated at cy,
  last at cy+120. The body cmd drags the foot to the far side (around cy-58), the cy cmds hold it there (clamp keeps it
  within 58 of cy), the final cmd swings the eye 178 deg away from the foot, so the clamp pulls the foot to eye-58.
  Unlike normal desync (eye and foot both near the client's real yaw) the networked eye is now 120 deg away from what the
  client itself predicted/used, and the foot made a ~120 deg swing in a single cmd (balance-adjust layer 3 trigger,
  LBY re-target). (inferred)
- Budget caveat (important): CRunCommand costs 1 budget tick and the budget grows 1/tick (server doc 5.3, riptide LC2).
  With choke C the server earns C+1 budget per packet but receives 17 cmds; the surplus (the NEWEST cmds = the fabricated
  ones incl. the +120 one) is dropped once the budget is exhausted. So on stock servers (sv_maxusrcmdprocessticks 16) the
  fabricated cmds mostly do not run and only the body-yaw desync of the real cmds remains. It works where the budget is
  disabled/large (`sv_maxusrcmdprocessticks 0` or high, common on HvH community servers). This matches the UI tooltip
  "Doesnt work on all servers" and the LBY Breaker tooltip "Works even on servers where Extended Yaw is patched".
  (inferred; the script itself reads `sv_maxusrcmdprocessticks` only to size `total`: `<=0 -> 16`, else `min(cvar,16)`,
  L79351)
- Running 17 cmds per (C+1) ticks makes AdjustPlayerTimeBase see estimated tickbase outside [tc, tc+4] every packet and
  reset it backward (`tickbase = tc + 3 - 17`), so most cmds of the packet run at curtimes the previous packet already
  used (animstate dt <= 0 for them). The last few run with dt = 1 tick. No forward tickbase jump, so no riptide-style LBY
  overshoot. (inferred from server doc 5.5)

## 3. User settings

### 3.1 Menu (AA page `persistence_ui_pages_aa`, L147380-L153180; confirmed labels, icons stripped)
| element | type / range / default | line |
|---|---|---|
| "Extended Yaw" (+ "*" marker) | switch, false. Tooltip "The exploit that makes your desync bigger than usual, therefore unresolvable. PROTIP: Doesnt work on all servers" | L150704, L151158 |
| "Yaw" (`manuals`) | combo: Back, Left, Right, <user presets>, Custom, SPIIIIIN (only after an easter-egg unlock `w_axis_spin_unlocked`) | L147436, L167096 |
| "Fake Lag" | slider 1..14, default 1; disabled and forced to 11 when LBY Breaker applies (Back/Forward/preset with breaker) | L147459, L151317 |
| "Yaw Base" | combo "Local view" / "At target" | L147482 |
| "Spin Speed" | slider -720..720, default 180 (deg/s), only for SPIIIIIN | L147517 |
| "Delete" / "Edit" | buttons for the selected preset | L147497-L147513 |
| "LBY Breaker" (`opposite`) | switch; tooltip "Breaks your LBY by producing micro-moves. PROTIP: Works even on servers where Extended Yaw is patched." | L152981, L151205 |
| "Inverter" (`opposite_inverter`) | switch: side = inverter ? +1 : -1 | ~L152990 |
| "Hide Shots" (`hide_shots`) | switch: script's own HS (sec 2.1) and hands body yaw to NL desync | ~L153000 |
| "Yaw Logger" | switch (debug log) | ~L153010 |
| "Visualization" | combo Disabled/Hitboxes/Flat/Gloss/Material/Mesh Wireframe, "Real" color (80,210,255,140), "Fake" Flat (190,170,255,100), Transparency (In Scope, Grenades) | L153017-L153160 |

Preset builder ("Extended Yaw Presets" input, "Make your own", L150758-L150900): "Yaw" -180..180 def 20,
"Pitch" -89..89 def 89, "Extended Yaw" -180..180 def 110, "Body Yaw" -60..60 def -60, "LBY Breaker" false,
"Inverter" false, "Name" input, "Add"/"Save". These same sliders are the `custom_*` values used by "Custom".
Presets are user-made only (stored in config `w_axis_presets[] = {name, yaw, pitch, extended, body, opposite, inverter}`);
no shipped preset values. (confirmed)

### 3.2 Built-in modes (`manual_offsets` L87867, constants L74135-L74151; confirmed)
| mode | yaw offset | extended offset | body (deg, x2 on wire) |
|---|---|---|---|
| Back | 180 | **120** | -60 (side-signed by Inverter when breaker on) |
| Forward | 20 | **110** | -60 |
| Left / Right | +96 / -96 | 90 | 0 (no body cmd) |
| SPIIIIIN | normalize(cmdnum*interval*spin_speed) | 90 | 20 |
| Custom / preset | slider | slider | slider |
Pitch: preset pitch, else Custom pitch slider, else 89 (down). Roll: untouched.

### 3.3 Side / jitter / LBY breaker / spin (confirmed unless noted)
- No yaw jitter. The only alternation is the micro-move sign: `sidemove = amount * (cmdnum even ? 1 : -1)` (opposite.run
  L78420) and on fabricated cmds `+-move by (cmdnum - last) parity` (sec 1.2).
- Body side: `body_frac` sign from the mode; with LBY Breaker the body becomes `|body| * (inverter ? 1 : -1)` (apply_refs L78740).
- LBY Breaker ON (opposite mode, `opposite.run` L78141 + `opposite_wire_yaw` L92329): choke 11; while standing
  (speed2D <= 2, on ground, no inputs) the first cmd of each cycle gets `yaw = command_yaw + 120*side` and a sidemove
  micro-move of `move_amount` alternating sign; on the wire the choked cmds get `body_yaw = cy + 2*body`, the pulse cmd
  `body_yaw + 120*side`, the last 1-2 cmds `cy`. Moving: separate "opposite_move_mode" 1..7 state machine
  (stop/slow-walk pulses, `update_opposite_move` L82764) placing the +120*side pulse on cmd `last-1` or `last-2`.
  The extended fabricated tail is still appended. (confirmed for the standing path; moving modes only skimmed)
- Spin: yaw offset = `tickcount*interval*spin_speed` (deg/s), ext 90, body 20. (confirmed)

## 4. When it turns off / hands off

createmove `function_0403` (L80046) order, confirmed:
1. No local player or dead -> `shutdown` (restores refs, clears cycle). (L80058, L80140)
2. Drop-weapon key (G, `drop_key 71`) handling -> returns early that tick (`sync_drop_key`/`sync_drop`, L80125-L80130).
3. `should_pause` (`function_0068`, L77889) -> `pause` (state "use" / "paused", plain cmd, no fabrication):
   - E / +use pressed (`use_pressed`).
   - `antiaim.blocked_action` (aa_state, `native_0374` ~L14560): movetype ladder / noclip (the two movetype captures, values
     not resolved: inferred 9/8), FL_FROZEN flag, `m_bFreezePeriod` (freeze time), `m_bIsRescuing`, grenade being thrown /
     released (`is_grenade_release`, m_bPinPulled, m_fThrowTime), knife attack, C4 arming / attack with C4. (confirmed list,
     constant values inferred)
4. Otherwise every tick `enforce_exploits_off` (`function_0285` L79722) forces Neverlose **Double Tap OFF and Hide Shots
   (on_shot) OFF** via `override(false)`. The script's own "Hide Shots" replaces NL's. (confirmed)

Inside the cycle (confirmed):
- Shots: a real cmd with attack bits is written unmodified (no body/extended yaw on it, L86190 step_153); fabricated cmds
  get `buttons &= ~attack_mask` (IN_ATTACK|IN_ATTACK2) so a shot is never duplicated. Grenade throws keep their buttons
  (`preserve_attack_buttons`). In LBY Breaker mode attack/blocked resets the breaker seed (L90465-L90490).
  `shot_fake_lag_suppress_ticks = 2` after a shot disables the body cmd / forced choke for 2 ticks (L87295, packet_state).
- Choke: body cmd only if `max_commands >= 3`, `max_choked >= 2`, no attack, HS off, no shot suppression; then choke >= 2
  (packet_state `function_0550` L81526). `no_choke` or `choked > 14` -> send. (confirmed)
- The wire rewrite is skipped (engine writes normally) when: the newest cmd is not this tick's `cycle_command`
  (e.g. CL_Move called without CreateMove), `total <= new` (choke already >= max_commands), backup > 7, overflowed
  bf_write, commandack window broken, non-finite angles. (confirmed, sec 2.1)
- Standing vs moving: extended tail is appended in both. Standing (speed2D <= 2, no inputs, on ground) adds the
  micro-move alternation; moving with LBY Breaker uses the stop/slow-walk pulse modes. Airborne disables the breaker's
  standing path (`opposite_standing` returns false, L92223). (confirmed)
- Fake duck: not handled anywhere in the module (no check found). (confirmed by grep)
- "Extended Yaw is patched.": NOT a runtime check. It is only tooltip text of LBY Breaker ("Works even on servers where
  Extended Yaw is patched.", L151204). The script never detects patching; the only server-dependent value is
  `sv_maxusrcmdprocessticks` read for `max_commands` (L79351). (confirmed)

## 5. Local visualisation ("Visualization" / Real + Fake, bones module L63058)

- Fed from the serialize hook once per packet, after the write commits (L84785-L84840; native-path twin in
  `write_native_delta` `function_0899` L90951-L91000):
  `record_packet(w, first_new, last_real, last_real, target_pitch, target_yaw, target_roll)` and
  `record_fake_packet(same args)`. Gated by `w_axis_estimated_hitboxes` (Visualization != Disabled). (confirmed)
- "Real" (`record_packet` -> `native_1461`, L72765-L73159), a Lua copy of the animstate foot logic, run per real cmd of
  the packet, dt = 1 tick each (cmd time = tickbase*interval - (last - cmd)*interval), reading each cmd's yaw/pitch from
  CInput (`get_visual_command`, +16/+12) (confirmed):
  - width = 1 + min(speed/(maxspeed*0.52),1)*(-0.2-0.3*walk_run), duck-blended toward 0.5 (`*0.34`).
  - foot clamp to `eye +- aim_yaw_max/min (58) * width`.
  - standing (speed <= 0.1, |vz| <= 100): approach LBY at 100 deg/s; LBY := eye, timer +1.1 s when |foot-eye| > 35.
    Moving/air: approach eye at 30+20*walk_run deg/s; LBY := eye, timer +0.22 s.
  - after the loop the drawn eye is set to the PASSED target angles: `eye_yaw = target_yaw` (cy+ext),
    `eye_pitch = target_pitch`, `eye_roll = target_roll` (0 in fake_view). The fabricated tail is NOT run through the foot
    logic. So the preview shows the foot left where the real cmds put it (around cy -+58 after the body cmd) and the
    eye/head at cy+120: a ~120-178 deg split. (confirmed)
- "Fake" (`record_fake_packet` -> `native_0075`, L64114): separate pose object (`fake_pose`), counts the valid cmds of the
  packet (skips `hide_shot_invalid_tick`), clock advances `count * interval`, uses the newest real cmd's yaw/pitch
  (+16/+12) as the eye, i.e. what a normal client-side animation of this packet would show. (confirmed)
- Note vs our server RE: the legacy server has NO same-curtime guard in animstate Update (riptide Q1) and runs an Update per
  executed cmd, so if the +120 cmd runs, the server re-clamps the foot to within 58 of it. The script's "Real" preview
  (foot not re-clamped) therefore matches the server only if the fabricated tail is NOT animated server-side. Treat the
  178 deg preview as the author's model, not verified server truth. Worth a live check with server hitboxes on a listen
  server with `sv_maxusrcmdprocessticks 0`. (inferred)

## 6. Port recipe (C++, runs after another cheat's AA)

Required hook: **WriteUsercmdDeltaToBuffer** (VClient018 index 24). Without it you cannot put more cmds in a packet than
were created, and the extended cmd IS that extra cmd. Not needed: CL_Move hook, prediction hooks (only for the
script's own hide shots), tickbase manipulation. Optional: body-yaw cmd, LBY-breaker micro-moves, visualisation.

CreateMove (end, after the other AA), per tick:
```
if (dead || +use || ladder/noclip || freeze || FL_FROZEN || grenade throw || knife/C4 attack) { pending=false; return; }
force DT off, HS off (the extra cmds eat the budget/shift headroom)
cy = cmd->viewangles.y                    // the other cheat's yaw (or base + 180 Back / +20 Forward)
st.target = { cmd->viewangles.x, normalize(cy + ext /*120 back, 110 fwd, 90 manual*/), cmd->viewangles.z }
st.cycle_cmd = cmd->command_number; st.pending = true
// optional, if the other AA has no desync of its own:
if (choked == 0 && !send) cmd->viewangles.y = normalize(cy + 2*body*side)   // body = 60 -> +-120
```
Choke must leave room: `total = min(maxcmds + 1, 61)` with `maxcmds = sv_maxusrcmdprocessticks (<=0 -> 16, cap 16)`;
need `choked + 1 < total` (persistence uses choke 2 default, 11 with breaker, never > 14).

WriteUsercmdDeltaToBuffer(this, slot, buf, from, to, isnew):
```
if (from != -1) return st.suppress ? true : orig(...);          // engine's later calls for this packet
st.suppress = false;
int* backup = (int*)((uintptr_t)buf - 0x30), *newc = (int*)((uintptr_t)buf - 0x2C);   // CLC_Move counters
int first = to, last = to + *backup + *newc - 1;
if (!st.pending || last != st.cycle_cmd || *backup > 7 || *newc < 1 || *newc > 62) return orig(...);
st.pending = false;
int total = min(maxcmds + 1, 61), E = total - *newc; if (E <= 0) return orig(...);
*newc = total; st.suppress = true;
int f = -1;
for (int t = first; t <= last; ++t) { if (!orig(this, slot, buf, f, t, true)) { restore *newc; return false; } f = t; }
CUserCmd prev = *GetUserCmd(last), fake;
for (int k = 1; k <= E; ++k) {
    fake = prev; fake.command_number = prev_last + k;   // tick_count unchanged
    fake.impulse = fake.weaponselect = fake.weaponsubtype = fake.mousedx = fake.mousedy = 0;
    fake.buttons &= ~(IN_ATTACK | IN_ATTACK2);
    if (k == E) fake.viewangles = st.target;            // the extended cmd, newest in the packet
    WriteUsercmd(buf, &fake, &prev); prev = fake;       // client.dll "55 8B EC 83 E4 F8 51 53 56 8B D9 8B 0D"
}
return !buf->IsOverflowed();
```
(`prev_last` = last real command_number; persistence writes the real cmds itself too only to re-yaw them; calling the
original per cmd is equivalent when the other AA already set their yaw.)

Expected limits (inferred, sec 2.2/5): on stock servers the budget drops the tail (only the real cmds count); where it
runs, the server re-clamps the foot to the +ext eye. Verify on a listen server (server hitboxes) before trusting the
"bigger desync" claim.
