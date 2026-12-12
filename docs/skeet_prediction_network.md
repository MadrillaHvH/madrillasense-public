# skeet prediction, latency and ping spike: reconstruction notes

Source: the reconstruction at `%TEMP%\skeetsrc_clone` (github makavtoJJ1/Skeet-hook-source, shallow clone, read
only). Paths are relative to it. Addresses are from its `// 0x...` / `//43...` comments. IDA MCP was down for this
pass, so **nothing here was checked against the dump unless it says so**; where `docs/skeet_prediction_re.md` (an
earlier IDA pass on the dump) already covers something, that doc wins and is cited.

The reconstruction mislabels several fields. The corrected names used below:

| address / field | reconstruction name | what it really is |
|---|---|---|
| `0x43476928` (float) | `interpolation` | **round-trip latency** (out + in) of the net channel, recomputed after every send and every incoming update (`query_channel_interpolation`) |
| ctx/ws `+0x198` (float) | `latency_198` | **lerp**: `max(interp_floor, max(cl_interp, cl_interp_ratio / cl_updaterate))` (`src/client/command_capture.cpp:67`) |
| ctx/ws `+0x14C` (int) | latency | mean of the last 16 "ticks from sending a command to the server acking it" samples, rounded |
| ctx/ws `+0xD4` (int) | `field_d4` | skeet's **estimate of the server tick** when this command arrives: `adjusted_command_tick + latency_ticks` |
| ctx/ws `+0x144` (int) | | `+0xD4` plus a ConVar offset (`command_tick_offset`) |
| `0x43468230` (int ms) | `maximum_unlag_ms` | menu slider "sv_maxunlag2" (200..1000, Settings tab), skeet's own copy of sv_maxunlag |

## 1. Ping spike (skeet's "fake latency")

Menu: Misc tab, checkbox `Ping spike` (`0x434691FC`, setting hash `0x916F47DA`) + hotkey (`0x43469388`) + slider
1..200 ms (`0x43467EDC`, hash `0xC5290E81`) (`src/menu/misc_menu.cpp:92-95`).

### Mechanism

`ping_spike_send_datagram_hook` → `PingSpikeChannelRuntime::send_datagram` **`0x433204DC`**, a VMT hook on
`INetChannel` **slot 46 `SendDatagram`** (`src/engine/build_hook_initialization.cpp:80`, `{46, 0x433204DC, 0xB20}`).
Per call (`src/misc/ping_spike_channel.cpp:116`):

1. Save `channel+0x1C` = **`m_nInSequenceNr`** (the newest server packet we have received, which the outgoing packet
   acks).
2. If a "skip" bit is pending in `0x4347C9F4` (low 8 bits), clear one and don't rewind. Otherwise
   `PingSpikeRuntime::rewind_sequence` **`0x433B15CE`** (`src/misc/ping_spike.cpp:11`):
   ```
   if !active() (0x43419A40: enabled && hotkey && IsInGame && !IsPlayingDemo && !IsHLTV) return
   latency   = smoothed_out (0x4347A508) + smoothed_in (0x4347B120)       // skeet's own RTT estimate, seconds
   requested = ms * 0.001
   if requested + latency > maxunlag: requested = maxunlag - latency        // maxunlag = 0x43468230 * 0.001
   requested = clamp(requested, 0, maxunlag)
   ticks     = (int)(requested / interval_per_tick + 0.5)
   m_nInSequenceNr -= ticks
   ```
3. Call the original SendDatagram (`metadata[-2]->original[46]`).
4. `record_ping_spike_sequences` **`0x433F5077`**: skeet's own copy of the engine's `FlowNewPacket` latency
   bookkeeping, 2 flows x 128 frames at **`0x4347A500`** (flow 0 out) / **`0x4347B118`** (flow 1 in), each
   `{double raw_average, double smoothed, int sequence, pad, sample[128] {double sent_at, u8 present, double rtt}}`.
   Clock = the engine's `Plat_FloatTime` resolved into `0x43468C84`.
5. `average_ping_spike_sequences` **`0x433EA740`**: `raw = mean(rtt of present frames)`,
   `smoothed = 0.75 * smoothed + 0.25 * raw`.
6. `0x43476928 = query_channel_interpolation()` **`0x4333600F`**: normally `GetLatency(0) + GetLatency(1)`. If the
   channel's own flow timestamps line up with skeet's clock it uses the mean of the channel's per-frame latencies
   instead, but only when that differs from the engine value by < 1 s.
7. Restore the real `m_nInSequenceNr`, return `acknowledge_datagram_sequence(0x43475BE0 ring, result)` **`0x4339C502`**.

`m_nInReliableState` (`+0x28`) is **not** touched: only the sequence number is rewound.

### How it raises your ping on the server

The server's `FlowNewPacket` sets the latency of outgoing frame `ack` to `now - frame.sent_at` the first time that
frame is acked. Acking a frame N ticks older than the newest makes every new latency sample about N ticks larger, so
the server's `GetLatency(FLOW_OUTGOING)` rises, and `CLagCompensationManager` rewinds enemies by
`correct = clamp(latency + lerp, 0, sv_maxunlag)`. You can shoot records up to ~sv_maxunlag old.

### Weaknesses

- **P1. Ticks, not time.** The rewind subtracts `requested / interval` *sequence numbers*. That equals the requested
  time only if the server sends exactly one packet per tick. It doesn't when `cl_updaterate` < tickrate, the server
  rate-limits you (`rate` too low for the snapshot size, common on busy 128-tick servers), or packets are lost. Then
  the fake latency you get is `ticks * (real time between server packets)`, which is larger than asked, often by 2x.
  Over sv_maxunlag the server clamps `correct`, so records you think are valid aren't.
- **P2. Fixed step on activation.** Turning it on jumps the ack back by the full amount at once. The server ignores
  re-acks of frames it already measured (`aframe->latency != -1`), so nothing happens until new frames are acked; the
  ramp is fine. But turning it **off** jumps the ack forward by N at once; harmless, but the client-side estimate in
  `0x43476928` lags for a few packets because `smoothed` is an EMA with a 0.25 weight.
- **P3. The client side doesn't know the exact added latency.** Record validity uses `0x43476928`, the engine's
  measured RTT. While the spike ramps up (or the server's real smoothing differs) the client's `correct` is off from the
  server's, and the 0.2 s window check accepts records the server will reject. There is no "fake latency target" fed
  to lagcomp: it relies on the engine's latency eventually reflecting the spike.
- **P4. Reliable state untouched.** Fine for normal play; but an old in-sequence with a current reliable state is a
  combination a stock client never produces (detectable in principle; not a gameplay bug).

### What a better ping reducer / spike does

- **Index by time, not ticks**: record `{in_sequence, in_reliable_state, realtime}` for every server packet we
  receive (after `CL_ReadPackets` / in `ProcessPacket`). In SendDatagram, pick the newest record whose receive time is
  `<= now - requested` and send *that* sequence (and its reliable state). The added latency is then exactly what was
  asked for, whatever the server's send rate, packet loss or choke.
- **Clamp against the server's view**: `requested <= sv_maxunlag - real_latency - lerp - margin` (not just
  `- latency`): the server adds lerp to `correct` before clamping.
- **Ramp** the requested latency over a few hundred ms on enable / disable so the server and client estimates move
  together.

(Implementation in madrillasense: section 6.)

## 2. Latency model used by lagcomp, rage and tick shift

### Incoming ack timing (`process_incoming_update` `0x433CF7E4..0x433CFB4A`)

A hook on the client-state packet-entities / incoming-update path (`src/network/incoming_update.cpp:111`). Per
update with a new acknowledged command (`*0x43475BA4 - *0x43475794 != 0`):

`record_acknowledgement_timing`: look up the acked command in the sent-command ring (`0x43476450`, 150 entries); take
`current = (int)(engine->GetLastTimeStamp() (slot 14) / interval + 0.5)` and
`elapsed = clamp(current - sent.adjusted_tick, 0, 64)`, push it into a 16-entry ring at **`0x43478C70/74/78`**.
`average_latency_ticks` **`0x43385D57`** = rounded mean of that ring → ctx `+0x14C`.

So skeet's latency in ticks is "how many server ticks passed between when we thought a command would run and the
snapshot that acked it" — a direct, tick-quantised measurement, independent of the engine's float latency.

### Server tick estimate (`adjusted_command_tick` `0x4340C3FA`)

```
delta = last_sent_command - last_acked_command
tick  = (have_ack && have_sent && 1 <= delta <= 9) ? base + delta : base
ctx+0xD4 = tick + latency_ticks
```
`base` is the clientstate / globals tick the command is built on. Used by the tick-shift (DT) code to predict when a
shot command will run (`src/network/packet_control.cpp:298`) and as the "clock" for the sv_maxunlag dead-time check.

### Record validity (`src/lagcomp/record_validity.hpp`, native `0x4339438E`, `0x4337EA43`, `0x4337F00E`)

```
correct = clamp(rtt(0x43476928) + lerp(ctx+0x198), 0, maxunlag(0x43468230)/1000)
valid   = |(curtime - simtime) - correct| <= 0.2
dead    = simtime < (int)(server_tick_estimate * interval - maxunlag)      // native truncates to whole seconds
```

Weaknesses:

- **V1. RTT, not outgoing latency.** The server uses `GetLatency(FLOW_OUTGOING)` from *its* side, which is about one
  RTT, so `out + in` is the right order of magnitude; but the engine's client-side `GetLatency(FLOW_INCOMING)` already
  contains the server's half and skeet adds both directions measured by the client. Not wrong by much on clean
  connections; on asymmetric or lossy ones the 0.2 s window absorbs it.
- **V2. Lerp ignores server clamps.** `cl_interp_ratio` is not clamped to `sv_client_min/max_interp_ratio` and
  `cl_updaterate` not to `sv_min/maxupdaterate`, as the server does when it computes `m_fLerpTime`. With unusual
  client cvars the lerp differs from the server's.
- **V3. Dead-time truncation.** `(int)(curtime - sv_maxunlag)` matches the CS:GO server, so it is correct, not a bug
  (the reconstruction "fixes" it, which is wrong for real servers).
- **V4. curtime vs server tickcount (unverified).** The 0.2 window is fed a clock that looks tickbase-based. The
  server compares against `gpGlobals->tickcount`, not tickbase, so with tickbase shifting (DT) the two would drift by
  the shifted amount. madrillasense's C++ ragebot already tests both tickbases (`rage_aimbot.cpp` `InWindow`).

## 3. Engine prediction

Covered in depth by `docs/skeet_prediction_re.md` (IDA on the dump). The reconstruction matches it
(`src/prediction/command.cpp`, `player_simulation.cpp`). In short:

- Prediction is inlined in `player_createmove_hook` **`0x433D2E40`** (C_BasePlayer::CreateMove, player vtable
  slot 289). It runs one `SetHost` / `SetupMove` (IPrediction 20) / `ProcessMovement` / `FinishMove` (21) pass per
  command, in block `0x433D4389..0x433D4704`. That block sits inside `pred_scope_begin` **`0x433697EE`** /
  `pred_scope_end` **`0x433E2143`** and a time scope (`curtime = tickbase * interval`,
  `frametime = paused ? 0 : interval`, `in_prediction = 1`).
- RunCommand is wrapped through `C_CSPlayer::PhysicsSimulate` (slot 155) **`0x433EB3F4`**. It runs tick callbacks
  (`0x43475AB0`): pre, post, tickbase adjust (the shifted-tick fix), and skip for `tick_count == 0x7F7FFFFF` commands.
- Netvar compression fix: feature #8, a 150-entry per-command snapshot ring (punch, view offset z, stamina, ...).
- The shoot position (`pred_compute_shoot_pos` **`0x433B5BC4`**) comes from bones of the local animstate. skeet
  advances that animstate only on sent packets.

### Weaknesses

- **E1. No `IPrediction::Update`** (IDA-confirmed: only slots 13 / 20 / 21 are ever called). **Not a real problem
  (tested live, see section 6):** the engine's own prediction run always follows the packet read and comes before
  CL_Move, so when skeet predicts, `IPrediction+0xC` (m_nPreviousStartFrame) already equals `m_nDeltaTick`. That held
  on a listen server and with `net_fakelag 60`, `net_fakejitter 25`, `net_fakeloss 2`.
- **E2. The predicted state stays on the player** (IDA-confirmed). Origin, velocity, flags and tickbase are not backed
  up or restored around the block. The scope restores only the prediction flags, the seed, the prediction player, two
  ConVars and one 12-byte netvar. Leaving the state is what lets several commands per frame chain correctly at low
  FPS. It also allows a double step if the engine later predicts the same command from that state. Without an
  `Update` call, nothing cleans this up until the next world update.
- **E3. The mid-choke shoot position** comes from an animstate up to `choke` commands old. madrillasense already fixes
  this per command (`skeetsdk.rage_cmd_shoot_pos`, `RebuildShootPosition`), but today only the fake duck script turns
  it on.
- **E4. No prediction-error tracking.** skeet learns about a bad eye position only after a miss
  (`shot_miss_analyze` `0x433866BD`: more than 0.5 u from the server's FireBullets origin).

### What would be better

- ~~Call `IPrediction::Update` before skeet's prediction~~: tried and removed. It never had anything to do (E1).
- Turn on the per-command shoot position whenever choking with a gun, not only while fake ducking.

## 4. IDA verification of the ping spike (dump, read-only)

A background RE agent did this once the IDA MCP came back. Its notes are `ida_ping_prediction.md` in the side-session
notes folder.

- `0x433204DC` hooks slot 46 (+0xB8). It saves `+0x1C`, may call `0x433B15CE`, calls the original, and restores
  `+0x1C` at `0x43320565`. **It touches no other channel field**, so not `+0x28`. The skip mask `0x4347C9F4` is set at
  `0x4336C206`.
- It does **not** return the original's value. It returns `0x4339C502(orig_ret)`, a lookup in the 150-entry table at
  `0x43475BE0`.
- The `0x433B15CE` clamp is confirmed exactly as in section 1. The gate also requires being in game, no demo and no
  HLTV.
- `0x43476928` is written at `0x43320558` and `0x433CFACC`. Readers: `lagcomp_latest_tick 0x4337EA43`,
  `lagcomp_earliest_tick 0x4339438E`, `lagcomp_select_records 0x433AEC1F / 0x433AEE8E`, plus `0x4332FE76`,
  `0x43354CD5`, `0x43354E94`, `0x43354F30`, `0x4340634E`. Validity: `corr = min(ws+0x198 + latency, maxunlag/1000)`,
  window +-0.2 s (constant `0x4346F868`).
- `0x43468230` holds 200 in the image's data and no code writes it. It is the Settings slider (200..1000 ms)
  registered at `0x4348BD2D`.
- Live (CS:GO running, `lua_exec`): CNetChan `+0x18` out sequence, `+0x1C` in sequence, `+0x20` out sequence ack,
  `+0x28` in reliable state (a bitmask, e.g. 253), `+0x2C` choked.

## 5. Why the time-based fake latency also fixes skeet's lagcomp estimate

The client measures `GetLatency(FLOW_INCOMING)` in its own SendDatagram: `FlowNewPacket(FLOW_OUTGOING, out, in_ack)`
sets the acked incoming frame's latency to `now - received_at`. Acking an older frame therefore raises the client's
incoming latency by the same amount the server's outgoing latency rises. skeet recomputes `0x43476928 = out + in`
after every send, so its `correct` follows the fake latency automatically. With the tick-based rewind (P1), the client
and server values are both off by the same factor. With the time-based pick, both are right.

## 6. What madrillasense changes

### Time-indexed fake latency (implemented)

Code: `skeet/rage_hooks.cpp` (`SendDatagramHook`, `PatchNetChannel`, `FrameStageHook`). Lua native:
`skeetsdk.fake_latency(ms) -> requested, applied, hooked`. Script: `lua/fake_latency.lua`.

- **Hook point**: the engine's own `CNetChan::SendDatagram`, vtable slot 46. skeet swaps the channel's vtable for a
  copy and calls the engine table it keeps at `[-2]+8`. We patch that engine table, so both skeet's path and plain
  calls go through us, below skeet's hook. The patch is re-checked every frame, because a new connection means a new
  channel.
- **Receive timestamps**: at `FrameStageNotify` `FRAME_NET_UPDATE_END` (the frame's packets have been read), every new
  `{m_nInSequenceNr, m_nInReliableState}` is stamped with `Plat_FloatTime` into a 256-entry ring. Each send stamps too.
- **Send**: `applied` ramps up by at most 0.5 s per second, so acks keep advancing and there is no frozen-ack window.
  It drops at once. It is clamped to `sv_maxunlag2 (0x43468230) - GetLatency(out) - lerp (ws+0x198) - 1 tick`: past
  that the server clamps `correct`, and extra ping only delays you. We ack the newest packet received at or before
  `now - applied`, with **its own reliable state** (a consistent pair, what a really lagged client sends). Both fields
  are restored after the send.
- This fixes P1 (exact time), P2 (ramp), P3 (the client estimate matches, see section 5) and P4 (consistent reliable
  state), and adds lerp to the clamp.
- Use it **instead of** skeet's Misc "Ping spike". If both are on, ours wins, because it writes absolute values after
  skeet's rewind.

### Prediction re-sync (tried, removed)

A hook on feature #1's pre-prediction slot (vtable `0x4346FF8C` slot 2 = `0x433B383E`, checked live) called
`IPrediction::Update(m_nDeltaTick, true, last_command_ack, last_outgoing + choked)` whenever `IPrediction+0xC`
(m_nPreviousStartFrame) differed from `m_nDeltaTick`. Client-state offsets checked live: signon `+0x108`,
delta tick `+0x174`, last outgoing `+0x4D2C`, choked `+0x4D30`, last command ack `+0x4D34`.

In game against bots (loopback), and again with `net_fakelag 60; net_fakejitter 25; net_fakeloss 2`, the condition
never fired: 0 runs, and the two values were equal at every check. The engine is always up to date when skeet
predicts, so the hook was dead code and was removed. It stays in git history (commit 43cc36e) in case an online
server behaves differently.

The remaining prediction weakness worth acting on is E3, the mid-choke shoot position. madrillasense already has the
fix (`skeetsdk.rage_cmd_shoot_pos`); it just isn't turned on outside fake duck.
