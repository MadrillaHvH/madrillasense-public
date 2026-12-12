# skeet: anti-aim vs grenade throw (auto release + down pitch)

IDA `skeet.bin.i64` (base `0x43310000`), static only. Region has no IDA functions (junk bytes),
read from linear disasm. **C** = confirmed from code, **I** = inferred.
Registers in `aa_createmove`: `esi = ctx`, `edi = A` (AA object), `[ebp+8]` = local player,
`[ebp+0xC]` = cmd.

## 1. `aa_createmove` grenade path (0x4332D3E4..0x4332D5A8)

```
wt = ctx+0x124
if (wt == 9 || *g_p_last_outgoing_cmd == A+0x150 /*latch*/) {        // 0x4332D3F0 / 0x4332D3FB
    w = ctx+0xC                                                        // object the netvar slots are read on (I: weapon)
    if (w.m_bPinPulled == 0                                            // 0x4332D4AF
     && w.m_fThrowTime > 0.0                                           // 0x4332D4E0, const 0x4346EE6C = 0.0
     && player.m_nTickBase * interval > w.m_fThrowTime) {              // 0x4332D4FC..0x4332D51F, strict >
        if (*chokedcommands (0x434757DC) == 0) *bSendPacket = 0        // 0x4332D524
        A+0x150 = *g_p_last_outgoing_cmd                               // 0x4332D536  latch write (only writer here)
        return                                                         // AA SKIPPED
    }
}
// 0x4332D541
if (wt == 9 && cmd.buttons & 0x618 /*FWD|BACK|MOVELEFT|MOVERIGHT*/) {
    if (ctx+0xFC (limit) <= 6)             return                      // AA skipped (!), C
    if (!byte_4346A740 || !dword_43467F60) return                      // AA skipped, C (I: feature gates)
    if (g_move_flags (0x434759C0) & 0x600) return                      // AA skipped, C
    if (ctx+0x15C (choked) < limit) { *bSendPacket = 0; return }       // AA skipped, choke
    cmd.buttons &= ~0x618                                              // send tick: strip move buttons
}
... normal AA (writes pitch / yaw)
```
`0x4332EF25` = `pop edi; pop esi; ...` = function epilogue, i.e. every `jmp loc_4332EF25` is "no AA on
this command". C.

### Which commands get AA (weapon type 9) - C for the conditions, I for timing (see below)

- **AA skipped** only when, *at the time AA runs*: pin not pulled, `m_fThrowTime > 0`, and
  `m_nTickBase * interval > m_fThrowTime`. That is the engine's own throw condition
  (`m_fThrowTime < curtime`), evaluated with whatever tickbase / m_fThrowTime the player and weapon hold
  when AA runs. No range or window: one condition, re-evaluated every command.
- Also skipped (but not "real angles" related) for move-key commands with limit <= 6 or flags `0x600`
  or while choking.
- The latch `A+0x150` (written only at 0x4332D536 = on a skip) keeps the grenade path entered while
  `last_outgoing_command` has not changed since the skip, even after the weapon type changed (grenade gone).
  It does not skip AA on its own: the same pin / throwtime / tickbase test still has to pass.
- `g_move_flags & 0x600`: 0x200 = "send this tick" (set by fakelag on shot / knife path), 0x400 is
  cleared by the knife on-shot path; here either bit just means "do not choke / strip move buttons
  this tick" (I).
- Every other grenade command (pin held, release command, the ~6 ticks between release and throw,
  and commands after the throw) gets **full AA**. C.

### Second skip, earlier in `aa_createmove` (entry 0x4332D1C4)

```
0x4332D1F4  if (!byte_4346A740) return            // AA master
0x4332D201  if (ctx+4 & 4)      return            // AA skipped for the whole command
```
Writers of `ctx+4 |= 4`: grenade slot 4 at **0x433935ED** (`cmd# == G+0x54`, the faster-toss throw command,
see 2), plus 0x4332A334, 0x4336518F, 0x433C0EF7 (other features, not followed). C.

### Timing of the predicate (what tickbase / m_fThrowTime AA sees)

- `ctx+0xC` is the **active weapon**, not the player: `m_bPinPulled` / `m_fThrowTime` are read through it
  here, in slot 2 (weapon arg) and slot 4; tickbase is read on the player (`[ebp+8]`). C. (Corrects the
  "local player" label in `skeet_grenade_throw_setup_re.md`.)
- skeet's own prediction in the hook (0x433D4418..0x433D4704) is only SetupMove / ProcessMovement /
  FinishMove (+ UpdateAccuracyPenalty for non-grenades). No ItemPostFrame, no `++m_nTickBase`;
  `pred_scope_begin/end` save and restore flags, `m_pCurrentCommand`, curtime / frametime. C.
- So AA (post-prediction slot 4) sees the **engine-predicted** state after the previous command:
  `m_nTickBase` = tickbase this command will run at, `m_fThrowTime` = `R_tb * interval + 0.1` from the
  engine's prediction of the release command R. The predicate is therefore exactly "the engine will throw
  on this command" **as the client predicts it**. C (code) / I (engine order).
- Normal (non-faster) throw at 64 tick: release R, throw on `R + 7` (`(R+7) > R + 6.4`). AA is skipped on
  `R + 7` only. After the engine predicts R+7 the client has `m_fThrowTime = 0` (engine ThrowGrenade),
  so `R+8..` get AA again. The latch keeps the path entered until the next send but does not by itself
  skip AA. So yes: **one command**, the one the client predicts as the throw. C (code) / I (engine).
- Release command R: pin still pulled in the predicted state, so R gets AA. Harmless, the server only
  releases the pin on R (`StartGrenadeThrow` does not use the angles). I.
- Between R and the throw: AA on every command (slot 2 replays the saved angles first, AA overwrites).
  Harmless as long as the server throws on the predicted command. C / I.

## 2. "Faster grenade toss" = `byte_43467560` (I for the label, C for the code)

Menu labels are encrypted (string id `0x4890`, builder `0x4348BEE0`, checkbox after `g_nospread_off`,
`byte_4346A328`, `byte_43467CC0`, `byte_4346A527`, i.e. the MISC > Settings run, where
`lua/grenade_camera.lua` refs it). `byte_43467560` is the only checkbox there whose every use is
"grenade + exploit charge", so it is "Faster grenade toss" (I, strong). Its six uses (C):

| where | what |
|---|---|
| exploit slot 3 `0x433B56ED` | if exploit mode != 0, charged (`E+0x104 >= E+0xFC`), weapon type 9, option: `ctx+4 \|= 1`, `g_move_flags = (f & ~0x400) \| 0x200` (send request); if `E+0x108` (cmd# of the last charge tick) `== *last_outgoing`: `ctx+4 \|= 2`; if `chokedcommands == 0 && *sp`: `*sp = 0` |
| grenade slot 4 `0x4338ADB2` | gate for the ctx+4 bits used below |
| grenade slot 4 `0x43393514` | **release edge**: option && `ctx+4 & 1` && pin pulled && prev cmd (`input->commands[(n-1)%150]`) had `IN_ATTACK\|IN_ATTACK2` && this cmd has none && `ctx+4 & 2` && `choked != 0` -> `G+0x54 = n + 1`, `*sp = 1`, `ctx+0xFC = choked` |
| grenade slot 4 `0x433935DF..` (no option check) | `n == G+0x54`: `*sp = 0`, **`ctx+4 \|= 4`** (AA off, see 1), and it is the **throw tick** (`ctx+4 \|= 8`, saved angles re-applied, super toss). `n == G+0x54 + 1`: `*sp = 1`, limit = choked, and the function **returns before the predicted-throw test** (0x43393629) |
| exploit slot 5 `0x43366A6C` | charged, `cmd.weaponselect == 0`, type 9, no attack, pin released, `m_fThrowTime > 0`, weapon byte `0x43467A6C` set -> `E.flags \|= 0x40` + send request; then `E.flags & 0x40 && choked != 0` -> `*sp = 1`, `E.flags &= ~0x12` (no filler padding / hide-shot arm), `E+0x134 = cmd#` |
| exploit slot 2 `0x433D6A2A` | option **off**: while a grenade throw is pending, `E.flags = (f & ~2) \| 0x80` (exploit stays out of the throw) |

Also (C, from `skeet_grenade_throw_setup_re.md`): with `ctx+4 & 2` the auto-release evaluation extrapolates
**1 tick** instead of 7, the draw 2 ticks (`G+0x50`).

What it does to the commands:
- No `weaponselect`, no `lastinv`, no button change (no writer of `cmd+0x38` in grenade code). C.
- Angles: only through `ctx+4 & 4` (AA skipped on `R+1`) and the slot 4 throw-tick re-apply on `R+1`. C.
- Send packet: release `R` sent, `R+1` choked, `R+2` sent. C.
- So skeet **moves its own idea of the throw tick from `R+7` to `R+1`** (= `G+0x54`). It relies on the server
  throwing on `R+1` (I: the charge leaves the server tickbase behind, the next packet's tickbase correction
  jumps it past `m_fThrowTime`). Nothing on the client re-checks that.
- `R+2..R+7`: full AA, slot 2 and slot 4 both skip `R+2` explicitly, and the predicate in 1 only fires if
  the client's predicted `m_fThrowTime` is still > 0 and due.
- Yes, it can put the server throw on an AA command: if the server does not throw on `R+1` (jump smaller
  than the 6.4-tick delay, correction not applied, packet split differently), it throws on a later command
  `R+2..R+7`, and those carry AA unless the client predicted exactly that command as the throw. I (server
  side not visible statically).

### Auto release gate (C, `0x4338EA12..0x4338EA2A`)

```
if (ctx+4 & 1) {                       // faster toss armed (charged DT/HS + grenade + option)
    if (chokedcommands == 0) no release
    if (!(ctx+4 & 2))        no release
}
```
So when faster toss is armed, **auto release can only fire on a command that also passes the
faster-toss edge test**: every auto release goes through `G+0x54 = R+1`. Manual release has no such gate:
the user releases whenever, and usually `ctx+4 & 2` (no packet since the charge finished) or
`choked != 0` is false, so the edge path is not taken and the throw is the normal `R+7`, covered by the
predicate. C (code) / I (how often manual hits the ready state).

## 3. Order inside the CreateMove hook (C)

```
0x433D3315  slot 1 pass (grenade_cm_save_raw_cmd: cmd -> G+0x1E4)
0x433D333E  rep movsd cmd -> esp+0x488          // RAW COPY taken here
0x433D3365  curtime = tickbase * interval
0x433D3466  random_seed
0x433D349B  slot 2 pass (pre-prediction), feature order:
              #10 0x433E41AD  lua setup_command (lua_setup_command_dispatch)
              #20 0x43383139  grenade_cm_hold_release_cmd (angles/moves/buttons replay)
              #25 movement, #26 fake lag, #28 aa_micromove_roll
0x433D34E0  rep movsd esp+0x488 -> ctx+0x14     // only a move of the copy made at 0x433D333E
0x433D4418..0x433D4704  skeet prediction (ProcessMovement / FinishMove)
0x433D4E3F  slot 4 pass: #4 exploit_createmove, #13 rage, #20 grenade_createmove, #25, #26 fakelag,
              #28 aa_createmove
0x433D4F5D  slot 5 (exploit 0x4336663F), slot 6, slot 7 (shift exec 0x43359E37), slot 8
```
- `ctx+0x14` is the cmd **after slot 1, before slot 2**: Lua `setup_command` changes are **not** in it, so
  `G+0x178` (saved at release from `ctx+0x14`) never holds Lua's angles / buttons. C.
- Lua `setup_command` (#10) runs **before** grenade slot 2 (#20): during the 0.25 s window the replay
  overwrites Lua's viewangles / fwd / side / buttons. C.
- Throw-tick re-apply (`cmd->pitch/yaw = G+0x184/+0x188`, slot 4 #20) runs **before** `aa_createmove`
  (#28). It survives only because AA returns early on that command (`ctx+4 & 4` or the predicate). On
  any command where neither holds, AA overwrites the pitch with 89. C.
- DT shift extra commands (slot 7) copy `ctx+0x14` (raw user angles), then Lua setup_command and
  movement; no AA (`0x43320B61` is a duck tweak). C.


## 4. Conclusion

Where the down pitch can reach the server's throw (C for the client side, I for the server side):

- skeet keeps real angles on only **two** kinds of command: the one the client predicts as the throw
  (predicate in 1, needs `m_fThrowTime > 0` still in the predicted state) and the faster-toss command
  `G+0x54 = R+1` (`ctx+4 & 4`). Every other command after the release gets AA pitch 89, and the slot 4
  re-apply of the saved angles runs **before** AA, so it does not help on those.
- With Faster grenade toss armed (charged DT / hide shots + grenade), **auto release is gated to fire only
  in the faster-toss state** (0x4338EA12: `ctx+4 & 1` -> needs `choked != 0 && ctx+4 & 2`), so every auto
  release goes through `G+0x54 = R+1`. skeet then treats `R+1` as the throw tick (1-tick extrapolation,
  AA off, angles re-applied, `R+2` explicitly skipped by slot 2 and slot 4).
- If the server does not throw on `R+1` (the tickbase jump does not cover the 6.4-tick delay, or does not
  happen with this packet layout, e.g. under fake lag 14), it throws on one of `R+2..R+7`. Those commands
  have AA (pitch 89) unless the client happens to predict exactly that one as the throw; if the client
  already predicted the throw on `R+1`, `m_fThrowTime` is 0 and the predicate never fires. Result: the
  grenade leaves with pitch 89, at the feet. (I: which command the server throws on is not visible in the
  binary.)
- Manual throw is fine because manual release is not gated: it normally happens outside the faster-toss
  ready state (`ctx+4 & 2` / `choked != 0` false), so no `G+0x54`, the normal `R+7` throw is predicted
  correctly and the predicate keeps real angles on it. Also nothing replays saved angles for a manual
  throw; the user's view is the real angle on the predicted throw command. (C for the gate, I for the
  "usually" part.)

Smallest fix point:
- skeet side: the due-test in the AA grenade predicate, `0x4332D522 jbe short 0x4332D541` (`76 1D`,
  after `comiss tickbase*interval, m_fThrowTime`). Without it AA is skipped on every command with the pin
  released and `m_fThrowTime > 0`, i.e. the whole release-to-throw window as long as the client still has
  the throw pending. Side effect: the branch also does `if (choked == 0) *sp = 0` on each of those
  commands. Not enough on its own if the client predicted the throw on `R+1` (then `m_fThrowTime` is
  already 0); the robust condition is "slot 2 window active" (`|G+0x180 - tick| < int(0.25 / interval +
  0.5)`, i.e. 16 ticks after an auto release) -> no AA. (Not patched, per instructions.)
- Simplest alternative without touching AA: turn off Faster grenade toss (`byte_43467560`) while auto
  release is on; then the auto release has no `ctx+4 & 1` gate and the normal `R+7` path is used.
