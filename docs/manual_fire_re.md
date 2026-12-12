# Manual fire RE (revolver, knife / zeus, DT hold)

Static RE (IDA, skeet.bin @ 0x43310000) for the `manual_click` logic in `skeet/rage_hooks.cpp` `RageHook`:
`manual_click = manual_fire && (cmd->buttons & IN_ATTACK)` is sampled **before** `original_rage`, in the
slot-4 pass, at feature #13.

## Who writes cmd->buttons (+0x30) IN_ATTACK / IN_ATTACK2, in command order

All writers were found by a raw byte scan of the CRC range for `or [r+30h], ...`, plus the `mov [r+30h], r` writes that have an `or` or
`and` close before them.

| when | where | what |
|---|---|---|
| pre-prediction slot 2, feature #10 | `lua_setup_command_dispatch` 0x43347D5C (write 0x433480F8) | Lua `cmd.in_attack` etc. (user scripts) |
| fill_ctx (pre- and post-prediction, **before any feature slot**) | 0x433D3CAA / 0x433D4A18 | `can_fire` 0x4333D377's third out byte -> `buttons \|= IN_ATTACK`, `ws.flags \|= 0x100000`. That byte is set **only for burst fire**: item 4 / 10 (Glock / FAMAS), burst mode on, `m_iBurstShotsRemaining > 0`, `curtime >= m_fNextBurstShot` (0x4333D3E4..0x4333D440). Never for the revolver |
| slot 4, feature #4 `exploit_createmove` | none | no attack writes |
| slot 4, feature **#12 knifebot** 0x433257DA | 0x43325A34 / 0x43325B58 / 0x43325C04 | `IN_ATTACK` or `IN_ATTACK2` (see Q2) |
| slot 4, feature **#13 rage_createmove** (our hook) | 0x4334FB06 | auto reload: `clip == 0 && reserve > 0` -> `buttons = (buttons & ~IN_ATTACK) \| IN_RELOAD` |
| | 0x43355173 | DT hold tick: `buttons &= ~IN_ATTACK` (Q3) |
| | 0x43355E04 | fire: `buttons \|= (ws.flags & 0x800) ? IN_ATTACK2 : IN_ATTACK` |
| | 0x43356FFF | auto scope `IN_ATTACK2` (only when IN_ATTACK is not set) |
| slot 4, feature #17 legit / trigger 0x43399A38 | 0x4339C013 / 0x4339C43D; strip in 0x433EE27B (called at 0x43399E5E) | after rage |
| slot 4, feature #18 `zeus_bot` 0x433A12BD | 0x433A13A6 | after rage |
| slot 4, feature #20 grenades 0x4338AD80 | 0x4338AE4E / 0x4338AE58 | copies the previous command's attack bits (grenade throw hold); after rage |
| slot 7, exploit shift 0x43359E37 | 0x4335A695 / 0x4335ACB0 | shifted copies; burst only |
| createmove hook, before the features | 0x433D4368 | with Reduce aim step (`ws.flags & 0x40`), masks the attack bits while the angle step is too large |

Within one slot pass the order is feature #1 -> #28 (`skeet_prediction_re.md`). So for the ragebot tick, only Lua, fill_ctx (burst) and
the knifebot (#12) can set IN_ATTACK before our hook samples it.

## Q1. Revolver (item 64)

**Nothing sets IN_ATTACK for the revolver before the ragebot slot.** skeet has no separate auto-revolver
feature. `can_fire` (0x4333D377) only computes R8 readiness:
- primary: `m_Activity == 0xD0 && m_flPostponeFireReadyTime < curtime`;
- secondary: `m_flNextSecondaryAttack <= curtime`, the int at netvar `0x8CFC633A` <= 0, activity != 0xD0, and **no IN_ATTACK in the cmd**.

Its force-attack output is burst-only. fill_ctx also sets the R8 mode bits:
- `ws.flags 0x800` (use IN_ATTACK2) = the nospread bit `ws.flags 0x4000` (0x433D3BFC..0x433D3C39);
- `ws.flags 0x8000` = its inverse (normal cocking).

The cocking press is **inside `rage_createmove`**, on the normal fire path:
- 0x43355E04: `buttons |= IN_ATTACK` (or IN_ATTACK2 in nospread mode) whenever it has an aim point;
- 0x43355E07..0x43355E28: for item 64 in cocking mode (`!(ws.flags & 0x800)`), while `curtime <= ws+0x1E4`
  (`m_flPostponeFireReadyTime`, the gun is not ready), it jumps to 0x43356146. The shot bookkeeping is skipped
  (`0x434759C4`, the shot record), but the IN_ATTACK is left in the cmd.
- So skeet holds attack every tick while it has a target, and the shot counts only on the tick the hammer is ready.
  With Reduce aim step on, the partial-step path 0x433555F2..0x43355638 presses only once the R8 is ready
  (`ws+0x1E4 < curtime`, `0x43468410` on).

Because this press happens inside `original_rage`, after `RageHook` has sampled the buttons, **our hook never
sees skeet's own cocking**. The next command is a fresh CUserCmd from CInput. Nothing in skeet copies the
previous command's IN_ATTACK into the next one for the R8. The only carry-over is the grenade feature #20, after rage.

**Strip of the user's IN_ATTACK with the R8:** there is no revolver-specific strip. The strips that also hit
the R8:
- auto reload on an empty clip (0x4334FB06);
- the DT hold tick (0x43355173). It is skipped only when `[esp+22h]` is set: item 64 with Reduce aim step
  (`ws.flags & 0x40`, 0x4334FB36..0x4334FB4C), not the normal case;
- the aim-step mask (0x433D4368).

The R8 is only special-cased in the DT logic:
- item 64 with `ws.flags 0x8000`, `m_flNextSecondaryAttack > curtime` and IN_ATTACK2 in the cmd -> no hold (0x4335509B..0x433550EB);
- no tickbase swap for item 64 (0x43354E10 / 0x4334FC0A).

So holding attack with the R8 sets `manual_click` on every tick you hold it, which is what you want: the game
cocks the gun from your own hold, and the forced min damage 1 / hitchance 0 make the ragebot take the shot as soon as `ws+0x1E4 < curtime`.

## Q2. Knife and zeus

### Knifebot: feature #12, slot 4 `0x433257DA` (vtable 0x43471EB8), runs **before** rage #13

It is **not** part of `rage_createmove`. It reads neither Automatic fire (`0x43468410`, which has only 4 references:
0x4332E8C5 AA, 0x43354FD9, 0x4335502D, 0x43355615) nor the rage object's min damage or hitchance.

Gates (0x433257F4..0x43325838):
- its own enable byte `this+0x14`;
- `ws->weapon` is set;
- `ws+0x124 == 0` (weapon type knife);
- **returns when `cmd->buttons & 0x801`**: the user (or Lua) already attacks;
- when Rage is enabled (`byte_43467224`), it needs `ws.flags & 0x402` (primary or secondary ready).

Logic:
- It picks records with `lagcomp_select_records(.., 1)` (closest record).
- It scores them with `sub_43397F0A`, using its own damage logic (the 0x41 / 0x37 constants at 0x433258D4 suggest backstab and armor thresholds) (?).
- `0x4335C256` sets up the angles.

When it decides to attack:
- `buttons |= (r & 2) ? IN_ATTACK : (r & 1) << 11` (IN_ATTACK2), at 0x43325A34, 0x43325B58 and 0x43325C04;
- `cmd.tick_count = record tick + lerp ticks` (0x43325A83 / 0x43325B7C);
- `*sendpacket = 0`, `g_move_flags = (f & ~0x400) | 0x200` (0x43325B7F..0x43325B94);
- the 0x43325C07 branch also sets `ws.flags |= 0x2000000`.

Consequences for manual fire:
- **A user click with a knife never auto-stabs.** The knifebot bails when IN_ATTACK is already held, and
  our overrides (`0x43468410`, obj min damage / hitchance, DT hitchance) are not read by it. You get a plain
  slash, the game's own.
- **False click:** when the knifebot itself decides on a left-click slash (`r & 2`), it writes IN_ATTACK
  *before* our hook. `RageHook` then sees `manual_click = true` with a knife. The knifebot's own choice is
  unaffected. The rage overrides are applied to a knife tick:
  - `item_is_firearm` 0x4334F7A2 is false for knives, so rage only treats it as a non-firearm;
  - the ScanHook forces `t->cfg.min_damage = 1`.
  This is harmless unless rage scans with a knife (not traced further). A right-click stab (IN_ATTACK2) does not trigger it.

### Zeus (item 31)

- **`zeus_bot` 0x433A12BD is feature #18, slot 4, after rage.** It is an independent auto-zeus:
  - trace damage `>= 0x6E` (110), at 0x433A1373;
  - plus its own cfg byte (hashed netvar check at 0x433A13A1);
  - then `buttons |= IN_ATTACK` at 0x433A13A6.
  It runs after our hook has sampled the buttons, so it never fakes a click on the same tick. It does not read our overrides.
- The ragebot itself also handles the taser (31 is in the `item_is_firearm` table `0x43474580`):
  - **the normal hitchance path applies**: the hitchance threshold is `obj+hitchance` / DT hitchance, and no taser branch was found that skips it;
  - the only taser special cases:
    - the config rewrite `min = max(v, 105)` (= HP + 5, a kill), with prefer body forced on;
    - multipoint cleared while `m_fAccuracyPenalty > 0.05`;
    - `need_mult = 0` in the hitgroup filter;
    - quick stop is skipped;
    - exempt from `mp_damage_headshot_only`;
  - so `hitchance = 0` makes a manual click zap whatever spread.
- **Caveat:**
  - Setting obj min damage = 1 alone is harmless for the taser: `max(1, 105)` still means HP + 5.
  - But our `ScanHook` writes `t->cfg.min_damage = 1` at `rage_scan_record` entry, **after** that rewrite. So with a
    manual click, the zeus fires for any damage (a non-lethal zap) instead of requiring a kill.
  - Skip the override for item 31 (`ws+0xD8 == 31`) if that is not wanted.

## Q3. Double tap mode 2 "second shot" and Automatic fire

What the docs call the mode-2 "second shot" is, in the code, a **one-tick hold of the first shot**. It is
decided at 0x43354FB2..0x43355120 and applied at 0x4335513C..0x433551A0.

`[esp+33h]` = hold. It is computed on **every** rage tick that reaches the fire stage:
```
hold = 0; hold_mode1 ([esp+5Bh]) = 0
if ws.flags & 0x40000000 || tickbase_swapped([esp+23h]): skip              // 0x43354FB5 / 0x43354FCB
hold_mode1 = !r8_aimstep([22]) && AUTOFIRE(0x43468410) && dt_mode()==1 && choked >= choke_limit   // 0x43354FD3
if fires_next_tick([83]): hold = 1                                          // 0x43355004 -> 0x4335511C
else if t+0x28 >= t+0x08 (lethal (?))            -> 0                       // 0x43355012
else if [22]                                     -> 0
else if !AUTOFIRE (0x4335502D)                   -> 0
else if body yaw (0x434685B8) == Off             -> 0
else if dt_mode() != 2                           -> 0
else if ws+0x15C (choked) != 0                   -> 0
else if obj+0x170 & 0x23                         -> 0
else if ws.flags & 0x40 || ws.flags & 0x102000   -> 0
else if ws+0x1D4 == 2 (hide shots) || choke_limit <= 0 -> 0
else if R8 && ws.flags&0x8000 && next_secondary > curtime && buttons & IN_ATTACK2 -> 0
else if last shot 0x434759C4 is still choked (in (last_outgoing, cmd#))  -> 0
else hold = (0x434759C8 + 1 != cmd#)                                        // 0x43355104..0x4335511C
```
Effect (0x4335513C):
- `hold_mode1`: record the target for AA (`0x434759CC/D0`, `0x434759C8 = cmd#`) and **skip the shot**.
- `hold`:
  - `player_state+0x194 = t+0x13C`;
  - `*sendpacket = 0`;
  - **`buttons &= ~IN_ATTACK` unless `[22]`** (0x43355173). This strips the user's click too;
  - `0x434759C8 = cmd#`;
  - skip the shot.
- Otherwise: the normal path (`can_fire || [22]` -> aim -> `buttons |= IN_ATTACK` at 0x43355E04).

**So `0x43468410` is read on the click tick (N), not on N+1:**
- Tick N (click, our hook forces autofire = 1): with DT mode 2 and all the conditions above, `hold = 1`.
  The tick is choked, the user's IN_ATTACK is stripped, and `0x434759C8 = N`. With menu Automatic fire OFF and no
  override, `hold` would be 0 and the shot would go out on tick N.
- Tick N+1: `0x434759C8 + 1 == N+1` -> `hold = 0` **whatever Automatic fire is** (the autofire test only sends
  you to `hold = 0` as well). The normal fire path runs, and Automatic fire is not read on it at all.
  - The shot on N+1 therefore depends only on rage finding a target that passes **N+1's** min damage / hitchance / DT hitchance.
  - If the user released attack, `manual_click` is false on N+1. The menu values are back, so a target that only qualified with the
    forced min damage 1 / hitchance 0 is dropped, and **no shot happens**: the click was eaten.
  - With menu Automatic fire ON, the same is true. Autofire on N+1 neither blocks nor allows; the menu damage / hitchance decide.
- The docs' statement "mode-2 second shot needs Automatic fire on" is right only in this sense: the hold is
  only armed when `0x43468410` is on, on the tick it is armed.
- Also, with DT mode 1 and `choked >= choke_limit`, forcing autofire = 1 arms `hold_mode1`, which skips the shot
  on that tick (mode 1 + autofire on only).

**Not confirmed:** what plain "Automatic fire OFF" does to the main shot. The only 4 references to `0x43468410`
are the three above and the AA one (0x4332E8C5). No user-IN_ATTACK test gates the normal fire path at 0x43355E04
(the only buttons reads in rage are IN_RELOAD 0x4334F5C6, IN_ATTACK2 0x433550E4 and the post-shot bookkeeping
0x4335775B). Either the label "Automatic fire" for `0x43468410` (taken from the registration order) is wrong, or
its gate lives outside `rage_createmove`. Check live before relying on it.

## Recommended changes (rage_hooks.cpp RageHook)

1. **Real-click test**: ignore skeet-made presses that come before the hook:
   `manual_click = manual_fire && (buttons & IN_ATTACK) && !(ws->flags & 0x100000) /* fill_ctx burst force */
   && ws->weapon_type(+0x124) != 0 /* knife: knifebot #12 wrote it */`.
   Lua-set `cmd.in_attack` still counts, which is probably what you want. The revolver needs nothing: skeet's
   cocking press comes after the sample.
   - Fully robust alternative: sample `cmd->buttons` in the slot-289 `player_createmove_hook_entry` wrapper, before skeet runs.
2. **DT hold latch**: after `original_rage`, if `manual_click && 0x434759C8 == ws->cmd_number && !(obj flags & flag_shot)`
   (a hold happened), keep the manual overrides armed for the next command, so the deferred shot still uses
   min damage 1 / hitchance 0 even if the button was released.
3. **Zeus**: skip the ScanHook `min_damage = 1` override (and optionally the obj overrides) when `ws+0xD8 == 31`,
   to keep skeet's kill requirement (HP + 5).
