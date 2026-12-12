# Working notes

What we've learned working on madrillasense that isn't obvious from the code. The detailed reverse-engineering
notes are the other files in `docs/` (start with `skeet_rage_modding.md` and `skeet_ragebot_re.md`).

## Setup

- **Game:** regular CS:GO legacy, launched with `-game migi/csgo` (not the CS2:GO mod). Game data and logs live in
  `migi/csgo` or the base `csgo/` folder. Verify client offsets live, since some differ from public SDKs (e.g. the
  CCSPlayerInventory SO cache is at +0xB4 on this client, not +0x90).
- **The skeet dump** is `skeet.bin`, mapped at base `0x43310000`. Static RE is done in IDA (the `.i64` is ignored by
  git; rebuild it from `skeet.bin`). Every address in the docs and code is in that mapping.
- **CRC range:** skeet checksums its code at `0x4331E000`, size `0x105B12`. Anything that patches code inside it must
  be installed before `skeet_t::extra()` (see the comments in `skeet/dllmain.cpp`). Vtables in `.rdata` and the game's
  own DLLs are outside it.

## Build and deploy

Full steps are in `CLAUDE.md`. In short:

1. Build `skeet.sln` Release|Win32 (`-p:Configuration=Release -p:Platform=x86`), without `/m`.
   `LNK1104` on `steam.exe` while it's running is expected and harmless when only skeet changed.
2. Copy `Release\skeet.dll` over `%TEMP%\skeet.dll`. While CS:GO has it loaded the file is locked: wait for the game
   to unload it. Never kill csgo.exe to free it.
3. Copy changed `lua\` scripts into the CS:GO folder, where skeet loads scripts from.

## Debugging

- `madrilla_hang.log` (CS:GO folder): `skeet/hang_watch.cpp` logs every thread's stack after 5 s without a response,
  (no in-process dump for hangs any more: `MiniDumpWriteDump` on our own process deadlocked the game). It also logs who ended the game (ExitProcess, TerminateProcess, LuaJIT panics) and writes
  `madrilla_crash.dmp` for crashes. It never ends the game itself.
- `lua/madrilla_debug.lua` turns on the console log (`migi\csgo\madrilla_console.log`) and starts the debug server
  (`skeet/debug_server.cpp`) that the madrillasense MCP tools use to run Lua and read memory in the live game.
- Steam's `dumps\crash_csgo.exe_*` folder can also hold dumps from other CS:GO installs (Divinity, a 2018 build):
  check each dump's csgo.exe path and ignore those.

## Lua API added in C++ (`skeetsdk.*`)

Registered in `skeet/ui_tabs.cpp` (`RegisterLuaApi`); the comments in `skeet/rage_hooks.hpp` are the reference.

| function | what it does |
|---|---|
| `exploit_state()` | defensive ticks, shift window, exploit mode (1 DT, 2 hide shots, 3 fake peek), charged ticks, swapped shot, recent shot, choked, cmd number. Read it in `run_command`. **`charged` is a guess** (`exploit_tick - tickbase - 1`), not verified live. |
| `rage_target_damage(index, damage)` | minimum damage for one player only (final damage, no "HP + n" encoding); -1 clears. Inline hook on `rage_scan_record` 0x4335CD37, which only reads the target's own `cfg.min_damage` copy. |
| `server_hitboxes(index [, duration, mono])` | the server's hitboxes through the debug overlay. Listen server only (offline / local). Signatures for the current `server.dll`; the 2018 `UTIL_PlayerByIndex` pattern `85 C9 7E 2A A1` no longer matches. |
| `rage_override`, `rage_last_shot`, `rage_skeet_state`, `net_info`, `fake_latency`, ... | older ones, see `rage_hooks.hpp` |

## Lua scripts added recently

- `shot_logger.lua`: one JSON line per ragebot shot in `shot_log.jsonl` (CS:GO folder) for resolver / prediction
  work: the aim (hitgroup, damage, hitchance, backtrack), the target's state at fire and at the result (angles,
  lower-body yaw, animated body yaw, choke history, simtime going backwards, player-list settings), our exploit and
  network state, and how far the bullet passed from the aim point (`miss_distance`: small on a miss = resolver or
  prediction, large = spread). gamesense's `writefile` can't append, so it rewrites the file and rotates at 3000 lines.
- `head_hidden_baim.lua`: when an enemy's whole torso (pelvis to upper chest) is hittable and the head isn't, forces
  body aim on them and lowers their minimum damage to the best body damage (per player, via `rage_target_damage`).
- `server_hitboxes.lua`: draws server hitboxes on every player (listen server only).
- `anti_skeet.lua`: anti-aim against skeet's resolver, based on `docs/skeet_resolver_flaws.md` (pitch 69, timer
  reset, flip on miss / hit). Not tested against real skeet users yet.
- `anti_neverlose.lua`: while you and a Neverlose user (cheat revealer, voice packets) can hit each other or will in 0.3 s, holds Never slide + body yaw
  jitter and turns freestanding body yaw off (`docs/nl_resolver_safepoint_re.md` 5b no. 2, 11, 12); optional random wide yaw and pitch 0 (8.3). Not tested live.

## Findings

- **Join freeze on long-running servers (fixed).** C_BaseEntity's `m_flSimulationTime` proxy (client+0x1E3BC0) runs
  an interpolation catch-up (client+0x1E86F0) while `cl_simulationtimefix` is 1:
  `for (t = old; t < new; t += interval)`. Past 2^18 s of server time (~72 h of uptime at 64 tick), a float can't hold
  `t + 1/64`, `t` never moves, and the game hangs right after loading in. `skeet/rage_hooks.cpp` wraps that proxy and
  turns the convar off while the server clock is past 200,000 s (back on below it). Seen on two HvH servers
  (~5.5 days of uptime).
- **skeet's resolver** only starts correcting a player after ~1.2 s of pitch > 70 while choking, or |LBY − eye| > 40,
  or instantly on a simtime discontinuity (DT / defensive). Details and the safe-point notes in
  `docs/skeet_resolver_flaws.md` (from the reconstruction, not all verified on the dump).
- **Menu window object** at `*(0x4347691C)`: +0x08 HWND, +0x0C position, +0x14 size, +0x54 tabs vector. Tab icons that
  don't fit a short menu are hidden in `ui_tabs::HideOverflowIcons`.

## Not verified yet

- `exploit_state()` live with DT / hide shots, and whether it updates with the ragebot off.
- `rage_target_damage` / `head_hidden_baim.lua` against a real head-hidden target.
- The simtime fix on a real long-uptime server.
- The glove back-plate tint changes in `skeet/glove_tint.cpp` / `lua/glove_color.lua` (still being tested).
