# C++ ragebot: native parity RE (final hitchance call, shot entry flags)

Base 0x43310000. `t` = target_t (0x1190), offsets from its start. `obj` = ecx of rage_createmove (obj+8 in
the older notes, see skeet_rage_modding.md 0). Written incrementally.

## Q1. Calling `rage_final_hitchance` 0x4341B4C2 from the rebuild

`bool __thiscall rage_final_hitchance(obj /*ecx*/, ws_t* ws, target_t* t, float* out_hc)`, retn 0Ch. `ecx` is the
same `obj` the rebuild already uses (flags at obj+0x178, rage_sdk `obj::flags`). The native fire loop calls it
as `lea ecx, [esi-8]` with esi = rage_createmove this (0x43354B52), so ecx = obj. No other register input.

### Q1.1 What it reads from target_t (confirmed from the disassembly 0x4341B4C2..0x4341C9D8)

| t offset | field | used for |
|---|---|---|
| +0x004 | index | `entlist->GetClientEntity` (0x4341B4F8); obj+0x1AC bit `index & 63` (0x4341BBD8); job arg |
| +0x008 | health | safe mode only: shots-to-kill for the min group multiplier (0x4341BCF2 / 0x4341BD3D) |
| +0x00C..0x014 | best.pos | basis eye -> pos (0x4341B528); job: miss distance precheck (< 60 u) |
| +0x028 | best.damage (int) | safe mode: base damage / shots; on failure: body fallback `(int)(dmg*0.3125+0.5) >= cfg.min_damage` (0x4341C820) |
| +0x02C | best.hitbox | studio hitbox `set + set->hitboxindex + hb*0x44` (0x4341BB8D): its radius (+0x30) gates safe mode, its studio group (+0x04) == 1 picks the head rule in the job |
| +0x030 | best.hitgroup | safe mode: `scale_damage_mult` 0x4338A519 + `g_hitgroup_mult[hg & 15]`; on failure: `== 1` (head) for the body fallback |
| +0x034 | best.flags | bit 1 only (safe point requested). No other point bit is read here |
| +0x0D0 | cfg.min_damage | job: `dmg * bullets >= min_damage` (normal) / `(int)(dmg_scale * fbd.dmg) >= min_damage` (safe); fallback |
| +0x0D4 | cfg.hitchance (0..1) | budget `sets*n - cvtss2si(sets*n*hc) + 2`; pass if `hc <= hits/samples` (0x4341C84B) |
| +0x0F0..0x118F | record (0x10A0) | normal mode: the **whole record** is applied to the entity (below). Safe mode: rec+0x5C (t+0x14C) `& 0x80`, rec+0x230 (t+0x320) 19 matrices, rec+0x5D0 (t+0x6C0, = variant[0].hb_mat, stride 0x3A0) 3 x 19 matrices |

Not read: best.scale / src_*, best.hitchance (+0x38), best_body / best_safe, tick (+0xB4), the rest of cfg,
sort keys, t->flags (+0x00). (The native loop itself swaps best_body / best_safe into +0x0C and retries, and stores
`*out` into best.hitchance +0x38 only on success, 0x43354C5C.)

ws fields read: flags (0x4000 nospread, 0x40000 on ground, 0x400 can fire), +0x0C weapon (fbd_init, GetMaxSpeed),
+0xDC eye, +0xC4 inaccuracy, +0xD0 spread, +0xD8 item id (31 = taser), +0x1D0 local team, +0x150 velocity,
+0x108 inaccuracy_pre. obj fields read: +0x178 (bit 8 only), +0x1AC (u32[2] player bitset), +0xD1C / +0x111C
(spread tables). Written: obj+0x178 `|= 0x40` on failure (0x4341C9B5, not when bit 8), and on the body fallback
`get_player_state(t->index)+0xF8 = 3` (obfuscated block at 0x4341C98F (?), from the older notes).

### Q1.2 Record apply: done inside, nothing to do before the call

It does its own backup / apply / restore around the seeds, on a stack object at `esp+0x2FD0` (0x10B8 B):

```
4341BC56  sub_4339F326(ecx = &bk, ent)        // ctor: bk[0] = ent, bk+0x10B0 = bk+0x10B4 = -1 (no backup yet)
          if (!safe) {
4341C785    loc_4331E453(ecx = &bk, &t->record) // retn 4. "apply record":
                //   sub_433E41CA: if bk+0x10B0 != *(*0x434678F8) (stamp), sub_43389C5D(ecx = bk+0x10B0, edx = ent)
                //     saves the entity state (sim time, origin, abs angles, mins/maxs, bones...) and the stamp;
                //   memcpy(bk+0x10, rec, 0x10A0);
                //   writes sim time (rec+0x4C * ivl), +0x1C / +0x28 / +0x40 (abs origin via 0x4334C8F6), layers
                //   (sub_4331ED0B(bk+0x70)), and if rec+0x5C & 4 the bone cache from rec+0x230 (sub_43407EA3).
          }
          ... 64 / 32 seed jobs ...
4341C9CA  sub_4336630D(ecx = &bk)             // if bk+0x10B0 == stamp: sub_43365DB2 restores the entity; bk+0x10B0 = -1
```

So:
- **No pre-restore is needed**, and the native fire loop does none (0x43354B48..0x43354BD3 calls it directly, three
  times for best / body / safe). The entity is back to its exact pre-call state on return.
- Normal mode traces the real entity (engine trace `sub_43364CEC`, ecx = `*0x43475808` local player, edx = eye,
  filter vtable `0x4346F784` with skip = ent, mask 0x4600400B) with the record applied, so t+0xF0 **must be a full,
  valid skeet lag record** (the ring record after the 0xC0 retag, which the rebuild already applies). A zeroed
  record would move the player to the origin and zero its bones for the duration of the call.
- Safe mode does **not** apply the record; it uses the matrices in t (rec+0x230 / rec+0x5D0) plus a plain autowall
  to `eye + dir*t` on the entity as it is (live pose) (?, the native caller also has the live pose at that point).

### Q1.3 State it needs that only the native tick produces

1. **Spread tables obj+0xD1C (now) and obj+0x111C (stopped)**, `{float x, y}[128]` each. They are built only in
   rage_createmove 0x433500A1..0x433502C6, once per cmd (`obj+0x1C4 = ws->cmd_number`). With the native tick
   replaced they are **stale** (last native tick's values, or zero). The rebuild must write them every tick
   before the call. Its `spread` / `spread_stopped` arrays (rage_aimbot.cpp BuildSpread) have exactly that layout:
   `memcpy(obj+0xD1C, spread.data(), 0x400); memcpy(obj+0x111C, spread_stopped.data(), 0x400);
   At<int>(obj, 0x1C4) = ws->cmd_number;` (ponytail note: our BuildSpread uses the single-bullet path for shotguns
   with the pattern cvar on, skeet averages pellets, so shotgun hc can still differ slightly.)
2. **obj+0x178 bit 8**: must be 0 for the normal shot check (64 seeds, now table, teammate check, body fallback).
   Set it only around an "Early" quick-stop probe (32 seeds, stopped table, no teammate check, no fallback), as
   native does; clear it after. Nothing else in +0x178 is read. The native prologue rebuilds the word, so the
   rebuild should also clear 0x40 at tick start (it is set by every failed call).
3. **obj+0x1AC u32[2]**: cleared per tick by native (0x433528B5, unless +0x178 & 9) and set by rage_scan_record's
   autowall when `fbd.flags & 2`. With native off it keeps its last bits forever, so those players would be stuck
   at 32 seeds. Rebuild: zero it each tick, and set bit `index & 63` when its own autowall returns
   `fire_bullet_data_t.flags & 2` (or just keep it zero: 64 seeds for everyone).
4. Nothing else: no ws history, no obj+0x1C8 pool, no g_rage_current_target. `byte_434683FC` (thread pool on) and
   `*0x43475808` (local player) are global and live independently of the ragebot tick.

### Q1.4 Thread / context safety

- Call it from the game thread inside the createmove hook, where native calls it (ws valid, prediction run). It
  does not depend on being inside rage_createmove's frame.
- With `byte_434683FC` set it posts 64 jobs to skeet's pool (`sub_43387448(0x1C)` job object, vtable 0x4346F518,
  `sub_4338714F` dispatch, vfunc +4 = `sub_43346F24` wait) and **waits** before restoring, so the entity is
  restored on the calling thread after all workers finished. Same as native; safe as long as nothing else touches
  the entity meanwhile (the game thread is blocked in the call).
- Do not call it from a worker thread of our own (it applies the record to the real entity).

### Q1.5 Recipe

```cpp
// once per tick, before any call (native prologue parity)
std::memcpy(obj + 0xD1C,  spread.data(),         0x400);
std::memcpy(obj + 0x111C, spread_stopped.data(), 0x400);
At<int>(obj, 0x1C4) = ws->cmd_number;
At<std::uint64_t>(obj, 0x1AC) = 0;                  // or our own fbd.flags & 2 bits
At<std::uint32_t>(obj, 0x178) &= ~(0x8u | 0x40u);

// per call
static target_t t;                                  // 0x1190, game thread only (same buffer RecordShot uses is fine)
std::memset(&t, 0, sizeof t);
t.index          = index;
t.health         = c.health;                        // 1..100 minus pending damage, as the scan uses
t.best.pos       = c.pos;
t.best.damage    = (int)c.damage;
t.best.hitbox    = c.hitbox;                        // studio hitbox index 0..18
t.best.hitgroup  = c.group;
t.best.flags     = c.need_safe ? 1u : 0u;           // bit 1 = run the 3-variant safe test
t.cfg.min_damage = c.min_damage;
t.cfg.hitchance  = required_hc;                     // 0..1 (DT value already swapped in)
std::memcpy(t.record, c.record, sizeof t.record);   // REQUIRED: the ring record after the 0xC0 retag
float hc = 0.f;
using FinalHcFn = bool(__thiscall*)(void* obj, ws_t*, target_t*, float*);
bool ok = reinterpret_cast<FinalHcFn>(0x4341B4C2)(obj, ws, &t, &hc);
// Early quick-stop probe: At<u32>(obj,0x178) |= 8; call with the braked ws; At<u32>(obj,0x178) &= ~8;
```

- `c.record == nullptr` (live pose): do not call it with a zero record. Either copy the newest ring record
  (`ring.ptr[ring.head]`, if its sim_tick is the current one) or keep our FinalHitchance for that case (?).
- `ok` already includes the teammate-in-cone block and the nospread early-out (`*out = 1`).
- On failure with the body fallback, skeet writes R+0xF8 = 3; the rebuild's target builder only honours that if it
  reads R+0xF8 when choosing prefer-body (?).

## Q2. The shot entry's point flags (bit 4 and others)

The "flags" in question are `best.flags` = point_t +0x28 = target_t +0x34 = shot entry `e+0xC4` (the entry copies
the whole target_t at e+0x90). target_t +0x00 (`t->flags`, 4 = extrapolated) is a different word.

### Q2.1 Where skeet's point flags come from (confirmed)

In `rage_scan_record` 0x4335CD37 (8 stack args, retn 20h; arg5 = `[ebp+18h]` = "point base flags"):

```
4335EF62  pre = &prepoints[i]                     // 0x18 B: pos, scale, +0x10 group mask, +0x14 src flags
4335EF77  P.flags (stack [esp+7Ch]) = pre->src_flags | arg5
4335F7E4  -> stored at point +0x28 when the point is kept (pushed at 0x433606B7)
```

Pre-point src flags (multipoint builder, 0x4335D6B0.. loop over g_hitbox_order 0x434749F0): the hitbox center /
multipoints get `0` (0x4335EEDD `push 0; pop esi`), the chest / stomach centroid point gets `1` (0x4335EA4E). The
multipoint generators `sub_433D5A95` / `loc_433FD9B7` fill their own entries (not decoded (?)). Bit 1 also ends
up meaning "run the safe-point test" in rage_final_hitchance (Q1.1); the rebuild already writes it from
`best.safe`.

arg5 is built by rage_createmove per (target, tick) just before the scan (0x43351A2F..0x43351A8C):

```
base = 0                                          // 0x4335154B
if lagcomp_select_records(...) returned >= 1 tick:  base = 4      // 0x433515BE
      // (0 when select is empty: the fallback "clamped newest / predicted tick" path 0x433515CB..0x4335174F)
restore = lagcomp_restore_record(ws, player, tick, rflags, &t->record, &out)      // 0x43351A0B
   or, when !lagcomp_is_active: lagcomp_extrapolate_record(ws, &t->record, &out); t->flags |= 4   // 0x43351958
if (out & 0x40) { if (tick_index [esp+64h] != 0) skip this tick; base |= 0x20; t->cfg.prefer_body = 1; } // in-air LC-break prediction, first tick only
if (out & 0x10) base |= 0x08                      // restore interpolated past the latest record (IDB comment)
if (out & 0x20) base |= 0x10                      // extrapolated: extrap_simulate_record / lagcomp_extrapolate_record
                                                  //   (0x43387CB8 `or [out], 20h`)
arg5 = base
```

Note `base = 4` is decided by the record **selection**, before and independent of lagcomp_is_active, so a native
extrapolated shot also has bit 4 (plus 0x10) whenever select returned something (?: select may itself be empty
when lag comp is off, not checked).

| bit | meaning | source |
|---|---|---|
| 0x01 | point needs / is a safe-point point (centroid, safe hitboxes) | pre-point src flags |
| 0x04 | tick is a normal backtrack tick from lagcomp_select_records | arg5 |
| 0x08 | record interpolated past the latest one | restore out 0x10 |
| 0x10 | record extrapolated | restore / extrapolate out 0x20 |
| 0x20 | in-air lag-comp-break prediction (forces prefer body; the fire loop scales its hc, 0x43354C0F) | restore out 0x40 |
| 0x80 | point rejected (min damage / hc), never stored | scan 0x433606D7 |

### Q2.2 What the resolver does with them (confirmed)

- `rage_record_shot` 0x4341D449, 0x4341D6ED: `if (best.flags & 4) && rec.side && best.hitchance > 0.9 &&
  best.damage >= health` -> `e.flags |= 0x80`; unless fake duck (`g_move_flags & 0x40`):
  `m = resolver_next_mode(R, e, eye, dir)`, `bucket[side].mode = m`; if `m != rec.mode`: `R+0xA0 = 0`,
  `e.flags |= 0x40`, tag ring records with the same side / mode and `sim_tick >= t.tick` with `rec+0x5C |= 0x40`.
  This is the fire-time mismatch prediction; **without bit 4 it never runs**.
- `resolver_next_mode` 0x4337CB8A: `step = !(best.flags & 1)` (0x4337CB9D); the side 1/2 variant ray test needs
  `!(best.flags & 0x28)` (0x4337CCA4).
- `shot_miss_analyze` 0x433866BD, resolver-miss branch:
  - `best.flags & 0x10` -> `R+0xD0 = now` (0x43386D51; no reader found in the resolver);
  - `(best.flags & 5) == 4` and side != 0 -> walk the ring (newest first, stop after the first 0x200 record) and
    set `rec+0x5C |= 0x40` on records with the shot's side and mode (0x43386D8C..0x43386DDA). That 0x40 is what
    makes the next lagcomp_restore (and the rebuild's ApplyResolverRetag) re-pose those records to mode + 1.
    **Without bit 4 a resolver miss advances the bucket but leaves the already-recorded ring records on the old
    mode**, so the next shots at those records repeat the missed mode until they age out.
  - the bucket advance itself (`!(e.flags & 0x40)` -> `bucket.mode = next_mode`) does not depend on best.flags.

### Q2.3 What the rebuild must write

In `RecordShot` (rage_aimbot.cpp, `target.best.flags`):

```cpp
std::uint32_t pf = best.safe ? 1u : 0u;
if (best.record && !newest_only_for_this_candidate) pf |= 4;   // tick came from ChooseRecords (= lagcomp_select_records)
if (best.extrapolated) pf |= 0x10;                             // native: lagcomp_extrapolate_record sets out 0x20
target.best.flags = pf;
```

- Bit 4 for a ChooseRecords record (not the `NewestRecord` tick -1 fallback, not the live pose). For strict
  parity also set it on an extrapolated candidate when ChooseRecords would have returned records for that player
  (native picks base 4 before the lag-comp-active check). Leaving it off for extrapolated shots is the deliberate
  deviation suggested in skeet_resolver_re.md (G-list, line ~558), since the prediction there is meaningless.
- Bit 8: the rebuild never interpolates a record, so 0. Bit 0x20: the rebuild has no in-air LC-break prediction,
  so 0 (if it ever adds one, set 0x20: it disables the variant skip in resolver_next_mode).
- Keep `best.hitchance` (0..1) and `best.damage` / `health` exact: the prediction needs `hc > 0.9` and
  `damage >= health`. Keep the record copy's side / mode bytes (+0x58 / +0x59) as the scanned record had them
  (after ApplyResolverRetag), and `target.tick` = the record's tick (the ring tagging walks `sim_tick >= tick`).
- The candidate needs to carry whether its record came from ChooseRecords (e.g. a `bool selected` set at the
  record loop, rage_aimbot.cpp ~731, `record_count > 0 && !newest_only`).

## Q3. lagcomp_restore_record from the rebuild

`R` = skeet per-player state `get_player_state(entindex)` 0x433B8A2B (ring at R+0x5D4 head / +0x5D8 count / +0x5DC
ptr[32], rage_sdk `lag_ring_t`). `this` = rage_createmove ecx (= obj + 8), so `this+0x170` = `obj+0x178` flags.

### Q3.1 Calling convention (confirmed, 0x4336C53B..0x4336D851)

```cpp
// retn 10h, __fastcall (ecx, edx) + 4 stack args, callee cleans. Returns al: 1 = record built, 0 = tick dropped.
using RestoreFn = bool(__fastcall*)(ws_t* ws, void* player /*C_CSPlayer* */, int tick, std::uint32_t flags,
                                    lag_record_t* out, std::uint32_t* out_flags);
reinterpret_cast<RestoreFn>(0x4336C53B)(ws, ent, tick, flags, out, &out_flags);
```

- ecx = **ws** (passed on to `lagcomp_earliest_tick` / `latest_tick` / `dead_tick` 0x4339438E / 0x4337EA43 / 0x4337F00E,
  which read ws+0x198 lerp, and to the in-air predictor / record finalizer).
- edx = **entity pointer** (`C_CSPlayer*`, not an index): it calls `(ent+8)->vfunc[0x28/4]` = `IClientNetworkable::
  entindex` (0x4336C553) and `get_player_state(index)`. The bytes after the `jnz` at 0x4336C55F (`lodsb / iret`) are
  junk for index 0 (never reached).
- stack (push order last..first): `tick` (int, server tick), `flags` (u32), `out` (lag_record_t*, 0x10A0), `out_flags`
  (u32*). Entry zeroes `*out_flags` and `out->[0]` (0x4336C593 / 0x4336C59D).
- Return 0 when: the ring is empty (R+0x5D8 == 0), any walked record (newest -> chosen) is `dist^2 > 4096` (64 u, float
  at 0x43472B60) from the previous one (the first compare is against R+0x13C), or the in-air predictor /
  extrap_simulate_record return < 0. Otherwise 1.
- `out+0x00` = the source ring-record pointer after the plain copy (0x4336C690); it is reset to 0 when the record was
  synthesised (interpolated 0x4336D736, or out & 0x60 0x4336D7EF).

Native call site (rage_createmove, per (player, tick), `[esp+..]` as at 0x433519AC):

```
43351925 mov eax,[esp+32Ch]; mov eax,[eax+ecx*4]   ; ticks[tick_idx]  (vector from lagcomp_select_records / fallback)
4335192A mov [esi+0B4h], eax                        ; t->tick = tick (t = esi = [esp+4Ch], targets + count*0x1190)
43351930 mov [esp+1A4h], edx(=0)                    ; out_flags = 0
4335193A call lagcomp_is_active (ecx = ws, edx = t->index) -> false: lagcomp_extrapolate_record path (1.7), skips the restore
43351977 mov esi,[esp+1Ch]                          ; esi = rage_createmove this
4335197E mov ecx,[esi+170h]                         ; obj+0x178 flags
43351984..43351999  flags = 1 | (!(objf & 1) ? 4 : 0) | ((objf & 8) ? 8 : 0)
4335199C test [edi],4000h                           ; edi = ws: ws->flags & 0x4000 (nospread) -> keep bit 0
433519AC..433519E4  else: cur = g_rage_current_target (0x4346DB1C, EHandle); key = cur == -1 ? 0x1FFF : (u16)cur;
                    if ((ent+8)->entindex() != key) flags &= ~1           ; [esp+108h] = ent+8
433519EC lea edx,[esp+1A4h]; push edx               ; arg4 out_flags (stack local)
433519F4 mov edx,[esp+1Ch]                          ; edx = ent ([esp+18h] before the push; set at 0x433503A7)
433519F8 lea ecx,[eax+0F0h]; push ecx               ; arg3 out = &t->record
433519FF push [esp+50h]                             ; arg2 flags
43351A03 mov ecx,edi                                ; ecx = ws
43351A05 push [eax+0B4h]                            ; arg1 tick = t->tick (int)
43351A0B call lagcomp_restore_record
43351A10 test al,al; jnz ok; else t->tick = -1 (0x43351A18), jmp 0x43351C13 = next tick (slot not consumed)
```

### Q3.2 The flags argument (confirmed)

Only bits 1 and 4 are read inside (`test [ebp+arg_4],4` 0x4336C64E, `and [ebp+arg_4],1` 0x4336C692). Bit 8 is passed but
**never read** (no other use of arg_4 in 0x4336C53B..0x4336D854).

| bit | native value | effect inside |
|---|---|---|
| 1 | `(ws->flags & 0x4000) \|\| entindex == (u16)*(u32*)0x4346DB1C` (`-1` -> 0x1FFF, never matches) | enables the newest-record branch: in-air LC-break predictor (out 0x40) or `extrap_simulate_record` (out 0x20). Without it a tick past the newest record is just the newest record copied |
| 4 | `!(obj+0x178 & 1)` | resolver retag of the **ring record** before the copy: `(rec+0x5C & 0xC0) == 0xC0` -> `rec+0x5C &= ~0x40; record_set_resolver_mode(rec, rec+0x59 + 1)` (0x4336C654..0x4336C66F). This writes the ring, not only the copy |
| 8 | `obj+0x178 & 8` | none |

- `0x4346DB1C` is the anti-aim "at targets" EHandle (written by `aa_update_target` 0x4335BA8E via `GetRefEHandle`, see
  skeet_rage_modding.md); Source handles keep the index in the low 16 bits, so `(u16)handle == entindex` is right. The
  rebuild's habit of writing an entindex there also matches (serial 0).
- `obj+0x178 & 1` comes from the rage_createmove prologue 0x4334F5A0..0x4334F66C: `ws->weapon` present, a weapon byte
  netvar == 0, `cmd buttons & 0x2000` (IN_RELOAD), and two weapon int netvars compared (clip < max, reserve > 0 (?)):
  "reload in progress" (likely). `ws->flags & 0x8000000` then overwrites the word with 0x20 (bit 1 cleared). Same bit
  makes the fallback skip the player (0x4335176F). So in practice bit 4 is almost always set.
- `ws->flags & 0x4000` here is the nospread flag: with nospread every player is treated as the current target.

### Q3.3 What it reads / writes, side effects, safety

Body, in order (decoded from the disassembly; decompiler output is unreliable around the obfuscated stack slots):

1. Walk `i = 0 .. count-1` (newest first): abort (ret 0) on a > 64 u jump vs the previous origin (start: R+0x13C);
   stop at the first record with `tick*ivl >= rec.sim_tick*ivl`. If none, the oldest record is used (no abort).
2. flags & 4: ring retag (Q3.2).
3. `memcpy(out, rec, 0x10A0)`; `out+0 = rec`.
4. flags & 1 and i == 0 (newest chosen): compute the LC-break choke length `n` (doc skeet_extrapolation_triggers 1.6:
   newest not on ground, newest/rec1 or rec1/rec2 > 64 u, `max_choke_ticks` 0x433A13ED clamp).
5. "Interpolate" (out 0x10) only if `tick == rec.sim_tick` exactly, `n == 0`, `tick > lagcomp_latest_tick(ws)`,
   `latest >= lagcomp_dead_tick(ws)`, an older record `o` exists with `o.sim < latest` and no 64 u jump `rec`->`o`:
   `out.sim_tick = tick`, `frac = clamp((tick - o.sim) / (rec.sim - o.sim), 0, 1)` (= 1.0 by construction, as decoded
   at 0x4336C96E..0x4336C9E7 (?)), lerp origin +0x30 / velocity +0x0C / yaw +0x28, copy +0x1C, and **re-pose o's 19
   hitbox matrices** (and o's 3 variants when both records have 0x80, else `out+0x5C &= ~0x80`) from o's (origin, yaw)
   frame into the new one. `out+0 = 0`; the later steps use `tick = latest`.
6. flags & 1, i == 0, count > 1:
   - `n > 0`: `r = loc_4333D6D9(ecx = ws, edx = ent, push R, out, n)` (retn 0Ch). `r < 0` -> ret 0; `r > 0` or
     `R+0 & 0x100` -> out 0x40.
   - else if `tick > newest.sim`: `r = extrap_simulate_record(edx = ent, push R, out, tick - newest.sim)` (retn 0Ch,
     returns the simulated tick count, 0 if `> 32`). `r < 0` -> ret 0; `r > 0` -> out 0x20. With `r == 0` the record
     stays the plain newest copy but the function still returns 1.
7. out & 0x60: `out+0 = 0`; `sub_4339C8E2(ecx = ent, edx = out)` = SetupBones on the entity at the record's origin /
   angles into `out+0x230`, `out+0x5C = (f & ~0x24) | 4`; if the source ring record had 0x80 and not 0x40:
   `loc_433FAC08(edx = R, xmm0, push out)` rebuilds the 3 variants.
8. Always: `loc_43327659(ecx = ws, edx = ent, push out)` (retn 4): writes record origin & co. into the entity, runs
   `sub_4338AC35(ent, mats)` over `out+0x230` (if flag 4) and the 3 variants at `out+0x5D0` (if 0x80), restores every
   field it touched.

Out buffer: any writable 0x10A0 bytes. No aligned SSE store to `out` in this function (movups only); native uses
`targets + k*0x1190 + 0xF0` (16-aligned if the pool is). Use a 16-aligned buffer to be safe (`alignas(16)`) (?).

Writes outside `out` / `*out_flags`:
- the **ring record** (flags & 4 retag: `rec+0x5C`, and `record_set_resolver_mode` re-poses its matrices);
- the **entity, temporarily**: `extrap_simulate_record` and `loc_4333D6D9` swap the entity's animstate pointer to a
  0x348-byte stack copy, run movement + an animstate update, capture layers into `out+0x60`, then put back the animstate
  pointer, abs origin (through the function pointer `dword_434688C8`, only if non-null) and, in extrap_simulate_record,
  the 13 layers (`sub_4331ED0B`). I found no layer restore in `loc_4333D6D9` and no pose-parameter restore in either
  (?). `sub_43388720` (SetupBones helper) and `loc_43327659` save / restore everything they set.
- no target_t fields, no obj fields, no globals other than the ring.

Reads: ws+0x198 lerp and the skeet time globals (lagcomp windows), ws+0xD4 server_tick + ws+0x18C dt_send (predictor,
`0x4333D6ED`), R+0x13C / +0x168 / +0x110 / ring, engine net channel (vfunc 0x38 of `dword_4346A514`). All of these are
produced by skeet's createmove wrapper / net update before the rage tick, not by rage_createmove, so they are valid
inside the rebuild's hook. Nothing depends on rage_createmove's frame or obj spread tables.

Safety: call it on the game thread, inside the createmove hook, **serially** (not while our own worker threads are
reading that player's entity or ring records), exactly where native calls it (before the scan of that tick). The entity
ends in its pre-call state except possibly pose parameters / layers after the in-air predictor (?), which native
tolerates because the next SetupBones / record_fill uses its own values.

### Q3.4 How native uses the result (confirmed, 0x43351A10..0x43351A8C, 0x43354B25..0x43354C5C)

```
if (!ret) { t->tick = -1; continue; }                   // next tick of the same player, target slot reused
base = [esp+34h]                                          // 4 if lagcomp_select_records returned ticks, else 0 (Q2.1)
if (out & 0x40) {                                         // in-air LC-break prediction
    if (tick_idx != 0) break;                             // 0x43351A44 -> 0x43351C26: ends THIS PLAYER's tick loop
    base |= 0x20; t->cfg.prefer_body (t+0xDD) = 1;
}
if (out & 0x10) base |= 0x08;
if (out & 0x20) base |= 0x10;
scan(..., point base flags = base)                        // rage_scan_record 0x4335CD37 (0x43351C08); count++ after
```

- `t->tick` stays the **requested** tick (`ticks[tick_idx]`, written at 0x4335192A before the call); the restore never
  changes it, also not for interpolation (internally it continues with `latest`) or extrapolation (out.sim_tick may
  differ (?)). Only the `!lagcomp_is_active` path sets `t->tick = out.sim_tick` (`t+0x13C`, 0x43351963) and
  `t->flags |= 4`. The restore path never sets `t->flags & 4`.
- Dropped tick: `t->tick = -1`, nothing scanned, the slot (`targets + count*0x1190`) is overwritten by the next tick.
- In-air case hitchance (fire loop): `hc` = rage_final_hitchance's `*out` when `obj+0x178 & 0x10` (else 1.0, `[esp+68h]`
  = 1.0 from 0x4334FA06). Then
  ```
  hc_test = (best.flags & 0x20) ? hc * 0.5f : hc;   // [esp+90h] = 0.5 const (0x4334FB95)
  if (!(0.0f < hc_test)) next target;               // [esp+2Ch] = 0.0 const (0x4334F748), comiss at 0x43354C30
  best.hitchance (+0x38) = hc;                      // UNSCALED (0x43354C5C); the scaled value [esp+16Ch] is never read
  ```
  So the "scale" is effectively a no-op: the real gate is rage_final_hitchance's own `cfg.hitchance` test (it returned
  true), and `hc > 0` always holds then. Nothing to port beyond setting bit 0x20.

### Q3.5 Live entity with no record: native never does it (confirmed)

Every scanned (player, tick) has a full skeet record in `t+0xF0`; `rage_scan_record` / `rage_final_hitchance` only read
matrices from it. Players without a usable record are **skipped**:
- lag comp active, `lagcomp_select_records` empty -> fallback (0x433515CB..0x4335174F, extrapolation_triggers 1.4): skip
  the player if `obj+0x178 & 1`, ring empty (0x43351789 `jz 0x43351C26`), `latest < ref sim`, or moving with
  `lastSnapshotTick - newest.recv > 2`; else push `tick = latest < e ? latest : clamp(newest.sim, e, latest)`,
  `e = max(earliest, dead)` (point base 0, not 4). The restore then copies / extrapolates from the ring.
- restore returns 0 -> that tick is dropped (no live fallback).
- lag comp inactive: `lagcomp_extrapolate_record` 0x43387BCE copies the newest ring record when the ring is non-empty and
  (`k >= R+0x168 - 1` or `k >= newest.sim`), `k = round(R+0x110 / ivl)`; otherwise it builds one from the live entity
  with `loc_433FD690` (record_fill: SetupBones, variants) and reports out 0x20 even with 0 steps. That is the only "live pose",
  and it is still a full record (and it is reached only after a tick was pushed, which needs a non-empty ring).
So the rebuild's `record == nullptr` / `SetupBones(player, bones...)` path and the `tick -1` NewestRecord shot have no
native counterpart: remove them (no record -> skip the player).

### Q3.6 Recipe for the rebuild (rage_aimbot.cpp Pick, ~723-805)

```cpp
using RestoreFn = bool(__fastcall*)(ws_t*, void* player, int tick, std::uint32_t flags, lag_record_t* out, std::uint32_t* out_flags);
constexpr std::uintptr_t lagcomp_restore_record = 0x4336C53B;

// per player, game thread, serial
const std::uint32_t objf = At<std::uint32_t>(obj, rage::obj::flags);          // obj+0x178
const std::uint32_t cur  = At<std::uint32_t>(0x4346DB1C);                     // at-targets EHandle
const bool current = (ws->flags & 0x4000) || (cur != 0xFFFFFFFFu && (cur & 0xFFFF) == static_cast<std::uint32_t>(index));
const std::uint32_t rflags = (current ? 1u : 0u) | ((objf & 1) ? 0u : 4u) | (objf & 8u);
alignas(16) static lag_record_t restored[65][5];                              // must live until RecordShot copies the winner

int ticks[5], n = 0; std::uint32_t base = 0;
if (LagcompActive(ws, index)) {
    // ChooseRecords as now -> ticks[k] = records[k]->sim_tick, base = 4
    // empty -> native fallback tick (Q3.5: skip rules, tick = clamp(newest.sim, max(earliest, dead), latest)), base = 0
    //          (replaces NewestRecord; no tick -1, no live pose)
} else {
    // keep Extrapolate (lagcomp_extrapolate_record) exactly as now: one candidate, c.tick = out.sim_tick,
    // target.flags |= 4, point flags = base | 0x10 (native base is 4 if lagcomp_select_records found ticks, Q2.1)
}
for (int k = 0; k < n; ++k) {
    std::uint32_t of = 0;
    lag_record_t& rec = restored[index][k];
    if (!reinterpret_cast<RestoreFn>(lagcomp_restore_record)(ws, player, ticks[k], rflags, &rec, &of)) continue; // dropped
    std::uint32_t pf = base;
    bool prefer_body = false;
    if (of & 0x40) { if (k != 0) break; pf |= 0x20; prefer_body = true; }    // in-air LC-break: first tick only, then stop
    if (of & 0x10) pf |= 0x08;
    if (of & 0x20) pf |= 0x10;
    // scan `rec` (its own +0x230 matrices / +0x5C0 variants) with:
    //   c.record = &rec; c.tick = ticks[k] (the REQUESTED tick, also for 0x10 / 0x20 / 0x40);
    //   c.point_flags = pf (new field; RecordShot: target.best.flags = (safe ? 1 : 0) | c.point_flags);
    //   c.extrapolated = false (target.flags & 4 / ws 0x2000000 only for the lagcomp-inactive path);
    //   prefer_body -> target cfg.prefer_body (t+0xDD) = 1 and the rebuild's body preference for this player.
}
```

- Drop `ApplyResolverRetag` for these records: rflags bit 4 makes the restore do the same retag on the ring record
  (it clears 0x40, so calling both is harmless but redundant).
- Drop `c.selected` / the `extrapolated && record` logic in favour of `point_flags` (bit 4 = base, 8 / 0x10 / 0x20 from
  out flags). The 0x40 case also disables the resolver variant skip (Q2.1) through bit 0x20.
- `MatricesUsable(&rec)` may stay as a NaN guard (native has none).
- Remove the `record_count == 0 -> SetupBones(live)` path and NewestRecord (Q3.5).
- In-air case needs no extra hitchance handling (Q3.4: the 0.5 scale only feeds a `> 0` test).
- The restore needs no spread tables / obj state, only ws + the entity + skeet's ring. Call it before our worker
  scans start (it moves the entity temporarily and edits the ring).
