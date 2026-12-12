# madrillasense bug review (read-only review, running file)

IDs are stable; new findings are appended. Ranked by severity within each batch (S1 crash / corruption, S2 wrong behaviour that matters,
S3 minor). Confidence: confirmed (code or live log proves it) / plausible (needs a live or IDA check).
IDA (ida-pro-mcp) was unreachable during batch 1. It was used later for the xmm liveness checks and the discharge patch-site check (see "IDA check of the discharge patch sites" in batch 3).
If a fixer edits code after a finding was written, it is noted on the finding instead of re-reviewing.

## Batch 1: discharge quick stop (rage_aimbot.cpp, rage_hooks.cpp, dt_*.lua)
Live evidence: %TEMP%\madrillasense_stop.log, %TEMP%\madrillasense_shift.log (843 shifts).

### B1 (S2, confirmed live) ~9% of discharge requests never shift
- **Status: PARTIAL (diagnostic added, cause still open).** ExploitExecuteHook now logs a `DISCHARGE NO SHIFT` line to madrillasense_shift.log for a discharge cmd that did not shift: charged/needed/max, E.flags before (needs 9), sendpacket, choked, ring 0x1C4 before/after, mf before/after. IDA: the slot 7 gates before 0x43359EFC are sendpacket (0x43359E54), a per-ws byte (0x43359E82), E.flags&9 (0x43359E94), ring min <= 0 (0x43359EF6). Needs a live session to read the new lines.
- Where: `skeet/rage_aimbot.cpp:1357` DischargeStop / slot 7; diagnosis blind spot at `skeet/rage_hooks.cpp:133`.
- Problem: 26 of 285 requests (full charge, block 0, choked 0 or 1, `discharge ok`) are followed by a tick with the same charge and no
  shift-log entry (e.g. 18:12:53.519..627, 7 ticks at 14/14). ExploitExecuteHook only logs when the charge drops, so the failing gate is invisible.
- Scenario: a fast peek gets a plain stop (~93 ms) instead of the discharge, while the trace says "discharge".
- Fix: in ExploitExecuteHook, when `ws->cmd_number == discharge_cmd`, log E.flags (needs 9), `*ws->sendpacket`, g_move_flags,
  chokedcommands and E+0x1C4 before and after the original whatever the charge does. Suspects: E.flags&1 clear (0x43359E8C),
  sendpacket false at slot 7, ring min 0 (`jle` 0x43359EF6).

### B2 (S2, confirmed) 0x100000 shift request re-set after slot 5 consumed it
- **Status: FIXED.** KeepDischargeSend(ws, request): the slot 4 call (before slot 5) still sets 0x100000, the slot 6 call only re-sets the send bits. EndExploitExecute also clears 0x100000 after slot 7 on the discharge cmd.
- Where: `skeet/rage_aimbot.cpp:1497` (KeepDischargeSend), called from FakelagOnShotHook `skeet/rage_hooks.cpp:110` (slot 6, after slot 5).
- Problem: 255 of 843 slot 7 runs exit with 0x100000 still set. Harmless after a real shift (next slot 5 sees charged < needed and clears it).
- Scenario: (a) slot 7 didn't shift (B1): next tick slot 5 sees full charge + 0x100000 and does an unclamped full non-shot shift
  (13-14 ticks, 0.5 block, slow-path cmds), the whole DT charge thrown away. (b) DT switched off: the mode-0 path never clears the bit,
  so it fires a full shift as soon as DT is back and charged.
- Fix: in the slot-6 call only re-assert the send bits (split KeepDischargeSend), or clear 0x100000 in ExploitExecuteHook after the
  original when `cmd_number == discharge_cmd`.

### B3 (S2, confirmed code) LimitShotShift caps every shift on an IN_ATTACK cmd
- **Status: FIXED.** LimitShotShift caps only a real DT shot: IN_ATTACK && E.mode (0xF4) == 1 && ws->exploit_mode == 1 && (ws->flags & 0x400) && item != 31.
- Where: `skeet/rage_aimbot.cpp:1484-1490`.
- Problem: only checks IN_ATTACK + shot_shift_limit. Also clamps hide-shots (mode 2) shifts, Defensive / force_defensive shifts and ticks
  where attack is held but the gun can't fire, and Slot7Clamp then writes E+0x124 = 0 (instant recharge) for them.
- Scenario: SSG ticked in dt_shot_ticks.lua + hide shots on: every HS shot shifts 4 instead of the full charge.
- Fix: gate on `E.mode == 1 && ws->exploit_mode == 1 && (ws->flags & 0x400) && ws->item_id != 31`.

### B4 (S2, plausible) Leftover partial charge spent on later stops
- **Status: SKIPPED (needs user decision).** Requiring a full charge or adding a cooldown changes the tuned discharge gates.
- Where: `skeet/rage_aimbot.cpp:1375`.
- Problem: DischargeStop accepts any charge >= 1 (partial-charge patch) and has no cooldown, so the remainder after a capped DT shot or an
  earlier discharge is spent on the next stop; DT re-arms later. Log shows back-to-back DISCHARGE requests (18:14:50.541 / .554).
- Fix: require `charged >= needed`, or skip while `E+0x124 > 0` / within N cmds of `discharge_cmd`.

### B5 (S3, plausible) dt_opts = 0 can leak past slot 7
- **Status: NOT A BUG.** IDA: `test esi, esi` at 0x43359F0A tests ws ([ebp+8], already dereferenced), so the jnz is always taken and the bytes after it are junk. Scanning 0x43359F1A..0x4335B699 finds no branch out (only junk-decoded retn / jmp), so slot 7 always reaches the reset at 0x4335B699.
- Where: `skeet/rage_aimbot.cpp:1223`.
- Problem: only slot 7's own 0x4335B699 resets 0x43468488 to -1. An early exit between 0x43359EFC and the loop (`test esi, esi`
  0x43359F0A) leaves 0, and normal quick stop loses opts bits 1..3 (slow walk to accurate, move between shots) until the next full shift.
- Fix: write dt_opts only in ExploitExecuteHook before the original and restore -1 after it.

### B6 (S3, confirmed code) extra_full_stop only cleared by LimitShotShift
- **Status: FIXED.** extra_full_stop is also cleared at the top of Tick and after slot 7 (EndExploitExecute in ExploitExecuteHook). Not in Slot7Clamp: StopDecisionOr reads it inside slot 7's loop.
- Where: `skeet/rage_aimbot.cpp:1486`.
- Problem: if a fake lag slot isn't called on a tick, it stays true and the ChargeCompare patches accept a partial charge for a
  Lua force_defensive request too.
- Fix: also clear it in Slot7Clamp (`mov extra_full_stop, 0`) and at the top of Tick.

### B7 (S3, confirmed code) NativeDischargeStop ignores booleans
- **Status: FIXED.** NativeDischargeStop uses ReadToggle, falling back to the current value.
- Where: `skeet/rage_hooks.cpp:779`.
- Problem: ReadNumber only; `discharge_stop(true/false)` (documented at rage_aimbot.cpp:1204) is silently ignored.
- Fix: use ReadToggle.

### B8 (S3) dt_mode_switch.lua
- **Status: FIXED.** It now uses globals.tickcount() and treats a negative difference as expired. It remembers the DT mode from before its first override and restores it on checkbox off and shutdown. The per-extra-cmd setup_command is left alone (harmless).
- Where: `lua/dt_mode_switch.lua:55-59`.
- (plausible) command numbers restart on reconnect: `command_number - last_target_tick` goes negative, passes `<= hold`, Offensive sticks
  until the counter catches up. Fix: `globals.tickcount()`, treat a negative difference as expired.
- (confirmed) hold counted in command numbers, which jump by n+1 per shift: a 16 "t" hold can expire in one shift.
- (confirmed) overrides the DT mode every tick and never restores the user's choice on checkbox off / shutdown.
- (confirmed, harmless) setup_command also fires per slot 7 extra cmd, so ui.set / discharge_stop run mid-shift.

### Checked OK (batch 1)
Stub esp offsets (+4 for the return address), flags surviving `ret` + nop for the `jl`, Slot5Clamp flags as the original `add`,
StopDecisionOr keeps eax, signed cmovg / jle, AccurateSpeed thunk (no stack args; works live), mid-choke room (choked + 1 + n <= maxproc;
66/72 mid-choke requests shifted), slot 5 / slot 7 clamp consistency for the tickbase ring, 0.1 s block (E+0x124 counts down live, so
docs/skeet_tickbase_shift_re.md 7(d) "no decrement" is wrong), thread safety (all game thread), dt_shot_ticks.lua item defs.
Minor: predictive `!(move_flags & 8)` at rage_aimbot.cpp:1582 is always true (bit just masked off); SimulateBrake runs twice on
predictive stop ticks; both debug logs grow unbounded and fflush per line on the game thread.

## Batch 2: whole project
Files: 30k lines of own C++ (skeet/*.cpp|hpp minus Json/MinHook/SkeetSDK headers) + steam/steam.cpp. Groups: ragebot / hooks
(rage_*.cpp, debug_server, hang_watch, crash_report), ESP / visuals (esp_*, chams_extra, glove_tint, grenade_camera, renderer_blur,
entity_icon, shared_esp, cheat_revealer, player_preview), inventory / skins (inventory, skin_models, cs2_glove_bake), UI / Lua bindings
(ui_*, menu_anim, feature_binds, fontawesome, config_*, persist, lua_loadstring_guard, jit_lib, voice_message), loader (dllmain,
skeet.cpp, saver.cpp, steam/steam.cpp).

### B9 (S1, plausible) saver.cpp config parse reads past the data and memcpy is unbounded
- **Status: FIXED.** The loop walks offsets from sizeof(ConfigHead) and stops at the first unit whose header or data doesn't fit in `size`. The LARRAY memcpy is clamped to sizeof(OnStartupHash). RegDeleteValueW uses `regkey` (HKCU\SOFTWARE).
- Where: `skeet/saver.cpp:37-56`, `:84`.
- Problem: the loop tests `cursor - header < size`, but each unit is read at `cursor + sizeof(ConfigHead)` (12 bytes further). After the
  last real unit `cursor - header == size - 12 < size`, so one more "unit" is parsed from uninitialised allocator memory past the value
  (and possibly more, as cursor advances by its garbage data_size). `LARRAY` does `memcpy(Menu->OnStartupHash, data, data_size)` with no
  bound: OnStartupHash is uint32_t[128] (512 B), data_size is uint16 (up to 65535).
- Scenario: a garbage trailing unit with type 6, or a registry value with a long LARRAY, overwrites CMenu past +0x320 -> crash in the
  menu at startup; other garbage types write random colors / hotkey / pos.
- Fix: loop while `off + 12 + sizeof(ConfigDataUnit) <= size` and `off + 12 + sizeof(ConfigDataUnit) + unit->data_size <= size`; clamp
  the memcpy to `sizeof(Menu->OnStartupHash)`.
- Also (S3, confirmed): `RegDeleteValueW(HKEY_CURRENT_USER, ...)` at :28 deletes from the HKCU root, but the value was read from
  `HKCU\SOFTWARE` (`regkey`), so a bad-type value is never removed. Use `regkey`.

### B10 (S3, confirmed) steam.exe prints dangling strings
- **Status: FIXED.** Inject returns std::string. It applies once steam.exe is closed and rebuilt (LNK1104 while it runs).
- Where: `steam/steam.cpp:99-127`, `:157`.
- Problem: `skCrypt(...)` yields a temporary skCrypter (the macro's lambda `return crypted;` copies it); `Inject` returns its decrypted
  `char*`, which points into that temporary, destroyed at the end of the return statement. `std::cout << Inject(...)` reads dead stack.
- Scenario: garbage / truncated status line in the loader console (no effect on the game).
- Fix: return a `std::string` (or an enum and print in main).

### B11 (S3, confirmed) dllmain thread entry has the wrong calling convention; busy spin
- **Status: FIXED.** `static DWORD WINAPI thread(LPVOID)` with `return 0`, no cast at CreateThread, Sleep(10) in the serverbrowser wait.
- Where: `skeet/dllmain.cpp:23`, `:35`, `:102`.
- Problem: `static void thread(HMODULE)` (cdecl, void) cast to LPTHREAD_START_ROUTINE (stdcall, DWORD): esp is 4 off on return and the
  exit code is garbage. Harmless today (the thunk exits right away). `while (!GetModuleHandleA("serverbrowser.dll"));` burns a core
  while the game loads.
- Fix: `static DWORD WINAPI thread(LPVOID)`, `Sleep(10)` in the wait loop.

### Checked OK (batch 2 so far)
esp_styles stubs (Ammo/Name/Distance/Arrow/Bone/Layout/Box/Health): pushad/popad + flags from `test al,al` survive popad; IDA: no xmm
register is live across any of the 8 sites (C++ callees clobber xmm0-7). esp_dpi FontSet/FontSlot/FontScale/LoopBegin/AfterLoop stubs:
stack offsets right (pushad+pushfd+ret = 0x24), no live xmm at 0x433AD5FC / 0x433AD626. chams_extra HistoryStub (ecx slot rewrite, no
live xmm at 0x434066DF) and its 12-byte prologue trampoline (position independent, no jumps into it). rage_hooks ScanHook trampoline,
resolver-fix stubs (disabled), SimtimeProxy convar vfuncs 13/16. hang_watch Hotpatch (only known prologues).

### B12 (S2, confirmed) debug server: unauthenticated memory write / Lua exec, enabled in every build
- **Status: PARTIAL.** Fixed: SO_RCVTIMEO 5 s on each client socket, and a generation check so a late lua_exec reply only answers the chunk that was polled. SKIPPED (needs user decision): token auth and `enabled = false` would break the madrillasense-mcp client.
- Where: `skeet/debug_server.hpp:18` (`enabled = true`), `skeet/debug_server.cpp:64` (WriteMemory), `:101` (LuaExec), `:299` (Serve).
- Problem: any local process can read / write csgo.exe memory and run Lua through 127.0.0.1:27100 with no token. FromBrowser only
  stops browsers. Serve is single-threaded with no recv timeout: one client that connects and sends nothing blocks the server forever.
  A late Lua reply from a timed-out lua_exec is taken as the reply to the next one (lua_waiting is true again by then).
- Scenario: any program on the PC (or a stuck tool) pokes game memory; a half-open connection makes every later MCP call hang.
- Fix: require a random token (written to %TEMP% at start, sent as a header); `setsockopt(SO_RCVTIMEO)` on the client socket; tag
  lua_exec requests with a sequence number. Keep `enabled` false for builds you share.

### B13 (S3, plausible) VEH shows a MessageBox for every first-chance AV inside the cheat image
- **Status: SKIPPED (plausible, needs a live check).** The box is the user's crash report path, and no handled AV inside skeet has been shown to trigger it. Don't change working behaviour on a guess.
- Where: `skeet/skeet.cpp:250-256`.
- Problem: the vectored handler runs before SEH, so an AV that skeet code would catch itself (__try around entity reads) still pops a
  modal MessageBox, on whatever thread faulted (render thread included), then continues the search. `static size_t c` / `static int i`
  in the handler are unsynchronised if two threads hit int3 replays at once.
- Fix: only report from an unhandled-exception filter (SetUnhandledExceptionFilter / hang_watch's), or log instead of MessageBox.

### Checked OK (rage tick)
Rescan banks (`restored[2][65][5]`): Early / probe rescans use bank 1, so the main winner's record survives. `extrapolated[65]` is shared,
but the rescan only runs when the main hitchance already failed, so no shot uses the overwritten record. Lua natives that read the stack
(chams_extra, esp_styles, glove_tint, grenade_camera, inventory, player_preview ReadNumber) all check lua_type first.
inventory.cpp: SyncFromCfg guarded by __try + catch; recv proxy / equip hooks on the game thread.
Note: rage_hooks.cpp line numbers shifted during the review (a fixer is editing it); B2 / B7 line refs are from the original file.

### B14 (S2, confirmed) skeetsdk.open_path / list_files hand any Lua script process launch and directory creation
- **Status: FIXED.** New InGameFolder() resolves the path with GetFullPathNameA and requires it to be under csgo.exe's folder. list_files checks it before CreateDirectory; open_path also requires an existing directory, so it never ShellExecutes a file or URL. The only caller (esp_extras.lua) uses game-folder paths. os / io are not exposed by any desandbox code in this repo.
- Where: `skeet/esp_styles.cpp:646-651` (NativeOpenPath), `:614-619` (NativeListFiles, `CreateDirectoryA` on any path).
- Problem: `skeetsdk` is a global table every loaded script sees. `skeetsdk.open_path("C:\x\evil.exe")` (or a URL / .lnk / .bat)
  runs it through ShellExecute; list_files creates any directory it is handed. A workshop / pasted script gets code execution even where
  skeet's sandbox blocks io / os. (Moot if the lua-desandbox work already exposes os.execute to every script.)
- Fix: only open paths under the CS:GO folder (canonicalise with GetFullPathName, compare the prefix) and only directories, or
  explorer.exe with `/select,`; same prefix check before CreateDirectory.

### B15 (S3, confirmed) shot_logger.lua: DT impacts land on the wrong shot; full rewrite per shot
- **Status: FIXED.** last_fire is gone. Each impact goes to the pending shot whose eye -> aim line it lies closest to, and a shot keeps its furthest impact. Pending shots older than 10 s are dropped. The file is rewritten every 10 shots, on round_end and on shutdown, instead of per shot (a crash loses at most 9 lines).
- Where: `lua/shot_logger.lua:165-168`, `:18-25`.
- Problem: bullet_impact events arrive a round trip after the shot, so with a double tap the first shot's impacts arrive after the second
  aim_fire set `last_fire = shot2`: shot 1 gets no impact (miss_distance nil) and shot 2's impact may be shot 1's. Also `flush` rewrites
  the whole file (up to 3000 JSON lines, several MB) on every hit / miss, on the game thread: a growing hitch per shot. `pending`
  entries for shots that never get aim_hit / aim_miss (disconnect, map change) are never dropped.
- Fix: keep fires in a FIFO and attach impacts to the oldest shot without a result (or match by impact tick ~ fire tick + latency);
  write only the new line with a second rolling file, or flush every N shots / on round_end; clear `pending` on level change.

### B16 (S3, plausible) head_hidden_baim.lua: plist value restore by entindex, traces per extra cmd
- **Status: FIXED.** Runs once per globals.tickcount(), so a DT shift's extra cmds don't re-trace. A nil original is stored as "-". On player_disconnect the player is unforced while the entindex is still theirs.
- Where: `lua/head_hidden_baim.lua:98-117`.
- Problem: `forced[player]` keeps the old "Override prefer body aim" by entindex; a player leaving and another taking the index gets the
  first player's value written back on unforce. If plist.get returns nil the next tick re-reads our own "Force" as the original and it
  sticks. setup_command also runs once per slot 7 extra cmd, so up to 6 trace_bullet per enemy x (n + 1) cmds in one frame on DT shifts.
- Fix: clear forced / lowered on player_connect_full / player_disconnect / level change; store `false` for a nil original; skip work when
  `cmd.chokedcommands` / command_number didn't advance from a real cmd (or rate-limit to once per tick via globals.tickcount()).

### Checked OK (Lua in scope)
esp_flag_filter.lua (mask bits, shutdown restore 0xFFFFFFFF fits the native's range). desync_fakewalk.lua (choke budget <= maxproc - 2,
releases on attack / key up; the discharge forcing a send mid-cycle only shortens that cycle). dt_shot_ticks.lua item defs.
lua_loadstring_guard / config_scripts / ui_tabs inline hooks: every copied prologue is whole position-independent instructions.
voice_message Capture: bounded copy (max_bytes), SSO layout check, queue under SRWLOCK; NativePoll's 14 pushes fit LUA_MINSTACK (20).

### B17 (S3, plausible) feature_binds: WndProc holds the overlay lock while handling input
- **Status: SKIPPED (plausible, not seen live).** Handle() only touches the overlay / menu element state, and no wait on the render thread is visible in it. Queueing input would be a larger change without an observed freeze.
- Where: `skeet/feature_binds.cpp:833-845` (WndProc) and `:925` (Overlay, the menu render).
- Problem: one recursive_mutex is held across Handle() on the window thread and across the whole overlay draw. If the draw runs on the
  render thread (mat_queue_mode 2) and anything Handle() reaches waits for the render thread, the two deadlock; esp_dpi.cpp documents
  exactly this freeze for the font lock. Not seen live.
- Fix: in WndProc, copy the input into a small queue under the lock and process it in Overlay, or use try_lock in Overlay and skip the
  frame when it's held.

## Coverage of batch 2
Read in full or at the patch / hook / native level: steam.cpp, dllmain.cpp, saver.cpp, skeet.cpp (VEH), rage_hooks.cpp, rage_aimbot.cpp
(Pick, hitchance, Tick, discharge), esp_styles.cpp stubs + natives, esp_dpi.cpp stubs, chams_extra.cpp, hang_watch.cpp hotpatch,
debug_server.cpp, inventory.cpp hooks, voice_message.cpp capture / natives, lua_loadstring_guard / config_scripts / ui_tabs inline hooks,
grenade_camera RenderView hook, feature_binds WndProc, jit_lib SetParam, glove_tint threads / ReadNumber, fake latency SendDatagram.
Pattern sweeps over all files: unbounded string ops (none), Lua stack reads without a type check (none), naked stubs (all checked).
Not reviewed line by line in batch 2: menu_anim, renderer_blur, ui_children, ui_listbox, ui_texture, persist, config_files, entity_icon,
player_preview, cs2_glove_bake, fontawesome, crash_report, the rest of glove_tint / cheat_revealer / esp_dpi. Embedded Lua sources inside
the C++ files (cheat_revealer, persist, entity_icon) were skipped. All of these were covered in batch 3 (below).

## Batch 3: the files batch 2 skipped, plus a re-check of the B1-B13 fixes

### Re-check of the fixer's changes (read-only, `git diff` of the files below as of 21:26)
No new bugs found in the fixes.
- rage_aimbot.cpp: the LimitShotShift gate, KeepDischargeSend(ws, request), EndExploitExecute (clears extra_full_stop, and clears 0x100000 on the discharge cmd), the Tick reset, and the DischargeAllowed / DischargeCmd getters are all correct.
- rage_hooks.cpp: the slot 4 / slot 6 split is correct. So is the DISCHARGE NO SHIFT log (before/after the original). The non-firearm path clears stop bit 8; Pick already returns "not a firearm" there, so QuickStop never ran for grenades anyway. NativeDischargeStop uses ReadToggle.
- saver.cpp: the unit loop is bounded (`off + sizeof(ConfigDataUnit) <= size`, plus a data_size check). sizeof(ConfigDataUnit) is 8 with the uint16_t LinkedType. The memcpy is clamped to OnStartupHash, and RegDeleteValueW uses `regkey`.
- dllmain.cpp (WINAPI thread, Sleep(10)) and steam.cpp (std::string return): correct.
- debug_server.cpp: SO_RCVTIMEO and the lua_gen / lua_polled_gen check are correct. B12 is still partial: there is still no auth token, and the server is still on by default.
- esp_styles.cpp (B14): InGameFolder compares the full path's prefix with csgo.exe's folder. The callers in esp_extras.lua pass GetGameDirectory paths, which resolve inside that folder, so they still work.
- dt_mode_switch.lua, head_hidden_baim.lua, shot_logger.lua: correct as described in their Status lines.
- B1: still open. The slot 7 gates the fixer listed (sendpacket, the per-ws byte, E.flags&9, ring min) match the suspects. The new log line will show which one stops it.

### B18 (S2, confirmed code) config_files: config names that differ only in case share one file, and one config's data overwrites the other's
- **Status: FIXED.** New FileNamesOf(configs): when names collide case-insensitively, their A-Z are escaped as %XX (NameOf already decodes it), so "HvH" -> `%48v%48.cfg` and "hvh" -> `hvh.cfg`. `mirrored` is now a case-insensitive set of the files written, and deletion compares files, not names. A moved name's old plain file is deleted. At startup, the folder no longer overrides store names in such a collision group (the shared file held only one of them). Known limits (ponytail comments): only ASCII case is escaped, and an outside edit of a collision-group file made while the game was closed is lost once.
- Where: `skeet/config_files.cpp:163-194` (FileNameOf), `:331-346` (WriteFolder), `:417-423` (Start).
- Problem: FileNameOf escapes only illegal characters. On NTFS, which is case-insensitive, the names "HvH" and "hvh" both become `hvh.cfg`
  (one file). WriteFolder writes both configs to that file, so the second one wins. LoadFolder gives back a single name for it.
- Scenario: the store has "HvH" and "hvh". On the next launch, Start merges in the folder ("the folder wins when both have a name"). The surviving name gets the
  other config's data, `configs != from_store`, and StoreFromFolder rewrites the cheat's store with it. Any later folder
  change does the same through `StoreFromFolder(LoadFolder())`, which also drops the other name from the store. The user's config is
  silently replaced. The deletion loop in WriteFolder can also delete the shared file when only one of the two names is removed.
- Fix: escape upper-case letters in FileNameOf (for example `A` -> `%41`; NameOf already decodes %XX), or add a `~<n>` suffix when a lower-cased
  name collides.

### B19 (S3, plausible) config_files: at startup, a stale folder copy overwrites a newer store save
- **Status: NOT CHANGED (user decision, 2026-11-26).** Keep "folder wins": copying a config in always works, and the rare stale-file overwrite is accepted.
- Where: `skeet/config_files.cpp:415-423`.
- Problem: the startup merge always lets the folder win. Cases where the store's copy is the newer one:
  - the config was saved while the sync wasn't running (vanilla skeet, or Start had not run yet);
  - an earlier WriteIfDifferent of that file failed (the file was locked by an editor or antivirus).
- Scenario: in either case, the old `.cfg` replaces the newer save in the store at launch, with no prompt.
- Fix: prefer the newer copy by timestamp (StampOf(file).written against the store's write time), or let the folder win only for names the
  store doesn't have.

### B20 (S3, plausible) player_preview: a crash caught by the SEH guard leaves the render context pushed
- **Status: FIXED.** Render records how far it got (render_stage, render_context, and the frustum moved to file scope). After a fault, Paint runs a guarded RenderCleanup that clears the forced material override and SuppressEngineLighting, then pops the view / render target / viewport, then EndRender + Release, up to the stage reached. It only runs after a crash.
- Where: `skeet/player_preview.cpp:467-471` (Guarded) around Render `:320-463`.
- Problem: Render calls BeginRender, PushRenderTargetAndViewport, Push3DView, sets the forced material override and
  SuppressEngineLighting, and only undoes them at the end. If anything in between faults, `__except` swallows the fault and nothing is popped. The
  preview turns itself off, but the material system keeps the extra render-target / view push, the override material and
  suppressed lighting. With B13's VEH, the user also sees a MessageBox first.
- Scenario: a stale `model` or a bad chams material faults inside CMergedMDL::Draw. The world renders with skeet's chams material
  forced, or into the wrong viewport, until a map change; or the next PopView unbalances the stack.
- Fix: use `__try / __finally` (or a second guarded cleanup step) that always runs the pops that the pushes before the fault need.
  At minimum, reset the forced material override and SuppressEngineLighting.

### B21 (S3, confirmed code) player_preview: the capture keeps copying after the script stops asking
- **Status: FIXED.** Paint's "not asked / lapsed" early return now takes swap_lock and sets settled = 0, last_drawn = false, so Capture stops copying.
- Where: `skeet/player_preview.cpp:504` (Paint returns early) and `:627` (Capture's settled check).
- Problem: when the request lapses (the script's paint stopped calling, or the user switched tabs), Paint returns before it updates
  `settled` / `source`. Capture still sees `settled >= 3` and StretchRects the old `source` region (menu pixels) into the texture
  every frame.
- Scenario: the user leaves the tab and comes back. The texture holds whatever was under that spot, and with settled still >= 3 the first
  1-2 frames after coming back (queued frames) show it before the model is drawn there again. It also costs one StretchRect per frame
  while nothing shows the texture.
- Fix: in Paint's early return, take swap_lock and set `settled = 0` (or have Capture skip when `now > request.until`).

### B22 (S3, plausible) cheat_revealer: detector state and users stay tied to an entindex across server changes, or while the revealer is off
- **Status: FIXED.** player_connect_full runs with the revealer off too. Our own connect clears shown icons, `users` and every detection table (new clear_detections, which also handles nl's sig_count / found sub-tables). Another player's connect clears that slot, nl sub-tables included.
- Where: `skeet/cheat_revealer.cpp:719-733` (player_connect_full), `:328-357` (get_players cleanup, called only from paint).
- Problem: `users` and every `detection_storage_table.*[target]` are keyed by entindex. They are reset only by player_connect_full (which
  returns early when the checkbox is off) and by get_players (which runs only while scoreboard icons are on).
- Scenario:
  - You join another server. Players who were already in it don't fire player_connect_full for you, so their slots keep the
    previous server's detector counters (for example ft's counter, which never decreases) and fire false detections sooner.
  - With the revealer off while slots change hands, turning it back on shows the old occupant's cheat as an ESP flag on the new player.
- Fix: on the local player's player_connect_full (and on level change), clear every detection table, not only `users`. Run that handler
  whether or not the checkbox is on. Or key both tables by steam64, the way `memory` already is.

### IDA check of the discharge patch sites (skeet.bin.i64, via ida-pro-mcp)
All six sites the shift clamp patches were checked: 0x43359EFC (14 bytes), 0x433666AB (11), 0x43366A3E (6), 0x4336708C (6),
0x4335B439 (7) and the guard bytes at 0x4335B436.
- Their bytes match the `original` arrays in `rage_aimbot.cpp:1317-1329`.
- Each patched range starts and ends on an instruction boundary.
- No code reference lands inside a patched range, so no branch jumps into the nop padding.

The stub inputs match the comments:
- Slot 7, at 0x43359EFC: eax = n, edx = E, and n is at [esp+24h]. The stub writes [esp+28h], which is +4 for the return address.
- Slot 5, at 0x433666AB: ecx = n_pre and [esp+18h] = choked. The stub reads +1Ch and writes +24h.
- The value after both sites: the next call (max_choke_ticks) reloads ecx before using it, so the clamped ecx doesn't leak into it.
- StopDecisionOr: the flags it changes are dead (the next instruction is a `mov`).

Both slots compute n the same way: min(maxproc - choked - 1, E+0x104, the minimum over the 0x1C4 ring). This confirms the batch 1 claim that the tickbase ring stays consistent.

It also confirms the B1 suspects, in the order slot 7 checks them:
1. *sendpacket (0x43359E54)
2. a per-ws byte (0x43359E82)
3. E.flags & 9 == 9 (0x43359E94)
4. n <= 0 after the ring min (0x43359EF6)

One addition: a ring entry of 0 makes n = 0, so no shift happens even with a full charge.

### Checked OK (batch 3)
- menu_anim: the Render trampoline (7-byte prologue, whole instructions).
  - SetBounds / ResetBounds vtable wrap: Install runs once, so the wrap can't wrap itself.
  - The flush slot is hooked only when it still holds the original. player_preview chains on it.
  - CapturePreview runs under preview_lock with range-checked texture entries. Tab slide: child counts capped at 64, and visibility is saved and restored.
- renderer_blur: QueueBlur is `__fastcall` with 4 stack args (`retn 10h`, same as the original).
  - The rect list moves under a mutex. The per-frame render targets are released before present, and the state block is restored.
- ui_children: the overflow buffers are per filler and rotated, and the fallback on a failed resize is the game's own 1024.
- ui_listbox / ui_texture / persist / entity_icon / fontawesome / esp_dpi:
  - Lua stack balance (find_table / get_field / set_top) is right in every RegisterLuaApi / Install*Wrapper.
  - ReturnTrue relies on LUA_MINSTACK.
  - The vtable copies include vtable[-1], and the destructor unregisters under the SRW lock.
  - persist's encode / decode round-trips (lengths, nan / inf, depth and cycle checks), and its byte accounting stays consistent.
  - The PNG writer is correct: stored zlib blocks, adler32, CRC32 per chunk.
  - FontAwesome's size query and fill in GetFontUnicodeRanges agree, and it patches all-or-nothing.
  - esp_dpi takes the font lock with TryAcquire only, and the lock is always released by the end command that every recorded begin gets.
- glove_tint: the CS2 bake is cached by placement, and glove_color.lua debounces the sliders (cs2_dirty_at).
  - keep_newest's `"normal.bmp"` rewrite is the right length.
  - The startup sweep pattern `glove_cs2_*.bmp` does not match the `glove_cs2c_*` cache, so the cache is kept as intended.
  - The sleeve-table write is validated, and the glove_hd patch is byte-checked.
- crash_report: has a reentrancy guard. The stack walk is bounded by the TEB stack top and VirtualQuery checks.
- cs2_glove_bake.hpp: math only. The callers guarantee `size >= 1`, square raw / corr, and a non-empty pattern. A 1x1 kit with a normal map would read
  out of bounds in the emboss's one-sided differences (`h(row, 1)`), but the ported kits are never that small.

## Coverage (all batches)
- Every `.cpp` / `.hpp` in `skeet/` and `steam/` has now been read in full, or at the patch / hook / native level for the very large ones (rage_aimbot,
  rage_hooks, inventory, skin_models, esp_styles, feature_binds), with pattern sweeps across all of them.
- The embedded Lua in cheat_revealer, persist, entity_icon, ui_listbox, ui_texture and esp_dpi has been read.
- Lua scripts in scope: dt_shot_ticks, dt_mode_switch, esp_flag_filter, head_hidden_baim, desync_fakewalk, shot_logger (plus the glove_color.lua
  slider debounce, for B-check only).
- Not covered: the rest of `lua/` (out of scope by request), `tools/`, and IDA re-verification of the RE docs' byte claims beyond the xmm
  liveness checks and the fixer's B1 / B5 notes.
