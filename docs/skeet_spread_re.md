# Skeet hitchance spread tables (RE)

Dump base 0x43310000 (IDA, skeet.bin.i64).

## 1. Table layout and build

**Where / when.** `rage_createmove` 0x433500A1..0x433502C6 (edi = rage obj, `this` of the hitchance code is obj-8,
so obj+0xD14 = this+0xD1C and obj+0x1114 = this+0x111C):
```
433500A1 test byte [obj+170h], 10h ; jz skip          // hitchance enabled for this weapon cfg
433500AE cmp  [obj+1BCh], ws+0ACh  ; jz skip          // ws+0xAC = cmd->command_number: rebuilt once per new command
...      build both tables (128 entries each)
433502C0 obj+1BCh = ws+0ACh
```
So the tables are built **once per command (tick)**, from the real (unpredicted) ws of that tick, not per target and
not per point. Every target / point / quick-stop rescan of that tick reads the same tables.

**Layout.** Two arrays of **128 x {float x, float y}** (8 bytes, 0x400 bytes each), entry `i` from seed
`byte_4346FC50[i]` (the raw byte, no +1 here; the +1 happens inside spread_offset, see 2):

| table | address | inaccuracy (xmm1) | spread (xmm0) | recoil (xmm2) |
|---|---|---|---|---|
| now | this+0xD1C (obj+0xD14) | `ws+0xC4` (inaccuracy) | `ws+0xD0` | `ws+0x100` |
| stopped | this+0x111C (obj+0x1114) | `ws+0x160 - ws+0xD0` (cone - spread, **no clamp at 0**) | `ws+0xD0` | `ws+0x100` |

ecx = item id `ws+0xD8`, edx = weapon mode `ws+0xB0` for both.

**Shotgun branch** (`ws+0x124 == 4 && ws+0x19C (bullets) > 1`, 0x433500C0):
```
for i in 0..127:
    pellet = (i / 4) % bullets                        // pushed as arg 2, but spread_offset ignores it (see 2)
    now[i]     = spread_offset(id, mode, spread, inacc,          recoil, seed=order[i], pellet, bullets)
    stopped[i] = spread_offset(id, mode, spread, cone - spread,  recoil, seed=order[i], pellet, bullets)
```
**Normal branch** (0x433501FA):
```
for i in 0..127:
    now[i]     = 0x4339EF31(ws, order[i])   // = spread_offset(id, mode, ws+0xD0, ws+0xC4, ws+0x100, order[i], <junk>, ws+0x19C)
    stopped[i] = spread_offset(id, mode, ws+0xD0, ws+0x160 - ws+0xD0, ws+0x100, order[i], 0, 1)   // bullets forced 1
```
**All 128 entries are always filled**; the seed count only changes which entries are read:
- final hitchance (3): 64 seeds read entries `0, 2, 4, ..., 126` (stride 128/64 = 2), 32 seeds read `0, 4, ..., 124`
  (stride 4);
- the scan estimate in `rage_scan_record` (0x4335FAEF / 0x433600F9): 32 samples, stride 0x20 bytes = entries
  `0, 4, ..., 124`, **from the stopped table** (this+0x111C).

`byte_4346FC50` (128 distinct seeds out of 0..137):
```
2,3,4,10,13,15,27,29,37,38,41,46,47,49,50,52,56,57,58,62,66,68,70,72,76,83,87,97,108,109,110,111,
113,121,122,125,135,1,5,6,8,17,25,26,28,31,32,36,39,44,51,61,67,71,74,77,78,79,80,81,84,89,90,91,
92,96,98,101,102,104,107,114,115,119,9,11,16,19,20,22,30,48,54,59,60,65,69,73,75,82,85,86,88,94,
99,103,105,112,116,117,118,124,0,7,12,14,18,21,23,24,33,34,35,40,42,43,45,53,55,63,64,93,95,100,
106,120,133,137
```
(4 sorted runs of 37 / 37 / 28 / 26, not 4 x 32.) Seeds above 127 index the 256-entry base tables, so they are valid.

**Shotguns.** No per-pellet table entry: with `weapon_accuracy_shotgun_spread_patterns`-style cvar on (?) every entry is
the **average offset of all pellets** for that seed (see 2). With the cvar off they use the plain table path.

For the rebuild:
```cpp
struct SpreadXY { float x, y; };
SpreadXY now_tbl[128], stopped_tbl[128];   // rebuild when cmd->command_number changes (and hitchance is on)
for (int i = 0; i < 128; ++i) {
    const int seed = seed_order[i];                         // u8 at 0x4346FC50, no +1 here
    const bool sg = ws->weapon_type == 4 && ws->bullets > 1;
    now_tbl[i]     = SpreadOffset(ws->item_id, ws->weapon_mode, ws->spread, ws->inaccuracy, ws->recoil_index,
                                  seed, ws->bullets);
    stopped_tbl[i] = SpreadOffset(ws->item_id, ws->weapon_mode, ws->spread, ws->cone - ws->spread, ws->recoil_index,
                                  seed, sg ? ws->bullets : 1);
}
// final hitchance: n = 64 or 32, entry k uses tbl[k * (128 / n)]
// scan estimate:   32 samples, stopped_tbl[k * 4]
```

## 2. spread_offset 0x433ADB4F

Signature: `ecx` = item id, `edx` = weapon mode, `xmm0` = spread, `xmm1` = inaccuracy, `xmm2` = recoil index;
stack `arg0` = seed (0..255), `arg4` = pellet index (**never read**), `arg8` = bullets; returns x in xmm0, y in xmm1;
`retn 0Ch`.

```
433ADB88 inacc = minss(1.0, xmm1)                 // min(1, inaccuracy); NO lower clamp, spread is not clamped
433ADB58 cv = dword_43468520 ^ 0x394BFF56; follow ->+0x1C parent; int value 0  <=>  [cv+0x30] == cv
433ADB9A if cv.int == 0                          -> rec = g_spread_tbl_a[seed]   (0x43478C60)
433ADBA3 elif !g_shotgun_cb (0x43467DDC) || bullets <= 1 -> rec = g_spread_tbl_b[seed]   (0x43478C64)
         else shotgun pattern path (below)
table path (433ADD65):
    rec = tbl + seed*24            // {cos t0, sin t0, cos t1, sin t1, r0, r1}
    a = curve(id, mode, recoil, rec.r0) * inacc
    b = curve(id, mode, recoil, rec.r1) * spread
    x = b*rec.cos_t1 + a*rec.cos_t0
    y = b*rec.sin_t1 + a*rec.sin_t0
shotgun pattern path (433ADBBC):
    RandomSeed(seed + 1)
    base = (int)recoil * bullets                  // cvttss2si (truncate) of the recoil index
    sx = sy = 0
    for k in 0..bullets-1:
        r0 = RandomFloat(0, 1); t0 = RandomFloat(0, 2pi)          // 2pi = 0x40C90FDB
        g_shotgun_cb(id, mode, base + k, &t1, &r1)                // game fn ptr; out1 = angle, out2 = radius
        a = curve(r0) * inacc;  b = curve(r1) * spread
        sx += b*cos t1 + a*cos t0;  sy += b*sin t1 + a*sin t0
    x = sx * (1.0f / bullets); y = sy * (1.0f / bullets)
```
`sin` / `cos` are the CRT imports 0x7750C6D0 / 0x7750A770 (float versions, called with xmm0).

**Base tables** (`init_spread_seed_tables` 0x43402E74, now re-defined as code in the IDB): 256 records each, record
`k-1` from `RandomSeed(k)`, k = 1..256 (so `tbl[seed]` == `RandomSeed(seed + 1)`):
```
A (0x43478C60): r0 = RF(0,1); t0 = RF(0,2pi); r1 = RF(0,1); t1 = RF(0,2pi)
B (0x43478C64): r0 = RF(0,1); t0 = RF(0,2pi); t1 = RF(0,2pi); r1 = RF(0,1)      // t1 before r1
record = { cos t0, sin t0, cos t1, sin t1, r0, r1 }   (RF results stored through fstp as float)
```
**The cvar.** Its name string is encrypted, but all 3 readers (0x433ADB58, 0x433580B3, 0x43389AC6) use it only together
with `g_shotgun_cb` and `bullets > 1`, so it is `weapon_accuracy_shotgun_spread_patterns` (?, default 1). Consequence:
on a default server **every single-bullet weapon uses table B (r0, t0, t1, r1)**, table A only when the cvar is 0.

**Curves** (`spread_curve_density` 0x433C0041; ecx = id, edx = mode, xmm0 = recoil, xmm1 = r; applied to r0 and r1):
```
if id == 64 (revolver):  return mode == 1 ? 1 - r*r : r
if id == 28 (negev) && recoil < 3.0f:
    j = 3; do { --j; r *= r; } while ((float)j > recoil);  return 1 - r     // same as for(j=3;j>recoil;--j) r*=r
return r
```
No other item ids. No `weapon_accuracy_nospread` / `weapon_recoil_scale` access in here (nospread is the ws.flags 0x4000
early-out in the final hitchance, see 3).

For the rebuild:
```cpp
float Curve(int id, int mode, float recoil, float r) {
    if (id == 64) return mode == 1 ? 1.f - r * r : r;
    if (id == 28 && recoil < 3.f) { for (int j = 3; (float)j > recoil; --j) r *= r; return 1.f - r; }  // equal count
    return r;
}
SpreadXY SpreadOffset(int id, int mode, float spread, float inacc, float recoil, int seed, int bullets) {
    inacc = std::min(1.f, inacc);
    const bool patterns = cv_shotgun_patterns->GetInt() != 0;
    if (patterns && g_shotgun_cb && bullets > 1) {
        RandomSeed(seed + 1);
        const int base = (int)recoil * bullets;
        float sx = 0, sy = 0;
        for (int k = 0; k < bullets; ++k) {
            const float r0 = RandomFloat(0, 1), t0 = RandomFloat(0, 2 * pi);
            float t1 = 0, r1 = 0; g_shotgun_cb(id, mode, base + k, &t1, &r1);
            const float a = Curve(id, mode, recoil, r0) * inacc, b = Curve(id, mode, recoil, r1) * spread;
            sx += b * cosf(t1) + a * cosf(t0); sy += b * sinf(t1) + a * sinf(t0);
        }
        const float inv = 1.f / bullets; return { sx * inv, sy * inv };
    }
    RandomSeed(seed + 1);
    const float r0 = RandomFloat(0, 1), t0 = RandomFloat(0, 2 * pi);
    float r1, t1;
    if (patterns) { t1 = RandomFloat(0, 2 * pi); r1 = RandomFloat(0, 1); }   // table B
    else          { r1 = RandomFloat(0, 1); t1 = RandomFloat(0, 2 * pi); }   // table A
    const float a = Curve(id, mode, recoil, r0) * inacc, b = Curve(id, mode, recoil, r1) * spread;
    return { b * cosf(t1) + a * cosf(t0), b * sinf(t1) + a * sinf(t0) };
}
```
(Caching 256 records per variant like skeet does gives the same numbers; `g_shotgun_cb` is the game's shotgun spread
pattern function, the pointer skeet keeps in 0x43467DDC.)

## 3. Hitchance evaluation in rage_final_hitchance 0x4341B4C2

It is not a function in the IDB (Hex-Rays fails). I read it from the linear disassembly, and the instructions are now
defined. `__thiscall`, ecx = this (= rage obj - 8). Args: `ws`, `target` (the point / candidate struct; it embeds the
record at +0xF0) and `float* out`. `retn 0Ch`, returns bool. Target fields used:
- +0x4 entity index, +0x8 health, +0xC aim point;
- +0x28 point damage (int), +0x2C hitbox, +0x30 hitgroup, +0x34 flags (bit 1 = needs safe point);
- +0xD0 min damage, +0xD4 required hitchance (fraction);
- +0x14C record flags (0x80 = has the 3 desync sets), +0x340 record bones, +0x6E0 desync sets (stride 0x3A0).

### 3.1 Early outs
```
4341B4DA if (ws.flags & 0x4000)  { *out = 1.0f; return 1; }      // nospread / always-accurate state
4341B4F2 ent = entlist->GetClientEntity(target+4); if !ent return 0  (*out untouched)
```

### 3.2 Basis (4341B528)
The basis comes from the **eye `ws+0xDC` to the aim point `target+0xC`**. It does not use view angles, aim punch or recoil:
```
d   = point - eye;  fwd = d * (1 / (|d| + FLT_EPSILON))                     // eps 1.1920929e-7 (0x43472108)
if fwd.x == 0 && fwd.y == 0:  right = (0, -1, 0); up = (-fwd.z, 0, 0)
else: right = normalize_eps(fwd.y, -fwd.x, 0)                                // = cross(fwd, (0,0,1))
      up    = normalize_eps(cross(right, fwd))
```
This equals `AngleVectors(VectorAngles(point - eye))` up to float rounding (roll 0).

### 3.3 Teammate-in-cone block (4341B7A5, skipped when this+0x178 & 8)
The block runs unless `mp_teammates_are_enemies != 0`. It is also skipped when
(`mp_friendlyfire == 0 || ff_damage_reduction_bullets <= 0`) and `ff_damage_bullet_penetration > 0`. Otherwise:
```
c = min(1, ws+0xC4) + ws+0xD0                              // edge of the cone
for (x, y) in {(c,0), (0,c), (-c,0), (0,-c)}:
    dir = normalize_eps(fwd + right*x + up*y)
    fire-bullet sim 0x43364CEC(eye, dir, filter(team ws+0x1D0), fbd)
    if (fraction < 1 || startsolid || allsolid) && hit entity is a player with team == ws+0x1D0:
        *out = 0; return 0
```

### 3.4 Seed count (4341BBC7)
```
n = 64
if (this+0x178 & 8) || (this+0x1AC bitmap has bit (target.index & 0x3F)): n = 32     // = obj+0x170 / obj+0x1A4
stride = 128 / n                                           // 2 or 4
tbl = (this+0x178 & 8) ? this+0x111C (stopped) : this+0xD1C (now)      // 4341C661
```
Flag 8 is the quick-stop "Early" rescan (stopped table + 32 seeds). The player bit is a per-player "fast hitchance"
mask (?).

### 3.5 Mode select: trace vs safe (4341BB96)
```
safe = (target+0x34 & 1) && (target+0x14C & 0x80) && studio_hitbox(target+0x2C).radius (+0x30) > 0
sets = safe ? 3 : 1
budget = sets*n - (int)rintf(sets*n * hc) + 2            // cvtss2si (round to nearest), hc = target+0xD4
```
- **safe == 0 (the normal case)**: the record is applied to the real player (0x4331E453 copies target+0xF0, 0x10A0
  bytes; 0x4336630D restores it at the end). Every seed is a **real engine bullet trace** (full fire-bullet simulation).
- **safe == 1**: 19 hitbox entries (0x90 each) are built from each of the 3 desync sets (+0x6E0). The seeds are tested
  against those 3 sets.

Damage gates, safe mode only (4341BC6D):
```
if item == 31 (taser): dmg_scale = 1.0; min_mult = 0
else:
  dmg_scale = scale_damage_mult(player, target.hitgroup, ...)            // ctx+0x30
  base  = (float)target.dmg / g_hitgroup_mult[hg & 15]                  // {1,4,1,1.25,1,1,0.75,0.75,1,...}
  shots = dmg > 0 ? max(1, (health - 1 + dmg) / dmg) : INT_MAX           // ceil(hp / dmg)
  min_mult = g_hitgroup_mult[hg]
  for m in {0.75, 1, 1.25, 4}:                                           // xmmword_434709D0
      d = (int)(m * base); s = d > 0 ? max(1, (health - 1 + d) / d) : INT_MAX
      if s <= shots: min_mult = m; break                                 // ctx+0x34
```
So the safe mode accepts any hitgroup that kills in the same number of shots as the aimed point.

### 3.6 Per-seed job (sub_433DF8A0)
The job runs for k = 0..n-1, on the thread pool when byte_434683FC is set, otherwise serially.
```
(x, y) = tbl[k * stride]
dir = fwd + right*x + up*y;  dir *= 1 / (|dir| + FLT_EPSILON)            // order: (x*right + fwd) + y*up
t = dot(point - eye, dir)
miss_dist = (t < 0 || t > range + 40) ? FLT_MAX : |point - (eye + dir*t)|   // range = weapon range (fbd+0x14)
hits = 0
if miss_dist < 60.0:
  if !safe:
     dmg = fire_bullet_sim 0x43364CEC(shooter, eye, dir, filter{target entity, 8192}, fbd(automatic penetration cfg))
           // FireBullets clone: range falloff (pow), penetration. It returns the int damage only when the bullet
           // ends in an enemy player on hitgroup 1..8, else 0
     hits = (dmg > 0 && dmg * fbd+0x24 >= target.min_damage) ? 1 : 0     // fbd+0x24 = weapon info dword +0xFC (bullets?) (?)
  else:
     for each of the 3 desync sets:
        if point hitgroup == HEAD:
            hit = the ray hits that set's head capsule (0x4339FA8E) at fraction f_head,
                  and no stomach/chest capsule (group 2/3, radius > 0) of the set is hit at fraction < f_head
        else:
            hit = the ray (eye, eye + dir*range) hits ANY capsule (radius > 0) of the set with
                  g_hitgroup_mult[group] >= min_mult            (0x433E73A4; no closest-hit ordering)
        hits += hit
     if hits: hits = (autowall(eye -> eye + dir*t) > 0 && (int)(dmg_scale * fbd.dmg) >= target.min_damage) ? hits : 0
counter += (sets << 16) | hits          // atomic; lo word = hits, hi word = samples (1 or 3 per seed)
if (hi - lo) > budget: set abort, the remaining jobs return at once
```
There is **no head rank rule and no first-hit hitbox rule here**. In normal mode the game trace decides, in safe mode
the "any capsule of a good group" rule above. The head rank rule exists only in the scan estimate (3.8).

### 3.7 Result (4341C7ED)
```
misses = hi - lo
ratio = (misses >= budget || aborted) ? 0 : lo / hi          // hi = sets*n when not aborted
*out = ratio
if ratio >= hc: return 1
if !(this+0x178 & 8): this+0x178 |= 0x40                     // "hitchance failed", except in a narrow
                                                             // on-ground / can-fire / settled-inaccuracy case
return 0
```
The threshold is plain `hits / samples >= target+0xD4`. The budget only cuts short cases that fail anyway (it reports 0
instead of the partial ratio). I found **no "flags 0x20 = compare at half" rule** in this function. The only threshold
is target+0xD4; the DT hit chance swap happens upstream, where target+0xD4 is filled. Safe-point samples give partial
credit (0..3 per seed).

### 3.8 The scan estimate (rage_scan_record, 0x4335FAEF safe / 0x433600F9 normal), for comparison
- 32 samples from the **stopped table** `this+0x111C`, entries 0, 4, ..., 124. Same basis, ray length `range`.
- Hitboxes are tested in `g_hc_hitbox_order` {0,2,3,4,6,15,16,17,18,7,8,9,10,11,12}.
- Rank table `dword_43474970` by group: generic 5, head 0, chest 2, stomach 1, arms 4, legs 6, neck 3. The loop breaks
  when rank(group) > limit. On a closer hit, a non-head hitbox stops the loop; a head sets limit = 2.
- A sample is accepted if `bullets > 1 || best.group == point.group || mult[best.group] >= need_mult`.
- `target+0x38 = hits * 0.03125`.

This estimate only scores points (flag 0x200000 when >= target+0xD4). The shot is gated by 3.1-3.7.

For the rebuild:
```cpp
// returns pass; out = ratio
bool FinalHitchance(bool early_flag, bool fast_player, bool safe, float hc /* target+0xD4 */, ...) {
    if (ws->flags & 0x4000) { out = 1.f; return true; }
    Vec fwd = point - eye; fwd *= 1.f / (fwd.Length() + FLT_EPSILON);
    Vec right, up;   // right = norm_eps(fwd.y, -fwd.x, 0), up = norm_eps(cross(right, fwd)); degenerate case as 3.2
    if (!early_flag && team_block_enabled && TeammateOnConeEdge(fwd, right, up)) { out = 0; return false; }
    const int n = (early_flag || fast_player) ? 32 : 64, stride = 128 / n;
    const SpreadXY* tbl = early_flag ? stopped_tbl : now_tbl;
    const int sets = safe ? 3 : 1, total = sets * n;
    const int budget = total - (int)std::nearbyint(total * hc) + 2;
    int hits = 0, samples = 0;
    for (int k = 0; k < n; ++k) {
        Vec dir = fwd + right * tbl[k * stride].x + up * tbl[k * stride].y;
        dir *= 1.f / (dir.Length() + FLT_EPSILON);
        const float t = Dot(point - eye, dir);
        const float miss = (t < 0.f || t > range + 40.f) ? FLT_MAX : (point - (eye + dir * t)).Length();
        int h = 0;
        if (miss < 60.f)
            h = safe ? SafeSets(dir, t)                                    // 0..3, rules in 3.6
                     : (FireBulletDamage(eye, dir) * bullets_field >= min_damage ? 1 : 0);  // record applied to player
        hits += h; samples += sets;
        if (samples - hits > budget) break;
    }
    const float ratio = (samples - hits >= budget) ? 0.f : float(hits) / samples;
    out = ratio; return ratio >= hc;
}
```

## 4. Differences vs our rage_aimbot.cpp

Ranked by how much they move the hit ratio. Line numbers are from `skeet/rage_aimbot.cpp` as read.

1. **RandomFloat order (BuildSpread, l.163-175).** We draw `r0, t0, r1, t1` (table A). Skeet uses table A only when the
   shotgun-pattern cvar is 0. On a default server (cvar 1) every single-bullet gun uses **table B: `r0, t0, t1, r1`**.
   All our offsets (except r0 / t0) are wrong on normal servers.
   Change: read `weapon_accuracy_shotgun_spread_patterns` (?) and swap: `t1 = RF(0,2pi); r1 = RF(0,1)` when it is non-zero.
2. **Evaluation method (Hitchance / FirstGroup, l.178-209).** Our method: first-hit hitbox group over all boxes, then
   the `need_mult` rule. Skeet's shot gate (rage_final_hitchance) works differently: per seed it rejects rays passing
   >= 60 units from the aim point, then runs a **full fire-bullet trace with penetration** against the player (record
   applied). The seed counts when `damage * fbd+0x24 >= min_damage`.
   Our rule is the scan estimate (3.8) without its ordering.
   Change: for the gate, use our autowall / fire-bullet path per seed (the 60u precheck and the damage >= min damage
   test). Keep the hitbox method only as the point-scoring estimate.
3. **Seed count and stride (hitchance_rays = 32, `order[i*4]`).** Skeet's gate uses **64 seeds, entries 0, 2, ...,
   126**. It uses 32 seeds (entries 0, 4, ..., 124, which is what we do) only for the Early quick-stop rescan
   (`obj+0x170 & 8`) or when the player's bit is set in `obj+0x1A4`.
   Change: build all 128 entries and read `tbl[k * 128/n]` with n = 64 normally and n = 32 in the Early rescan.
   (`RandomSeed(order[i] + 1)` per entry is correct.)
4. **Table choice per use.** Skeet's gate reads the **now** table (`ws+0xC4`), and the stopped table only with flag 8.
   Its scan estimate (target+0x38, point scoring) reads the **stopped** table. Our gate already uses `spread` and our
   quick stop uses `spread_stopped`, so the gate matches.
   Change: if we keep a scan estimate for scoring, feed it `spread_stopped`.
5. **Safe point (Hitchance with set_count > 1, l.204-206).** Ours: a ray counts once if the record's first group passes
   and every variant connects with anything. Skeet's safe mode applies only when the point needs safe point, the record
   has the 3 sets and the hitbox is a capsule. It then tests **only the 3 desync sets** (not the record), with
   **partial credit**: hits += sets hit, total = 3*n.
   - Head points: the head capsule is hit and no stomach / chest capsule is closer.
   - Other points: any capsule with `mult[group] >= min_mult` is hit. `min_mult` is the smallest of {0.75, 1, 1.25, 4}
     that kills in the same number of shots as the point (3.5); taser 0.
   - Then an autowall to the projected point must do `>= min_damage`.

   Change: implement 3.5 / 3.6 for need_safe points.
6. **need_mult rule (l.195).** `min_damage / (point_damage / mult)` exists only in the scan estimate. The gate has no
   multiplier rule in normal mode (damage from the trace instead), and in safe mode it uses the shots-to-kill min_mult.
   The scan rule also accepts any hit when `bullets > 1`, which we lack.
   Change: add `ws->bullets > 1 ||` to the estimate's accept test; use the shots-to-kill rule for safe.
7. **Shotguns.** With the pattern cvar on and bullets > 1, skeet's entry is the **average of all pellets**:
   `RandomSeed(seed+1)`, per pellet `r0, t0` from RF, `(t1, r1)` from the game's pattern callback with
   `idx = (int)recoil * bullets + k`, then sum / bullets. We use the single-bullet formula.
   Change: port the pattern path (2).
8. **Head rank / hitbox order (scan estimate only).** Skeet tests the 15 hitboxes in `{0,2,3,4,6,15,16,17,18,7,8,9,10,11,12}`
   with the rank break (after a head hit only stomach / chest can win). Ours takes the closest of all 19 boxes.
   Change: only matters if we mirror the estimate; then add the order + rank table {5,0,2,1,4,4,6,6,3,...}.
9. **Teammate-in-cone block.** It is missing. Skeet traces 4 rays at the cone edge
   (`min(1, inacc) + spread` along ±right / ±up) and fails with hc 0 if one ends in a teammate. The cvar rules are in
   3.3; the block is skipped in the Early rescan.
10. **Nospread early-out.** It is missing: `ws.flags & 0x4000` -> ratio 1.0, pass.
11. **Ray length.** We use 8192. Skeet uses the weapon range (fbd+0x14) for the ray / capsule tests, with t <= range + 40
    for the precheck.
12. **Stopped inaccuracy clamp (StoppedInaccuracy, l.161).** We use `max(0, cone - spread)`; skeet has no lower clamp.
    Both then apply `min(1, x)` (ours in BuildSpread, skeet inside spread_offset). Negligible unless cone < spread.
13. **Normalisation / epsilon.** Skeet normalises with `1 / (len + FLT_EPSILON)` and builds the basis directly
    (`right = norm(f.y, -f.x, 0)`, `up = norm(cross(right, f))`). Ours goes through AngleVectors(VectorAngles()).
    Same within float error.
14. **Threshold.** Same (`ratio >= required`, a fraction). Skeet's early-abort budget
    `total - round(total*hc) + 2` only changes the reported ratio (to 0) for already-failing points. No "half" flag
    was found in the gate.

Already matching: the curves (revolver mode 1 `1 - r^2`, negev `recoil < 3` squaring loop), `min(1, inaccuracy)`, the
`x / y` combination `b*cos t1 + a*cos t0`, `RandomSeed(seed + 1)`, the 32-seed stride-4 set for the Early rescan, and
building the tables once per tick from the unpredicted ws.
