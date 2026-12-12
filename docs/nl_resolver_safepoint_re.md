# Neverlose (nl.bin) resolver + safe point RE

Static, IDA via ida-pro-mcp. Tags: **[C]** = confirmed (read from code), **[L]** = likely (inferred).

## 0. Image layout

- IDB `stuff to add maybe\nl.bin.i64`: one flat RWX segment `seg000` 0x412A0000..0x447A1000 (0x3501000 bytes), 32-bit, 44685 functions auto-found. **[C]**
- IDA imagebase already reads **0x412A0000**, the same base as the live dump `nl_live_dump_0x412A0000.bin`. So nl.bin is a memory-mapped image (dumped at that base), not a raw file; no rebasing needed. All addresses below are absolute at 0x412A0000. **[C]** (segment), **[L]** (that it is the mapped image of the same build).
- Only CRT/SEH names exist; no prior RE names.

## 0.1 Obfuscation (why string / offset searches come up empty)

- **Strings are encrypted** in both nl.bin and the live dump: "resolver", "safe point", "missed due to", menu labels: zero hits. **[C]**
- Code is interleaved with **junk bytes behind opaque predicates**: `mov ecx,[g_ctx 0x424AFD68]; mov ecx,[ecx]; test ecx,ecx; jz X; cmp ecx,3FFFFh; ja X; <garbage>`. The garbage is never executed. IDA does not make functions out of most of the game-logic code because of this. **[C]**
- **Constants and NL-struct offsets are built by arithmetic chains** (`mov eax,C; sub; rol; add …; mov [esi+90h],eax; … [eax+ecx]`). Example 0x4132EBB5 folds to 0x103C0, an offset into the global context at [0x424AFD68]. A capstone pass that folds every such chain found 4141 chains. None of them build a C_CSPlayer offset. **[C]**
- Player fields are read with plain displacements or through the getter **`get_animstate` 0x41B70930** (`mov eax,[ecx+9960h]; ret`), which has 13 callers. Raw `+0x9960` appears only 5 times in the whole image. **[C]**

## 0.2 Hook table → client.dll functions

Every detour finds its own trampoline with `mov eax,[g_HooksDescs 0x42500C44]; … cmp [eax+0Ch], offset self`. There are about 100 detours in 0x4159D000..0x415E4E00. The installers in 0x415CA000..0x415D1000 compute the hook target as an absolute VA (a folded chain), store it in desc+0, and store the detour in desc+0xC. **[C]**

The dump came from a process where **client.dll was loaded at 0x28130000**. Proof: the target `0x2856EEA0` minus ModifyEyePosition RVA 0x43EEA0 (from CCSGOPlayerAnimState.h) gives exactly 0x28130000. The installed client.dll has the same PE timestamp 0x65272025, so the RVAs below can be read directly from it. **[C]**

| installer | client RVA (Ghidra VA) | client prologue / identity | NL detour |
|---|---|---|---|
| 0x415CD7A1 | 0x3E7A80 (0x103E7A80) | `55 8B EC 51 56 8B F1 80 BE 14 9B 00 00 00 74 36 8B 06 FF 90` = **C_CSPlayer::UpdateClientSideAnimation** [C by signature] | **0x415BCF00** |
| 0x415CE571 | 0x3E9759 (mid-function) | `call …; cmp byte [esi+9B14h],0; jz` (UCSA-related inline site) [C bytes, L identity] | 0x415BD6E0 |
| 0x415CCF40 | 0x43EEA0 | CCSGOPlayerAnimState::ModifyEyePosition [C, header] | 0x415B3920 |
| 0x415CD864 | 0x3E8480 | C_CSPlayer method near UCSA [L] | 0x415A5490 |
| 0x415CD927 | 0x3E8EA0 | C_CSPlayer method near UCSA (big frame 0xFC) [L] | 0x415E4E00 |
| 0x415CFE0D | 0x3E5F70 | C_CSPlayer method (frame 0x8C) [L] | 0x415D6960 |
| 0x415CA456 | 0x1B24A0 | C_BaseAnimating method [L] | 0x415B17E0 |
| 0x415CCB71 | 0x1B56B0 | C_BaseAnimating method (mdlcache lock) [L] | 0x415B1C60 |
| 0x415CD6DE | 0x1ADF00 | C_BaseAnimating method [L] | 0x415BB3B0 |

## 0.3 Inline XOR strings (netvar names, labels)

Strings are not stored anywhere. They are built on the stack from qword immediates and decrypted with a single `xorps xmm0,[key]`. Example in 0x4134E630 at 0x4134FF5A..0x4134FFEC: data `{0x16E39E14_13418B7C, 0xBE4DF872_411AE214}` XOR key `{0x7380EC7B_552FD411, 0xBE4DF872_24748D56}` = **"m_nForceBone"**. So NL resolves netvars by name at runtime, with the names hidden in code, which explains why plain player-offset immediates are so rare. **[C]**

## 1. Resolver

### 1.1 Entry: UpdateClientSideAnimation detour 0x415BCF00 [C]

```
detour_UCSA(player):                                   ; 0x415BCF00, thiscall
  if (!player || !player->vfunc_0x278() /*IsAlive [L]*/ ) -> call original (0x42508214 = trampoline)
  if (index out of range || !sub_41B6FF10(player))       -> call original
  if (byte g_allow_ucsa 0x425008D4) { call_original_wrapper 0x4159EE50; return }   ; NL is driving the update itself
  sub_4134E630(player)                                   ; NL per-player anim / record update
  if (player == local) {                                 ; 0x415BD114
     as = get_animstate(player)                          ; 0x41B70930
     save as->m_pPlayer (+0x60); as->m_pPlayer = 0       ; 0x415BD16E: stock Update early-outs on m_pPlayer==NULL
     [0x4250850C][player] = -1 ; call original ; restore both
  }
```
So for non-local players the game's own UCSA never runs freely. Animation only happens when NL sets `g_allow_ucsa` 0x425008D4 and calls the original itself. This is the standard "client-side animation lock" every cheat uses; the resolver logic sits in what NL does around those calls (0x4134E630 and below).

### 1.2 Per-record side simulation: `anim_update_side` 0x41335700 [C]

`__thiscall anim_update_side(ctx /*ecx: per-player NL state, [ctx+0]=player*/, rec /*[ebp+8]*/, prev_rec /*[ebp+0Ch], may be NULL*/, int side /*[ebp+10h], 0..3*/)`; returns `ret 0Ch`.

Order of work (addresses in the function):
1. Writes the record's eye angles `rec+0x28/0x2C/0x30` into the player (0x41335CA6..CC7), and copies rec origin/velocity/flags/duck into the netvars (0x41336E3B..EA5).
2. Restores the animstate from the record: `as+0x98/0x9C` (primary cycle / move weight) ← rec+0x22C/+0x220, `as+0x19C/0x190/0x198` (strafe seq / weight / cycle) ← rec+0x250/0x258/0x264, `as+0x180` (accel weight) ← rec+0x370, and `as+0x108 m_bOnGround` ← rec flags & FL_ONGROUND, with `as+0x109` set if rec+0x1E8 > 0 (0x41335D87..E00).
3. **Side override of the foot yaw** (0x41336EAB):
```
if (side != 0) {
   yaw = rec->eye_yaw (rec+0x2C)
   if (prev_rec)  yaw = side==1 ? ctx+0x1014 : side==2 ? ctx+0x1010 : ctx+0x1018   ; continue that side's own chain
   else           yaw = side==1 ? yaw+60  : side==2 ? yaw-60   : yaw-30            ; 0x4206CDF8/CDFC/CE00 = +60/-60/-30
   yaw = remainder(yaw,360) wrapped to [-180,180]          ; 0x42031040 + consts 0x4206CDC8..CDDC
   animstate->m_flFootYaw (+0x80) = yaw                    ; 0x41337065
}                                                           ; side 0: foot yaw left as the game computes it
```
4. `ctx+0x84 = as+0x124` (in-air smooth value), sets curtime/frametime to the record's simtime (rec+0x4C), clears an EFL bit (0x1000) in m_iEFlags, sets `as->m_nLastUpdateFrame = framecount-1` and bumps `m_flLastUpdateTime` if equal (forces a real update), then `g_allow_ucsa=1`, forces m_bClientSideAnimation, calls UCSA (0x41B73AA0), restores, `g_allow_ucsa=0` (0x41337131..413371B5).

So **the side only changes the starting foot yaw**. The game's own SetUpVelocity then clamps it against eye yaw by the real max desync, so NL never hard-codes 58° here. The ±60 starting value is just "past the max on that side". The clamp produces the true extreme. -30 for side 3 is a half-desync / low-delta guess.

### 1.3 Driver: four animstate chains + four bone matrices per record: 0x4133CB50 [C]

The driver calls `anim_update_side` four times per new record. Each call is followed by `0x4132CCE0(player)` (ecx = buffer). **Correction:** 0x4132CCE0 is not a bone setup. It is an **anim snapshot**: animstate 0x348 bytes at +0, foot yaw at +0x348, 24 poses at +0x34C, 13 layers (0x2D8) at +0x40C; 0x6E4 bytes in all. **[C]** The matrices are built from these snapshots elsewhere (§2.1).

| side | call site | anim snapshot buffer (driver frame) | foot-yaw result stored in record | carried to next record in |
|---|---|---|---|---|
| 0 (game's own foot yaw) | 0x4133E17A | +0x900 | rec+0x98 (from frame+0xC48) | (not carried) |
| 1 (start eye+60) | 0x4133DB6A | +0xFE4 | rec+0xA4 (frame+0x132C) | **ctx+0x1014** |
| 2 (start eye-60) | 0x4133D856 | +0x16C8 | rec+0xA8 (frame+0x1A10) | **ctx+0x1010** |
| 3 (start eye-30), only if `ctx+0x40` | 0x4133DE77 | +0x1DAC | rec+0xAC (frame+0x20F4) | **ctx+0x1018** |

The four buffers are 0x6E4 apart. The carry-over is written at 0x4133E7BB / 0x4133E7CB / 0x4133E7F9, and the reads are in `anim_update_side` at 0x41336F96 / 0x41336F8C / 0x41336EE3.

Consequences:
- **NL keeps a separate, persistent animstate chain for each side**. Side 1's foot yaw this record starts from side 1's result last record, not from one shared animstate. A player who really desyncs left converges in the "left" chain the same way the server's animstate does: foot yaw lags, then is clamped. The other chains stay wrong, but self-consistent. **[C]** for the carry, **[L]** for the intent.
- Before each side run, the animstate's move-yaw trio `as+0x88/0x8C/0x90` is restored from per-side snapshots in ctx (side 2 from ctx+0x1050.., side 1 from ctx+0x103C.., side 0 from ctx+0x1028.., side 3 from ctx+0x1060..). So move yaw is per-chain too. **[C]** 0x4133D829.., 0x4133DB3D.., 0x4133E14A.., 0x4133DE47..
- After side 0 the record's 13 **server** layers (rec+0xB0, 0x2D8 bytes) are copied back **onto the player** (dst = `0x41B71CA0(player)`, src = rec+0xB0, 0x4133E193..E1A3). An earlier version of this doc had the direction reversed. The sims' own layers stay in the frame snapshots. **[C]**
- **The two sides are re-sorted after every record.** `0x41573C40(side1_foot, eye_yaw)` is a normalised difference (0x4133E1AB..E1E2). If it is negative, 0x4133E1E8..E783 swaps the whole side-1 snapshot (frame+0xFE4) with the side-2 snapshot (frame+0x16C8) before the carry is stored. So "side 1" means "foot yaw on the positive side of the eyes", and the chains below can change places. They are not two fixed identities. **[C]**
- **No-desync flag**: rec+1 = |side0−side1| < 0.1 && |side0−side2| < 0.1 (0x4133E8F2..E983, 0.1 at 0x4206CDBC). rec+3 (side 3 valid) is masked the same way. **[C]**
- **Air pose fix** (0x4133E986..F06A): off ground, with matching layer 4 sequence and an advancing cycle, time in air is rebuilt from the server's layer-4 cycle and written with the jump_fall pose into all four snapshots. **[C]**
- **Side matrices are built from server layers**: each bone job takes its side's poses and foot yaw but layers = rec+0xB0 (0x4133F073..F758). Bone mask 0x7FF00. **[C]**

This answers "does NL simulate multiple animstates / bone matrices per player": **yes, 3 or 4 per record, each with its own persistent animstate chain.** Skeet simulates 3 variants per record (`R+0x660` work record, variants flag 0x80) from one shared animstate.

- Per-player NL state: `ctx = g_player_ctx[idx]` at **0x424F45B0 + idx*4**. Fields seen so far: +0x00 player, +0x24 simtime, +0x34 max simtime seen (reset flag +0x3D is set when simtime < max, i.e. defensive / tickbase shift, or on teleport), +0x3F "new record" flag, **+0x40 side-3 enable** (result of 0x41B8AD90, which is `o=[0x42508430]; return o && o->vf[0x34]()`. It takes no player, so side 3 is a **global** switch, not a per-player detection. When it turns on, the side 3 chain is seeded from **side 2**: ctx+0x1044.. and rec+0xA8, 0x4133D085..D0AF), +0xA0..+0xB0 record ring {ptr, cap, head, count}, +0x1010/1014/1018 per-side carried foot yaw, +0x1028..0x1068 per-side move-yaw snapshots. **[C]** offsets, **[L]** names. (0x4133D00F..D185)

### 1.4 Miss classification: 0x414C0A50 [C, partial]

Decrypted labels (first 16 bytes): "missed shot due to …", "spread", "correction", "damage rejection", "backtrack failure", "prediction error", "death".
Reason code (0x414C225C..0x414C2857):
- `0x414BE620(...)` true (record invalid / lag-comp broken) → **6 = backtrack failure**;
- else, if the trace did not hit the shot matrix and no flag is set → **1 = correction** (resolver); with the prediction flag (+0xD0) → 4;
- else +0x10C or +0xD0 → 4 (**prediction error**); `player+0x95` → 5 (**correction**, second path);
- else the distance from the aim point to the impact > 16 u → 3, else 2 (**spread** family);
- 7 = **damage rejection** (server reported less damage).
Printing switch: 0x414C2BFB..0x414C36E0. The mapping and the resolver writes are now read, see **§7.5**. Corrections to the list above: code 5 also prints "correction", codes 2 and 3 both print "spread".

### 1.5 Side selection from the server's move layer: 0x4133F758..0x41340478 [C]

Layer offsets in the record: layer 5 weight rec+0x1E8; layer 6 sequence +0x218, weight +0x220, playback rate +0x228, cycle +0x22C; layer 12 (lean) weight +0x370.

**Gates.** Any failure leaves rec+0x9D = 0 (no side read from layers):
- not rec+1 (no desync), not frame+0x13 (likely teammate [L]), not frame+0x29FC (not identified) (0x4133F758..F768);
- a config byte is on: [0x424F639C]+0x5ED if +0x5EE is set, otherwise +0x5EC (0x4133F76E..F790);
- a previous record exists, and **both records are on the ground** (0x4133F782..F7AA);
- **2D speed > 1** (0x4133F7B0..F7D4), and **layer 6 playback rate > 0.0005** (0x4133FD07..FD19);
- if rec+0x40 >= 2 (likely ticks in the choke [L]): layer 6 sequence unchanged, and then, unless rec+5 is set, all of the following (0x4134047D..0x413405F4):
  - layer 5 weight is 0 (not landing or climbing);
  - |rec+0x6C - simtime| < 1 tick;
  - layer 6 weight fell by no more than 2 tick intervals;
  - lean weight <= 0.001: speed changed by at most 1280 x interval (20 u/s at 64 tick). Lean weight > 0.001: at most 320 x interval (5 u/s), and the velocity direction changed by at most 1 degree (dot > 0.999848).

**Test.** For side = 0, 1, 2, and 3 if it is allowed:
```
delta   = normalize(velocity_yaw - foot_yaw[side])
w       = layer6.weight / max(1 - layer5.weight, 0.55) / ctx+0x84 / lerp(duck, clamp(as+0xF8), clamp(as+0xFC))   ; each divide skipped if its term is 0
d       = w < 1 ? acos(clamp(pow(w, 0.430675), 0, 1)) : 0      ; inverse of the game's Bias(absdot, 0.2) on move weight
poses   = that side's poses, with move_yaw replaced by (delta - d), then by (delta - (180-d))
speed   = |sequence linear motion(layer6.sequence, poses)|     ; 0x41B74940 -> 0x41B74850
error   = |speed - expected|                                   ; expected comes from the server's layer 6 playback rate
```
- The expected speed is at 0x4133FFB6..0x41340007. The two candidates are at 0x41340216..0x41340387 and 0x41340387..0x41340168. With w >= 1, both offsets are 0.
- The smallest error wins, with a strict `<`. It must be **under 4.0**. The side 3 pass uses a limit of **10.0** if no side matched before it (0x41340182..0x413401A0).
- Side 3 is tested only if rec+3 is set and |side-2 foot yaw (ctx+0x1010) - eye yaw| > 35 (0x4133FD4D..FDBC).
- Result (0x413403EA..0x41340478): **rec+0xA0 = best side, rec+0x9D = 1**. One entry is also pushed to an **8-entry history ring** at ctx+0xF68 (0x14 each: eye yaw, [[0x4223F428]+0x16C], side, ctx+0xC, simtime), with the write index at ctx+0x1008 and the count (max 8) at ctx+0x100C.

So NL does compare a server layer with each simulated side, but only layer 6, and only while the player is moving on the ground. This corrects the older note in §5 that it might use no layer heuristic. A record with rec+0x9D = 0 goes to freestanding, the ring and the shot history, see **§7.2**.

### 1.6 Where the read stopped

All four items of the old resume list are answered: side selection §7.2 to 7.4, the async job §7.9, miss handling §7.5 and §7.8, safe points and hitchance §7.6, 0x41CC8F20 §7.7. What is still open needs a live dump, see §7.10.

## 2. Safe points

### 2.1 Matrices per lag record [C]

Moved to §7.1 (layout) and §7.6 (rules). The earlier text was wrong in four places: `0x413F9E00` is the extrapolation copy, not the aimbot target builder; +0xC0 is the side 0 matrix and not "the matrix the shot is aimed with"; the fifth matrix (+0x60C0) is the pitch variant and is **not** part of the safe-point test; `0x41CC8F20` is an icon table.

## 3. Comparison with skeet (from the skeet_* docs, as far as NL is known)

| | skeet (gamesense) | Neverlose |
|---|---|---|
| side sims per record | 3 variants from one shared animstate (R+0x660 work record) | 3–4 sides, each with its **own persistent animstate chain** carried across records (ctx+0x1010..18, move yaw per side) |
| how a side is applied | sets the resolved yaw / goal feet yaw directly | only sets the *starting* foot yaw (eye ±60 / -30, or the chain's previous result); the game's SetUpVelocity does the clamp, so max desync is always the engine's own |
| low-delta | none | optional side 3 = eye-30 chain (`ctx+0x40`) |
| matrices kept | per variant inside the work record | up to 5 full 128-bone matrices per lag record, flag-gated |
| miss attribution | reason 0/1/2 with an ambiguous 0 (see skeet_resolver_fixes_re.md) | 7 reasons: backtrack failure / prediction error / damage rejection are separated out before "correction", so the classifier *can* keep lag-comp and prediction misses away from the resolver. Mostly it does, but a **backtrack failure is stored as a resolver miss** in the shot history (§7.4) |

## 4. Your misses, judged against NL [L, based on what has been read]

- **Mode 0 (no desync) missed 6/9.** NL also runs side 0 (game-computed foot yaw), but only as one of 3–4 parallel chains, and side 0 is the *first* candidate in its layer test (§1.5). NL ends on side 0 only for bots, records without sides, no weapon in hand, or when nothing else answers (§7.2). Trying both sides before mode 0 (your latest change) matches NL's priorities better than starting at 0.
- **Unsafe head on desyncing humans hit 10/22; safe body 20/22.** NL builds both ±max matrices (and the -30 one) *for every record*, so a point that is inside the hitbox in all of them is cheap to find. That is the mechanism behind the 20/22: the body overlaps across sides, the head does not. Forcing safe point on desyncing targets once a side has missed is consistent with what NL makes cheap. The exact rule: a point is safe only if its ray hits the same hitbox in **all** sides (§7.6). NL has no "force after a resolver miss" in the code read; force is a setting, and the only automatic force is T+0x1A (lethal body).

## 5. Not done yet

Only the items in §7.10. Also not read: the details of the body-aim disabler mask (config +0x10424 bits 2, 4 and 8) and the multipoint generators 0x414AC630, 0x41495330, 0x4149C450, 0x41490FA0.

## 5b. Weaknesses

Ranked again after the second pass. Mechanisms are [C] unless marked. How much each one costs in a real game is [L]. "Us" = what it means for madrillasense.

1. **A layer read beats everything, and one miss throws it away.** 0x413FEB.. (step 4 of §7.2), 0x414C28D0. The layer side is used even if the shot history has already disproved it, needs no margin (no. 7 below), and in "prefer" mode it also pushes the safe point to second place. Then a single correction miss turns off layers **and** the ring for 5 s for that player, right or wrong. Us: score layer reads by margin, lower the weight of the side after a miss, and keep safe points first.
2. **First shots trust freestanding, and it always assumes a hidden head.** 0x413FDE5D, 0x413FE6DB. An AA that shows the open side, or that flips against the wall, gets the wrong side on the first shot. Nothing checks it until there is a shot result. Us: good AA idea, and use freestanding only with a safe point.
3. **Safe points are all or nothing, and only for the sides NL simulated.** 0x414B2884, 0x4149CDD0. The sides are the two maximums (plus -30 if on). A desync in between is covered only as far as the capsules between the extremes overlap. A wrong pitch is never covered (the pitch variant is not tested). If the pitch variant is chosen, or the record is marked "no desync", **every point is called safe** with no test (0x414B27C6..27F5). Us: test the middle and the pitch variant too, and do not treat "no desync" as safe without proof.
4. **Hitchance normally looks at one side only.** 0x4149D7A5. With safe points on "prefer" the 128 seeds are tested against the aim side alone, so a point with a safe *centre* can still have most of its spread outside the other sides. Us: count seeds against all sides whenever the side is a guess.
5. **The shot history is split into narrow buckets.** 0x414C3840. Eye yaw relative to us within 35 degrees, plus ground / air / on-shot and matching side / pitch flags. A jitter or a switch wider than 35 degrees, or jumping, starts from thin or fallback history. Us: for AA, wide yaw changes between shots; for our resolver, keep a player-wide fallback.
6. **Non-resolver misses feed the resolver.** 0x414C2AC7..2AD5. Backtrack failures are stored as result 5 and are read as resolver misses. Prediction errors and spread are kept out. Us: breaking lag comp makes NL's brute force move on for the wrong reason. In our own code keep them separate.
7. **The layer test needs no margin.** 0x41340156..0x4134016B. The smallest error under 4 u/s wins, however close the second one is; an equal error keeps the lower side number. Us: require a gap, otherwise report "unknown".
8. **Two contradicting misses repeat the same side** (§7.4, 0x413FF712..FFB34). After misses on both sides 1 and 2 that each still allow the other, NL shoots the newest miss's side a second time. It is meant for targets that flip, and it costs a shot against one that does not. Us: cheap to avoid.
9. **After one standing miss, side 0 means "feet under the eyes".** 0x41339A95. No decay found. On-shot without history picks the side farther from side 0's foot yaw, so it then depends on this shifted yaw. Only for targets under 5 u/s. Us: low value.
10. **No layer evidence while standing or in the air** (the old no. 1, demoted). Gates at 0x4133F799, 0x4133F7A6, 0x4133F7D4, 0x4133FD19. It is not empty: freestanding, ring and shot history answer instead, and those are weaker (2, 5). The ring itself also needs speed above 2 and the ground, so a standing target gets only freestanding and history.
11. **Irregular movement switches the layer test off during choke.** 0x4133FD22..FD47, 0x4134047D..0x413405F4. Speed change over 20 u/s (5 when leaning) at 64 tick, a turn over 1 degree while leaning, landing, or a layer 6 sequence change.
12. **Only one sign of the move-yaw lag is tried.** 0x4133FEC3..FF19, 0x4134021B, 0x4134038C. The lag can be +d, -d, +(180-d) or -(180-d), and NL tests only `delta - d` and `delta - (180-d)`. Us: test all four.
13. **The low-delta side is one-sided.** Seed from side 2 at 0x4133D085..D0AF, or eye-30; global switch; looser limit (10). A small desync on the positive side has no chain. Us: one low-delta chain per direction.
14. **Side identity is by sign, not by chain.** 0x4133E1AB..E783. The two chains can swap, while the shot history and the ring keep plain side numbers. Us: do not read a stored side number as "the same chain as last record".
15. **The ring's mirror rule** (reason 3): eye yaw turned by 180 degrees gives the other side. An AA that turns around without swapping its desync side breaks it. Holds only for 5 s and only while moving.
16. **Bots are never resolved** (0x413FEA7C) and everyone resolves to side 0 while we hold no weapon (0x413FEBDD), unless a layer side exists. Harmless, but do not judge NL on bots.

### Hypotheses (not supported by code read so far)
- Moving straight forward or backward makes the two sides mirror images, so their speeds nearly tie (feeds no. 7). Needs the real sequence motion data.
- A simtime that goes backwards sets the full reset (ctx+0x3D), so it may drop what was learned. The reader of that flag was not followed.

## 6. Worth porting to madrillasense (ranked, final)

**Ported 2026-12-02, not tested in game:** ideas 1, 2 and 3 (3 = `ShotMemory` / `RememberedMode` in `rage_aimbot.cpp`). 1 = `Scan` / `ScanEstimate`; 2 = `OnShotMissed` + `SkipRuledOutModes` in `rage_aimbot.cpp`, called from `MissStub` in `rage_hooks.cpp` (0x43386C76). Only sides 1 / 2, only shots on a real record. The optional "force safe after a miss" was not done.

Skeet already has a move-layer match, freestanding, 5 s lockouts after a miss and three desync poses per record (skeet_resolver_re.md 3.2, 3.4, 3.7), so those are not on the list. Rechecked in the raw bytes by the coordinator: the all-sides count (0x414B2884..291B), the safe flag and drop (0x4149CDCA..CE71), the per-seed all-sides test (0x4149D7A5..D878), the freestanding damage rule (0x413FDE5D..DE73), the miss lockouts (0x414C28B7, 0x414C28D0, 0x413353E0) and the elimination loop (0x414C2A0C..2AD5). The inside of its ray test 0x414BE620 was not rechecked. Expected gains are [L]: nothing has been tried in game.

1. **Really prefer the safe point in the scan.** `Scan` in `rage_aimbot.cpp` sorts points by shots-to-kill, then damage, and runs the hitchance / safe test only on the first 4 (`max_hitchance_points`). Head centre + 3 head multipoints are 4 points, so with "Prefer safe point" a safe body point of the same pose may never be tested, and an unsafe head wins [C for the code, L that it caused the 22 unsafe heads]. NL tests safety on every point before it compares them (0x4149CDC0), and a safe chest / stomach point that kills ends the scan before the head (0x414A85D3, 0x414A83FF).
   - Fit: when `want_safe`, reserve part of the shortlist for the best chest / stomach points. Small change, same cost limit.
   - With it: in the scan a head point counts as safe when the ray hits *any* box in the other poses (`FirstGroup(...) >= 0` in `ScanEstimate`). NL needs the head itself in every side (0x414F6499). `SafeSetHit` already has that rule.
   - Optional, ours and not NL's: set `need_safe` for a player after one resolver miss until a hit.
2. **Rule out sides with the bullet that missed.** After a correction miss NL re-tests the real bullet line against every side's matrix and keeps only the sides that fit (0x414C2972..2AA1, ray test 0x414BE620). One miss can rule out two sides. Skeet's version (`resolver_next_mode` 0x4337CB8A) looks one step ahead only, and its gate `!(rec.flags & 0x80)` turns it off for records that have variants, so normally it just steps mode + 1 (skeet_resolver_flaws.md F3).
   - Fit: a step after skeet's miss analysis that uses the shot's copied record and its 3 variant matrices, then writes the bucket's mode. Must skip spread, backtrack and prediction misses. Medium change; needs a hook where the shot and impact are both known.
3. **Remember shots by situation.** NL looks up earlier shots with a similar eye yaw relative to us (35 degrees) and the same ground / air / on-shot state (0x414C3840), and reuses what hit. Skeet keeps one mode per side bucket and a hit locks it in across deaths and rounds (flaw F2).
   - Fit: a small per-player ring of {relative yaw, air, on-shot, side, mode, result}, read where `SkipZeroDesync` re-poses the record, with a player-wide fallback (weakness 5). Medium change; helps against jitter and switching anti-aim, little against static ones.

Lower value or too big for now:
- **Margin in the layer match** (weakness 7): skeet's also takes the best error under 10 without a gap. It is inside skeet's own code, so it needs a patch there.
- **Test safe points' hitchance on all sides when only preferred** (weakness 4): ours already does this for `need_safe`.
- **Persistent per-side animstate chains** (1.3) and **seeding past the maximum and letting the engine clamp** (1.2): the most faithful, but they replace skeet's animation update.
- **Do not copy:** backtrack failures counted as resolver misses, "no desync" records treated as always safe, one miss switching the layer side off for 5 s.

## 7. Second pass: how the side is really chosen (read 2026-12-02)

Tools: Binary Ninja (`0x413FD8F0`, `0x413FE970` decompiled) plus `nlr.py`, a capstone recursive-descent reader over the raw nl.bin that drops junk paths and folds constant chains. BN's own output of these two functions has holes where the junk bytes derail it, so the addresses below come from nlr.py unless noted.

### 7.1 Two record types. The aim record is not the driver's record [C]

`0x413F6DE0` converts a finished driver record (rec, §1.3) into an **aim record** (0xF0C0 bytes, one deque per player, stride 0x10940). It waits for the bone job by reading ctx+0x1570 etc. after it has finished. Earlier sections that wrote "rec+0xB0 flags" or "rec+0xC0 matrix" meant the aim record.

| aim record | from | meaning |
|---|---|---|
| +0x60 / +0x64..6C | ? / rec+0x28..30 | eye angles (+0x68 = eye yaw) |
| +0x70 / 74 / 78 / 7C | rec+0x98 / A4 / A8 / AC | foot yaw of side 0 / 1 / 2 / 3 |
| +0x80, +0x84, +0x94 | rec+0x38, tick received, rec+0x4C | flags, server tick, simtime |
| +0x90 and flag 0x4 | rec+0xA0, rec+0x9D | the layer-6 side of §1.5 and "it is valid" |
| +0xB0 bit 0 | rec+4 | **on-shot**: a time read from the player's weapon (rec+0x54, last shot time [L]) lies in (previous simtime, simtime] (0x4135612C, 0x41357BB3) |
| bit 3 | origin moved more than 64 u since the previous record (0x413F72F5) | lag comp broken |
| bit 5 (0x20) | set together with the side 1/2 matrices | sides exist. Without it every side resolves to the side 0 matrix |
| bit 6 (0x40) | ctx+0xF5D | pitch variant exists |
| bit 7 (0x80) | ctx+0xF5E | side 3 exists |
| bit 8 | rec+1 | no desync |
| +0xC0 | ctx+0x1570 | side 0 matrix |
| +0x30C0 / +0x18C0 / +0x48C0 | ctx+0x2D70 / 0x4570 / 0x5D70 | side **1** / side **2** / side 3 matrix |
| +0x60C0 | ctx+0x7570 | **pitch variant**: side 0 yaw and poses with pose parameter 12 (body_pitch) forced to 0, i.e. looking straight up (0x4133F586) |
| +0x78C0..+0xD8C0 | `0x413F3AC0` | a second copy of the same five matrices, passed through 0x41B6D170. Used when the global 0x41B8AD90 returns 0 (the normal case) |

**Correction to §2.1:** `0x413F9E00` is not the aimbot target builder. Its edi is the newest aim record, and ebx+0x1870 is an **extrapolated aim record** (same layout, so +0x1930 = its +0xC0). It copies all matrices and then moves and rotates every bone by the origin and yaw difference (0x413FA307..A773).

`0x413F89C0` get_matrix(aimrec, side, pitch) is the one place that turns a side into a matrix: pitch==1 and flag 0x40 → the pitch variant; no flag 0x20 → side 0; otherwise side 1/2/3 by table (side 3 falls back to side 2 without flag 0x80). The shot's matrix is therefore picked **at read time**, and "which matrix reaches +0xC0" is always side 0.

### 7.2 `resolve_side` 0x413FE970, the order of decisions [C]

Called only from the per-tick cached wrapper `0x413F3A40` (result in aimrec+0x8C, reason in aimrec+0x58). The wrapper returns side 0 if flag 0x20 is clear or the desync config byte is off. First match wins:

1. `player_info.fakeplayer` set (the buffer at +0x13C) → **side 0** (0x413FEA7C..EA88). Bots are never resolved.
2. Pitch variant chosen (`0x413FE770` returns 1, needs flag 0x40 and an enemy) → side 0 with the pitch matrix.
3. Override config on, and this player is the override target ([0x424B1C98]+0x1144) → `0x41348A60`, which picks from the two foot yaws and our view (0x413FEAD5..EB1B). [L] that this is the "resolver override" key.
4. **Layer side** (reason 1): flag 0x4 set, aimrec+0xA5 == 0, and more than **5 s** since the last failed layer shot (ctx+0xF64, `0x413353E0`) → aimrec+0x90. It comes before everything else and is not checked against the shot history.
5. If we hold no weapon → side 0 (0x413FEBDD).
6. **Freestanding** (reason 5; 7 or 8 when the shot history agrees), skipped for on-shot records. `0x413FD8F0`, see §7.3. If it finds a side, the newest matching shot result can veto it: kept if that shot proves the side, or the shot used it and was not a resolver miss, or it is the only side that shot left possible. Otherwise fall through, except that a *damage-based* result (aimrec+0x44 = 1) is still kept when aimrec+0xA5 or flag 0x400 is set.
7. **Layer history ring** (reason 2, or 3 when mirrored): only if the 5 s lock of step 4 is not active, speed > 2, and on the ground. Walks the ring (§1.5) from newest to oldest, at most 5 s old. Eye yaw within 35 degrees of an old entry → same side. Within 35 degrees of its opposite → the other side (table 0x420747CC).
8. **Shot history** (reason 6), see §7.4.
9. **No history** (reason 4), 0x413FF168..FF70B. On-shot: compare the side 1 and side 2 foot yaws with side 0, and if the two distances differ by more than 5 degrees pick the side **farther** from side 0. Otherwise: if side 2's foot yaw is within 10 degrees of the direction from us to the target → 2, else the same test for side 1 → 1, else the farther-from-side-0 rule, else side 0.

So a record with no layer evidence is *not* left empty: freestanding answers first, then the ring, then the shot history. Weakness 1 in §5b is worth less than it looked.

### 7.3 Freestanding 0x413FD8F0 [C]

Writes aimrec+0x48 (side) and aimrec+0x44 (1 = "damage based"). Both are cleared first.

- **A, damage.** Needs valid weapon data. Takes the centre of hitbox 0 (head) from the side 1 matrix and from the side 2 matrix and traces penetration damage (`0x4136DF20`) from our eye to each (around 0x413FDE22). If the two damages differ by more than **5** (0x413FDE5D), or exactly one of them is above 0, side = (dmg1 > dmg2) + 1, i.e. the side where the head takes **less** damage. +0x44 = 1.
- **B, world rays**, only if A gave nothing. Two rays (mask 0x600400B) from points left and right of the target's head height (64 - 18*duck, offset = head radius clamped to 4..32) to our eye. If the fractions differ by 0.1 or more (0x413FE4DE), direction = yaw -90 or +90 (table 0x420747F8) by the larger fraction. The side whose foot yaw is farther from that direction wins, if the difference is at least 5 degrees (0x413FE6DB..E6ED). +0x44 stays 0.

So both parts assume the enemy **hides** their head.

### 7.4 Shot history [C]

Per-player state at [0x424B1C98]+idx*0x44: deque at +0x20..+0x30, miss counter at +0x34, lag-comp votes at +8..+0x1C. New shots go to the **front** (0x414BA43C..A490).

Entry, 0x48 bytes, built in `0x414BA1E0`: +4 tick, +0xC side used, +0x10 pitch variant used, +0x14 result, +0x18 on-shot, +0x19 in air, +0x1A speed >= 2, +0x1B sides existed, +0x1C pitch variant existed, +0x20 and +0x24 two eye yaws relative to the us-to-target direction, +0x28 "true side known", +0x2C / +0x30 true side / pitch, +0x34 shot was taken with a freestanding side, +0x3C/+0x40 vector of {pitch, side} pairs that fit what happened.

- **Results:** 0 pending, 1 hit, 2 = impact more than 16 u off the line, 3 other, 4 = correction miss with at least one matrix that fits, 5 = correction miss with none that fits **or a backtrack failure** (0x414C2944, 0x414C2AC7..2AD5). Readers test `(result & ~1) == 4`, so **a backtrack failure counts as a resolver miss**.
- **Elimination** (0x414C2972..2AA1): the real bullet line is re-tested against every matrix of the record (`0x414BE620`). Only the {pitch, side} pairs that would have produced the observed outcome are kept. One miss can therefore rule out several sides.
- **Lookup** `0x414C3840`: sides-existed and pitch-existed must match. With a freestanding side: entries with +0x34, eye yaw within 35 degrees, else without the angle. On-shot: on-shot entries, no angle. Air: air entries within 35 degrees. Ground: both yaws within 35 degrees, else only the first.
- **Choice** (reason 6, 0x413FF712..FFB34): newest entry with a result. True side known → that side. Else candidates = the vector's sides with pitch 0, or {0, 3, 2, 1} if empty. Last result not a resolver miss and its side still a candidate → same side again. If the two newest resolver misses within 5 s used sides 1 and 2 and each vector still allows the other's side → the newest miss's side **again**. Otherwise the candidate never used, else the least recently used.
- While all matching shots are still pending it already alternates on the sides last used (0x413FF724..FF78F). The exact table for side 0/3 was not double-checked [L].
- **Pitch** `0x413FE770`: entry+0x30 if known; 1 if only pitch 1 fits; goes to the pitch variant after about 2 resolver misses without it, and leaves it after a miss with it.

### 7.5 What a miss changes (0x414C0A50) [C]

- Reasons as printed (0x414C2BFB..36E0): 1 "correction", 6 "backtrack failure", 7 "damage rejection", 4 "prediction error", 5 "correction" (lag-comp calibration mismatch, 0x414BE173), 2/3 "spread".
- On a correction miss, **or a hit that proved another side than the one used** (0x414C279D), 0x414C2878..28D0 looks at the resolver reason of the shot (shot+0xC0):
  - reasons 1, 2, 3 (layer side or ring) → ctx+0xF64 = curtime: **layer side and ring off for 5 s** for that player (`0x413353E0`). One miss is enough.
  - reasons 5, 7, 8 (freestanding) → ctx+0xF60 = curtime: for **10 s** a damage freestand that the history contradicts is no longer kept (0x413FF9CD..F9ED). A freestand the history agrees with, or with no history, still works.
- Miss counter +0x34 rises only on reason 1 when the target was slower than 2 u/s (0x414C2AD8..2AF5).
- Locks, history and ring are cleared when the slot is bound to another entity (0x41353765..41353849).

### 7.6 Safe points

**Count function `0x414B27A0` (T, ray) [C].** T is the per-target aimbot object. T+0xF8 is an array of five capsule sets, one per matrix (0..3 = sides, 4 = pitch variant), T+0xDC is the resolved side, **T+0xD8 the number of sides** (the loop bound at 0x414B2884).

```
if !(aimrec.flags & 0x20) || (aimrec.flags & 0x100) || T+0xE0 == 1:  return T+0xD8   // no sides, or no desync, or pitch variant: everything is "safe"
n = 1                                   // the resolved side counts without a test
for i in 0 .. T+0xD8-1, i != T+0xDC:
    n += ray_vs_capsule(sets[i], hitbox, ray)      // 0x414F62C0
return n
```

So a point is tested against **sides 0, 1, 2 and (if it exists) 3**, not only the two extremes, and **never against the pitch variant**.

`0x414F62C0` is the ray test. It walks every capsule of the side's set with the ray (`0x414F3560`), scaled to the player's model scale, and looks at what is hit. For the **head** the hit must be hitbox 0, any other capsule in front means "not hit" (0x414F6499). For **other hitgroups** another group is accepted too if its damage value in T+0x20.. is at least that of the wanted group (0x414F6580..658A). So a "safe" body point may hit the chest on one side and the stomach on another, as long as the damage is not lower. Set entries are 0x40 bytes.

**Point evaluation `0x4149C740` [C]** (callers 0x414A6EAA, 0x414A85CB, 0x414A8D51):

1. count = `0x414B27A0(T, centre ray)` → point+0x2C; **point+0x25 "safe" = count >= number of sides** (0x4149CDC0..CDD0). All or nothing; there is no "2 of 3 is good enough".
2. Is a safe point required here (0x4149CDD4..CE77)? T+0xCB (force) → yes. Else T+0x1A set and the hitgroup is not chest/stomach → yes. Else the per-hitbox mask T+0xCC: bit 0 head, bit 1 and 4 chest area, bit 2 pelvis group, bit 3 arms, bit 5 feet (jump table 0x42078308 by hitbox id), skipped when the object at 0x42500A10 reports true. Required and not safe → **the point is dropped** (0x4149CE71).
3. The ray is tested against the set of the *aim* side (T+0x134), the hit position is taken from there and the penetration damage is traced to it.
4. **Hitchance**: 128 precomputed spread seeds (table 0x425052E4), in batches 0-30-50-65-77-88-97-104-112-118-124-128 (0x422422B0). Allowed misses = 128 - T+0x64, then it stops early. If a whole batch hits and only the wanted hitgroup was hit, all later seeds are counted as hits without testing (0x4149DA07..DA73; [L] the table is sorted from wide to narrow). Percent = hits * 0.78125, needs T+0x60.
5. **Which matrices the hitchance uses:** normally only the aim side. If the safe point was *required* in step 2, a seed counts only when it hits the aim side **and every other side** (0x4149D3F2..D423, 0x4149D7A5..D878). So forced safety also raises the hitchance demand; a merely preferred safe point does not.
6. If T+0x138 is set, `0x41490890` re-tests the point with the four extra sets T+0x13C..+0x160 (eye-yaw offset variants from `0x41478530`) and counts the ones that still hit in point+0x28.

**Force / prefer [C]** (`0x4149DFE0` fills the settings into T; meaning of the config fields from how they are used):

- T+0x50 = target health, T+0x54 = minimum damage, T+0x58 / +0x5C = hitbox and multipoint masks, T+0x60 = hitchance percent, T+0x64 = that as a seed count out of 128, T+0x68 = the same out of 32.
- **Force** (T+0xCB): combo value 2, or the per-hitbox mask T+0xCC has all six bits, or the weapon is the taser (0x4149E32D..E35E). Unsafe points are dropped everywhere.
- **Per-hitbox force**: mask T+0xCC, see step 2 above.
- **Prefer**: combo value 1 (0x414A8292..82A8, also aim-loop local +0x88). Never drops a point. It only changes the *order* in which points are compared, in `0x4149E790` (best point of the target) and 0x414A86A8..8973 (best points of one hitbox):
  - aim record **without** a layer side (flag 0x4 clear): safe beats unsafe first. Tie → "at least 3 of the 4 yaw variants hit" (point+0x28) beats fewer.
  - aim record **with** a layer side: the order is swapped. The yaw variants come first and the safe point is only the tie break (0x414A8886, 0x4149EA3F). NL trusts the layer side enough to put safety second.
  - then, both modes: body point that kills in two charged shots and is safe, shots to kill (point+0x30), hitchance (more than 5 points apart), count of sides hit (+0x2C), variants (+0x28), damage (+0x3C).
- **Default** (value 0): safe only appears in the late tie breaks of that list.
- A **safe chest/stomach point** that kills (or does so in two charged shots) ends the hitbox scan, so the head is not looked at any more (0x414A85D3..8637, 0x414A83FF..8431).
- T+0x1A (`0x4148EC00`) makes head and limbs need a safe point for one tick: body is lethal (T+0x19) or lethal in two with the double shot charged, we move faster than 10 u/s, and the target's stored hit direction is fresh (2 ticks) and roughly ahead of us. It looks like "peeking with a lethal body, don't gamble on the head" [L]. A config switch can clear it again (0x414A8449..849B).

**Yaw variants** (`0x41478530`): the resolved side's matrix is rebuilt by 0x41B6D170 (bone mask 0x100) with eye yaw +0, +45, -45, +90 (0x42077EA8) into T+0x13C / 148 / 154 / 160. They cover the head/upper-body turn that depends on the eye yaw, not the foot yaw. Off when 0x41B8AD90 is true. The count needs 32 seeds scaled by T+0x68, so "hits" means the hitchance also holds on that variant.

**Answer to the coordinator's questions:** tested matrices = sides 0, 1, 2, and 3 when present, not the pitch variant and not other records. Test = ray against the lag-comp capsules: the same hitbox for the head, an equal or better hitgroup for the rest. Needed = all of them. Hitchance = aim side only, all sides when safety is forced.

### 7.7 What 0x41CC8F20 is [C]

A **FontAwesome icon name table**. It is 167k instructions of XOR-decrypted names ("arrows-to-circle", "asterisk", "atom", "audio-description", ...) passed to 0x41D9E6E0, reached only through a jmp at 0x41D9E8E0. The "+0x1930 / +0x3130 / ..." offsets that tied it to the matrices were stack offsets in its 0x3E7D0-byte frame. Nothing to do with safe points. (nlr.py listing; the caller search covers the raw bytes for E8/E9, not BN's xrefs.)

### 7.8 Who reads the standing-miss counter [C]

`0x41339A95`, in the foot-yaw seeding helper `0x41339870` (called once, at 0x41336314 inside `anim_update_side`). For **side 0** on the first record of a chain step: not on-shot (rec+4 == 0), 2D speed below **5**, counter > 0 → the animstate's foot yaw (as+0x80) is set to the **eye yaw** (rec+0x2C). So after one correction miss on a standing target, side 0 stops being "the foot yaw the client simulated" and becomes "no desync, feet under the eyes".

- I found no decrement, and the only other reference is the increment at 0x414C2AF5. The counter goes back to 0 only with the per-player state reset [L: search over the direct users of 0x424B1C98, not over every alias].
- The same helper holds the side seeds: no previous record → eye +60 / -60 / -30, else the carried foot yaw ctx+0x1014 / 1010 / 1018.

### 7.9 The job queued at 0x4133F6F0 [C]

Job object: vtable 0x4206D504 (its 4th entry 0x4134D880 calls the bound method), method pointer 0x41349AA0 at +0x10, {prev, rec, ctx} at +0x14 / +0x18 / +0x1C. So it runs **`0x41349AA0(ctx, rec, prev)`**. The queue call counts through ctx+0x107C. The method does two things:

1. **Predicts the next record** (skipped when `0x41B70A30(target, local player)` returns true: teammate check [L], see §8.2):
   - Pitch: up to 3 recent pitches that differ by more than 1 degree; with 2 or more, rec+0x28 is overwritten with the one closest to the others (0x41349EB5..0x4134A028).
   - Yaw: `0x4133A0E0` looks for a repeating pattern in the player's yaw history (ring ctx+0xD8.., needs at least 4 entries, compares the history with itself at each lag, entries within 6 degrees). Result: predicted next eye yaw at ctx+0xD68, absolute or relative to the current yaw (flag ctx+0xD64).
   - Movement simulation data (ctx+0xD70..0xF28).
   - The next real record checks the guess: within 10 degrees → ctx+0x10 += 1, always ctx+0x14 += 1 (0x41355585..0x413556A8). This is jitter/spin *prediction for extrapolation*. It does not choose a side.
2. **Builds the matrices** with `0x414C5BE0`: sides 1 and 2 (ctx+0x117C, +0x1278, if ctx+0xF5C), side 3 (ctx+0x1374, if ctx+0xF5E), pitch variant (ctx+0x1470, if ctx+0xF5D), and always side 0 (ctx+0x1080), which is also copied into the player's own bone cache (0x4134A9A7..A9D9).

It does not pick a side and does not write rec+0xC0.

### 7.10 Needs a live dump (read only, not settled statically)

| question | capture | situation |
|---|---|---|
| What turns on side 3 and turns off the second matrix set | the dword at 0x42508430, and, if not 0, its vtable and the function at vtable+0x34 | any match with the resolver on |
| ~~aimrec+0xA5~~ | settled statically: extrapolated copy, see §8.6 | - |
| rec+6 and its netvar (forces pitch 89 and builds the pitch variant) | the dword at 0x425006E4 (netvar offset) and that float on the player entity | enemy with pitch down, with pitch up, with pitch 0 |
| the object at 0x42500A10 (skips per-hitbox force) | the dword and its vtable+0x34 function | per-hitbox force on, once normally and once with any override key held |
| does the standing-miss counter ever decay | dword at [0x424B1C98] + idx*0x44 + 0x34, sampled each round | after a "correction" miss on a standing enemy |
| spread table order | 128 x 8 bytes at 0x425052E4 (zero in the file, filled at run time) | once in game |

## 8. Off switches: what stops NL from resolving or lag-compensating a desyncing target

Read with nlr.py over the raw image. "Side 0" = the matrix of the animstate chain whose foot yaw is left to the client's own update.

### 8.1 Choke count and the collapse of the side sims

- **Choked ticks are replayed with fake eyes [C].** With a previous record and 2 or more entries in the tick list ctx+0x1070 (0x41335E45..5E50), every tick except the last one gets eye yaw = record yaw **+118 / -118 / -30** for side 1 / 2 / 3, written to the player's eye yaw (0x41339B9E, 0x41339B94, 0x4133999D, write at 0x41339C77). The last tick uses the real eye yaw (0x413398A5). 118 past the eyes drags the foot yaw to the +60 / -60 limit at once, so **one record with 2 or more ticks opens the sides again completely**.
- **1-tick updates do not get that [C].** With fewer than 2 entries the side only continues from its carried foot yaw (ctx+0x1014 / 1010 / 1018, 0x41336EC2..6F9E) and runs a single animation update (0x41337131). The eye +60 / -60 / -30 seed is used only when there is **no previous record** (0x41336EBE).
- Choke count rec+0x40 = round((simtime - previous simtime) / tick). **0, negative, or 63 and more becomes 1** (0x41356C73..6CB4).
- **It is corrected from layer 11 [C].** If the alive-loop layer (rate rec+0x340, cycle rec+0x344) is usable, NL counts how many ticks fit between the old and new cycle (0x41356CC9..6E0F). When the simtime did not advance, that count replaces rec+0x40. So a shifted or repeated simtime alone does not turn a choked record into a 1-tick one.

**Correction to §7.8:** the standing-miss rule (0x41339A95) sits in the same per-tick helper and runs only for side 0 on the *choked* ticks (not the last) of a record with 2 or more ticks. A 1-tick target is not affected by it.

### 8.2 "No desync" (rec+1) and the gate for the side matrices (ctx+0xF5C) [C]

- **Threshold:** rec+1 = |side 0 − side 1| < **0.1** and |side 0 − side 2| < **0.1** degrees of foot yaw (0x4133E8F2..E980). It also blocks rec+3.
- **Gate:** ctx+0xF5C..F5E are cleared for each record (0x4133D11E, D127). The side 1/2 job is skipped for only two reasons: rec+1 (0x4133F084) and frame+0x13 (0x4133F07A). frame+0x13 = `0x41B70A30(target, local)`, a **teammate check [L]** (the same call filters players in the update loop, 0x413F85A6). There is no pitch, speed, weapon, on-shot, air, duck or ladder test.
- **Effect:** the aim record gets flag 0x20 only if rec+1 is clear and ctx+0xF5C is set (0x413F741F..7442). Without it the wrapper 0x413F3A40 returns side 0, and the safe-point test has nothing to compare, so every point counts as safe.
- **How a target gets there:** only by a run of 1-tick records (§8.1). Both sides then follow the same game update and drift together: moving 30 to 50 deg/s towards the eyes, standing 100 deg/s towards the LBY (stock animstate rates, not re-read in NL). From 60 degrees apart that is roughly 0.6 to 2 s [L].
- **How long:** it ends at the **first record with 2 or more ticks**. The +118 / -118 replay opens the sides again and needs no carried value.
- **Is it worse than resolving?** Mostly no. A true 1-tick player cannot hold a desync either: the server's foot yaw converges the same way. It hurts only if rec+0x40 is *wrongly* 1: simtime delta 0, negative or ≥ 63 ticks **and** the layer 11 count unusable.
- **Side 0 for a desyncing player:** its choked ticks use the real eye yaw from the record, so the feet follow the visible eyes. That is close to the no-desync pose and off by up to the full desync.
- The first record after dormancy has no previous record, so the sides are seeded with eye +60 / -60 / -30. It does not collapse.

### 8.3 Pitch

- **Pitch 0 is special [C].** rec+6 = |eye pitch + netvar float [0x425006E4]| < **0.1** (0x41353FC7..FE3). The netvar is probably third-person recoil [L]. Then rec+0x28 is **forced to 89.0** (0x41353FE9).
- rec+6 also builds the pitch variant (ctx+0xF5D, 0x4133F458..F5B1), with body_pitch forced to 0. `0x413FE770` picks it from the shot history, after about 2 resolver misses. From then on the resolver returns **side 0 with the pitch matrix and chooses no side** (§7.2).
- So a real pitch of 0 (within 0.1) makes NL aim first at an 89-down pose with the correct side, then, after the misses, at the correct pitch with side 0. Both are wrong for someone who really desyncs at pitch 0. It lasts as long as the pitch stays within 0.1 of 0 and the history holds.
- The job 0x41349AA0 replaces the record's pitch with the middle one of up to 3 recent pitches that differ by more than 1 degree (0x41349EB5..A028). A pitch that changes every update therefore gives a pose from another tick. This does not affect the side.
- **No ±45 rule and no pitch range anywhere I looked [C]:** driver gates 0x4133CB50, `anim_update_side` 0x41335700, seeding helper 0x41339870, aim record conversion 0x413F6DE0, wrapper 0x413F3A40, `resolve_side` 0x413FE970, freestanding 0x413FD8F0, history 0x413FE770, 0x4148EC00. The 35 in resolve_side (0x413FEEA2, 0x413FEFD1) compares **yaws**. Pitch up is an ordinary pitch.

### 8.4 Simtime: records that are never created [C]

Names: ctx+0x24 = simtime, +0x1C = previous, +0x34 = highest so far (0x4133D0B7..C1).

- **No new aim record** (0x413F6DE0) if
  1. rec+2 is set (0x413F70C6; only in the normal mode, int 0x42241C4C = 1), or
  2. the newest aim record's simtime ≥ the current simtime (0x413F703F..704E).
- rec+2 is set when the previous simtime is **greater** than the new one (0x41357A40..A45), or when ctx+0x44 is 0 (0x41356E12..E21, writer not found). In the second case it is cleared again if a simtime can be rebuilt from the layer 11 ticks (0x41356E25..EB3).
- So after a simtime step back, condition 1 holds for one record and condition 2 holds **until the simtime passes its old maximum**. The length is the size of the step.
- The driver still resolves and advances its sims on these updates. Only the aimbot has no record of them.
- ctx+0x3D (set at 0x4133D15E..D185) is copied to ctx+0x3C and only feeds itself. I found no aimbot reader.
- An update with the same simtime and 13 identical layers is dropped completely (0x41353BC7).
- The update loop 0x413F80F0 also skips dormant, dead, teammates, and players with the byte [0x42500B88] set (spawn immunity [L]) (0x413F8550..85DD).

### 8.5 Record flags and what the aimbot does with them [C]

Flags are the dword at aimrec+0xB0:

| flag | meaning | set at |
|---|---|---|
| 0x8 | origin moved more than **64 u** since the previous record (4096 squared); not tested if the previous record has 0x800 | 0x413F72F5 |
| 0x10 | stale: server tick > simtime tick + 0.2 s − 2 ticks | 0x413F75AE..7605 |
| 0x20 | side matrices exist | 0x413F741F |
| 0x800 | first record after dormancy or a reset (rec+0) | 0x413F760B..7619 |

**`0x41400BF0`, is a record usable for lag compensation.** True if |correct − (tick time − simtime)| ≤ tolerance (normally 0.2 s minus 0 to 2 ticks). It also writes **one byte, aimrec+0xA4** = not older than sv_maxunlag [L, convar name]. With lag compensation off (0x42241C4C = 0 and the object at 0x42501CA4 inactive) both are always 1.

**`0x4148F180`, chooses the target's record:**
- It walks from newest to oldest and **stops at a record with 0x8 or 0x800** (0x4148F527..F533). One step of more than 64 u therefore removes every older record from backtrack.
- Newest has 0x8 (0x4148F786..F818):
  1. stale (`0x413F6D50`: older than max(choke + 8, 32) ticks, capped at 32) → shoot it as it is;
  2. or `0x413FE710` (in the air, or just landed without a landing layer) **and** `0x413F94D0` (arrived on this server tick, or speed ≤ 100, or fewer ticks have passed than the speed needs for 64 u) → shoot it as it is;
  3. else, arrived on this server tick → extrapolate;
  4. **else no record at all: NL does not shoot.**
- Newest has 0x800 → no record.
- Nothing valid → extrapolate.

**`0x413F9E00`, extrapolation. It refuses (returns no record) when:**
- the newest aim record has 0x800 and is more than **2** server ticks away (0x413F9EA8..9EC8). Within 2 ticks it is returned unchanged;
- in the normal mode: fewer than **2** driver records, or the **newest driver record has rec+2** (0x413F9EE2..9F07). So the update on which the simtime steps back is neither stored nor extrapolated.

**`0x413F9580` does the work.** It uses the simulated updates in ctx+0xF3C..F40 (made by 0x4135F0E0 from the target's recent choke pattern, ctx+0xCE0). If the predicted origin is within 64 u of the newest record, the **newest record is used as it is** (return 1). Otherwise the newest record's matrices, side matrices included, are only **shifted** to the predicted origin. The pose and the side are the old ones.
- **Every extrapolated copy gets +0xA5 = 1** (0x413F9CF5; the copy is embedded at T+0x1870, so +0xA5 is T+0x1915).
- **+0xA6 = 1 means "do not shoot this one"** (0x413F9CEF). Set when:
  - the newest record's simtime is not older than the predicted entry's (0x413F99A8..99B2). This is the case during a step back;
  - or the record did not arrive on this server tick and more than **tickrate/10 = 6 ticks** have passed since it arrived (0x413F9D87..9DB1) [L: that +0x88 is the arrival tick]. This test only runs if the local tick is 3 or more ticks away from 0x42501CBC, plus a config test (0x413F9CBB..CEB);
  - or lag compensation is off, choke ≥ 3 and speed > 2 (0x413F9D5F..9D81).

**`0x4148F830`, final "may I shoot" test (0x4148FE12..FEAF; the same list in the target sort 0x41477C32..7C76).** If the record is not stale, it refuses for:
- flag 0x800 (0x4148FE58);
- candidate+0x17, set at 0x4149C3E7: an extrapolated record **and** ctx+0x2C = the last update's tick, i.e. average speed > **350** and more than **250** above the previous velocity (0x413579CC..7A1B);
- aimrec+0xA6 (0x4148FE67).

### 8.6 aimrec+0xA5: answered [C]

It means "**extrapolated copy**". The only writer found is 0x413F9CF5. In `resolve_side` it skips the layer side (0x413FEB3B, 0x413FF9EF). That closes the +0xA5 row of §7.10.

The consequence matters: **each time NL extrapolates, it drops its best evidence** (the animation layers) and falls back to shot history and freestanding. A target that keeps forcing extrapolation (more than 64 u per update) is therefore resolved by guessing, although the record itself was resolved from layers. Flag 0x20 is copied (0x413FA791), so the side matrices still exist.

### 8.7 Wrapper 0x413F3A40, all early returns [C]

Two only: flag 0x20 clear (§8.2), and the desync config byte off ([0x424F639C] + 0x5ED or 0x5EC, chosen by +0x5EE). Then comes the per-tick cache and resolve_side. The second is the NL user's setting, not under the target's control. Inside resolve_side, side 0 also comes from: bot, the pitch variant chosen, no weapon in *our* hand, or no evidence (§7.2).

### 8.8 Ranked

"Worse for NL" is judged against a normal resolved shot.

| # | condition | where, threshold | read | how the target triggers it | how long | what NL does instead |
|---|---|---|---|---|---|---|
| 1 | > 64 u between two updates | 0x413F72F5; 0x4148F533, F786..F818 | [C] | fast movement plus choke: about 17 ticks at 250 u/s, 14 at 300 (64 tick) | every update that does it | Loses all backtrack. On the ground it has one tick to shoot (the arrival tick), then no record. That shot is extrapolated: old pose shifted, **layer side skipped** |
| 2 | simtime steps back | 0x41357A45; 0x413F703F, 70C6; 0x413F9F03; 0x413F99B2 | [C] | tickbase shift (defensive style) | until the simtime passes the old maximum, i.e. the size of the step | No new record, no extrapolated shot. Only old records that are still inside 0.2 s |
| 3 | first record after dormancy or reset | flag 0x800: 0x4148F55B, 0x4148FE58 | [C] | leaving and entering PVS, respawn | until the second record arrives | No shot. Not a resolver failure: the sides are seeded ±60 |
| 4 | pitch within 0.1 of 0 | 0x41353FC7..FE9; 0x413FE770 | [C], the netvar is [L] | eye pitch exactly 0 | while it is held | Aims at an 89-down pose. After about 2 misses the pitch is right but the **side is 0** |
| 5 | speed spike > 350 and > 250 above the previous velocity | 0x413579CC..7A1B; 0x4149C3E7 | [C] | teleport-like move in one update | that update | No extrapolated shot |
| 6 | all sides within 0.1 degrees | 0x4133E8F2..E980 | [C], the time is [L] | a long run of 1-tick updates | ends at the first ≥ 2-tick record | Side 0. The server pose has converged too, so NL mostly loses nothing |

**1 and 2 are weaknesses of lag compensation, not of the side choice, and they are mostly the server's own limits.** The server also drops its history after a 64 u step, and a step back also affects what it can rewind. NL's avoidable losses are: the layer side thrown away on extrapolated copies (1), and pitch 0 (4).

For madrillasense's own resolver: keep the layer result when extrapolating (the side does not change because the origin was moved), and treat pitch 0 as one more pitch candidate *with* a side, not instead of one.

### 8.9 Checked, does NOT turn it off

- **Pitch ±45, or any other pitch range, up or down.** Only |pitch| < 0.1 is special (§8.3).
- Yaw value, LBY value: no gate. They only feed the sims.
- Choke of 2 or more: opens the sides (§8.1). A single 1-tick update does nothing.
- Repeated simtime alone: the choke count is rebuilt from layer 11.
- Shooting (rec+4): skips the standing-miss rule and changes the last tick's eyes. The sides are still built.
- Speed, standing, air, duck, fake duck (rec+0xB): no gate in front of the sides. Fake duck only changes the duck reconstruction.
- Ladder / movetype 9: used only in the jump-pose fix.
- Weapon of the target, freeze time: no test found in the driver gates.
- The teammate test: not under an enemy's control.

### 8.10 Not settled

| question | capture |
|---|---|
| who writes ctx+0x44, and when it is 0 (it decides whether rec+2 starts set) | that dword per enemy, over a round |
| is 0x41400BF0's convar really sv_maxunlag | the float behind the object pointer folded at 0x41400CDD |
| does +0xA6 really fire at 6 ticks | T+0x1915, T+0x1916, 0x424F4B7C and 0x42501CBC while an enemy moves fast and chokes 14 or more |
| which netvar [0x425006E4] is | same capture as in §7.10 |
