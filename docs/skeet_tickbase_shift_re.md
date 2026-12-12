# Skeet tickbase shift / discharge RE (for "discharge to quick stop")

Builds on `skeet_rage_stage2.md` section 3 and `skeet_rage_stage2_answers2.md` section 3. IDA only.
`E` = exploit feature object (`this` of feature #4, vtable 0x4346EDD4). `ws` = rage work state.

## 1. Charge state and shot-triggered shift request

### Storage (E fields)
| field | meaning |
|---|---|
| E+0x14 | flags: 1 "send normally" (slot 7 needs it), 2 weapon switch pending (slot 2), 4 = bit 2 latched at last send, **8 shift scheduled**, 0x10 HS armed, 0x20 window open |
| E+0x64 | cfg shift-reserve (default 2) |
| E+0xF4 | mode 0 none / 1 DT / 2 hide shots / 3 fake peek |
| E+0xFC | **needed** = `clamp(maxproc - E+0x64 - 1, 1, 15)` (13 at 16/2). "Charged" = `charged >= needed` |
| E+0x100 | maxproc = sv_maxusrcmdprocessticks |
| E+0x104 | **charged ticks** |
| E+0x108 | cmd# of the last charge tick |
| E+0x124 | float post-shift block (0.5 on shift; recharge needs `<= 0`) |
| E+0x128 | `shot cmd# + n - 1` (ws.flags 0x8000000 while within 10 cmds) |
| E+0x1C0/0x1C4/0x1C8 | ring of 8 server-confirmed charge samples |

Slot order in player_createmove: slot 1 0x433ABC86 (mode + charge) -> slot 4 0x433CE4BC (fills ws: `ws+0x1D4 = charged>=needed ? mode : 0`, `ws+0x1D8` shifted tickbase, `ws+0x1E0 = charged+1+choked`) -> ragebot -> movement -> slot 5 0x4336663F (**schedule**) -> slot 7 0x43359E37 (**execute**).

### Shift request on a shot (slot 5, DT path)
Condition: `E.mode == 1 && charged >= needed && maxproc ok`, then `can_fire 0x4333D377` + the cmd really fires
(IN_ATTACK with can fire, or burst), `!(ws.flags & 0x100000)`, item != 31 (taser).
Request = **`E.flags |= 8`** (+ `E+0x128 = n-1+cmd#`, `E+0x124 = 0.5`). No ws flag / global is the trigger;
slot 5 detects the shot itself from the cmd buttons + can_fire. (Hide shots keys on `ws.flags 0x20000000` instead.)
Details verified below.

### Slot 5 0x4336663F verified (IDA, code was undefined at the entry; `create_insn` fixed it)
`__fastcall(E = ecx, ws = edx, [esp+4] = ?, [esp+8] = cmd)`, `retn 8`. Order:
| addr | what |
|---|---|
| 0x43366658..0x433666B2 | `n_pre = min(charged, maxproc - choked - 1, ring samples)`; `[esp+20h] = choked + 1 + n_pre` |
| 0x433666B6..0x43366832 | mode re-selection (same as slot 1): `E.mode = 0`, then fake peek 3 / DT 1 / HS 2, `needed = clamp(maxproc - E+0x64 - 1, 1, 15)` |
| 0x4336684C..0x4336688D | **mode == 0 && charged > 0 -> `E.flags |= 9`** (dump the charge when DT/HS is switched off) |
| 0x43366A3E..0x43366A62 | **mode != 0: if `charged >= needed && (g_move_flags & 0x100000)`: clear 0x100000, `E.flags |= 8`** ; if `charged < needed`: just clear 0x100000 |
| 0x43366A6C.. | grenade path (`byte_43467560`): DT + throwing grenade -> E.flags 0x40 |
| 0x43366BD2..0x43366E8E | DT shot path: `mode == 1 && charged >= needed && E+0xF0 == 1` + can_fire + shot -> n, `E+0x128 = cmd# + n - 1`, `E.flags |= 8` |
| 0x43366E91..0x43366F1D | `ws.flags & 0x20000000` (swapped shot) -> `E.flags &= ~1` + choke; revolver IN_ATTACK or window open -> `E.flags &= ~1`, `*sendpacket = 1`, `g_move_flags = &~0x200 | 0x400`; then `E+0x124 = 0.5f` |
| 0x43366FF7..0x43367083 | hide-shots scheduling (answers2 3) |
| 0x43367086..0x433671E5 | if `charged >= needed && *sendpacket`: (flags & 9) == 9 or flags & 2 -> **filler loop** (below) |

**`g_move_flags` 0x100000 = non-shot shift request.** Its only writer is the Lua usercmd write-back
`lua_setup_command_dispatch` 0x43347D5C at 0x433481DE (`cmd+0x33 != 0`, the field after quick_stop +0x31 / +0x32),
i.e. gamesense `cmd.force_defensive` (?: name not in the binary, strings encrypted; it is the only bool after
`quick_stop` that ORs a new bit). The only reader is slot 5 0x43366A4B. Neither touches E+0x124 nor needs a shot.

Note on `g_move_flags` 0x200 / 0x400: `(f & ~0x400) | 0x200` is the **"send this packet" request** to fake lag (slot 7
writes it together with `*sendpacket = 1`; the charge step too). The stage2 doc's "set choke" label is wrong (?).

## 2. How the shift is executed (slot 7 0x43359E37)

`__fastcall(E = ecx, ws = edx, player = [ebp+8], cmd = [ebp+0Ch])`, `retn 8` (same shape as the fake lag slots
that `rage_hooks.cpp` already wraps).

It is **extra commands, not a backward tickbase only**: the n cmds are appended to the current packet and predicted
locally. Gates and steps:
| addr | step |
|---|---|
| 0x43359E51 | `!*ws->sendpacket` -> return (never forces a send itself) |
| 0x43359E82 | player dead (decrypted byte) -> return |
| 0x43359E8C | `(E.flags & 9) != 9` -> HS bookkeeping only (0x4335B766), return |
| 0x43359E9A..0x43359EF6 | `n = min(charged, maxproc - choked - 1, min(ring samples))`; `n <= 0` -> return |
| 0x43359EFC | `E.flags &= ~8; E+0x124 = 0.5f` |
| 0x43359F57 | `pred_scope_begin`, save curtime / m_nTickBase |
| 0x43359F6A..0x43359FEB | if `cmd.tick_count != 0x7F7FFFFF && E+0x108 != *last_outgoing`: `m_nTickBase = lead(0x43468290 ms) + server_tick_est 0x4340C3FA + avg_latency 0x43385D57 - n + 1` |
| 0x4335A2C3..0x4335A5E5 | **pre-loop stop decision**: shot cmd has IN_ATTACK -> `0x43468488 = 0x4346A674 & ~ws+0x1DC` (`&~4` if `g_move_flags & 0x20000`). No IN_ATTACK -> if quick stop on (0x434671E0), can fire, on ground, firearm, rage key, `g_rage_current_target` valid: 14-tick stop sim (0x433CE0FE / movement_sim_tick) + trace 0x433CC0F2 mask 0x600400B to the target -> `[esp+0Bh]` "visible from the stopped spot" |
| 0x4335A61B..0x4335B68D | **per extra cmd loop** (below) |
| 0x4335B699 | `0x43468488 = -1`, notify listeners `[0x43475784, 0x43475788)` |
| 0x4335B6CD..0x4335B6EA | `charged = E.mode ? max(charged - n, 0) : 0` |
| 0x4335B710 | `0x434759F4 = last seq + 1` |
| 0x4335B715..0x4335B764 | `pred_scope_end`, restore curtime and m_nTickBase, `*sendpacket = 1`, ring cleared, `E+0x11C = INT_MAX`, `g_move_flags = &~0x400 | 0x200` |

### Per extra cmd (i = 0..n-1)
| addr | what the cmd carries |
|---|---|
| 0x4335A63E..0x4335A698 | `c = &CInput::m_pCommands[seq % 150]` (CInput `*0x4346A894 + 0xF0`, stride 0x64); `*c = ws+0x14` = the **user's own cmd copy taken before the features ran** (answers2 3: ws+0x44 is the user's buttons), so the user's fwd / side / viewangles; `c.command_number = seq`, `c.tick_count = real cmd tick_count`, `c.buttons |= real & IN_BULLRUSH`, `c.hasbeenpredicted = 1` |
| 0x4335A6AC..0x4335A6FB | `player.m_pCurrentCommand = c`, random seed = MD5_PseudoRandom(seq) & 0x7FFFFFFF, `curtime = m_nTickBase * ivl` |
| 0x4335A6FF..0x4335AC6D | rebuild a ws for c (`sub_43366497`, weapon info, can_fire 0x4333D377). IN_ATTACK is added **only for burst** (0x4335ACB0). No shot in extra cmds |
| **0x4335B0BC** | `lua_setup_command_dispatch(c)`: gamesense Lua `setup_command` runs for every extra cmd |
| **0x4335B0CB** | `sub_43328EE7` -> **`movement_main` 0x4336F912** on c (feature `*0x434759B0`): skeet's quick stop / slow walk / full_stop run per extra cmd, reading `g_move_flags & 8` and `0x43468488` as dt_opts |
| 0x4335B0FC | `0x43320B61(c)`: feature `*0x43475940` (velocity based fwd tweak, then its vfunc +0x10; AA (?)) |
| 0x4335B109..0x4335B43F | **per-cmd stop decision**: skip if `g_move_flags & 0x20000`; real cmd `buttons & 3` -> keep last decision; else if already stopping -> stop; else if `[esp+0Bh]` -> no new stop; else redo the 14-tick sim + trace from c's state. Stop = `g_move_flags |= 8; 0x43468488 |= 4`. It only **sets**, never clears bit 8; it takes effect from the **next** extra cmd (movement already ran for this one) |
| 0x4335B48B / 0x4335B4A1 | `movement_fix` to c's view angles, `cmd_normalize_clamp` |
| 0x4335B4E8..0x4335B5A1 | `m_CommandContext = {1, *c, seq}`, `m_nSimulationTick (0xA249061A) = -1`, **PhysicsSimulate** (decoded vfunc), restore |
| 0x4335B5C3..0x4335B609 | `hasbeenpredicted = 0`, `m_pVerifiedCommands[seq % 150] = {*c, CRC (0x43467C48)}` |
| 0x4335B65A | `++chokedcommands (*0x434757DC)` |
| 0x4335B669 | local anim update `0x43326621(player, c, &sp, 0)` |
| 0x4335B67A | `++m_nTickBase` |

So the movement of each extra cmd is produced by **skeet's own movement feature**, per cmd. If `g_move_flags & 8` is
already set when slot 7 starts (our ragebot set it this tick: rage start resets it, `movement_main`'s start mask
0xFFFD5F3C does not clear bit 8), every extra cmd brakes with `full_stop` 0x43388405 (450 opposite to velocity,
0.001 on the last tick, then 0 once friction alone stops us).

### Packet padding while charged (slot 5 0x433670C2..0x433671E5)
When `charged >= needed && *sendpacket` and no shift is scheduled but `E.flags & 2`, slot 5 appends
`maxproc - choked` filler cmds: copies of the cmd with `tick_count = 0x7F7FFFFF`, consecutive cmd#, `m_pVerifiedCommands`
+ CRC, `++chokedcommands` each. The server drops them (no tickbase advance). On the shift tick (`(flags & 9) == 9`)
this padding is skipped. `E.flags & 2` is set by slot 2 0x433D6A11 when the cmd or an unsent cmd carries a
`weaponselect` (+0x38) different from the active weapon, i.e. **a weapon switch** (?). Not part of our path.

## 3. Non-shot shifts that already exist

| trigger | where | what happens | needs |
|---|---|---|---|
| **`g_move_flags \|= 0x100000`** (Lua `cmd+0x33`, gamesense `force_defensive` (?)) | slot 5 0x43366A3E | `E.flags \|= 8` -> slot 7 shifts **without a shot**, full n | `E.mode != 0`, `charged >= needed` (else the bit is just cleared), then slot 7's gates |
| DT / HS switched off (mode 0) with `charged > 0` | slot 5 0x4336684C | `E.flags \|= 9` -> slot 7 runs, `charged = 0` (mode 0 branch at 0x4335B6D3) | `*sendpacket` |
| DT quick stop (`0x4346A674`) | slot 7 pre-loop / loop | not a trigger: only the **stop behaviour inside** a shot's extra cmds (mask -> `0x43468488`, read by movement as dt_opts). Non-shot shifts leave `0x43468488 = -1`, so movement uses the normal quick stop cfg `0x43467E40` | - |
| Lua `cmd+0x1D` -> `g_move_flags 0x80000` | slot 5 0x43366FDF | `E.flags \|= 0x10` = arm hide shots (no shift by itself) | mode != 0, charged |

So skeet's "defensive" is exactly the discharge we want: one packet with `choked + 1 + n` cmds, the n extra ones
movement-only. No separate teleport feature was found.

## 4. Minimal discharge request from our DLL

Feature slot order in one createmove: all slot 4s (exploit #4 `0x433CE4BC`, **our ragebot** in rage #13,
movement #25, fake lag #26), then all slot 5s (exploit `0x4336663F` reads the request), slot 6 (fake lag on shot),
slot 7 (exploit `0x43359E37` executes). So a bit set in our ragebot is consumed the same tick.

Exploit vtable `0x4346EDD4`, slot k at `+4k` (live-checked, unhooked): slot 5 `0x4346EDE8` -> 0x4336663F,
slot 7 `0x4346EDF0` -> 0x43359E37. Both `void __fastcall(E, ws_t* ws, player, CUserCmd* cmd)`, `retn 8`.

### Request (in the ragebot, on the stop tick, no shot this tick)
```cpp
auto& mf = At<std::uint32_t>(addr::move_flags);      // 0x434759C0
mf |= 8;                                            // stop (already done by the quick stop code)
mf |= 0x100000;                                     // non-shot shift ("force defensive") -> slot 5 sets E.flags |= 8
mf = (mf & ~0x400u) | 0x200u;                       // ask fake lag to send this packet
*ws->sendpacket = true;
```
No call is needed. Slot 7 then appends n brake cmds to this packet.

### Constraints
| constraint | value / source |
|---|---|
| mode | `ws->exploit_mode != 0` (= DT/HS key on and `charged >= needed`). Use **DT (1)**: HS mode selection clears `E.flags & 1` (0x4336682E), so slot 7 may not run (?) |
| charge | full only: `charged < needed` -> slot 5 clears 0x100000 and nothing happens |
| n | `min(charged, maxproc - choked - 1, min(server ring samples))`, typically 13 at maxproc 16 / choked 0 |
| `E.flags & 1` | set by slot 1 when `choked == 0`; cleared by swapped-shot / revolver / HS paths. Request on a tick with `ws->choked == 0` |
| send | `*sendpacket` must be true at slot 7 (it never forces it). Our `hold_choke` / ApplyHold must not be active |
| `sv_maxusrcmdprocessticks` | `>= 7` for any mode; the server runs `choked + 1 + n <= maxproc` cmds |
| not allowed | dead, fake duck (`fakeduck_active` -> mode 0), not in game |

### Movement in the extra cmds
Skeet's own: each extra cmd is the user's cmd copy (ws+0x14) run through `movement_main` 0x4336F912 (via 0x43328EE7),
so with `g_move_flags & 8` it gets `full_stop` 0x43388405 (forwardmove 450 against velocity, 0.001 on the
overshoot tick, 0 after) and is predicted with PhysicsSimulate. **We write no forwardmove / sidemove.** For the
non-shot shift `0x43468488 = -1`, so movement uses the normal quick stop options `0x43467E40` (not the DT mask):

| option / state | effect in the extra cmds |
|---|---|
| none of the below | full stop each cmd, on ground only |
| `g_move_flags & 0x10` (we set it when already accurate) or cfg opt 4 | slow walk to `(maxspeed-1)*0.34` instead of a full stop: do not set 0x10 on a discharge tick |
| cfg opt 8 (move between shots) | may keep moving while the weapon cannot fire |
| slow motion key held / fake duck | stop converted to slow walk (`& ~0x12018 \| 0x80`) |
| burning (`m_fMolotovDamageTime` < 1 s) without opt 0x10 | no stop |
| skeet's per-cmd re-decision (0x4335B109..) | only adds bit 8; needs `g_rage_current_target != -1` (our ragebot may leave it -1, then inert) |

Robust variant: wrap slot 7 (`0x4346EDF0`) like `FakelagHook` and re-assert `g_move_flags |= 8` before the
original when our discharge is armed. The wrapper also gets `E` (ecx) for reading `E+0x104` charged / `E+0xFC`
needed / `E+0x124`. Without E: `charged = ws+0x1E0 - 1 - ws->choked` (slot 4 0x433CE4DA).

## 5. Side effects

| item | behaviour |
|---|---|
| charge after | `charged = max(charged - n, 0)` (mode != 0), usually 0; ring cleared, `E+0x11C = INT_MAX`; next tick `ws->exploit_mode = 0` (no DT shot, no shifted-tickbase swap) |
| recharge | slot 1: only on `choked == 0`, no IN_ATTACK / IN_ATTACK2 (grenade excepted), **not while `g_move_flags & 0x2008`** (our stop request blocks it), not with a ragebot target within 120 u (rage key held), and **blocked while `E+0x124 > 0`** (0.5f after every shift). No decrement of E+0x124 was found statically: only `= 0.5f` (0x43359F00, 0x43366F22) and `= 0` (mode 0 at 0x433ABE99, or `g_move_flags & 0x200000` at 0x433ABF67, set by `movement_main` 0x43371D1A). How DT re-arms after a shift is (?): verify live via the slot 7 wrapper |
| tickbase / prediction | handled by slot 7: tickbase rebased to `est + lat + lead - n + 1`, each extra cmd PhysicsSimulate'd and `m_nTickBase++`, verified cmds + CRC written, `chokedcommands += n`, tickbase / curtime restored after. Slot 5 also stores `{cmd#, tickbase}` in the `E+0x1E8` ring (150), read by the tick callback 0x43328C18 (tickbase fix for prediction) |
| keyed on the shot cmd | `E+0x128` (DT hitchance window, ws.flags 0x8000000) is written only on the shot path, so a non-shot shift does not switch the next 10 cmds to DT hitchance. `0x43468488` stays -1. `0x434759C4` (last shot cmd) untouched. Nothing found that breaks without a shot |
| camera | the local player is predicted n ticks forward in one frame: a visible jump of the braking distance (?) |
| Lua | gamesense `setup_command` fires once per extra cmd (0x4335B0BC) |
| enemies | one server tick with n+1 movement ticks; no LC break at braking speeds, but our simtime jumps (resolvers may flag it as defensive) |

## 6. Small / custom shift counts

| question | answer |
|---|---|
| (a) where n is decided | slot 5 / slot 7: `n = min(charged, maxproc - choked - 1, min(ring))`. No parameter. The charge target is `needed = clamp(maxproc - E+0x64 - 1, 1, 15)`; `E+0x64` is a menu int (default 2; probably the DT "fake lag limit" (?)). Both are recomputed every tick (slot 1, and slot 5 at 0x433666B6) |
| ways to get n = k | (1) **choke** `maxproc - 1 - k` cmds first: `n = maxproc - choked - 1 = k` (the choked cmds brake too; the server runs `maxproc` cmds that tick). (2) write `E+0x64 = maxproc - 1 - k`, so `needed = k` and the whole charge is k (changes DT too). (3) lowering `E+0x104` to k before slot 5 fails: `charged >= needed` is required |
| (b) after a partial discharge | the rest stays in `E+0x104` (`charged - n`), but `ws->exploit_mode` is 0 until `charged >= needed` again: not usable for a DT shot until recharged to full, and recharge waits on `E+0x124` (?) |
| (c) charge with DT off | **no**: slot 1 charges only in mode 1/2/3 (DT, on-shot AA or fake peek key active); mode 0 with `charged > 0` makes slot 5 dump the charge (`E.flags \|= 9`). Hide shots (mode 2) charges too, but see the HS caveat in 4 |
| how charging works | one sent cmd per tick with `tick_count = 0x7F7FFFFF` (server drops it, tickbase does not advance, local prediction skips it). Cost: no movement / shooting on those ticks (`needed` ticks, ~13 = 0.2 s at 64 tick), and no charging while attacking, stopping or near a target |

## Recommended implementation
1. Ragebot (rage_aimbot.cpp quick stop block): when it sets `move_flags |= 8`, there is no shot this tick,
   `ws->exploit_mode == 1`, `ws->choked == 0`, speed is above the accurate speed and the option is on: also
   `move_flags |= 0x100000`, force the send (`*ws->sendpacket = 1`, `mf = mf & ~0x400 | 0x200`), and skip the 0x10
   slow-walk bit that tick.
2. Wrap exploit slot 7 (`0x4346EDF0`, same pattern as the fake lag wrappers): when armed for this ws / cmd, re-assert
   `move_flags |= 8` before the original; log `E+0x104`, `E+0xFC`, `E+0x124` before / after to confirm n and recharge.
3. Next tick we are stopped: fire normally (no DT). Recharge stays skeet's (blocked while we keep requesting the stop).
4. Partial shifts only if needed, by choking `maxproc - 1 - k` first; otherwise accept the full discharge.

## 7. Choosing n per shift (override)

### (a) Reaching E at runtime
| way | detail |
|---|---|
| feature list | `feature_register` 0x43345EBC pushes **E itself** (ecx = `O+0x18`) into the vector at `g_cmove_features_begin` **0x434757A0** (begin) / 0x434757A4 (end). The order is **not** the static ctor order: live, E was entry 5 (heap `0x35FB42B8`). Find it by `*(uint32_t*)entry == 0x4346EDD4` (E's vtable). Heap address changes per load: scan once after injection |
| in the patched code | slot 5: `edi = E` (0x4336664B `mov edi, ecx`); slot 7: `edx = E` (0x43359E47 `mov edx, ecx`) at both patch sites below. A slot 5/7 vtable wrapper gets it as ecx |

Live read of E (DT off): `+0x14 = 7`, `+0x64 = 3`, `+0xF4 = 0`, `+0xF8 = 15`, `+0xFC = 12` (= 16 - 3 - 1), `+0x100 = 16`,
`+0x104 = 0`, `+0x124 = 0.0`. So `needed` follows `E+0x64` as derived.

### (b) n in slot 7 and the clamp site
```
43359E9A A1 DC 57 47 43        mov  eax, [0x434757DC]        ; &chokedcommands
43359E9F 8B 8A 00 01 00 00     mov  ecx, [edx+100h]          ; maxproc
43359EA5 2B 08                 sub  ecx, [eax]               ; - choked
43359EA7 8B 82 04 01 00 00     mov  eax, [edx+104h]          ; charged
43359EAD 49                    dec  ecx                      ; maxproc - choked - 1
43359EAE 3B C8                 cmp  ecx, eax
43359EB0 0F 4C C1              cmovl eax, ecx
43359EB3 83 BA C4 01 00 00 00  cmp  dword [edx+1C4h], 0      ; ring count
43359EBA 89 44 24 24           mov  [esp+24h], eax           ; n
43359EBE 74 34                 jz   43359EF4
43359EC0 .. 43359EE3           ring loop: edi = min(edi, ring[i])
43359EE5 8B 75 08              mov  esi, [ebp+8]
43359EE8 89 7C 24 24           mov  [esp+24h], edi
43359EEC 8B 7C 24 28           mov  edi, [esp+28h]           ; ws
43359EF0 8B 44 24 24           mov  eax, [esp+24h]
43359EF4 85 C0                 test eax, eax                 ; both paths join here, eax = n
43359EF6 0F 8E 90 18 00 00     jle  4335B78C
43359EFC 83 62 14 F7           and  dword [edx+14h], ~8       ; <- patch site (14 bytes, n > 0 here)
43359F00 C7 82 24 01 00 00 00 00 00 3F   mov dword [edx+124h], 0.5f
43359F0A 85 F6                 test esi, esi
```
Every later use of n reads **`[esp+24h]`**: rebase `43359FD5 sub edi, [esp+24h]`, loop bound `4335A5EF` (`[esp+44h] = n-1`)
and `4335B676`, charge `4335B6E1 sub eax, [esp+24h]` (`charged -= n`). Nothing reads n before 0x43359FD5 except the
`jle`. So clamping `eax` and `[esp+24h]` at **0x43359EFC** keeps the loop, rebase and decrement consistent.
- `jz 43359EF4` lands on `test`, so 0x43359EF0..EFB cannot be patched (a call there would split a jump target).
  0x43359EFC..0x43359F09 (14 bytes, no jump into it) is safe.
- Registers there: `eax = n (>0)`, `edx = E`, `esi = player`, `edi = ws`, `ecx` free (rewritten at 0x43359F1F).
  The stub must keep edx/esi/edi; flags are dead (`test esi, esi` follows).

Slot 5 also uses n: `[esp+20h] = choked + 1 + n_pre`, which goes into the `{cmd#, tickbase}` ring
(`0x4336691D`, prediction tickbase fix) on the shift tick. Clamp it too, or the ring tickbase is off by `n_pre - k`:
```
4336667E 8B 8F 04 01 00 00     mov  ecx, [edi+104h]   ; charged
43366685..433666A9             ecx = min(charged, maxproc-choked-1, ring)   (jz 4336668C -> 433666AB)
433666AB 8B 44 24 18           mov  eax, [esp+18h]    ; choked      <- patch site (11 bytes)
433666AF 40                    inc  eax
433666B0 03 C1                 add  eax, ecx          ; ecx = n_pre
433666B2 89 44 24 20           mov  [esp+20h], eax
433666B6 E8 32 AD 03 00        call max_choke_ticks   (eax / ecx / edx dead after; edi = E)
```
0x433666AB is a jump target (from 0x4336668C), so the call goes **at** 0x433666AB (fine: a target at the start).

### (c) Full-charge compare on the 0x100000 path (slot 5)
```
4336686F 8B 87 04 01 00 00     mov  eax, [edi+104h]   ; charged
43366875 85 C9                 test ecx, ecx          ; mode
43366877 0F 85 C1 01 00 00     jnz  43366A3E
43366A3E 3B 87 FC 00 00 00     cmp  eax, [edi+0FCh]   ; charged >= needed ?
43366A44 7C 1C                 jl   43366A62          ; no: just clear 0x100000
43366A46 ..                    test 0x100000 -> clear it, E.flags |= 8
```
One 6-byte compare, so relaxing it to `charged >= k` is one `call stub; nop` there. **But partial charge is not
recommended**:
- the shift-tick ring path `0x4336708C cmp ecx, [edi+0FCh]; jl 433668A0` would take the "no shift" branch (dl = 0,
  tickbase stored without n), so it needs the same patch (register ecx);
- the DT shot path `0x43366BDF` and slot 1 `0x433ABF23 / 0x433AC21C` use the same compare;
- `ws->exploit_mode` stays 0 below `needed`, so our own gate would need E anyway.

Use (b) instead: keep the full charge (`needed`, e.g. 12-13) and spend only k. Slot 7 has no `needed` check.

### (d) Leftover charge and re-arm
- After a clamped shift: `charged = needed - k` (0x4335B6EA). Slot 1 recharges with `++charged` per charge tick
  (0x433AC22B) from that value, so **only k ticks need recharging**. `ws->exploit_mode` is 0 until full again.
- `E+0x124` writes in the whole image (byte search for every `[reg+124h]` store form): only `= 0.5f` (0x43359F00 slot 7,
  0x43366F22 slot 5 shot path) and `= 0` (0x433ABE99 when mode == 0; 0x433ABF67 when `g_move_flags & 0x200000`).
  **No decrement exists.** The only reader is slot 1 `0x433AC16D: if E+0x124 > 0.0 (0x4346EE6C = 0) return` (no charge).
- `g_move_flags 0x200000` has one writer, `movement_main` 0x43371D1A, in a block that compares the origin with a saved
  position (`[esi+94h]/[esi+98h]`) and a time `curtime - [esi+0A0h]` clamped to 2.0 / 0.75: quick peek assist's
  return, most likely (?). So after **any** shift, recharge resumes only when DT/HS is switched off (mode 0) or that
  movement event fires. Live: DT is off now, `E+0x124 = 0.0` as expected. Whether normal DT shots re-arm only this
  way stays (?): with DT on, read `E+0x124` (E from the list scan) after a DT shot.
- For our discharge we control it: the slot 7 stub writes `E+0x124` itself, so it can store 0 to allow recharge right
  away (exposed as a flag), or 0.5 to keep skeet's behaviour.

### Patch plan
| # | site | original bytes | replacement |
|---|---|---|---|
| 1 | slot 7 `0x43359EFC` (14 bytes) | `83 62 14 F7 C7 82 24 01 00 00 00 00 00 3F` | `E8 <rel32 Slot7Clamp> 90 90 90 90 90 90 90 90 90` |
| 2 | slot 5 `0x433666AB` (11 bytes) | `8B 44 24 18 40 03 C1 89 44 24 20` | `E8 <rel32 Slot5Clamp> 90 90 90 90 90 90` |

Both apply only while `g_shift_limit > 0`; with 0 they reproduce the original exactly. Set `g_shift_limit = k` in the
ragebot together with `g_move_flags |= 0x100000` (section 4); the slot 7 stub clears it after use. The ragebot
should also clear it at the start of every rage tick, so it never leaks into a later DT shot. Write the patches with
`VirtualProtect`; slot 7 code is not otherwise hooked (live: vtable entries are original).

```cpp
// globals read by the stubs
extern "C" int g_shift_limit;        // 0 = off, else max ticks to shift (>= 1)
extern "C" int g_shift_keep_block;   // 1: E+0x124 = 0.5f (skeet), 0: 0.0f (recharge at once)
extern "C" void* g_exploit_E;        // captured E

// slot 7, call at 0x43359EFC: eax = n (> 0), edx = E, [esp+4+0x24] = n slot in the caller frame.
__declspec(naked) void Slot7Clamp()
{
    __asm {
        and  dword ptr [edx+14h], 0FFFFFFF7h        // original: E.flags &= ~8
        mov  g_exploit_E, edx
        mov  ecx, g_shift_limit
        test ecx, ecx
        jle  orig
        cmp  eax, ecx
        cmovg eax, ecx
        mov  [esp+28h], eax                         // caller [esp+24h] = clamped n
        mov  g_shift_limit, 0
        cmp  g_shift_keep_block, 0
        jne  orig
        mov  dword ptr [edx+124h], 0                // no recharge block
        ret
    orig:
        mov  dword ptr [edx+124h], 3F000000h        // original: 0.5f
        ret
    }
}

// slot 5, call at 0x433666AB: ecx = n_pre, edi = E, caller [esp+18h] = choked, [esp+20h] = out.
__declspec(naked) void Slot5Clamp()
{
    __asm {
        mov  eax, g_shift_limit
        test eax, eax
        jle  no_clamp
        cmp  ecx, eax
        cmovg ecx, eax
    no_clamp:
        mov  eax, [esp+1Ch]                         // caller [esp+18h]
        inc  eax
        add  eax, ecx
        mov  [esp+24h], eax                         // caller [esp+20h]
        ret
    }
}
```
Notes:
- k must be `>= 1` and `<= charged`; the stubs only lower n, so the server limit `choked + 1 + n <= maxproc` holds.
- With k < n the leftover `needed - k` stays charged, but there is no DT shot until it is back to `needed` (k ticks).
- Only the non-shot request should set `g_shift_limit`. If a shot happens on the same tick, slot 5's shot path
  still computes its own n for `E+0x128` (0x43366E5D), while slot 7 would clamp: harmless, but avoid it.
- Unverified (?): the exact re-arm of `E+0x124` in normal DT (see (d)). The camera jump and server acceptance were
  not tested live.

## 8. Movement of the extra cmds (why they don't brake)

All addresses below are in the CRC range 0x4331E000..0x43423B12 unless noted (data globals 0x4346xxxx/0x4347xxxx are not).

- **Copy source confirmed**: slot 7 sets `edi = edx (ws)` at 0x43359E45, `[esp+28h] = ws`; at 0x4335A5FD `edi = ws + 0x14`, stored in `[esp+60h]` (0x4335A60F). Nothing in the loop rewrites `[esp+60h]`, so **every** extra cmd starts as `rep movsd` x0x19 dwords of `ws+0x14` (0x4335A66F..0x4335A674), skipped only if `c == ws+0x14`. So fwd/side of each extra cmd start as ws+0x38 / ws+0x3C. The per-cmd variation must come from the chain after the copy.
- `c.viewangles` (after the copy, = ws+0x20..0x28) is saved into the loop-local ws `[esp+80h]+0x118` (`[esp+198h]`, 0x4335A75B..0x4335A771). This is the "original angles" passed to lua setup_command (edx at 0x4335B0A3), to movement_main (arg4 = ws+0x118, 0x4335B0C4 -> 0x43328F22) and to `movement_fix` 0x433B7FEA (xmm0..2 at 0x4335B45B). So a brake vector written into ws+0x38/0x3C is interpreted **relative to ws+0x20/0x24 (the user's view)**, and rotated by movement_fix to the cmd's final (AA) angles. Rotated fwd/side looking like "strafe" in the cmd is expected even when the world-space vector brakes (?).
- `movement_main` call shape (sub_43328EE7 0x43328F31): `movement_main(this=feat *0x434759B0, player, ws+0xC (weapon), cmd c, ws+0x118 (orig angles), ws+8, feat+0x1AC)`. The loop-local ws is `[esp+80h]` built by sub_43366497 (0x4335A6FF); its `+8` = `&[esp+0Ah]` (0x4335A743), NOT the real sendpacket.
- movement_main itself writes cmd fwd/side directly only at 0x43371C27 (`fwd = 450, side = 0`, fake duck/FD branch (?)). Brakes go through `full_stop` 0x43388405 (called at 0x433702FB, shared entry from 0x43371E8A).
- **Quick stop path inside movement_main** (per extra cmd too). Gates in order: player on ground (flags&1, 0x43371D6E) and cmd `!(buttons & IN_JUMP)` (0x43371D7C), weapon (arg ws+0xC) != 0, weapon decrypted byte (offset key 0x43467430) == 0 (0x4337207F, reload/pin flag (?)), **`g_move_flags & 8`** (0x4337208F). If the slow-walk feature byte `[feat+0x180]` is on and its key (0x434684A8) is held, 0x43371EBC instead runs: bit 8 set and `0x43468488 != -1` and `!(0x43468488 & 4)` -> stop path, else 0x43371EDD **clears bit 8** (moves it to 0x2000) and slow walks.
- **Option word** (0x43372098..0x433720B0): `opts = *0x43467E40` (quick_stop_opts, plain dword); if `0x43468488 != -1`: `opts = (opts & ~0xE) | 0x43468488` (dt_opts replaces bits 1..3).
  - `!(opts & 0x10)`: if a player float (key 0x434684CC) != 0 and `|curtime - it| < 1.0` -> no stop (0x4337210A..0x43372134).
  - `opts & 8` (move between shots, 0x43372198): `ticks = round(max(next_attack, weapon next_primary)/ivl) - round(curtime/ivl)` (0x433721E1..0x4337229C). `ticks < 1` (can fire now) -> 0x433729C2. Else a stop sim decides between 0x433729C2 and 0x43372AE5 (keep moving at accurate speed). `0x43468488 != -1` -> straight to 0x43372AE5.
  - 0x433729C2: **`opts & 4` -> 0x43372A03 = slow to accurate speed**, else 0x43372BE5 -> **`full_stop` 0x43388405 (0x43372C65)**.
  - Slow path target speed = `(min(weapon max speed, player maxspeed) - 1) * 0.34` (0x43472144) minus a jitter `4 * |frac(cmd# % 1000 * ivl * 7) - 0.5| * 2` (0x43372A64..0x43372017), then `sub_43340ACB` (0x4337CA9F).
- **sub_43340ACB(cmd, target, velocity, orig_angles)** = "hold speed at target": does nothing if `|cmd move| < 38` or speed < 28 (cmd keeps the copied user keys). Too fast -> `fwd = 450, side = 0` and rewrites orig_angles yaw to opposite velocity (brake, movement_fix rotates it). Slower than target -> **keeps the cmd's own fwd/side direction (the user's keys from ws+0x38/0x3C) scaled to reach the target** (`/0.34` when scoped/walk (?)). This is where the per-cmd varying ~220 / 450 strafe values come from: after the real cmd and the first extra cmd brake, predicted speed is below ~85 and every later extra cmd re-accelerates along the user's keys.
- With cfg 0x9D (bits 0x1,0x4,0x8,0x10,0x80) and dt_opts -1 on a non-shot shift: bit 8 -> can fire -> 0x433729C2 -> bit 4 -> slow path, never full_stop. **No gate blocks the stop: the cfg picks "slow to accurate speed" instead of full stop.** The real cmd brakes because it is still fast (too-fast branch).
- `0x43468488` writers: 0x4335A2F5/0x4335A303 (slot 7 pre-loop, shot cmd only), 0x4335B439 (`|= 4`, per-cmd stop decision), 0x4335B699 (`= -1` after the loop). Readers: 0x43371EC5, 0x43372061 only. Non-shot shifts never write it before the loop, so a write at the 0x43359EFC call patch survives into the loop and is reset to -1 by slot 7 itself.
- **Patch for our non-shot shift** (no code patch needed, data only): at the 0x43359EFC call patch (before slot 7's pre-loop), on the `g_move_flags & 0x100000` path, write `*(int*)0x43468488 = 0` and make sure `g_move_flags (0x434759C0) |= 8`. Then `opts = 0x9D & ~0xE | 0 = 0x91`: no move-between-shots (bit 8), no slow path (bit 4) -> 0x43372BE5 -> `full_stop` every extra cmd (on ground). It also passes the slow-walk branch at 0x43371EBC (dt_opts != -1, no bit 4). Slot 7 resets it to -1 at 0x4335B699, so no restore needed. Caveat: the per-cmd decision 0x4335B439 can OR in 4 (quick stop on 0x434671E0, rage target valid, stop sim says visible), which turns later extra cmds back to the slow path (still brakes down to ~85 u/s). To block that too, also set `g_move_flags |= 0x20000` (skips 0x4335B115), but movement_main's start mask 0xFFFD5F3C clears 0x20000 after the first extra cmd, so it only covers cmd 0 (?).
- Alternative (not recommended): temporarily clear bits 0xC in quick_stop_opts 0x43467E40 during slot 7 (`-1 | 4` stays -1 so the per-cmd OR can't re-enable it), but it needs a restore before the next tick's movement slot 4 (#25), which runs before our fake lag slot 4 hook.

### 8.1 Follow-up: the per-cmd `|= 4` (live: dt_opts = 0 fix still ends at ~85 u/s)
- `full_stop` 0x43388405 has **no speed floor**: it zeroes fwd/side, returns 0 only if speed (or speed after friction) < 0.1, else sets fwd 450 opposite velocity (0.001 when braking would overshoot). So a stable ~79-103 end speed is the 0.34 slow path, not full_stop.
- Per-cmd decision 0x4335B109..0x4335B43F, per extra cmd:
  - `g_move_flags & 0x20000` -> skip (0x4335B11A). Real cmd `buttons & 3` -> 0x4335B42A: `[esp+13h] = [esp+35h]` (last decision), and if set, stop.
  - **`[esp+13h]` (stopping latch, 0 at 0x4335A606) set -> 0x4335B436 directly**, so once latched every later extra cmd ORs again.
  - `[esp+0Bh]` (pre-loop: trace from the 14-tick stopped spot to the target is clear, 0x4335A5CC..0x4335A5E3) set -> 0x4335B445 = **no new decision, no OR**.
  - Else needs quick stop 0x434671E0, loop ws flags 0x400 (can fire) and 0x40000 (on ground), weapon, firearm, key 0x43467F34, `g_rage_current_target` valid. Then 14-tick sim from c's state + trace 0x433CC0F2. Clear -> `[esp+13h] = 1` (0x4335B423) -> stop.
  - Stop = 0x4335B436 `or eax, 8` / **0x4335B439 `or dword [0x43468488], 4`** / 0x4335B440 `mov [0x434759C0], eax`. **Confirmed**: this turns our dt_opts 0 into 4 -> opts 0x95 -> 0x433729C5 bit 4 -> slow path for this and every later extra cmd. It happens only when the pre-loop trace was blocked but a later cmd's trace is clear (?) (live you say "always").
- Only jump targets in 0x4335B436..0x4335B445 are 0x4335B436 (from 0x4335B132, 0x4335B428) and 0x4335B445. 0x4335B439..0x4335B444 have no incoming jumps, so a call patch at 0x4335B439 is safe.
- Bytes: `4335B436: 83 C8 08` (or eax,8) / **`4335B439: 83 0D 88 84 46 43 04`** (or dword ptr [43468488h],4, 7 bytes) / `4335B440: A3 C0 59 47 43` (mov [434759C0h],eax). At 0x4335B439: eax = new g_move_flags (old | 8, stored by the next instruction, must survive). ecx is junk (cl = latch, or g_move_flags copy), overwritten at 0x4335B445. EFLAGS are dead (next flag consumer is `cmp` at 0x4335B450). esp-relative locals, so the stub must return with esp balanced.
- Other places that can put opts back on the slow path per extra cmd: only the merge at 0x43372098..0x433720B0 (`(cfg & ~0xE) | dt_opts`), and the only per-loop dt_opts writer is 0x4335B439. 0x4335A2F5/0x4335A303 are shot-only and 0x4335B699 runs after the loop. Also, if dt_opts gets bit 4 and slow walk (`[feat+0x180]` + key 0x434684A8) is held, 0x43371EC5..0x43371EFB clears g_move_flags bit 8 entirely (slow walk, no stop). Not a slow-path source: 0x43370271 (`[feat+0x1F8]` = target valid && 0x4346DB2C) runs a separate peek/stop block first; it rejoins quick stop at 0x43371D5C except 0x43371C3C (returns after the `fwd=450, side=0` write at 0x43371C27) (?).
