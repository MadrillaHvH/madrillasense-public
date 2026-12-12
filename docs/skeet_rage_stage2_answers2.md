# skeet rage stage 2, part 2: extrapolation trigger, Early rescan, hide shots, fake-duck stop, shot records

Base 0x43310000. Everything read in IDA through ida-pro-mcp.

## 1. Extrapolation trigger (lagcomp_is_active)

`lagcomp_is_active` 0x43383E62 (ecx = ws, **edx = player entity index** 1..64, not the entity pointer; it is passed to
`get_player_state` 0x433B8A2B, which does `idx & 63`). It is anti-disassembled at 0x43383E89 (`test edi,edi;
jnz 0x43383E97`). Decoded:
```
43383E62  eax = g_cv_cl_lagcompensation (0x43467A78) ^ 0x3AE06513      // ConVar*
43383E75  while (eax->m_pParent(+0x1C) != eax) eax = eax->m_pParent    // walk to the parent
43383E7E  cmp [eax+30h], eax ; jz -> return 0                          // int value = *(int*)(cv+0x30) ^ (int)cv
43383E97  R = get_player_state(idx)
43383EB0  test [ws + ((idx&63)>>5)*4 + 0x1EC], 1 << (idx&31) ; jz -> return 1
43383EB9  k = cvttss2si(R+0x110 / *(float*)0x4346A338(interval) + 0.5f)   // 0x43472240 = 0.5
43383EDD  if (k >= R+0x168 - 1)              return 1
43383EE1  if (R+0x1D4 <= 1)                   return 0
43383EEA  if (ring.count (R+0x5D8) == 0)      return 1
43383EF3  if (k >= ring.ptr[ring.head & 31]->sim_tick (+0x4C)) return 1
          return 0
```
Note: section 6 of the previous answers had the `R+0x1D4` test backwards. `R+0x1D4 <= 1` returns false (extrapolate).
It does not return true.

**The R fields.** They are written by `player_net_update_simtime` 0x4337DE0B. That is a per-player callback on every
network update, `ecx = IClientNetworkable` (entity+8), and it is heavily anti-disassembled.
- Changed flag `[esp+13h]`. `loc_4332B87B(R, player)` snapshots 91 dwords (13 anim layers x 7) into R+0x2FC. The flag
  is 1 if they differ from the previous copy at R+0x468, i.e. **a real server update (the player simulated)**.
- **R+0x110 = m_flSimulationTime** (netvar hash 0xD5FD2E2C) as of the last network update (0x4337E2B1, written every
  update). The anim code writes the same field at 0x4340D10E as `(R+0x1E0 - 1) * ivl` when it corrects the simtime.
- **R+0x168 = arrival tick of the last real update** = `(int)(engine->GetLastTimeStamp() (vfunc 14) / ivl + 0.5)`
  (0x4337E2DC). It is written only when the changed flag is set.
- **R+0x1D4 = consecutive real-update counter**. `inc` on every changed update (0x4337E19C). It is reset to 0 together
  with `R.flags &= ~8` when the byte netvar hash 0x9D920E35 is non-zero (0x4337DEF9 -> 0x4337E27E). That netvar is
  likely m_bGunGameImmunity or a dormant / "skip animation" flag (?). The anim update 0x4340D085 skips on it too.
- `R.flags` bit 8 is set at 0x4337E1FC when `round(simtime/ivl) < arrival_tick - 1` (simtime lags behind the arrival
  time).
- `player_anim_update` repeats the same test at 0x4340D5F6..0x4340D658. If `k < R+0x168-1 && k < newest.sim_tick`, it
  sets `R.flags |= 0x200` and `R+0x1D8 = arrival tick`.

So `lagcomp_is_active` returns false only for a player who **is in the mask**, **whose simtime is behind the arrival
tick by more than 1 tick** (choking or simtime shifted back), and **who either has had <= 1 real update in a row or whose
simtime is now older than the newest stored record** (simtime went backwards, i.e. a tickbase / defensive shift).

**The ws+0x1EC mask.** It is built by `lagcomp_build_untransmitted_mask` 0x4340029E (ecx = feature object, edx = ws,
retn 8), a callback in the module table at 0x43470488. The other slot, 0x43386E3E, reads the mask.
- `ws+0x1EC` and `ws+0x1F0` are cleared every call.
- It returns early unless `byte_43467984` is set, `obj+0x30 (count) >= 2` and `obj+0x20 (valid)` is set.
  byte_43467984 is a feature toggle. It also gates the outgoing `net_Tick` rewrite in 0x4332CC6A, so it is most likely
  the fake-latency / ping-spike feature (?).
- History ring at obj+0x34: 128 entries x 12 B `{int tick; u32 bits[2]}`, head obj+0x2C, count obj+0x30.
  `transmit_history_push` 0x4336526D (in the table at 0x4346F990) pushes one entry per received snapshot:
  `tick = (int)(GetLastTimeStamp/ivl + 0.5)`, and bit i (i = 1..64) = `CEntityReadInfo->m_pTo (+8)
  ->transmit_entity (+0x10)` bit i. That is the set of players **the server transmitted in that snapshot**.
- `obj+0x1C` is the tick the client acknowledges in its outgoing `net_Tick` (type 4, `msg+0xC`). It is recorded by
  `net_tick_msg_adjust` 0x4332CC6A (this = obj+8), which may also rewrite the tick backwards by up to 80 ticks
  (`0x50`) for fake latency.
- The mask bit of player i is set (0x43400354) when i is transmitted in the **newest** snapshot but **not** in the
  snapshot whose tick == the acked tick (`obj+0x1C`). If the acked entry is the newest one or is not found, the mask
  stays 0.
- That matches the server's `CCSPlayer::WantsLagCompensationOnEntity(..., pEntityTransmitBits)`. The server does not
  lag-compensate an entity that was not in the client's acknowledged frame. So outside fake latency the mask is
  always 0 and `lagcomp_is_active` == `cl_lagcompensation != 0`.

**cl_lagcompensation.** It is the global `g_cv_cl_lagcompensation` 0x43467A78, an encrypted `ConVar*`
(`^ 0x3AE06513`). Skeet walks `+0x1C` (m_pParent) to the root, then reads the int value `*(int*)(cv+0x30) ^ (int)cv`
and only tests it for zero. This is the same scheme as other cvars (`GetFloat` = `+0x2C ^ this`).

For the rebuild:
```cpp
bool lagcomp_active(ws_t* ws, int idx) {
    ConVar* cv = (ConVar*)(*(uintptr_t*)0x43467A78 ^ 0x3AE06513);
    while (*(ConVar**)((char*)cv + 0x1C) != cv) cv = *(ConVar**)((char*)cv + 0x1C);
    if ((*(int*)((char*)cv + 0x30) ^ (int)cv) == 0) return false;      // or i::cvar->FindVar("cl_lagcompensation")->GetInt()
    char* R = (char*)g_player_state[idx & 63];                          // 0x434797BC
    if (!(((uint32_t*)((char*)ws + 0x1EC))[(idx & 63) >> 5] & (1u << (idx & 31)))) return true;
    int k = (int)(*(float*)(R + 0x110) / interval + 0.5f);
    if (k >= *(int*)(R + 0x168) - 1) return true;
    if (*(int*)(R + 0x1D4) <= 1) return false;
    int* ring = (int*)(R + 0x5D4);                                      // {head, count, ptr[32]}
    if (ring[1] == 0) return true;
    return k >= *(int*)((char*)ring[2 + (ring[0] & 31)] + 0x4C);
}
```
Or just call 0x43383E62 (ecx = ws, edx = idx). It is a register-only function, so wrap it in a naked stub. The mask is
non-zero only with skeet's fake latency on, so without it the trigger is just `cl_lagcompensation == 0`.

## 2. Quick stop Early rescan (0x433561A3..0x43356EE6)

The anti-disassembly is only the usual `test reg,reg; jnz next+k` (always taken) with junk bytes after it, at
0x433563DC, 0x43356555, 0x433566C0, 0x43356D2A and others. I decoded it by following those jumps. I did not
re-define the code in the IDB. Full flow:

```
433561A3  (a) standard check: if qs_on (0x434671E0) && qs_key && !(obj+0x170 & 0x80) && target:
              obj+0x170 |= 8; rage_final_hitchance(ecx = obj-8, ws, target, &hc /*=0*/); obj+0x170 &= ~8
              (on success the 0x180 bits are set inside the elided branch)
4335621F  if (obj+0x170 & 0x80) || !qs_on || !qs_key  -> skip
43356257  if !(cfg 0x43467E40 & 1)                     -> skip (Early off)
43356265  if !ws+0x0C (weapon) || !(ws.flags & 0x40000 /*on ground*/) || ws+0xD8 == 31 /*taser*/
             || (obj+0x170 & 3)                         -> skip
4335629A  target = pool entry (obj+0x1C0, count obj+0x1B8, stride 0x1190) with entry+4 == (u16)g_rage_current_target
          (0x4346DB1C), best by +0xE8; else (no current target) the entry with the highest +0xE8 key
4335635E  if target+0xB4 (tick) == -1 -> skip;  sub_433318B5(target+0xC); target+0xBC = 1
43356383  if ws.flags & 0x1000000: target+0xC0 &= ~2, target+0xC4 &= ~2;  if (target+0xC0 | target+0xC4) == 0 -> skip
433563B5  obj+0x170 |= 8                                    // stopped spread table + 32 seeds (see below)
433563C2  ent = entlist->GetClientEntity(target+4); R = get_player_state(idx)
433563FD  save ws+0xC8 (tickbase), ws+0xDC (eye), ws+0x10C (origin), ws+0x150 (velocity), ws+0x7C (m_fFlags),
          ws+0x98, ws+0 (flags)
43356480  acc2 = weapon_accurate_speed(weapon)^2
433564CC  movement_sim_init(&sim /*esp+0xA08*/, local, ws+0x10C, ws+0x150, ws+0x7C, ws+0xC8 + 1)
433564D7  for (i = 0; i < 14; ++i) {            // i at [esp+70h]
              if (acc2 >= sim.vel.x^2 + sim.vel.y^2) break;
              cmd = ws+0x14 (0x64 B); movement_sim_full_stop(ws, local, &cmd, &sim); movement_sim_tick(&sim, local, &cmd);
          }
43356553  if (i == 0 || |sim.origin - ws+0x10C|^2 < [esp+1B4h]) { i = 0; goto rescan; }   // no move -> current state
433565B8  ws+0xC8   = sim.tickbase (sim+0x20)
          ws+0xDC   = { sim.origin.x, sim.origin.y, sim.origin.z + sim+0x30 (view offset z) }
          ws+0x10C  = sim.origin (+0x04);  ws+0x150 = sim.velocity (+0x10)
          ws+0x98   = sim+0x2C;            ws+0x7C  = sim.flags (+0x1C)
          ws.flags  = ws.flags & ~0x40000 | ((sim.flags & FL_ONGROUND) << 18)
          *curtime (0x43467EB8) = (float)sim.tickbase * ivl
43356672  [shots-to-kill block, only if target+0xDE && ws.flags & 0x400 (can fire) && !(obj+0x170 & 3)
           && !(g_move_flags & 8) && ring non-empty && !(ws.flags & 0x8000000) && (item != 64 || obj+0x174 & 1)
           && !(ws.flags & 0x102000) && ws.flags & 0x40000 && !(ws.flags & 0x4000) && ...]
          It copies the newest ring record, runs two autowall + fbd_scaled_damage(hitgroup 3) shots from the predicted
          eye, computes ceil(hp / dmg) and stores the max in target+0xD0. That is a DT / R8 "shots needed" estimate, not
          part of the hit decision.
43356DCB  rescan: count = 0;
          rage_scan_record 0x4335CD37 (ecx = obj-8; ws, [esp+28h], ent, R, 0, target, &count, 0)
43356DFE  if (count) { hc = 1.0f;
              if (rage_final_hitchance(ecx = obj-8, ws, target, &hc)) {
                  obj+0x170 |= 0x100; ws.flags |= 0x10000; obj+0x170 |= 0x80; } }
43356E49  obj+0x170 &= ~8
43356E50  if (i != 0) restore ws+0xC8 / 0xDC / 0x10C / 0x150 / 0x98 / 0x7C and the 0x40000 bit from the saved flags;
          *curtime = saved_tickbase * ivl
```

**Curtime during the rescan** = `sim.tickbase * ivl`. sim.tickbase starts at `ws+0xC8 + 1`. Whether
movement_sim_tick advances +0x20 per tick I could not confirm (I found no write to +0x20 in the readable part of
0x433D7606) (?). If it does not, curtime is `(tickbase + 1) * ivl`. ws+0xC8 is set to the same value. Skeet does not
change the eye-pitch or `ws+0xC4`/`ws+0xD0` spread values for the rescan.

**Hitchance "hc = 1.0".** It is not a threshold. Arg 3 of `rage_final_hitchance` 0x4341B4C2 (`[ebp+10h]`) is an
**output float*** that receives the achieved hit ratio:
- `*out = 1.0` and return 1 when `ws.flags & 0x4000` (0x4341B4E2);
- `*out = 0` on early fail (0x4341BC93);
- `*out = hits/total` at 0x4341C84E.

The 1.0 store is only an initialiser. The threshold is the same as always, `target+0xD4` (the cfg hitchance, loaded at
0x4341BC0C). Because `obj+0x170 & 8` is set, the check uses:
- the **stopped spread table** `this+0x111C` (`ws+0x160 - ws+0xD0` inaccuracy, built at the start of the tick from
  the real, unpredicted ws);
- **32 seeds instead of 64** (0x4341BBCF: seeds = `obj+0x170 & 8` or player bit in `obj+0x1A4` ? 32 : 64);
- no teammate-in-cone and no failed-hitchance bookkeeping (section 2 of the previous answers).

**ws.flags 0x10000** = "hittable after the Early (predicted) stop". It is set only at 0x43356E39, together with
`obj+0x170 |= 0x180`. I byte-searched every encoding of a test or and of bit 16 on `[reg]`, `[esp+x]` and `[reg+2]`
(`test dword [..], 10000h`, `test byte [..+2], 1`, `bt ..,10h`, `and r,1xxxxh`), plus the hook's ws at `[esp+58h]`.
**No reader turned up.** ws is rebuilt every tick in the createmove hook (0x433D355E clears it), so the bit is
informational or debug only (?). What drives the stop is `obj+0x170 & 0x80`, which part (c) turns into
`g_move_flags |= 8`.

For the rebuild: our Early pass should:
- set the predicted tickbase and `*curtime = sim.tickbase * ivl`;
- set eye = `sim.origin + (0,0,sim+0x30)`, plus origin, velocity, flags and FL_ONGROUND in our ws copy;
- rescan the target and run the hitchance with the **cfg threshold**, the **stopped table** and **32 seeds**;
- restore everything (curtime = `saved_tb * ivl`).

Skip the rescan when the sim did not run (`i == 0`) or barely moved. Setting ws.flags 0x10000 is optional, nothing
reads it.

## 3. Hide shots (exploit mode 2, ws+0x1D4 == 2)

Hide shots is `E+0xF4 == 2`. It is chosen in slot 5 0x4336663F at 0x43366801, from the "On shot anti-aim" checkbox
`E+0x28` and hotkey `E+0x3C`, when neither fake peek (3) nor DT (1) is active. Exploit feature vtable 0x4346EDD4:
slot 1 0x433ABC86, slot 2 0x433D6A11, slot 4 0x433CE4BC, slot 5 0x4336663F, slot 7 0x43359E37 (shift execute).

### E.flags (E+0x14) bits involved
| bit | set / cleared | meaning |
|---|---|---|
| 0x01 | many | "packet may be sent normally". Cleared when a shift is scheduled |
| 0x02 | slot 2 0x433D6B61 | ready. Cleared (with |= 0x80) when the last outgoing cmd == E+0x12C or a grenade throw is pending |
| 0x04 | slot 1 0x433ABCA2: `flags = flags & ~0x54 | (flags & 2) << 1` when choked == 0 | 0x02 latched at the last send |
| 0x08 | slot 5 | shift scheduled (slot 7 runs when `(flags & 9) == 9` and sendpacket) |
| 0x10 | slot 4 0x433CE736 (mode 2, charged) | hide shots armed |
| 0x20 | slot 1 0x433ABEF3 | shift window open: `tick(curtime) < E+0x114 && E+0x114 - tick < 16`. Mirrored to ws.flags 0x40000000 |

### Slot 4 `exploit_createmove` 0x433CE4BC (runs before the ragebot)
```
433CE4FC  ws+0x1D4 = charged >= needed ? E.mode : 0
433CE51B  ws.flags = ws.flags & ~0x40000000 | (E.flags & 0x20) << 25
433CE6D9  ws.flags |= 0x4000000 when the shot fits the shifted clock (see section 4 of the previous answers)
433CE6EB  if (E.mode == 2 && charged >= needed && !(ws.flags & 0x20000000) && item != 49 && item != 64
              && ws+0x124 (weapon type) != 9) {
              E.flags |= 0x10;
              t = (int)(curtime/ivl + 0.5);
              if (t + 2 > E+0x114 || E+0x114 - t >= 16 || E+0x108 != *g_p_last_outgoing_cmd || !(E.flags & 2)) {
                  g_move_flags = g_move_flags & ~0x400 | 0x200;          // choke this cmd
                  if (ws+0x44 /*buttons copy*/ & IN_ATTACK) cmd->buttons &= ~IN_ATTACK;   // drop the user's attack
              }
          }
433CE86B  if (ws+0x1D4 == 2 && (!charged || ws.flags & 0x20000000 || item 49 / 64 || type 9)) ws+0x1D4 = 0
```
So slot 4 only removes the **player's own** IN_ATTACK (from the cmd copy at ws+0x44), and only until the window is
ready. The ragebot runs after it and can still set IN_ATTACK.

### The ragebot (rage_createmove 0x4334FB6D..0x4334FD1B)
```
can_fire [esp+98h] = (ws.flags >> 10) & 1            (>> 1 instead when ws.flags & 0x800, the R8 / secondary path)
4334FB9E  if (g_nospread_off && ws+0x15C && 0x434759C4 (last shot cmd#) > *g_p_last_outgoing_cmd
              && 0x434759C4 < ws+0xAC (cmd#)) -> no fire this tick   // the previous shot cmd is still unsent
4334FBE1  if (ws+0x1D4 == 2 && !(ws.flags & 0x40000000)) {
              can_fire = 0; fires_next_tick [83h] = 0;
              if (item == 64) -> no fire;
              shifted_ready [33h] = (ws.flags & 0x4000000) != 0;   // only swap A (to ws+0x1D8) can fire
          }
          // with ws.flags 0x40000000 (window open) the normal can_fire path is used
```
On fire (0x43355E2E): if a swap happened (`[esp+23h]`), `ws.flags |= 0x20000000`. In mode 2 the only way to fire is
swap A, so a hide-shots shot always carries 0x20000000. Then:
- `ws.flags |= 0x1000`, `obj+0x170 |= 0x800`, `ws+0xE8 = aim point`;
- `0x434759C4 = cmd#`;
- `*sendpacket = 1` if g_nospread_off;
- `g_move_flags = g_move_flags & ~0x400 | 0x200`.

### Slot 5 0x4336663F (after the ragebot)
```
43366FF7  if (charged >= needed && *sendpacket && (E.flags & 0x10) && !(E.flags & 0x20) && (E.flags & 4)
              && item != 64 && type != 9) {
              if (ws.flags & 0x20000000) goto schedule;
              if (*0x43475BA4 (server ack counter) > E+0x134) {          // not shooting: re-arm
                  E.flags &= ~0x12; E+0x134 = cmd->command_number;
                  g_move_flags = g_move_flags & ~0x400 | 0x200;          // choke
              }
          }
4336706F  if (ws.flags & 0x20000000) schedule: E.flags = (E.flags & ~1 | 8) & ~0x12;   // shift this send
```
Slot 7 then sends the shot command and shifts the tickbase so the server runs it in the past, which hides the shot.
The DT path at 0x43366E91 also turns `ws.flags 0x20000000` into "choke instead of send".

### For the rebuild
A rage_createmove replacement keeps hide shots working if it:
1. With `ws+0x1D4 == 2 && !(ws.flags & 0x40000000)`: does not fire on the normal clock. It fires only when
   `ws.flags & 0x4000000`, never with the revolver, and only via swap A: `ws+0xC8 = ws+0x1D8`,
   `*curtime = ws+0x1D8 * ivl`, with the record valid at ws+0x1D8 or `t.tick <= 0`. With 0x40000000 set, it uses
   the normal path.
2. On that shot: sets `cmd->buttons |= IN_ATTACK` and **`ws.flags |= 0x20000000`**. This is what slot 5 keys on.
   It also sets `ws.flags |= 0x1000`, `obj+0x170 |= 0x800` and `0x434759C4 = cmd#`, sets `*ws->sendpacket = 1`
   (when g_nospread_off) and `g_move_flags = g_move_flags & ~0x400 | 0x200`. It keeps the swapped tickbase (no
   restore).
3. Does not touch E. Slot 4 already chokes and strips the user's IN_ATTACK, and slots 5 / 7 do the shift.
4. Honours the "previous shot cmd still unsent" gate (0x434759C4 vs last outgoing).

If our code fires on the normal clock in mode 2, slot 5 sees no 0x20000000. It then just chokes or re-arms, so the
shot goes out unhidden, or not at all if a later slot 4 strips the attack.

## 4. Force fake duck quick-stop option (cfg 0x43467E40 & 0x20 -> g_move_flags 0x100)

### Rage-side gate (rage_createmove 0x43357320..0x433573A2)
This block runs **after** the quick stop decision. Every failed qs gate (0x43357009 obj+0x170 & 0x80,
0x43357016 qs checkbox, 0x43357031 qs key, ...) jumps straight to 0x43357320, so it does not need a stop or the qs
key. The bitset feature below already requires the qs checkbox `0x434671E0`.
```
43357320  if (cfg & 0x20)
43357329   && is_firearm(ws+0xD8)          // sub_433D24BB(cx = item id): bit test in the static 65-bit table dword_43474580
43357339   && ws+0xD8 != 31                // not the taser
43357344   && ws+0x104 (movetype byte) == 2 /*MOVETYPE_WALK*/
4335734F   && ws.flags & 0x40000           // on ground
43357357   && !(ws+0x44 (cmd buttons copy) & 6)   // no IN_JUMP (2), no IN_DUCK (4)
4335735D   && g_rage_current_target (0x4346DB1C) != -1
43357368   && (ent = entlist->vfunc4 (GetClientEntityFromHandle)(target handle)) != 0
43357383   && !ent->GetNetworkable()->IsDormant()  // (ent+8)->vfunc 9 (+0x24)
4335738F   && fd_check() /*0x433C8BD6*/)
43357398      g_move_flags (0x434759C0) |= 0x100;
```
**"Weapon class ok"** is `sub_433D24BB(cx = item id)`: `id < 65 && dword_43474580[id >> 5] & (1 << (id & 31))`. The
table in the dump (`9e6f8bff df0100b0 01000000`) has ids 1-4, 7-11, 13, 14, 16, 17, 19, 23-36, 38-40, 60, 61, 63, 64,
i.e. **every firearm plus the taser**. No knife, grenade or C4. The taser is then excluded explicitly.

### `fd_check` 0x433C8BD6 (no args, returns al)
```
G = *(char**)0x43475A58;                                  // feature object
if (*(u32*)(G+0x14) | *(u32*)(G+0x18)) return false;      // loop over 2 dwords
if (*(u32*)(G+0x0C) | *(u32*)(G+0x10)) return true;
return false;
```
### Who fills the two masks: 0x433EDCA9 (feature slot in the table at 0x43470174, this = G+8)
```
if (!engine->IsInGame() || !arg || !local || local netvar 0x9D920E35 || !qs_checkbox || !(cfg & 0x20)) {
    memset(this+4, 0, 16); return;                        // both masks cleared
}
for (i = 1; i <= maxclients (*0x43469300); ++i) {
    p = entlist->GetClientEntity(i);
    if (!sub_43358962(p)) { clear bit i in this+4 and this+0xC; continue; }   // valid enemy test (?)
    if (!(p.m_fFlags (netvar 0xE2FBE695) & FL_ONGROUND)) continue;           // airborne: keep old bits
    end   = p.m_vecOrigin + (0,0,64)                          // 0x4346EDD0 = 64.0
    dmg48 = autowall(local, start = local.GetAbsOrigin() + (0,0,48) /*0x4346FF54*/, end, filter mask 0x600400B)
    bit i of this+0xC (= G+0x14) = (dmg48 == 0)
    dmg68 = autowall(local, start = local.GetAbsOrigin() + (0,0,68) /*0x4346FBD4*/, end, ...)
    bit i of this+4   (= G+0x0C) = (dmg68 == 0)
}
```
`this = G+8`, as with the ragebot object (its methods take obj+8). This is the only mapping where the writer's clear
range `this+4..this+0x13` matches the checker's `G+0xC..G+0x1B`. Nothing else writes those masks.

So skeet forces fake duck when **no valid on-ground enemy is blocked from a 48-unit shooting height, and at least
one enemy is blocked from a 68-unit height**. "Blocked" means the autowall to that enemy's origin+64 does 0 damage.
The meaning behind this is (?). The traces really go from the local origin + 48 / 68 to the enemy. I checked the
autowall argument order: edx = start = local point, [esp+4] = end.

For the rebuild:
```cpp
bool force_fd = (cfg_qs_opts & 0x20) && is_firearm(item) && item != WEAPON_TASER && movetype == MOVETYPE_WALK
             && (flags & FL_ONGROUND) && !(cmd->buttons & (IN_JUMP | IN_DUCK))
             && current_target_entity && !current_target_entity->IsDormant()
             && none_of(enemies, blocked48) && any_of(enemies, blocked68);   // masks refreshed only for on-ground enemies
if (force_fd) g_move_flags |= 0x100;
```
Simplest: call `0x433C8BD6()` (cdecl-like, no args, al) after our own gate. Skeet's own slot 0x433EDCA9 keeps the
masks up to date while the qs checkbox and option 0x20 are on.

## 5. Resolver miss feedback: the shot entry

### Who creates it
Only **rage_createmove itself, on fire** (0x43355E2E..0x43355F14). `shot_angles_record` 0x433DF660 (rage slot 6) is
unrelated: it is animation only.
```
43355E37  if (swapped [esp+23h]) ws.flags |= 0x20000000
43355E47  if (target->flags & 4 /*extrapolated*/) ws.flags |= 0x2000000
43355E4E  obj+0x170 |= 0x800; ws.flags |= 0x1000; ws+0xE8 = target+0xC (aim point); 0x434759C4 = ws+0xAC (cmd#)
43355E79  if (!*ws->sendpacket && g_nospread_off) *ws->sendpacket = 1
43355E8F  g_move_flags = g_move_flags & ~0x400 | 0x200
43355EA9  ent = entlist->GetClientEntity(target+4); if (!ent) skip;  if (ws+0x1A0 == 0) loc_43329B30(ws, ?, ent)
43355ED0  slot = obj+0x168 % 150; obj+0x168 += 1                        // obj = rage object (obj+0x170 status)
43355EFA  rage_aim_fire_event 0x4340C8C4 (ecx = ws, edx = target, push slot)   // Lua "aim_fire" (only with listeners)
43355F07  rage_record_shot   0x4341D449 (ecx = ws, edx = slot, push target)  // creates + pushes the entry, retn 4
43355F14  loc_4331F3F1(ecx = ws, edx = target)       // visuals (shot hitbox draw, gated on *0x43475A1C+0x2A8) (?)
43355F1C  DT follow-up (ws+0x1D4 == 1 && best.damage < health) ...
```
`target` is the pointer to the fired target_t (`[esp+18h]`, a pool entry). record_shot copies it whole. It does
**not** read obj+0x1C8, g_rage_current_target or ws+0xE8.

### rage_record_shot 0x4341D449 (`__fastcall(ws_t* ws, int slot, target_t* t)`, retn 4)
```
if (!*(void**)0x43475A7C || !g_cfg_antiaim_correction) return;       // shot tracker object, resolver checkbox
e = sub_433E4CE3(ecx = *(0x43475A7C) + 0x4C);                         // std::vector<shot_t>::emplace_back -> &back()
memset(e, 0, 0x1220);
e+0x04 = ws+0xAC (cmd#);  e+0x0C = ws+0xAC;  e+0x10 = **(float**)0x4346A334 (globals time, realtime (?))
e+0x08 = engine->vfunc205() (?);  e+0x14 = slot
e+0x38 = 0x4DC70629; e+0x3C = 0x09BFC248 or fnv(weapon name) (?)
if (weapon = ws+0x0C) {
    e+0x1C = weapon->vfunc2()->[0] (GetRefEHandle -> handle);
    e+0x20 = (cvar 0x434670D0^0x1320FFAA == 0) ? weapon netvar 0xCA5EC698 (m_iClip1 (?)) - 1 : -1;
    sub_433CCA5C(cx = ws+0xD8, edx = e+0x6C);     // 28-byte weapon info block (same as FBD.winfo: id, pen, range +0x74, ...)
    e+0x54 = ws+0x100 (recoil index); e+0x58 = fminf(1.0, ws+0xC4 (inaccuracy)); e+0x5C = ws+0xD0 (spread);
    e+0x60 = ws+0x9C (vec3) (?)
} else e+0x1C = e+0x20 = -1;
loc_433D1221(ecx = e, edx = t, [esp+4] = &ws+0xDC (eye), [esp+8] = 0):
    ent = GetClientEntity(t+4); if (!ent) return;
    e+0x00 = e+0x00 & ~1 | arg;  e+0x18 = (int)(curtime/ivl + 0.5);  e+0x24 = eye (shoot pos)
    e+0x30 = ent netvar 0x47877DEB (short, m_nModelIndex);  e+0x34 = ent netvar 0xC2B6FB10 (m_nHitboxSet)
    memcpy(e+0x90, t, 0x1190);                                   // target_t copy
R = get_player_state(t+4);  side = t+0x148 (rec+0x58)
R[0x14 + 0x24*side] = time;  side 1: R+0x3C = t+0x11C, R+0x60 = t+0x11C + c;  side 2: the other way round
if ((e+0xC4 (best.flags) & 4) && e+0x1D8 (side) && e+0xC8 (best.hitchance) > 0.9f && e+0xB8 (best.damage) >= e+0x98 (health)) {
    e+0x00 |= 0x80;
    if (!(g_move_flags & 0x40 /*fake duck*/)) {
        dir = normalize(e+0x9C (aim point) - e+0x24);
        m = sub_4337CB8A(ecx = R, edx = e, shoot pos, &dir);     // which resolver mode the ray hits
        R[0x10 + 0x24*side] = m;
        if (m != e+0x1D9 (rec mode)) {
            R+0xA0 = 0; e+0x00 |= 0x40;
            for ring records with sim_tick >= e+0x144 (t.tick): if (rec+0x58 == side && rec+0x59 == mode) rec+0x5C |= 0x40;
        }
    }
}
```
**Entry layout** (0x1220 B = 0x90 header + target_t 0x1190):

| off | meaning |
|---|---|
| 0x00 | flags: 1 = re-recorded via 0x433E0694 (same cmd#), 0x20 = result reported, 0x40 = resolver mismatch predicted / pending, 0x80 = lethal high-hc shot |
| 0x04 | cmd# of the shot |
| 0x08 | engine vfunc 205 (?) |
| 0x0C | cmd# of the packet that carried it. `shots_update_choked_cmd` 0x4340C927 (shot tracker slot, this = obj+8, vector at +0x44) rewrites it to the current cmd# while `e+4 > *g_p_last_outgoing_cmd` (shot still choked) |
| 0x10 | float time of the shot (*0x4346A334). `0x433240DD` compares it against now for the timeout |
| 0x14 | aim_fire id (slot 0..149) |
| 0x18 | tick = round(curtime/ivl) |
| 0x1C / 0x20 | weapon handle / clip - 1 (or -1) |
| 0x24 | vec3 shoot position (ws+0xDC) |
| 0x30 / 0x34 | target model index / hitbox set (for studiohdr in miss analysis) |
| 0x38 / 0x3C | weapon hash pair (?) |
| 0x54 / 0x58 / 0x5C / 0x60 | recoil index / min(1, inaccuracy) / spread / ws+0x9C vec3 |
| 0x6C..0x87 | weapon info (FBD.winfo layout; `+0x74` range is used by shot_miss_analyze) |
| 0x90 | target_t copy: `+0x94` idx, `+0x98` health, `+0x9C` best.pos, `+0xB8` best.damage, `+0xC4` best.flags, `+0xC8` best.hitchance, `+0x144` tick, `+0x180` record (`+0x1D8/9/A` = rec+0x58/59/5A, `+0x3B0` = rec+0x230 matrices, `+0x750` = variant 0 matrices) |

**Container:** `*(char**)0x43475A7C` = shot tracker object. `std::vector<shot_t>` begin / end / cap at `+0x4C / +0x50 / +0x54`.
Push = `shot_vec_emplace_back` 0x433E4CE3 (`ecx = obj+0x4C`, in place, or `sub_43406E18` to grow; new element zeroed,
`+0x1C = -1`). Readers:
- `0x433240DD` = per-frame / impact processing, this = obj+0x10. It calls `shot_miss_analyze` 0x433866BD
  (`ecx = R(?)`, `[ebp+8] = entry`, `[ebp+0Ch] = impact pos`, `[ebp+10h] = dir`, retn 0xC). That function:
  - uses e+0x24 / e+0x6C / e+0x74 / e+0x30 / e+0x34 / e+0x3B0 (ray vs the 19 record hitboxes, `sub_4339FA8E`);
  - reason 0 = resolver, 1 = spread, 2 = impact before the target;
  - `sub_43342FA6(ecx = e, edx = reason)` fires aim_miss, then `e |= 0x20`;
  - on a resolver miss, per-side counters in R (`+0xA8`, `+0x1A0`, `+0xA4`, `+0xB4/B8/CC/D0` via e+0x1DA) and the
    ring records with the same side / mode get `rec+0x5C |= 0x40` (0x43386DCA).
  The resolver_next_mode logic at 0x433249C4 advances `R[0x10 + 0x24*side]` using `byte_4347223C[side]` (the mode
  count).
- `shots_has_pending_mismatch` 0x433279A4 (ecx = idx): "a pending shot with 0x40 on this player".
- `pending_damage_get` 0x4341F16E: front entry's idx / best.damage.

### lagcomp_restore's "& 4, (flags & 0xC0) == 0xC0" step
Yes, it changes the resolver side or mode the scan uses. rage passes `a7 = 1 | (!(obj+0x170 & 1) << 2) | (obj+0x170 & 8)`
(0x4335197E), so bit 4 is normally set. For the chosen **ring record** (in place, before the memcpy into
target+0xF0), when it has variants (0x80) and was flagged bad (0x40):
```
4336C665  rec+0x5C &= ~0x40;  record_set_resolver_mode 0x433AB612 (ecx = rec, dl = rec+0x59 + 1):
    side = rec+0x58 (needs rec.flags & 0x80 and side != 0)
    side 1/2: k = mode % byte_4347223C[side];  v = {0: rec+0x960, 1: rec+0xD00, 2: rec+0x5C0}[k]
    side 3:   d = rec+0x2C - rec+0x04 (normalised to +-180 in 360 steps); k = mode % 3;
              k 0: d > 0 ? rec+0x5C0 : rec+0xD00;  k 1: the opposite;  k 2: rec+0x960
    rec+0x1FC (body_yaw pose) = clamp((v+4 - c) / range, 0, 1);  rec+0x28 (goal feet yaw) = v+0;
    sub_433E1179(ecx = v+0x10, edx = rec+0x230)        // copy the variant's 19 matrices over the main ones
    rec+0x59 = mode
```
So a record that got flagged 0x40 (by record_shot's prediction or by a resolver miss) is **re-posed to the next
resolver mode the next time skeet's scan restores it**. Our ragebot never calls lagcomp_restore, so it must do the same
before reading `rec+0x230`:
`if ((rec.flags & 0xC0) == 0xC0) { rec.flags &= ~0x40; record_set_resolver_mode(rec, rec.mode + 1); }`
(fastcall ecx = rec, dl = mode). What `obj+0x170 & 1` means (it disables the step) is (?).

### For the rebuild
On every shot our rage_createmove must do what 0x43355E2E..0x43355F07 does:
1. `ws.flags |= 0x1000`, plus `0x20000000` if the tickbase was swapped and `0x2000000` if the record was
   extrapolated. Then `obj+0x170 |= 0x800`, `ws+0xE8 = aim point`, `*(int*)0x434759C4 = ws+0xAC`,
   `*ws->sendpacket = 1` (if g_nospread_off) and `g_move_flags = g_move_flags & ~0x400 | 0x200`.
2. Build a **full 0x1190 target_t** on our side, zero-filled, with the following fields. record_shot reads only this
   struct and ws:
   - `+0x04` player idx and `+0x08` health;
   - `+0x0C` best point_t: pos, damage at +0x28, hitbox +0x2C, hitgroup +0x30, flags +0x34 (keep skeet's flag bits,
     at least 4 / 1 / 0x10), hitchance +0x38 (0..1);
   - `+0xB4` record tick;
   - `+0xF0` the exact 0x10A0 lag record used, with side / mode bytes +0x58 / +0x59 / +0x5A, matrices and
     variants.
3. `slot = obj+0x168 % 150; obj+0x168++`, then call `0x4340C8C4(ws, &t, slot)` (aim_fire, fastcall + 1 stack arg)
   and `0x4341D449(ws, slot, &t)`.

That alone makes shot tracking, aim_fire / aim_miss, the miss analysis and the resolver mode cycling work. All of them
read only the vector entry, R and the ring records. obj+0x1C8 is not needed. ws+0xAC, +0x0C, +0xD8, +0xDC, +0x100,
+0xC4, +0xD0 must be valid. Also apply the 0x40 / 0x80 retag above when picking records. The meaning of best.flags
bit 4 (it gates the mismatch prediction, and miss analysis tests `(flags & 5) == 4`) is (?), so copy skeet's point
flags rather than inventing them.
