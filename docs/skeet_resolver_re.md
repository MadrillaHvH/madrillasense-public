# Skeet (gamesense CS:GO) resolver — full RE and weakness audit

Raw 32-bit dump, base 0x43310000. All addresses absolute. Builds on skeet_ragebot_re.md, skeet_rage_stage2*.md, skeet_antiaim_re.md.

## 1. Data model

Everything below comes from this pass's own decode of `player_anim_update_resolver` 0x4340C971 (8646 insns, recursive descent past the opaque jumps). "R" is `g_player_state[idx & 63]` (0x434797BC). `get_player_state` 0x433B8A2B allocates the 0x1700-byte block on first use and zeroes it. **It never frees or resets the block again**: R stays alive across deaths, rounds, map changes and a different person taking the slot.

In the anim function, `ebx` = R, `[esp+0x20]` = entity, `[esp+0x108]` / `[esp+0x148]` = animstate, and `[esp+0x16C]` = `idx<<5` (the plist offset). The function is not a per-entity callback. It loops over every player 1..maxclients (`[esp+0x198]`) once per frame (vtable 0x43471D70 slot 2).

### 1.1 Per-update locals the resolver keys on

| slot | meaning |
|---|---|
| `[esp+0x150]` / `[esp+0x154]` | old-simtime tick / simtime tick (`m_flOldSimulationTime` 0x1599541F, `m_flSimulationTime` 0xD5FD2E2C) |
| `[esp+0x158]` | **choked** = clamp(sim_tick - oldsim_tick, 0, 16), ticks = (int)(t / ivl + 0.5), no -1 (0x4340D1CC..0x4340D236; 16 = `[esp+0x3F0]` from 0x4340CCA6). This is the simulation-tick delta, i.e. **choked commands + 1**: 1 = not choking, 2 = one choked command. When the clamp fires, `[esp+0x150]` is rewritten to sim_tick - choked |
| `[esp+0x160]` | max desync = `animstate_desync_range` 0x433EAEEB, or 58.0 without an animstate |
| `[esp+0x164]` | R+0xA1 on entry (the previous side) |
| `[esp+0x168]` state bits | 1 = reset / teleport: R+0x1A4 == now tick, or `m_fEffects & EF_NOINTERP` (0x38CA5228 >> 3 & 1), or byte netvars 0x043FA575 / 0x334B460C differ. 4 = the weapon fired inside this choke window (`m_fLastShotTime` 0x0176A381 tick in (oldsim, sim]); the tick goes to `[esp+0x15C]` and R.flags gets 0x20. 8 = R+0x1DC == now tick. 0x10 = freestanding wrote a mode. 0x20 = layer match wrote a mode |
| `[esp+0x103]` | real update: the 13 layers at R+0x2FC differ from the previous copy at R+0x468 |
| `[esp+0x132]` | `!is_enemy(local, player)` (0x4339EF8C: team compare, Danger Zone teams, `mp_teammates_are_enemies`) |
| `[esp+0x131]` | record creation allowed (computed on entry from engine state, `byte_43467224` and 0x43401219) |

Constants loaded at 0x4340CA33 (stack slot = value):
- 0x38 = 1.0, 0x8C = 0.5, 0x7C = 180, 0x30 = 360;
- 0x45C = 40, 0x460 = 70, 0x464 = 1.2, 0x334 = -30;
- 0x2A4 = 64, 0x1B8 = 48, 0x3A4 = 16, 0x200 = 45, 0x33C = 15, 0x340 = 165;
- 0x1BC = 20, 0x1DC = -20, 0x1C4 = 5, 0x1E0 = 2, 0x1A4 = 10, 0x1D4 = 0.1;
- 0x27C = 0.75, 0x278 = 0.0005, 0x288 = cos 5 deg, 0x3A0 = cos 75 deg, 0x1AC = FLT_MAX.

Globals: 0x434720E0 = 60, 0x4346F190 = 120 (the eye push), 0x43470764 = 10000 (100 u squared), 0x43472240 = 0.5, 0x434725E4 = 180.

### 1.2 R fields used by the resolver

| off | type | meaning | written by | read by |
|---|---|---|---|---|
| +0x00 | u32 | flags. 4 = jitter phase A (side 1), clear = phase B (side 2). 0x10 = shot in the previous update (copied from 0x20 at 0x4340D365). 0x20 = shot in this update. 0x40 = round-start mode already taken. 0x100 = work record not merged. 0x200 = simtime went backwards (defensive) | jitter 0x4340EAA1..0x4340EACB; round start 0x43411CED; 0x4340D62E | side choice 0x43411CA9 |
| +0x04 / +0x08 | float | round-start reference: a timestamp compared with gamerules float 0x9F8E7F71 (`get_round_marker` 0x433FC87C, m_fRoundStartTime (?)), and a reference yaw | no direct store found (?) | round start 0x43411CD6 |
| +0x10 + 0x24*s | bucket, s = 0..3 | `+0` mode byte: a raw counter, used `% byte_4347223C[s]`, i.e. `% 3` for s = 1..3. `+4` time of the last shot at this side. `+8` jitter reference yaw (s = 1/2 only: R+0x3C, R+0x60). `+0xC + 8*m` last miss time of mode m. `+0x10 + 8*m` miss count of mode m | mode: detection 0x4340D886, round start 0x43411DA3, freestanding 0x434137DB, layer 0x43416350, `rage_record_shot` 0x4341D7E3, `shot_miss_analyze` 0x43386D3D, hit 0x43324A0E / 0x43324D46. Refs: `rage_record_shot` 0x4341D6AB. Miss time / count: `shot_miss_analyze` 0x43386D12; the time is cleared on a hit | apply 0x43413BF5, `resolver_next_mode`, jitter |
| +0x34 / +0x58 / +0x7C | byte | bucket[1] / [2] / [3] mode (the `+0` above) | | |
| +0x88 | float | bucket[3] miss time of mode 0 | `shot_miss_analyze` | `resolver_next_mode` side 3 (10 s rule) |
| +0xA0 | byte | mode source / lock: 0 = brute force or reset, 1 = freestanding, 2 = layer match, 3 = round start (blocks freestanding until it changes) | 0x4340D88C (0), 0x43411DA7 (3), 0x43413805 (1), 0x43416321 (2); set to 0 by `shot_miss_analyze` / `rage_record_shot` when the mode changes | freestanding gate 0x43411DC3, layer hysteresis 0x43415DE9 |
| +0xA1 | byte | side of the last update. Sticky: side 0 writes the old value back | 0x4340E58B (= 0), 0x43413A9F, 0x4341682F (= 0) | layer gate 0x434151A3, and the bucket the layer match writes |
| +0xA2 | byte | mode applied last update (after `%`) | 0x43413A88 | mode-0 dead branch |
| +0xA3 | byte | choked count of the last update | 0x43413A95 | side choice |
| +0xA4 | byte | hit counter | ++ on a confirmed hit (0x43324A12 / 0x43324D4A); = 0 on a resolver miss (0x43386CC6) | pitch fix 0x43411C08 |
| +0xA6 | word | read only: detection `== 0`, pitch fix `% 11 == 10`. No writer found (?) | | 0x4340D7FA, 0x43411C3C |
| +0xA8 | word | resolver miss counter | `shot_miss_analyze` 0x43386CB7 | no resolver reader |
| +0xB0 | float | round marker of the last freestanding decision | 0x434137DF | freestanding gate |
| +0xB4 / +0xB8 | float / int | last miss time / miss count on freestanding-sourced shots (`rec+0x5A == 1`) | 0x43386D6E | freestanding off for the round after 2 misses, and for 5 s after one |
| +0xBC / +0xCC | float | round marker of the last layer match / last miss time on a layer-sourced shot (`rec+0x5A == 2`) | 0x43416319 / 0x43386D86 | layer match off for 5 s after a miss in the same round |
| +0xC0 | vec3 | origin at the layer match | 0x43416343 | freestanding skipped while R+0xA0 == 2 and the player is within 100 u of it |
| +0xD0 | float | miss time for a point with `best.flags & 0x10` | 0x43386D5C | not read here |
| +0xE4 / +0xE8 / +0xEC | byte / int / int | layer "two move-yaw offsets" flag / last winning candidate / its sim tick | 0x4341575C, 0x4341635D | layer hysteresis |
| +0xF0 / +0xF4 | float | yaw toward the nearest wall (first trace pass; FLT_MAX = none) / its change time | 0x4340E3D1, 0x4340E572 | not used by the mode choice |
| +0x104 / +0x150 | float | `m_flDuckAmount` (0x3309C0CF) / angle netvar 0x66146802, previous update | prev-snapshot 0x433302C6 / 0x433302F1 | velocity code, pitch fix |
| +0x108 | float | eye pitch of the record that was hit | 0x43324A25 / 0x43324D5D | pitch fix |
| +0x110 / +0x168 / +0x1D4 / +0x1D8 | | simtime / arrival tick / consecutive real updates / defensive arrival tick | `player_net_update_simtime` 0x4337DE0B; anim 0x4340D658 | `lagcomp_is_active` |
| +0x114 | float | eye yaw of the previous update | prev-snapshot 0x43330309 (= R+0x1AC) | side-3 test 0x4341392A |
| +0x118 | float | `m_flLowerBodyYawTarget` at the last update | 0x4332B8A4 | detection, re-sim |
| +0x13C | vec3 | network origin | 0x4340D015 | shot snapshot |
| +0x178 / +0x1C0 | float | accumulated time with pitch > 70 / with \|LBY - eye\| > 40 (choked * interval) | detection 0x4340D6C0..0x4340D7ED | detection (> 1.2 s) |
| +0x180 | float | goal feet yaw predicted by the stock approach for this update | 0x433CAFE0 (called at 0x43411970) | side 3 apply, mode-0 dead branch |
| +0x1A0 | float | time of the last resolver miss (0 after a hit) | 0x43386CC0; hit 0x43324A18 | `resolver_next_mode` side 0 |
| +0x1A8 / +0x1AC | float | eye pitch / yaw as received. Written by the eye-angle receive path, which was not located (?) | | everything |
| +0x1BC / +0x1C4 | float | shot yaw / pitch for the re-sim tick | | re-sim 0x434148DE |
| +0x234 / +0x238; +0x23C + 32*i | ring of 6 | per update `{sim tick, origin, move rate (R+0x524), m_fFlags, arrival tick, eye yaw}` | 0x4340E6CE | `player_is_choking_sim` 0x4334D33C |
| +0x2FC / +0x468 | 91 dwords | 13 anim layers now / at the previous update. +0x4FC..0x528 is the movement layer (seq +0x514, weight +0x51C, rate +0x524) | prev-snapshot 0x43330288 | real-update test, layer match |
| +0x5D4 | ring | lag records `{head, count, ptr[32]}` | anim | everything |
| +0x660 | 0x10A0 | work record | 0x43416051 | |

Record bytes `rec+0x58 / +0x59 / +0x5A` (side / mode / source: 1 = freestanding, 2 = layer) are filled from R by `record_fill` 0x433FD690 (0x433FD8D6..0x433FD8F0).

Record flags:
- set by the anim function: 2 = freestanding ran this update, 0x20 = layer match ran this update, 8 = the record contains a shot, 0x10 = state bit 8, 0x200 = reset, 0x400 = LBY changed, 4 = matrices valid;
- 0x80 = variants valid (only `build_desync_variants`, 0x433FB658);
- 0x40 = bad side / mode (set by the miss analysis or the fire-time prediction);
- 1 = a hit was confirmed on this record (0x433249B3).

The prev-snapshot function (0x43330288..) copies the layers R+0x2FC to R+0x468 and stores R+0x104, R+0x150, R+0x188 = R+0x1A8 and R+0x114 = R+0x1AC.

### 1.3 plist (`0x4347BE00 + idx*32`)

| off | use |
|---|---|
| +0x00 | identity (a `player_info` field from `engine->GetPlayerInfo`). When it changes, `player_net_update_simtime` zeroes +0x08..+0x1F (0x4337E5DC). **This is the only plist reset, and it never touches R.** |
| +0x0C / +0x14 | force pitch / value. It replaces the eye pitch (0x4340E692) and disables the pitch fix. |
| +0x0D / +0x10 | force body yaw / value: `goal_feet = R+0x1AC - value` (0x43411ACD, again at 0x43414F43). It bypasses the whole resolver. |
| +0x0E | **correction active**. Set by detection (0x4340D680 / 0x4340D7F4) and by every resolver miss (0x43386CB0). Only the identity reset clears it. While it is 0, apply (0x43411B16, 0x43411CC7) and the layer match (0x43415189) do not run. |
| +0x1C | override safe point. 2 builds variants for every record (0x43416416). |

### 1.4 Menu toggles (named by behaviour)

| global | role |
|---|---|
| `byte_4346754C` | "Anti-aim correction". It gates jitter-phase tracking (0x4340E854), the variant skip in `resolver_next_mode` (0x4337CC19), all shot processing and miss analysis (0x433240E3), and `rage_record_shot`. |
| `[obj+0x30]` byte (obj = `[esp+0x13C]`, the anim module) | resolver master switch. When it is off, the pitch fix, apply and layer match are skipped (0x43411A44, 0x4341517C), and variants are built only for the aimbot target (0x434163FC). |
| `[obj+0x34]` byte | fake-pitch fix (0x43411B37) |
| `[obj+0x2C]` byte | build bones and variants for new records (0x434160CE, 0x434163A6) |
| `byte_43468D7C` | puts on-shot updates into side 3 (0x43411C9B) and keeps the shot-tick eye in the re-sim. It is also the mode-2 bit of `doubletap_mode`, so it is probably a shared "on shot / defensive" option (?). |
| `dword_43468DC0` | layer (playback-rate) matching on |
| `byte_434683FC` | build bones and variants in worker jobs. `safepoint_build_if_needed` 0x4336A5B3 is the job callback (0x434169C9). |

## 2. Per-update flow

Order of operations for one player in one call of 0x4340C971. Every step was checked against the decoded listing.

```
for idx in 1..maxclients:                                        // 0x4340CE90
  R = get_player_state(idx); ent = entlist[idx]
  drop ring records with |rec.recv_tick - server_tick| >= 1.0/ivl + 0.5     // 0x4340CEC3: 1 s age limit
  drop origin-ring entries older than 1 s                                   // 0x4340CF1A
  if !ent or !alive (VM 0x433E533F) or dormant (+8 vfunc 0x24) or [esp+0x13B5]:
      R+0x234/0x238 = 0 ; continue                               // 0x43416981: lag ring and resolver state are KEPT
  R+0x13C = origin; R+0x130/134/138 = model / netvars
  if m_lifeState (0x9D920E35) or netvar 0xCDE290D2:              // dead / dying
      clear origin ring and lag ring ; continue                  // 0x4341695A (resolver state kept)
  simtime fix: if R+0x1E4 == now tick and |R+0x1E0 - now| <= 20:  // 0x4340D0DF
      simtime = (R+0x1E0 - 1)*ivl (written to R+0x110 and the netvar)
  choked = clamp(sim_tick - oldsim_tick, 0, 16)                   // 0x4340D221
  maxd = animstate_desync_range(animstate) or 58
  state bit 1 (reset), R.flags 0x10 <- 0x20, 0x20 = fired in (oldsim, sim], state 4 / [esp+0x15C] = shot tick
  if R+0x1D4 > 1 and choked and VM check: R+0x12C = origin.z + ..., R+0x148 = oldsim + ivl
  if state & 1: clear origin ring
  real = layers(R+0x2FC) != layers(R+0x468)                       // 0x4340D548
  if is_enemy:                                                    // [esp+0x132] == 0
     if choked:
        if R.count and sim_tick < R+0x168-1 and sim_tick < newest.sim_tick:
            R.flags |= 0x200; R+0x1D8 = now                       // defensive / simtime shifted back
        DETECTION (only while plist.correction == 0)              // 0x4340D665, see 4
        if plist.correction: FIRST TRACE PASS -> R+0xF0/0xF4       // 0x4340D89F..0x4340E57F (wall direction; not used later)
     R+0xA1 = 0                                                   // 0x4340E58B (old value kept in [esp+0x164])
     pitch: (no force) normalise R+0x1A8 -> eye.x ; normalise R+0x1AC -> eye.y ; force pitch -> eye.x = value
  if real: push origin-ring entry {sim tick, origin, R+0x524, flags, arrival tick, R+0x1AC}; R.flags &= ~0x100
  if local player: clear ring, continue
  if !real or m_bClientSideAnimation byte unchanged: skip to 0x43415FF9 (record only)
  if is_enemy and byte_4346754C and !(state & 1) and ring.count:  // 0x4340E854
      JITTER PHASE update of R.flags bit 4 (section 2.1)
  if no animstate: plain client anim update, go to record creation
  backup globals (curtime / frametime), velocity fix from the origin ring, landing / 979 activity checks
     (0x4340EC27..0x434118B6; animation fix, not the resolver)
  R+0x180 = stock_goal_feet(animstate, R+0x1AC, LBY R+0x118, choked*ivl)   // 0x433CAFE0
  if (state & 1) and ring empty and on ground: reset animstate +0x108/+0x109
  if obj+0x30 (resolver master):
     if plist.force_body_yaw: goal_feet = eye - value ; goto ANIM
     if !plist.correction: goto ANIM (no resolver)
     PITCH FIX (obj+0x34, no force pitch)                         // 0x43411B41
     SIDE  = section 2.2                                          // 0x43411C75
     MODE SOURCE: round start / freestanding (section 3.1, 3.2)   // 0x43411CCD..0x434138D2
     APPLY (section 3.3): goal_feet (+0x80) and eye_angles.y = eye +-120   // 0x434138D9
     R+0xA2 = mode, R+0xA3 = choked, R+0xA1 = side
     if move-layer rate R+0x524 > 0: LBY netvar = (pushed) eye yaw          // 0x43413AB6
ANIM:
  normalise goal feet; if !(state & 1) and choked > 1:
     re-simulate every choked tick (0x43413EAB..0x43414D06): restore layers from R+0x2FC,
     interpolate origin / velocity / duck between the two updates, per tick eye = the pushed eye
     (the last tick, or every tick from the shot tick when byte_43468D7C, uses raw R+0x1A8/0x1AC;
     the shot tick uses the shot angles R+0x1BC/0x1C4), LBY = R+0x118, animstate update (0x433A0F80)
  else: single animstate update at simtime
  restore LBY and eye netvars to the received values                         // 0x43414EEC
  force body yaw again if set; restore layers 0..12 from R+0x2FC and poses from R+0x528..0x5C4
  if obj+0x30 and plist.correction and ring.count and R+0xA1 in {1,2,3} and dword_43468DC0:
     LAYER MATCH (section 3.4)  -> may overwrite goal feet, poses and bucket[R+0xA1].mode   // 0x4341516F
  restore globals; set abs origin, invalidate bone cache (0x4334C8F6)
RECORD (0x43415FF9), needs [esp+0x131] and is_enemy, else the ring is cleared and R+0xA1 = 0:
  if ring empty or sim_tick > newest.sim_tick:                     // a new simulation tick
      rec = push slot (0x4334C657); record_fill(rec)               // rec+0x58 = R+0xA1, rec+0x59 = bucket[R+0xA1].mode, rec+0x5A = R+0xA0
  elif real:  fill the work record R+0x660 instead; it replaces the newest record only if
              work.recv_tick > newest.recv_tick and (now - 0.2 s) > newest.sim time    // 0x43416749
  flags: 0x400 (LBY changed), 0x200 (state 1), 8 (shot; and 0x800 with byte_43468D7C), 2 / 0x20 / 0x10 (state)
  bones: skeet SetupBones (0x433FF63C) -> 19 hitbox matrices, flag 4
  variants (0x433FAC08): when obj+0x2C and (obj+0x30, or the aimbot target, or plist safe point == 2, or the
           global safe-point options) -> flag 0x80. With byte_434683FC this is queued as a worker job
           (0x4336A5B3) and run after the player loop (0x434169AD).
  clamp eye pitch to [-89, 89] (0x434168AD); bone-snapshot / attachment refresh
```

### 2.1 Jitter phase (0x4340E854)

Runs before the animation fix. It needs anti-aim correction, an enemy, no reset bit, and at least one record.
```
eye  = R+0x1AC
prev = newest.rec+0x2C (rec+0x2C = R+0x1AC when that record was made)
if state & 4 (fired in this choke): prev = eye        // skipped: on-shot updates never move the phase
elif newest.flags & 8 (that record had a shot): prev = 2nd newest.rec+0x2C (needs count >= 2)
if prev == eye: no change                             // exact float compare
d1 = |norm(eye - R+0x3C)| ; d2 = |norm(eye - R+0x60)|   // refs from rage_record_shot, NaN -> 0
if d1 < 15:  flags |= 4                               // side 1
elif d2 < 15: flags &= ~4                             // side 2
else:
   d = fmod(eye - prev, 360) wrapped to (-180, 180]   // 0x4340EA24
   |d| > 165 : flags ^= 4    // a 180-ish flip toggles the phase
   d  >  20 : flags |= 4
   d  < -20 : flags &= ~4
   else     : unchanged
```
The refs come from `rage_record_shot` 0x4341D6A1. When skeet fires at a side-1 record, `R+0x3C = shot eye`, `R+0x60 = shot eye + 180`. When it fires at a side-2 record, the two are swapped. So the "other phase" is always assumed to be 180 deg away, and both refs are absolute world yaws. R+0x60 is never wrapped and can exceed 180, but `norm()` handles that.

### 2.2 Side (0x43411C75)

```
side = 0
if choked > 1 or R+0xA3 > 1:                       // this or the previous update was choked
    side = (state & 4 and byte_43468D7C) ? 3 : (R.flags & 4 ? 1 : 2)
```
- Side 0 means "not choking". There is no LBY, layer or freestanding input to the side. LBY is only used in detection, and layers / freestanding only choose the **mode** inside a side.
- Side 3 is "this update contains the shot" (on-shot / defensive).
- Round start can override side 0 into 1 / 2 (section 3.1).

### 2.3 Goal feet yaw

The apply step writes `animstate+0x80` (goal feet) directly. It also writes `m_angEyeAngles.y = eye +- 120`, so the stock clamp in the following animstate update keeps the feet at exactly +-maxd. The re-sim then animates every choked tick with that pushed eye. Afterwards the eye and LBY netvars are restored to what was received (0x43414EEC), so records, aimbot and visuals see the real eye.

Records store the result:
- +0x28 = animstate goal feet after the update;
- +0x2C = R+0x1AC;
- +0x58 / +0x59 / +0x5A = side, mode, source taken **after** the layer match has possibly changed the bucket.

## 3. Mode selection and brute force

A mode is a byte counter per side bucket. It is used `% 3` everywhere (apply, `record_set_resolver_mode`, the miss index) and is never reduced when stored. `resolver_next_mode` returns `m + step` and the byte simply wraps at 256.

| side | mode % 3 = 0 | 1 | 2 | variant used for scan / retag |
|---|---|---|---|---|
| 1 / 2 | feet = eye | feet = eye - maxd, eye pushed -120 | feet = eye + maxd, eye pushed +120 | `g_resolver_mode_to_variant` {1, 2, 0}: m0 -> rec+0x960 (0 deg), m1 -> rec+0xD00 (-120), m2 -> rec+0x5C0 (+120) |
| 3 | feet on the side `d = norm(eye - R+0x180)` points to: d > 0 -> eye + maxd, else eye - maxd | the opposite side | feet = eye | `record_set_resolver_mode` uses `d = rec+0x2C - rec+0x04` the same way |
| 0 | nothing applied (stock animstate) | | | `record_set_resolver_mode` returns without doing anything for side 0 |

### 3.1 Round start (0x43411CCD)

```
if !(R.flags & 0x40) and R+4 == get_round_marker():   // gamerules 0x9F8E7F71
    R.flags |= 0x40
    d = norm(R+0x1AC - R+8)
    if |d| < 60:
        side = R.flags & 4 ? 1 : 2                     // even when the player is not choking (side was 0)
        bucket[side].mode = d < -20 ? 2 : (d > 20 ? 1 : 0)
        R+0xA0 = 3 ; goto apply
```
R+4 / R+8 have no direct store in the code that was decoded. 0x40 is never cleared in the decoded code either. So this source fires at most once per value of R+4, and it depends on whoever refreshes R+4 / R+8 (?).

### 3.2 Freestanding (0x43411DBD..0x434138A1)

Gate, in order:
- R+0xA0 != 3 and !(state & 1);
- the player is the current aimbot target (`dword_4346DB1C`);
- choked > 1, or the two newest records are more than 1 tick apart;
- no pending shot with the 0x40 flag on this player (`shots_has_pending_mismatch` 0x433279A4);
- side is 1 or 2;
- per round marker: R+0xB8 < 2 misses, and the last freestanding miss was more than 5 s ago (R+0xB4);
- if a layer match is active (R+0xA0 == 2), same round, and the player moved less than 100 u from R+0xC0, then skip;
- the newest record has variants (0x80).

Method:
- Hull traces (16x16x2) from the local eye 0x43475BD4 to the target, +-48 u sideways, to find the occluding wall and its normal.
- For variants 0 (+120) and 2 (-120), it rotates the variant's head (hitbox 0) and stomach (hitbox 3) matrices onto the current origin and eye if they moved. It scores the exposure of each (a dot product with the wall normal, keeping the max over the two hitboxes).
- It keeps the variant with the lowest score and reads its body yaw `v+4`: `mode = by < -20 ? 2 : (by > 20 ? 1 : 0)`.

Writes:
- `bucket[side].mode = mode` **and the same mode into the other jitter bucket** (side 1 also writes R+0x58, side 2 also writes R+0x34);
- R+0xB0 = round marker, R+0x15C = tick, R+0xA0 = 1, state |= 0x10.

If the mode changed, it walks the ring from newest to oldest. Each record whose flags have no 0x22, whose side matches and whose mode equals the old mode gets `record_set_resolver_mode(rec, new)` and `flags = flags & ~0x40 | 2`. The walk stops at the first record that does not match, or after a record with 0x200.

### 3.3 Apply (0x434138D9)

Side 1 / 2:
```
m = bucket.mode % 3
m == 1: feet = eye - maxd; eye.y = norm(eye - 120)
m == 2: feet = eye + maxd; eye.y = norm(eye + 120)
m == 0: if plist.correction or misses[0] >= 2 or |now - miss_t[0]| <= 2: feet = eye
        elif side == old side and R+0xA2 == 0: feet untouched
        else: feet = R+0x180
```
plist.correction is always 1 here, because apply is only reached with it set. So the m0 "untouched / R+0x180" branch is **dead code**: m0 is always `feet = eye`.

Side 3:
```
if choked == 1 or (byte_43468D7C and shot tick == oldsim + 1):
    if |norm(eye - R+0x114)| < 120: m = 0, nothing applied     // eye barely moved since the last update
otherwise use the side-3 table above
```
Side 0: nothing; R+0xA1 = old side, R+0xA2 = old mode.

### 3.4 Layer (playback-rate) match (0x4341516F..0x43416370)

This runs after the animation update.

Gate:
- obj+0x30, plist.correction, ring.count, R+0xA1 in {1, 2, 3}, `dword_43468DC0`;
- the movement layer has the same sequence as at the last update (or the global 0x4347C9EC), and its weight is > 0;
- not within 5 s of a layer-sourced miss in the same round (R+0xCC);
- on the ground, and the newest record on the ground;
- velocity consistency checks (speed from the record vs the netvar, direction within cos 75 deg).

Method:
- Candidates are {-maxd, 0, +maxd} (feet offsets), plus 1 or 2 move-yaw offsets when the player is strafing (`R+0xE4`).
- For each, it sets the move_yaw pose and compares `|Studio_SeqLinearVelocity| (0x43347018)` with the speed implied by the server movement-layer playback rate.
- Best error < 10 wins. With R+0xA0 == 2, the previous winner (R+0xE8) is accepted at once under the 0x4346FAF4 threshold.

Winner:
- goal feet = eye - offset; poses 7 / 11 written;
- `bucket[R+0xA1].mode = {2, 0, 1}[cand]`;
- R+0xA0 = 2, R+0xBC = round marker, R+0xC0 = origin, R+0xE8 / +0xEC = candidate / tick, state |= 0x20.

No winner: R+0xE8 = -1.

### 3.5 Shot time: `rage_record_shot` 0x4341D449 (fire-time mismatch prediction)

```
bucket[side].+4 = now; side 1: ref1 = rec eye, ref2 = rec eye + 180; side 2: swapped
if best.flags & 4 and side != 0 and hitchance > 0.9 and damage >= health:   // lethal, high-hc shot
    e.flags |= 0x80
    if !(g_move_flags & 0x40 /*fake duck*/):
        new = resolver_next_mode(R, e, shoot_pos, dir to aim point)
        bucket[side].mode = new
        if new != rec mode:
            R+0xA0 = 0; e.flags |= 0x40
            tag ring records (newest -> older, while rec.sim_tick >= shot tick, plus the first older one)
                with rec side == side and rec mode == old mode: rec.flags |= 0x40
```
This advances the bucket **before the result is known**. If the shot kills, the change does not matter. If it misses, the next records already use the next mode, without waiting for the impact event. The 0x40 flag then stops `shot_miss_analyze` from advancing a second time.

### 3.6 `resolver_next_mode` 0x4337CB8A (ecx = R, edx = shot, start, dir)

```
step = (shot.best.flags & 1) ? 0 : 1          // bit 1 = safe point (hit regardless of the mode) (?)
side = shot.rec.side, m = shot.rec.mode (raw)
side 3: if m % 3 == 1 and |now - R+0x88| > 10: step = 2       // jump back to mode 0 when it has not missed for 10 s
side 1/2 (needs anti-aim correction, start and dir, !(flags & 8), !(flags & 0x20), alive, animstate,
          !(best.flags & 0x28), !(rec.flags & 0x80) [sic], !(shot.flags & 0x1E), studio hdr):
     n = (step + m) % 3
     if ray(start, start + dir*range) hits the 19 hitboxes of variant {1,2,0}[n] (shot+0x750+0x3A0*v): step++
side 0: if 0 <= now - R+0x1A0 < 0.5: animstate.goal_feet += 2 * body_yaw_pose   // writes the LIVE animstate
return m + step
```
`shot.flags` 0x1E come from the ack snapshot in 0x433240DD: 2 = 0x43368C91, 4 = the record was more than 0.2 s off, 8 = teleport between records, 0x10 = a newer record exists.

### 3.7 Miss handling (`shot_miss_analyze` 0x433866BD) and hits (0x433240DD)

Reason:
- 0 (resolver) when there is no impact / start pointer, **or the shot timed out after 0.5 s** (0x4332413C calls it with NULL);
- 0 also when a cvar at 0x43468EA4 is non-zero (nospread (?));
- 2 when the impact start differs from the shot position by more than 0.5 u;
- otherwise: the autowall trace end, then the ray against the shot record's own 19 matrices (shot+0x3B0): hit -> 0, no hit -> 1 (spread).

Reason 4 (unregistered shot): the weapon clip did not drop (0x4332433F). Reason 3: the target died.

Resolver miss:
```
plist.correction = 1; R+0xA8++ (word); R+0x1A0 = now; R+0xA4 = 0
bucket[side].miss_t[m % n] = now; misses[m % n]++        // side 0: index 0
if !(shot.flags & 0x40): bucket[side].mode = next_mode(...); if changed: R+0xA0 = 0
best.flags & 0x10: R+0xD0 = now; rec+0x5A == 1: R+0xB8++, R+0xB4 = now; == 2: R+0xCC = now
if (best.flags & 5) == 4 and side: tag ring records (newest -> older, stop after the first 0x200)
    with the same side and raw mode: |= 0x40
```

Confirmed hit (player_hurt match at 0x433249B7, or health drop at 0x43324C27):
- the first ring record with tick <= shot tick gets `|= 1`;
- `bucket[side].miss_t[m] = 0`, **`bucket[side].mode = m` (restores the shot mode, undoing the prediction)**;
- R+0xA4++, R+0x1A0 = 0, R+0x108 = shot record pitch.

Miss counts are never decremented or reset. They are only read by the dead m0 branch, so in practice nothing decays.

### 3.8 The 0x40 retag

- The ragebot's `lagcomp_restore` 0x4336C665: `(flags & 0xC0) == 0xC0` -> clear 0x40, `record_set_resolver_mode(rec, rec.mode + 1)`. This always moves to **mode + 1**, whatever the bucket now holds.
- `record_set_resolver_mode` 0x433AB612 needs 0x80 and side != 0. It copies the variant's goal feet (+0x28), body-yaw pose (+0x1FC = clamp((by + 60) / 120, 0, 1) (?)) and 19 matrices over the main ones, and sets rec+0x59. rec+0x5A (source) is left unchanged.

## 4. Correction gating

### 4.1 When the resolver acts at all

All of these must hold:
1. The player is an enemy (`is_enemy` 0x4339EF8C). Teammates are never resolved or tracked.
2. obj+0x30 (resolver master) is on.
3. plist force body yaw is off (if it is on, the forced value replaces everything).
4. **plist.correction (+0x0E) == 1.**
5. Something to apply: side != 0 (simtime advanced more than 1 tick, i.e. at least one choked command, this or the last applied update), or the round-start source.

`byte_4346754C` (anti-aim correction) is not required by apply. It is required by jitter-phase tracking, by the variant skip in `resolver_next_mode`, by all shot / miss processing (0x433240E3) and by `rage_record_shot`. With it off, the side flips only through round start, there is no miss feedback, and modes only come from freestanding / layer / detection.

### 4.2 Detection (0x4340D665): how correction gets set

This runs on every update while correction == 0, but only for enemies with a real update and choked > 0 (`[esp+0x158] != 0`):
```
if player_is_choking_sim(R):            // origin ring newest: sim_tick < arrival_tick - 1
    correction = 1
elif choked > 1:
    d = norm(LBY (R+0x118) - eye (R+0x1AC))        // NaN -> d = 0
    R+0x1C0 = |d| > 40 ? R+0x1C0 + choked*ivl : 0
    R+0x178 = pitch > 70 ? R+0x178 + choked*ivl : 0
    if R+0x1C0 > 1.2 or R+0x178 > 1.2:
        R+0x1C0 = R+0x178 = 0; correction = 1
        if word R+0xA6 == 0: bucket[1].mode = bucket[2].mode = (d < -30 ? 2 : 1); R+0xA0 = 0
else (choked <= 1): R+0x1C0 = R+0x178 = 0
```
Also: any resolver miss sets correction = 1 (`shot_miss_analyze`). That includes the 0.5 s timeout and the "?" cases (section 3.7).

### 4.3 What is never undone

- **plist.correction** is cleared only when the `player_info` identity of the slot changes (0x4337E5DC). It survives rounds, respawns, the player turning desync off, and map changes on the same server.
- **R** is never reset. Death (`m_lifeState`) clears only the lag ring and the origin ring (0x4341695A). Dormancy clears only the origin ring (0x43416981). Disconnect / reconnect, a different player in the slot, or a map change keep:
  - bucket modes, refs R+0x3C / R+0x60, miss counts and times;
  - R+0xA0 (including the round-start lock 3), R+0xA1 / A2 / A3, R+0xB8 / B4 / CC;
  - R.flags bits 4 / 0x40.
- Ring records age out after 1 s (`recv_tick` vs server tick, 0x4340CEC3), so stale records do not outlive a respawn.

### 4.4 Non-desyncing players and bots

- No `IsFakeClient` / bot test was found in the resolver path. Bots go through the same detection, so they are only resolved after a "miss" (often a timeout or a spread miss misclassified as resolver).
- A player who never chokes a command (simtime advances exactly 1 tick per update) is side 0, so nothing is applied: correct for legit / non-desync players. Choking even 1 command gives choked = 2, so every normal desyncer gets a side. A non-choking player still gets records with a non-zero `rec+0x58` if R+0xA1 kept a side from earlier (section 5, G3).
- The LBY / pitch timers (4.2) accumulate on every update with >= 1 choked command, but reset on every choked == 1 update. A desync that sends 2+ unchoked commands between chokes (e.g. choke, send, send) resets them each cycle and never reaches 1.2 s; only `player_is_choking_sim` or a miss can set correction then.

### 4.5 Teleport, defensive, simtime-back

- State bit 1 (EF_NOINTERP, reset tick, or a differing byte netvar) clears the origin ring. It also skips jitter tracking, freestanding and the choke re-sim, and marks the record 0x200 (no extrapolation; also stops retag / tag walks).
- A simtime behind the arrival tick and older than the newest record sets R.flags 0x200 / R+0x1D8. No record is created when sim_tick <= newest.sim_tick (0x4341603A); the work record merges into the newest one only after 0.2 s.
- `lagcomp_restore` refuses records across a 64 u teleport.

### 4.6 Round start

The only per-round logic:
- round-start mode source (section 3.1), once per R+4 value;
- R+0xB0 / R+0xBC round markers, which reset the freestanding 2-miss lockout and the layer 5 s lockout when the round marker changes.

Bucket modes, refs and the jitter phase carry over from the previous round.

## 5. Glitches and weaknesses

"Confirmed" = read directly from the decoded code. "(?)" = depends on a value or meaning that was not pinned down. Ordered by impact.

### G1. A shot with no result within 0.5 s counts as a resolver miss: confirmed
- **Where:** 0x43324124..0x43324143. Every shot entry with `|e.time - now| >= 0.5` is passed to `shot_miss_analyze(e, NULL, NULL)`. A NULL impact gives reason 0 (0x433866DC / 0x4338672D).
- **What goes wrong:** a timed-out shot does everything a resolver miss does: correction = 1, misses++, R+0x1A0 = now, `bucket.mode = next_mode()`, R+0xA0 = 0, ring records tagged 0x40, and an aim_miss "?" event.
- **Trigger:**
  - RTT plus choke above ~500 ms (high ping, or skeet's own fake latency up to 200 ms on top of a 300 ms route);
  - loss of the bullet_impact / player_hurt packets;
  - server lag spikes.
  
  In each case shots that actually hit can be logged as misses and rotate the resolver away from the correct mode. A late hurt event finds no entry, so the hit-restore of 3.7 never runs.
- **Fix in our rebuild:** keep our own shot list keyed by cmd# and resolve by the ack of the shot's command. Time out only after `max(0.5, 2*latency + choke*ivl + 0.2)`, and treat a timeout as "unknown" (no mode change, no correction). If we keep skeet's tracker, raise or patch the 0.5 constant at 0x43472240 only for this compare (it is shared!). Instead, mark our entries `e.flags |= 0x20` before they time out, so the timeout path skips `shot_miss_analyze`'s state update. Note that `aim_miss` also checks 0x20.

### G2. The "skip proven-wrong mode" test is inverted: confirmed
- **Where:** `resolver_next_mode` 0x4337CCB1: `test byte [shot+0x1DC], 0x80; jnz skip`. 0x80 is set only by `build_desync_variants` (0x433FB658), i.e. "variants valid".
- **What goes wrong:** the variant ray test runs only on records **without** variants. Those records' variant matrices are still zero from the `memset` in record creation, so the ray never hits them. Net effect: the next mode is always `m + 1`. The documented "skip a mode that the missed ray would also have hit" never happens. (With variants present, the test is simply skipped.)
- **Trigger:** every resolver miss on side 1 / 2. The brute force wastes a shot on a mode that was already geometrically disproven, about 1/3 of the time.
- **Fix in our rebuild:** do the skip ourselves after `shot_miss_analyze` returns:
  - for side 1 / 2 and `rec.flags & 0x80`, ray-test `start + dir*range` against variant `{1,2,0}[(m+1) % 3]` of the shot's record copy (shot+0x750+0x3A0*v);
  - if it hits, write `bucket[side].mode = m + 2`;
  - also re-check `m + 2` and fall back to `m + 1` if both hit.

### G3. The sticky R+0xA1 gives non-choking records a stale side: confirmed
- **Where:** side 0 apply 0x43413DA2 writes `R+0xA1 = [esp+0x164]` (the old side). `record_fill` 0x433FD8D0 stores `rec+0x58 = R+0xA1`, `rec+0x59 = bucket[R+0xA1].mode`, `rec+0x5A = R+0xA0`.
- **What goes wrong:** a player who was faking earlier and now chokes <= 1 tick has records tagged side 1 / 2 / 3 with that bucket's mode, although no desync was applied (stock feet). Then:
  - a miss on those records advances a bucket that is not being applied;
  - the 0x40 tagging plus `lagcomp_restore` re-poses these honest records to a ±120 deg variant (`record_set_resolver_mode` accepts any side != 0 with 0x80);
  - the mismatch prediction (3.5) also runs on them.
- The layer match also runs for side 0 through the stale R+0xA1 (gate 0x434151A3) and writes that bucket.
- **Trigger:** an enemy uses fake lag + desync, then switches to no-choke (legit AA, or standing still with fakelag off). The first misses on him after the switch re-pose correct records into wrong ones.
- **Fix in our rebuild:**
  - when reading a record, treat it as side 0 if the record's own choke (`rec.sim_tick - prev.sim_tick <= 1` and `R+0xA3 <= 1`) says it was not choking;
  - never call `record_set_resolver_mode` for such records;
  - clear 0x40 instead.

### G4. Fire-time prediction tags are not undone on a non-lethal hit: confirmed
- **Where:** `rage_record_shot` 0x4341D7F5..0x4341D840 tags records 0x40 and advances the bucket. The hit path 0x43324A0E restores `bucket.mode = m` but leaves the 0x40 tags.
- **What goes wrong:** the prediction fires when `damage >= health` is predicted. The shot can hit but not kill: armour, limb instead of head, reduced penetration, health regen, or a server-side damage difference. Then the bucket is restored, but every tagged record (all records since the shot tick) is re-posed to `mode + 1` when restored, i.e. to the wrong mode, for up to the whole lag window (1 s).
- **Trigger:** a DT second shot or an AWP body shot on a player with armour, predicted lethal, that lands for less.
- **Fix in our rebuild:** on our hit confirmation for a shot with `e.flags & 0x40`, walk the ring and clear 0x40 on records with `side == e.side`, `mode == e.mode` and `sim_tick >= e.tick`. Alternatively, run the prediction only when `best.flags & 1` (safe point) is false **and** the hitbox is the head.

### G5. Retag always uses mode + 1, while the bucket may be m + 2 or a reset: confirmed
- **Where:** `lagcomp_restore` 0x4336C665 calls `record_set_resolver_mode(rec, rec.mode + 1)`. Our `ApplyResolverRetag` (rage_aimbot.cpp:312) copies this.
- **What goes wrong:** the bucket can move by 2 (`next_mode` side 3 rule with step = 2; a working G2 skip; freestanding or layer overwriting the bucket after the tag). Tagged records are then posed to a mode that differs from what new records use. Two consecutive misses also do not compound, because the record keeps its old mode byte, so it never gets to m + 2.
- **Fix in our rebuild:** retag to the bucket's **current** mode: `record_set_resolver_mode(rec, R[0x10 + 0x24*rec.side])`. Skip the retag when that equals `rec.mode`.

### G6. The layer match writes side-1/2 mode codes into the side-3 bucket: confirmed
- **Where:** 0x43416346 does `bucket[R+0xA1].mode = {2, 0, 1}[cand]` with R+0xA1 allowed to be 3 (gate 0x434151B4).
- **What goes wrong:** side 3 modes mean {0: feet toward the eye delta, 1: the opposite, 2: feet = eye}. The layer winner "feet = eye" (cand 1) stores 0, which on side 3 means ±maxd. "feet = eye + maxd" stores 2 = eye. The current update is right, because goal feet are written directly. The next on-shot update, the next records' variant choice (`record_set_resolver_mode` side 3) and any retag use the wrong pose.
- **Trigger:** a moving enemy whose update contains a shot (byte_43468D7C on), with a layer match in that update.
- **Fix in our rebuild:** when `rec.side == 3 && (rec.flags & 0x20)`, derive the pose from rec+0x28 (goal feet) rather than from rec+0x59. If we drive modes ourselves, map layer results for side 3 through the sign of `norm(eye - R+0x180)`.

### G7. Correction and per-player state never reset: confirmed
- **Where:** plist +0x0E is cleared only on an identity change (0x4337E5DC). `get_player_state` R is never reset (3.x / 4.3).
- **What goes wrong:**
  - A player who once tripped detection (or got a timeout-miss, G1) is resolved forever, including after he turns desync off. With side 0 this is harmless, but the round-start source can still force side 1/2 with a ±maxd pose.
  - Bucket modes, refs, R+0xA0 = 3 locks, R+0xB8 freestanding lockouts (keyed by round marker, which does reset) and R.flags 4 / 0x40 carry over across rounds, deaths, maps and **different players in the same slot**.
  - A new player in slot k starts on the previous occupant's brute-force state and jitter references.
- **Fix in our rebuild:** on `player_info` identity change, map change, and (optionally) round start:
  - zero R+0x00..0xF4 (keep the rings);
  - set R.flags &= ~0x44;
  - clear plist +0x0E.

  Write to R through `get_player_state` before skeet's frame update.

### G8. The jitter references assume a 180 deg phase pair and are absolute yaws: confirmed (logic), impact (?)
- **Where:** `rage_record_shot` 0x4341D6AB sets ref_other = ref_shot + 180. The jitter test 0x4340EA07 matches |eye - ref| < 15 before any delta logic.
- **What goes wrong:**
  - For jitter amplitudes far from 180 (±30, ±60, random jitter), ref_other never matches, and ref_shot captures any phase within 15 deg of the old shot yaw.
  - With "at targets" yaw, the base yaw rotates when we move. After a ~2*amp drift, the *other* phase sits within 15 deg of ref_shot and is labelled with the wrong side. Its bucket's mode is then applied to the wrong phase until the next shot rewrites the refs.
  - The delta rules (> 20 sets, < -20 clears, |d| > 165 toggles) also misclassify jitter between 15 and 20 deg (no change, so it keeps the stale phase). Random jitter whose consecutive deltas share a sign keeps the same side for both real phases.
- **Trigger:** enemy jitter ±25 at targets while we strafe around him, or jitter 0..40 random.
- **Fix in our rebuild:**
  - store refs relative to the at-targets base (yaw to us) instead of absolute;
  - require that the ref match agrees with the delta direction;
  - for |d| < 20 phases, fall back to a two-cluster classifier over the last N eye yaws (k-means of 2 on the yaw history).

### G9. Jitter tracking is frozen on on-shot and same-yaw updates: confirmed
- **Where:** 0x4340E8B2 (state & 4 sets prev = eye) and 0x4340E8EF (exact float equality).
- **What goes wrong:**
  - An update that contains the enemy's shot never moves the phase. With byte_43468D7C off, that update is still side 1 / 2 with the stale phase.
  - Two consecutive updates with the same transmitted yaw (choke of the same phase across 2 sends) keep the phase, correct by accident. A jitter that alternates every **two** sends looks like "no change" on half of the updates.
- **Fix in our rebuild:** track the phase from our own yaw history (newest vs the two previous different yaws), not from rec+0x2C, and update it on shot updates too.

### G10. The fake-pitch / round-start / detection references read a word that is never written: (?)
- **Where:** 0x4340D7FA reads `word R+0xA6 == 0` (gates the detection-time mode seed). The pitch fix 0x43411C3C uses `R+0xA6 % 11 == 10`. The only miss counter is the word at +0xA8 (`inc` at 0x43386CB7).
- If +0xA6 really has no writer (none found by displacement search), the detection seed always runs and the pitch fix "every 11th miss" never triggers. This looks like an off-by-2 against R+0xA8.
- **Fix in our rebuild:** if we want the pitch alternation, use `R+0xA8 % 11`. Otherwise ignore it.

### G11. The side-0 "mirror" writes the live animstate: confirmed
- **Where:** `resolver_next_mode` side 0 (0x4337CE6C..0x4337CEED): `animstate.goal_feet += 2*body_yaw_pose` on the **current** entity animstate, within 0.5 s of the last miss.
- **What goes wrong:** the write happens at shot-processing time, outside the anim update. It is overwritten by the next anim update and does not affect records already built. It mainly corrupts visuals / the next re-sim base. Two misses within 0.5 s double-mirror back.
- **Fix in our rebuild:** ignore it. Do not rely on side-0 brute force. For side 0 records, use variants only through safe point.

### G12. The mode byte wraps at 256: confirmed, low impact
- **Where:** `next_mode` returns `m + step` without `% 3`.
- After 255 steps on one bucket (long games, G1 timeouts, G7 carry-over) the sequence ...254 (2), 255 (0), 0 (0) repeats mode 0 once. Bucket 3's `m % 3 == 1` rule is unaffected.
- **Fix in our rebuild:** `% 3` when we write a bucket ourselves.

### G13. Miss counters never decay; the miss-time logic is dead: confirmed
- Apply m0's "misses[0] >= 2 / 2 s" branch is unreachable, because correction is always 1 there (0x43413D39). Counts are never reset, so nothing decays with time. The brute force is a pure cycle driven by the last mode.
- Only freestanding (2 misses per round, 5 s) and layer (5 s) have any time window.
- **Fix in our rebuild:**
  - weight modes by hits minus misses with exponential decay (half-life ~10 s);
  - on a hit, keep the mode for that phase;
  - after a timeout or round change, decay toward the freestanding / layer suggestion.

### G14. Freestanding mirrors its result into the other jitter bucket: confirmed (?)
- **Where:** 0x4341380F / 0x4341381C. Side 1 also writes bucket 2, side 2 also writes bucket 1, with the **same** mode.
- For a jitter whose phases desync to opposite sides (common: inverted body yaw per phase), one bucket is forced wrong until a miss separates them. Every freestanding refresh re-merges them.
- **Fix in our rebuild:** apply freestanding only to the current phase bucket, or write the mirrored mode (1 <-> 2) to the other bucket when the enemy uses jitter (|ref1 - ref2| > 20 deg).

### G15. The choke-length assumptions: partly confirmed (corrected 2026-10-20)
- Side selection uses `choked > 1 || R+0xA3 > 1`, where choked is the simtime tick delta (choked commands + 1). A desyncer choking 1 command per packet gets choked = 2 on every update, so he is **not** side 0. The earlier claim "1-tick choke = side 0" was wrong.
- Side 0 is reached by a desyncer only when two applied updates in a row have choked <= 1:
  - irregular choke patterns with 2+ unchoked commands between chokes (choke, send, send: choked 2, 1, 1 -> the 2nd single-tick update is side 0). Cost: on unchoked commands the server feet converge to the sent eye, so the desync is smaller on those records;
  - simtime not advancing or going back (tickbase shift / defensive): sim - oldsim <= 0 gives choked = 0. Cost: needs tickbase manipulation; the update also sets R.flags 0x200 and creates no new record when sim_tick <= newest (4.5), so mostly the work record is affected;
  - the simtime fix at 0x4340D0DF (sim = (R+0x1E0 - 1) * ivl, R+0x1E0 = an int from the 3-arg recv-proxy-style hook 0x43402A54, prop not identified) can lower sim and shrink choked.
  Those records get the stale R+0xA1 side (G3).
- **Fix in our rebuild:** compute the choke from the arrival ticks in the origin ring (R+0x254 deltas), and treat `R.flags & 0x200` updates as "same side as the previous record".
- Verified (2026-10-20): 0x4340D1CC..0x4340D236 computes `tick(x) = cvttss2si(x / ivl + 0.5)` for netvar 0x1599541F (m_flOldSimulationTime -> `[esp+0x150]`) and 0xD5FD2E2C (m_flSimulationTime -> `[esp+0x154]`), `ecx = sim - old`, `jns` else 0, `cmp ecx,16; cmovg [esp+0x3F0]` (= 16, 0x4340CCA6), stored at `[esp+0x158]`; no -1. Side check 0x43411C80: `cmp [esp+0x158],1; jg side` / `cmp byte R+0xA3,1; jbe side0`. R+0xA3 = (u8)choked at 0x43413A95, only on the apply path. Detection 0x4340D68E uses the same `cmp choked,1; jle reset`. On the client m_flOldSimulationTime is the previous received simtime (copied before the new data is applied), not sim - ivl, so N choked commands give choked = N + 1: N=0 -> 1 (side 0), N=1 -> 2, N=2 -> 3, N=14 -> 15 (all side 1/2/3). A lost / merged snapshot only makes choked larger.

### G16. Extrapolated records and stale side: (?)
- Extrapolation (0x43387BCE) copies the newest record and rebuilds variants, keeping `rec+0x58 / 0x59`. If the newest record carries a stale side (G3) or a 0x40 tag, the extrapolated record inherits it, and the shot entry's prediction / tagging runs against the extrapolated tick.
- **Fix in our rebuild:**
  - for extrapolated targets (`ws.flags 0x2000000`), skip the fire-time prediction: do not pass `best.flags & 4`, or clear it in our target_t copy before calling `rage_record_shot`;
  - re-derive the side from the newest real record.

### G17. Race between the miss tags and records being created: confirmed, low
- Miss tagging walks newest -> older, until the first 0x200 record. It only matches `rec.mode == m` (the shot's mode), so newer records that already carry the advanced mode are left alone.
- Records created between the shot and the miss event (impact latency) still have the old mode, so they are tagged and later retagged to m + 1. That is consistent.
- The race is with freestanding. Between the shot and the miss it can re-pose the same records to its own mode (clears 0x40, `|= 2`). They then no longer match the shot mode, so the miss does not tag them, and they keep the freestanding pose even though that side just missed.
- **Fix in our rebuild:** none needed beyond G5.

### Ranked summary

| rank | id | short |
|---|---|---|
| 1 | G1 | 0.5 s timeout = resolver miss (high ping / fake latency poisons brute force) |
| 2 | G2 | variant skip runs only when variants are invalid, so it never skips |
| 3 | G3 | sticky side tags non-choking records, which then get re-posed to fake desync |
| 4 | G4 | prediction 0x40 tags survive a non-lethal hit |
| 5 | G8 | 180-deg ref assumption, absolute refs, 15-20 deg dead zone |
| 6 | G7 | correction and R never reset (slot reuse, map change) |
| 7 | G5 | retag uses rec.mode + 1, not the bucket |
| 8 | G15 | 2+ unchoked commands in a row / simtime-back gives side 0 |
| 9 | G6 | layer writes side-1/2 codes into bucket 3 |
| 10 | G14 | freestanding mirrors into the other phase |
| 11 | G9 / G13 / G16 / G10 / G11 / G12 / G17 | smaller |
