# skeet ragebot: remaining RE and modding map

Companion to `skeet_ragebot_re.md` (algorithms), `skeet_antiaim_re.md` and
`skeet_prediction_re.md` (the createmove ctx, called `ws` here). This file adds:
- the remaining RE;
- a modding map for madrillasense: hook points, struct layouts, menu values;
- recipes for common changes.

How it was done:
- Static only: IDA on a private idalib copy (`scratchpad/rage2/db`), plus pefile and capstone on the
  local CS:GO `client.dll`, `engine.dll` and `server.dll` for RTTI and ConVar names.
- Scripts are in `scratchpad/rage2`: `run.py`, `rehelp.py`, `dec.py`, `asmdump.py`. ConVar
  resolution is in `rage2/cv` (`ctxrows.py`, `cvmap.py`, `cvmap2.py`, `rtti.py`).
- New names and comments were added to the shared IDA database.
- "(?)" marks what is still a guess. "(by behaviour)" means the name comes from what the code does,
  not from a string.

## 0. Conventions and corrections to the old notes

### The ragebot object

`obj` is the allocation itself: 0x3464 bytes, built by `ragebot_ctor` 0x434803BC. Its interface
vtables:

| at | vtable | notes |
|---|---|---|
| `obj+0x00` | `0x4346F95C` | slot 5 `0x4340BCDA` = reset (clears the bitsets and the target list) |
| `obj+0x08` | `0x43472A00` | `rage_createmove` is slot 4; slot 1 is a stub (`retn 0Ch`) |
| `obj+0x10` | `0x43472C54` | slot 0 `0x4337F589` = paint; it calls `rage_visualize_paint` 0x433D12F7 with `ecx = obj` |
| `obj+0x18` | `0x43472480` | |

- `rage = obj + 8` is the `this` of `rage_createmove`.
- The old notes write `rage+X`, which is `obj+8+X`. This file always uses `obj+X`.

### Menu values ("cfg vars")

- Layout: `{+0 link, +4 link, +8 hash, +0xC u16 size, +0xE u8 type, +0x10 value}`.
- Constructors:
  - `0x43482470` int (slider / combo / multiselect; args `hash, default`);
  - `0x43385AE4` checkbox or combo (header written inline);
  - `0x434823C3` color (`hash, RGBA`);
  - `0x434903D1` hotkey (0x28 bytes; key state at `+0x10`, mode at `+0x24`, tested with
    `off_434721C4[mode](var+0x10)`).
- The menu builder binds widgets to vars by hash (`mov ecx, hash; call 0x433E7F74`). The rage tab
  builder is at 0x43486xxx..0x43487F80.
- The dump already holds the hash at `var+8`. Names here come from the builder order plus behaviour;
  the label strings themselves are hashed.

### Other conventions and corrections

- **Target struct.** "rec+0x14C" / "rec+0x6E0" in the old notes are target offsets. The target
  embeds a lag-record copy at `+0xF0`, so target `+0x14C` = record `+0x5C` and target `+0x6E0` =
  record `+0x5F0`.
- **Lag-record ring in `R`:**
  - `R+0x5D4` = head index;
  - `R+0x5D8` = count;
  - `R+0x5DC` = `record*[32]`;
  - newest record = `ptr[(head + i) & 31]`.
- **`sub_43367633` is `fminf_nan` and `sub_4332FC35` is `fmaxf_nan`.** Both are `xmm0, xmm1 -> xmm0`,
  and a NaN operand returns the other operand. They are not latency helpers.
- **CRC range** `0x4331E000..0x43423B12`. All ragebot code is inside it. Every vtable, global and
  heap object listed here is outside it.
- **Convar pointer globals** (`dword_434xxxxx ^ key`, walk `+0x1C` to the parent, then `+0x2C`
  float `^ this` or `+0x30` int `^ this`).
  - They are filled at startup by the VM; the dump holds a placeholder.
  - The names were recovered from the recorded VM contexts in `madrillasense/skeet/Binary/ctx.h`.
    Each write at VM rip `0x4354A152` gives `(rax = &global, rcx = ConVar*)`.
  - The ConVar addresses were matched against `ConVar::ConVar` call sites in the local binaries:
    - `client.dll` loaded at `0x281E0000`, 58 of 75 matched, including all used here;
    - `engine.dll` at `0x5ECA0000`;
    - `server.dll` at `0x52090000` (local listen server).

  Table in §2.3.
- **Netvar globals** (`*(base + (g ^ *slot ^ k))`) are filled by `netvar_init_record` 0x4348F24A.
  - It reads records `{class_hash, prop_hash, &g, &slot}` from the VM blob.
  - It finds the ClientClass whose network name matches `class_hash` (0x433412C1), then searches
    its RecvTable recursively for `prop_hash` (0x43381D8D, RecvProp stride 60, offset at `+0x2C`).
  - Hash (0x43359C70): `fnv1a32(name) ^ 0x92CA5DF1`.
  - Hashing every string in `client.dll` resolves all 231 recorded netvars. The list is in
    `rage2/cv/netvars.json` (`global -> class, prop, slot`). Examples:
    - `0x434671E4` = `CWeaponCSBase::m_fAccuracyPenalty`;
    - `0x4346A518` = `m_iTeamNum`;
    - `0x43468BA0` = `m_iItemDefinitionIndex`;
    - `0x434684E4` = `m_lifeState`;
    - `0x43468430` = `m_bIsPlayerGhost`;
    - `0x4346A610` = `m_bGunGameImmunity`.
  - The same scheme does not match the menu label hashes. Those are not FNV of the labels.

## 1. Remaining RE

### 1.1 `rage_final_hitchance` 0x4341B4C2

```
bool __thiscall rage_final_hitchance(obj_t* obj /*ecx*/, ws_t* ws, target_t* t, float* out_hc);  // retn 0Ch
prologue 55 8B EC 83 E4 F0 81 EC 98 72 00 00   (CRC range)
```

Called from the fire loop for each sorted target, best first, when `obj+0x178 & 0x10` (hitchance
on). If it fails and `ws->flags & 0x400`, the loop retries the target's alternatives before moving
on: `t+0x0C = t+0x44` if flag 8, then `t+0x0C = t+0x7C` if flag 0x10. A revolver with
`ws->flags & 0x40` takes the first target with hitchance 1.0.

1. If `ws->flags & 0x4000` (`weapon_accuracy_nospread`): `*out_hc = 1`, return true.
2. `ent = entlist->GetClientEntity(t->index)`; if it is null, return false.
3. Build the basis `fwd / right / up` from `ws->eye` to `t->best.pos`.
4. **Teammate-in-the-way check.**
   - Skipped when `obj+0x178 & 8`.
   - Otherwise it runs when:
     `(mp_friendlyfire && ff_damage_reduction_bullets > 0) || !(ff_damage_bullet_penetration > 0)`,
     and `mp_teammates_are_enemies == 0`.

     That is: bullets would hurt a teammate, or a teammate would stop the bullet.
   - It traces 4 rays at the spread edge, `(±1, 0)` and `(0, ±1)` scaled by `(spread + x)`.
   - If a ray hits an entity whose `m_iTeamNum` (netvar key `0x8B5586F6`) equals `ws+0x1D0` (local
     team), it sets `*out_hc = 0` and returns false.
5. **Hitbox sets**:
   - the 19 current hitboxes (144 B each);
   - plus the 3 desync variants from `t+0x6E0` (stride 928) when the point needs safe point
     (`t+0x34 & 1`), the record has `flags & 0x80`, and the hitbox radius is > 0.
6. **Seeds**: 64, or 32 when `obj+0x178 & 8` or the player's bit is set in the bitset at
   `obj+0x1AC`.
   - The early-out allows `seeds*(2*safe+1) - (int)(seeds*(2*safe+1)*t->cfg.hitchance) + 2` misses.
   - The work is 64 jobs of `0x433DF8A0`, multithreaded when `byte_434683FC` is set.
   - Result: `hits | total << 16`.
7. `*out_hc = hits / total`. If `t->cfg.hitchance <= *out_hc`, return true.
8. **On failure.** If `obj+0x178 & 8`, return false. Otherwise the accuracy-boost body fallback
   applies when all of these hold:
   - `ws->flags & 0x40000` (on ground: FL_ONGROUND << 18) and `t->best.hitgroup == 1` (head) and
     `ws->flags & 0x400`;
   - the player is slow: `|ws->velocity.xy| < weapon->GetMaxSpeed() * 0.34` (the ratio is lerped
     up to 0.95). GetMaxSpeed is C_WeaponCSBase slot 442; it uses the alt value when zoomed;
   - inaccuracy has settled: `0 <= ws->inaccuracy_pre (+0x108) - ws->inaccuracy (+0xC4) < 1e-4`;
   - `(int)(t->best.damage * 0.3125 + 0.5) >= t->cfg.min_damage`. 0.3125 = 1.25 / 4, the head
     damage converted to stomach damage.

   When it applies: `get_player_state(t->index)+0xF8 = 3`, so the next 3 target builds for that
   player prefer body. In every failure case `obj+0x178 |= 0x40` ("hitchance failed this tick"),
   which makes quick stop wait for minimum inaccuracy. Return false.

### 1.2 Dynamic multipoint scale (`rage_scan_record` 0x4335E4D4 / 0x4335EB02)

Configured cap:
```
v = obj+0xCC (Multi-point scale slider, 24 = "Auto")
t->cfg.mp_scale = (v == 24) ? 1.0 : fminf(0.9, v*0.01 - 0.01)
```

Per hitbox: `C` = center (or the centroid of the points), `E` = `ws->eye`, `D = |C-E|`,
`dir = (C-E)/D`, `s = obj+0x2C * 0.01` (the hit-chance slider), and:
```
thr = ws->cone (+0x160) * D * s * s
Q   = C + dir * 60
for each candidate P:
    dist = dist_point_segment(P, E, Q, &t, &closest)    // 0x4338590E
    if dist - thr <= 0: drop P                          // already inside the spread circle
    else:
        k     = sqrt((dist - thr)^2 + (t - D)^2) / |P - C|
        scale = clamp(fminf(k, t->cfg.mp_scale), 0.25, 0.9)
        P     = C + (P - C) * scale;  P.scale = scale
```
- No-spread weapon (`obj+0x178 & 4`): `P = C + (P - C) * t->cfg.mp_scale`.
- Helper signatures:
  - `float __fastcall dist_point_segment(const vec3* p, const vec3* a, const vec3* b, float* t_out, vec3* closest_out)`, retn 0Ch;
  - `vec_dir_normalized` 0x4337EC37: `ecx = {a, b}`, returns `normalize(b - a)` in `xmm0..2`.

### 1.3 Min damage

Configured value:
- `v = obj+0x68` (Minimum damage);
- if Minimum damage override (`obj+0x7C`) is on and its hotkey (`obj+0x80` var, state `obj+0x90`)
  is active, `v = obj+0xB8` and `t->cfg.override_active = 1`.

`h` = target health (entity vfunc 122 GetHealth).
```
if v >= 100:  min = h + (v - 100)                       // "HP + n"
elif v != 0:  min = min(v, h + 5)
else (Auto):
    cyc = weapon->vfunc433(false)   // C_WeaponCSBase slot 433 = CCSWeaponInfo::flCycleTime[alt] (+0xDC/+0xE0)
    dmg = weapon->vfunc431()        // C_WeaponCSBase slot 431 = CCSWeaponInfo::iDamage (+0xF0)
    x   = cyc * max(h + 1, 10) * (no-spread ? 1.0 : 1.25)
    min = (int)(fmaxf(fminf(x, dmg - 1.0), 1.0) + 0.5)
    shots = (min > 0) ? max(1, ceil(h / min)) : INT_MAX
    if shots > 1: min = min((h / shots) * 4 / 3 + 1, min)
```
- Fast weapons accept low damage; slow weapons (AWP, SSG) need up to `iDamage - 1`.
- The slots were confirmed with `client.dll` RTTI (`.?AVC_WeaponCSBase@@` vtable):
  - 431 GetDamage, 433 GetCycleTime(alt), 435 / 436 stand / crouch inaccuracy(alt);
  - 442 GetMaxSpeed (alt when `m_zoomLevel` != 0), 453 GetSpread, 461 GetCSWeaponData, 483 GetInaccuracy.
- **Taser (31).** The taser branch rewrites the config:
  - `min = max(v, 105)`. Because values of 100 or more mean "HP + n", the taser always needs a kill
    plus 5;
  - prefer body (`cfg+0x21`) is forced on;
  - the multipoint mask is cleared when the taser's `m_fAccuracyPenalty` is > 0.05. The netvar
    `0xD2563274` was resolved by hash to `CWeaponCSBase::m_fAccuracyPenalty`; `ws+0xF4` is the same
    value copied by fill_ctx. While the taser is still inaccurate, it aims only at hitbox centres.
- **`mp_damage_headshot_only`** (`0x43469028`): when on, `obj+0x178 |= 0x400`.
  - All hitbox sets are reduced to head (`&= 2`), and prefer body and `cfg+0x23` are cleared.
  - The taser is exempt.

### 1.4 Double tap and exploits

- `doubletap_mode()` 0x4331FF20 returns `byte_434684E0 ? 1 + (byte_43468D7C != 0) : 0`, where:
  - `0x434684E0` = Double tap;
  - `0x43468D7C` = Double tap mode, the second option. It also enables resolver side bucket 3.
- **The exploit object E** (`exploit_createmove` 0x433CE4BC, `ecx = E`, `edx = ws`) fills these ws
  fields before the ragebot runs:
  - `ws+0x1D4` = `E+0x104 (charged) >= E+0xFC (needed) ? E+0xF4 (exploit mode) : 0`;
  - `ws+0x1D8` = shifted tickbase = `tickbase + E.ticks + (int)(lerp / interval + 0.5)`;
  - `ws+0xCC` = tickbase;
  - `ws+0x1E0` = `*0x434757DC + E+0x104 + 1`;
  - `ws.flags 0x40000000` = `E+0x14 & 0x20` (shift requested);
  - `ws.flags 0x8000000` when `|ws.cmd_number - E+0x128| < 10`, i.e. an exploit shot within the
    last 10 commands. Then the ragebot uses the double-tap hit chance (`0x4346A4B0`).
  - The exploit mode `E+0xF4` is chosen by priority from three checkbox + hotkey pairs. `E` is the
    `this` of `exploit_createmove` = `O+0x18`, where `O` is the exploit object (ctor 0x4347DF2F). Its
    vars match the AA doc's table:

    | mode | value / hotkey state (E) | O var | meaning |
    |---|---|---|---|
    | 3 | `E+0x78` / `E+0x8C` | `O+0x80` `8494FC0D`, key `O+0x94` `AE772257` | **Fake peek** |
    | 1 | `E+0xB4` / `E+0xC8` | `O+0xBC` `0889939F`, key `O+0xD0` `67C9986D` | **Double tap** (ragebot follow-up shot when `ws+0x1D4 == 1`) |
    | 2 | `E+0x28` / `E+0x3C` | `O+0x30` `B2467427`, key `O+0x44` `8F4F3C91` | **On shot anti-aim** (hide shots; no second shot) |

    - Priority: 3 > 1 > 2. A mode needs `sv_maxusrcmdprocessticks >= 7` (`E+0x100`).
    - `O+0x6C` (`2B56E048`, int, default 2) is the shift amount: `E+0xF8 = max(1, v)` and
      `E+0xFC = clamp(maxproc - v - 1, 1, 15)`.
    - `O+0xF8` (`31E2D7DD`) is a combo (?).
- **Start of `rage_createmove`.**
  - When `byte_43468D7C && ws+0x15C` (choked commands) `!= 0`: if the last shot command
    `0x434759C4` lies in `(*0x43475B2C, ws.cmd_number)`, the fire computation is skipped.
  - When DT is on: "fires next tick" = `ceil(next_attack / interval) - (int)(curtime / interval + 0.5) == 1`.
  - When `*ws->sendpacket && doubletap_mode() == 1 && ws+0x18C < 1`: `ws+0x18C = 1`.
- **Tickbase shift for the shot.** All of these must hold:
  - not the revolver;
  - `ws+0x1D4 != 0` (an exploit is charged);
  - `cl_lagcompensation` (`0x43467A78`) is on;
  - `ws->tickbase < ws+0x1D8`;
  - `t->tick > 0`;
  - the target still fits the 0.2 s lag-comp window at the shifted time.

  Then `ws->tickbase = ws+0x1D8; *curtime = tickbase * interval`.
- **Second shot (mode 2 of Double tap).** Allowed only when all of these hold:
  - Automatic fire (`0x43468410`) is on;
  - `doubletap_mode() == 2`;
  - AA Body yaw (`0x434685B8`) is not Off;
  - `ws+0x15C == 0` (nothing choked);
  - `!(obj+0x178 & 0x23)`;
  - `!(ws.flags & (0x40 | 0x102000))`;
  - `ws+0x1D4 != 2` (not hide shots);
  - `ws->choke_limit (+0xFC) > 0`;
  - the revolver is ready;
  - the last-shot command number is outside the current window.
- **On the fire tick**:
  - if `!*ws->sendpacket && byte_43468D7C`, it forces `*ws->sendpacket = 1`;
  - after the shot (0x43355F1C), if `ws+0x1D4 == 1` (double tap) and `t->best.damage < t->health`,
    extra code runs that measures the eye→aim-point geometry, presumably to prepare the second shot
    (?).
- At the end of `rage_createmove`, the tickbase and curtime are restored if they were changed and no
  shot went out (`!(obj+0x178 & 0x800)`).

### 1.5 `rage_predicted_target_scan` 0x433320D4 and the aimbot visualisation

```
void __thiscall rage_predicted_target_scan(obj_t* obj /*ecx*/, ws_t* ws, void* a2, void* a3); // retn 0Ch
```
- It runs at the end of `rage_createmove`, only while the ESP activation hotkey (`0x4346A65C`) is
  held and one of two visualisation checkboxes is on:
  - `obj+0x11C`, color `obj+0x130`;
  - `obj+0x144`, color `obj+0x158`.
- It scans only the current aimbot target (`g_rage_current_target` 0x4346DB1C). It uses the same
  config, a spread table rebuilt per `cmd_number` (stored at `obj+0x1C4`), and a temporarily moved
  `ws->eye` that is restored at the end. It runs autowall per point.
- **Outputs** (obj-relative):
  - `obj+0x180` = target EHandle, or -1;
  - `obj+0x184 + 8*i` = `{int hitbox, int hittable}` for 4 fixed hitboxes 0, 3, 9, 10 (set by the
    ctor);
  - it clears `obj+0x178 & 1`.
- **Reader:** `rage_visualize_paint` 0x433D12F7, called from the paint slot of the `obj+0x10`
  interface. For each hittable entry it draws that hitbox capsule of the target, built from its
  bones and `mstudiobbox_t` radius `+0x30`.
- So this is the aimbot visualisation option pair, not a scan used for targeting.

### 1.6 Round-start resolver source (`R+4`, `R+8`)

- **Writer.** A handler at `0x433FCBD6` (`sub esp, 1Ch` prologue, no static references: a
  registered callback). It walks a protobuf-style message:
  - repeated entries at `msg+8`, count at `msg+0xC`;
  - entry: `+0x08` entindex, `+0x1C` int yaw, `+0x28` has-bits (bit 5 = yaw present).
- **Gate.**
  - The handler runs only if skeet's network client object `*0x434758DC` exists and either its
    `+0x358` byte or Anti-aim correction (`0x4346754C`) is on. The same object is gated elsewhere by
    `+0x1A0 / +0x358` and `game_type != 6`.
  - For each entry, the yaw is written only when the entity is a player (vfunc 158), Anti-aim
    correction is on, the yaw is present, and `g_plist[idx].correction` is set.
- **Writes:**
  - `R.flags &= ~0xC0`;
  - `R+4 = gamerules m_fRoundStartTime` (0x433FC87C);
  - `R+8 = (float)entry.yaw`;
  - `R+0xC = (int)(engine->GetLastTimeStamp() / interval_per_tick + 0.5)`.
  - It then updates the dormant player's data from the same entry.
- **Reading.** The source is skeet's own shared-ESP style feed, which other gamesense users on the
  server send. It is not a game event (likely).
- **Reader** (resolver 0x43411CD6): `!(flags & 0x40) && R+4 == round_start_time()`. It sets flag
  0x40 and uses `eye - R+8` with the ±20 / 60 thresholds; then `R+0xA0 = 3` (locked).

## 2. Modding map

### 2.1 Hook points

| what | address | exact contract | prologue | CRC | hook |
|---|---|---|---|---|---|
| ragebot tick `rage_createmove` | `0x4334F55F` | `void __fastcall(rage_t* rage /*ecx = obj+8*/, ws_t* ws /*edx*/, C_CSPlayer* local, CUserCmd* cmd)`, retn 8 | `55 8B EC 83 E4 F0 81 EC 48 73 00 00` | in | **vtable** `0x43472A00` slot 4 (`0x43472A10`) |
| per (target, record) scan `rage_scan_record` | `0x4335CD37` | `int __thiscall(obj_t* obj, ws_t* ws, void* unused1, C_CSPlayer* player, void* unused2, uint32_t restore_flags, target_t* t, volatile uint32_t* done_bits /*obj+0x1B4*/, int t_index)`, retn 20h. It ends with `lock or done_bits[t_index>>5], 1<<(t_index&31)` and may run on worker threads (job struct at 0x43351BA9). | `55 8B EC 83 E4 F0 81 EC A8 80 00 00` | in | inline |
| final hitchance | `0x4341B4C2` | `bool __thiscall(obj_t*, ws_t*, target_t*, float* out_hc)`, retn 0Ch | `55 8B EC 83 E4 F0 81 EC 98 72 00 00` | in | inline |
| lag-comp record pick | `0x433AEBA8` | `int __fastcall(ws_t* ws, C_CSPlayer* player, lag_ring_t* ring /*R+0x5D4*/, std::vector<int>* out_ticks, int budget /*g_lc_record_budget[cfg.accuracy_boost]*/)`, retn 0Ch; returns the newest sim tick when lag comp is off for the player | `55 8B EC 83 E4 F8 81 EC 80 00 00 00` | in | inline |
| lag comp active? | `0x43383E62` | `bool __fastcall(ws_t* ws, int entindex)`, reads `cl_lagcompensation` | | in | inline |
| target validity | `0x43358962` | `bool __thiscall(C_CSPlayer*)` | `55 8B EC 51 56 8B F1 85 F6 0F 84` | in | inline |
| autowall | `0x43329D2B` | `int __fastcall(C_CSPlayer* local /*ecx, *0x43475808*/, const vec3* start /*edx*/, const vec3* end, aw_filter_t* filter, fire_bullet_data_t* data)`, retn 0Ch. Returns `(int)data->damage`. The caller must run `fbd_init` first (see 2.2). | `55 8B EC 83 E4 F0 81 EC E8 00 00 00` | in | inline, or call it directly |
| fire_bullet_data init | `0x433EB28B` | `fire_bullet_data_t* __thiscall(fire_bullet_data_t* d /*ecx*/, C_WeaponCSBase* weapon, uint8_t allow_penetration)`, retn 8. It fills `d->winfo` through 0x433C8C4D. | | in | call |
| ScaleDamage | `0x4338A519` | `float __usercall(int hitgroup /*edx*/, float armor_ratio /*xmm0*/, C_CSPlayer* player, int item_id)`; returns a multiplier (1.0 for the taser) | | in | call |
| record shot | `0x4341D449` | `void __fastcall(ws_t* ws, int slot, target_t* t)`, retn 4 | `55 8B EC 83 E4 F8 83 EC 30 56 8B F1` | in | inline |
| lua `aim_fire` | `0x4340C8C4` | `void __fastcall(ws_t* ws, target_t* t, int slot)`, retn 4 | `55 8B EC 83 E4 F8 83 EC 0C 56 8B F2` | in | inline |
| anim update and resolver | `0x4340C971` | `int __fastcall(obj /*ecx*/, C_CSPlayer* /*edx*/, 1 stack arg)`, retn 4 | `55 8B EC 83 E4 F0 81 EC C4 13 00 00` | in | **vtable** `0x43471D70` slot 2 (`0x43471D78`) |
| miss analysis | `0x433866BD` | `__thiscall(owner, shot, pos, dir)`, retn 0Ch | `55 8B EC 83 E4 F0 81 EC 68 02 00 00` | in | inline |
| next resolver mode | `0x4337CB8A` | `uint8 __usercall(edx, ecx, 2 stack args)`, retn 8 | `55 8B EC 83 E4 F0 83 EC 58 56 57 8B` | in | inline |
| visualisation scan | `0x433320D4` | see 1.5 | `55 8B EC 83 E4 F0 81 EC 88 42 00 00` | in | inline |
| exploit tick | `0x433CE4BC` | `__fastcall(E, ws)` | `83 EC 1C A1 DC 57 47 43` | in | inline |
| player state | `0x433B8A2B` | `R* __fastcall(int idx)`, lazy alloc | | in | read `g_player_state` instead |

- Install inline hooks before `skeet->extra()`, using the `InstallHook` pattern in
  `config_scripts.cpp`, and verify the prologue bytes.
- There is no static `obj` pointer: the factory at 0x4348DA25 hands it to an obfuscated registry.
  Capture `obj = ecx - 8` in the slot-4 hook.

### 2.2 Struct layouts

```cpp
#pragma pack(push, 1)
struct vec3 { float x, y, z; };

// ---- ragebot object, 0x3464 bytes; cfg values are var+0x10 of the item at the noted offset ----
// obj+0x00  vtable 0x4346F95C       obj+0x08 vtable 0x43472A00 (rage_createmove this)
// obj+0x10  vtable 0x43472C54 (paint)    obj+0x18 vtable 0x43472480
// obj+0x2C  int   Minimum hit chance (%)       var 0x1C hash 3F5E5553, default 50
// obj+0x40  int   Maximum FOV (deg; 180 = no FOV test)   var 0x30 hash D6D22A5A, default 180
// obj+0x54  int   Target selection (combo)     var 0x44 hash 65E86322
// obj+0x68  int   Minimum damage (0 Auto, 1..99, >=100 HP+n)   var 0x58 hash 18C0E6BE, default 10
// obj+0x7C  u8    Minimum damage override      var 0x6C hash B80303B4
// obj+0x80  hotkey var (state obj+0x90, mode obj+0xA4)   hash 7EB3A142
// obj+0xB8  int   override damage              var 0xA8 hash 7DC413FE, default 10
// obj+0xCC  int   Multi-point scale (24 = Auto)    var 0xBC hash A25029BA, default 90
// obj+0xE0  u32   Multi-point hitboxes (mask)      var 0xD0 hash BFABB4A0 (key = global 0x43469410)
// obj+0xF4  int   Accuracy boost (combo, default 1): index into g_lc_record_budget {1,1,3,2,5}
//                 (by behaviour) var 0xE4 hash 4346EDB5
// obj+0x108 u8    Delay shot (by behaviour: gates the scoped-weapon newest-record re-check at
//                 0x43356679)   var 0xF8 hash A09C0D52 -> target cfg+0x22
// obj+0x11C u8    visualise aimbot A   var 0x10C hash 535095F5; color obj+0x130 (hash 7451E155)
// obj+0x144 u8    visualise aimbot B   var 0x134 hash E9CC8B95; color obj+0x158 (hash E20F6035)
// obj+0x16C u8    Force body aim on peek (builder: right after the Force body aim key)
//                 var 0x15C hash 9BBD48EA -> target cfg+0x23
// obj+0x170 int   0 (ctor)            obj+0x174 int -1 (ctor)
// obj+0x178 u32   per-tick flags (below)
// obj+0x180 int   visualisation target EHandle (-1)
// obj+0x184 {int hitbox, int hittable}[4] = hitboxes 0, 3, 9, 10
// obj+0x1A4 u32[2] player bitset, cleared per tick unless obj+0x178 & 9
// obj+0x1AC u32[2] "shot path crosses a special static prop" player bitset.
//   Cleared: rage_createmove 0x433528B5 (btr per player, unless obj+0x178 & 9).
//   Set:     rage_scan_record 0x4335F817 (bts) after autowall when fire_bullet_data.flags & 2.
//   The autowall sets that flag in handle_bullet_penetration 0x4339E047 when the trace hit the
//   world (m_pEnt == entity 0) on a static prop (trace.hitbox - 1 = static-prop index,
//   IStaticPropMgr 0x43467014 vfunc 4) that is SOLID_VPHYSICS, a studio model, and has a non-zero
//   model property word (0x4341DD0F; the exact property is unnamed).
//   Effect: for these players the final check uses 32 seeds, and cfg.accuracy_boost = 1 for the
//   current target.
// obj+0x1B4 u32[3] scan-done bitset (80 targets)
// obj+0x1C0 int   target_count
// obj+0x1C4 int   cmd_number of the spread tables
// obj+0x1C8 target_t* pool (0x1190 * 80)
// obj+0x1CC/0x1D0/0x1D4 vector begin / end / cap over inline storage obj+0x1DC (0xB40 bytes): sort list
// obj+0xD1C T1[128] {float x, y}         obj+0x111C T2[128] {float x, y} (used by the scan)
// obj+0x151C / 0x1520 / 0x1524.. 16 x 500 B ws history snapshots
```

`obj+0x178` flags, rebuilt at the start of each tick:

| bit | meaning |
|---|---|
| 0x1 | visualisation scan state |
| 0x2 | ws taken from shot history |
| 0x4 | no-spread weapon |
| 0x8 | final check on the stopped table: 32 seeds, no teammate check, no fallback (set and cleared around the quick stop checks in `rage_createmove`, see 1.5c) |
| 0x10 | hit chance > 0 |
| 0x20 | exploit shot within 10 commands (use the DT hit chance) |
| 0x40 | hitchance failed this tick |
| 0x200 | `ws.flags & 8` |
| 0x400 | `mp_damage_headshot_only` |
| 0x800 | shot fired this tick |

```cpp
// ---- createmove ctx (ws), on the stack of the createmove hook; see skeet_prediction_re.md ----
struct ws_t {
    uint32_t flags;          // 0x000 1 predicted, 8, 0x20 bones rebuilt, 0x40 revolver can fire / can
                             // shoot, 0x400 can fire, 0x800 attack uses IN_ATTACK2, 0x1000 shot this
                             // tick, 0x4000 nospread, 0x8000 / 0x800 R8 bits, 0x40000 on ground (FL_ONGROUND << 18)
                             //          0x100000, 0x400000 eye pitch forced, 0x8000000 recent exploit
                             // shot, 0x40000000 exploit shift requested
    uint8_t  _04[4];
    bool*    sendpacket;     // 0x008
    void*    weapon;         // 0x00C C_WeaponCSBase*
    void*    weapon_data;    // 0x010 CCSWeaponInfo* (slot 461)
    uint8_t  cmd_copy[0x64]; // 0x014 CUserCmd copy (view pitch / yaw at 0x20 / 0x24, buttons at 0x44)
    float    forwardmove;    // 0x078
    int32_t  m_fFlags;       // 0x07C
    float    sidemove;       // 0x080
    float    eye_height;     // 0x084 eye.z - origin.z
    int32_t  tickbase_pre;   // 0x088
    vec3     base_velocity;  // 0x08C
    float    duck_amount;    // 0x098
    vec3     aim_punch;      // 0x09C * weapon_recoil_scale
    float    eye_pitch;      // 0x0A8
    int32_t  cmd_number;     // 0x0AC
    int32_t  weapon_mode;    // 0x0B0 weapon int netvar (0x572AA59F), passed to get_spread_offset
    float    aa_pitch;       // 0x0B4 pitch used when no recent shot
    uint8_t  _B8[8];
    float    speed;          // 0x0C0 3D speed
    float    inaccuracy;     // 0x0C4 GetInaccuracy (post-prediction)
    int32_t  tickbase;       // 0x0C8
    int32_t  tickbase_copy;  // 0x0CC set by the exploit tick
    float    spread;         // 0x0D0 GetSpread
    uint8_t  _D4[4];
    int32_t  item_id;        // 0x0D8 item definition index
    vec3     eye;            // 0x0DC shoot position
    vec3     aimed_point;    // 0x0E8 written on fire
    float    accuracy_penalty; // 0x0F4 CWeaponCSBase::m_fAccuracyPenalty (netvar 0xD2563274)
    uint32_t f_0F8;          // 0x0F8 bit 1 tested with scoped weapons
    int32_t  choke_limit;    // 0x0FC sv_maxusrcmdprocessticks - 1, adjusted by features
    float    recoil_index;   // 0x100 m_flRecoilIndex
    int32_t  movetype;       // 0x104 (quick stop needs 2 = MOVETYPE_WALK)
    float    inaccuracy_pre; // 0x108 inaccuracy before prediction
    vec3     abs_origin;     // 0x10C
    vec3     view;           // 0x118 slot-2 view angles
    int32_t  weapon_type;    // 0x124 (0 knife, 4 shotgun, 9 grenade)
    uint8_t  winfo[0x1C];    // 0x128 weapon info copy
    uint8_t  _144[0xC];
    vec3     velocity;       // 0x150 predicted
    int32_t  choked;         // 0x15C choked commands
    float    cone;           // 0x160 min cone = GetSpread + base inaccuracy (stand / crouch)
    float    view_offset_z;  // 0x164
    vec3     abs_origin_pre; // 0x168
    vec3     aim_dir;        // 0x174 forward of (cmd angles + punch)
    vec3     velocity_pre;   // 0x180
    int32_t  f_18C;          // 0x18C set to 1 for DT mode 1 when sending; ctx flag 0x2000
    uint8_t  _190[8];
    float    latency;        // 0x198 used by lag comp (+ dword_43476928)
    int32_t  bullets;        // 0x19C
    uint32_t class_flags;    // 0x1A0 &1 accuracy boost = 1; &2 no feet multipoint; &4 no arms; &8 no legs; &0x10 no feet
    uint8_t  _1A4[0x14];
    vec3     obb_mins;       // 0x1B8 player vfunc 76
    vec3     obb_maxs;       // 0x1C4 player vfunc 77
    int32_t  local_team;     // 0x1D0 compared with m_iTeamNum
    int32_t  exploit_mode;   // 0x1D4 0 none / not charged, 1 double tap, 2 hide shots, 3 (?)
    int32_t  shifted_tickbase; // 0x1D8
    uint8_t  _1DC[4];
    int32_t  exploit_tick;   // 0x1E0
    float    revolver_ready; // 0x1E4 m_flPostponeFireReadyTime
    float    max_angle_step; // 0x1E8
};

struct point_t {             // 0x38
    vec3     pos;            // 0x00
    float    scale;          // 0x0C multipoint scale applied
    uint32_t src_mask;       // 0x10 hitgroup bit of the source hitbox (?)
    uint32_t src_flags;      // 0x14 pre-point flags (?)
    uint8_t  _18[4];
    int32_t  damage;         // 0x1C
    int32_t  hitbox;         // 0x20
    int32_t  hitgroup;       // 0x24
    uint32_t flags;          // 0x28 1 = needs safe point; 0x20 = hitchance compared at half
    float    hitchance;      // 0x2C
    uint8_t  _30[4];
    uint32_t key;            // 0x34 (~shots & 0xF) << 16 | 0x100000 body | 0x200000 hc ok | 0x400000 dmg ok
};
static_assert(sizeof(point_t) == 0x38);

// ---- autowall ----
struct aw_filter_t {         // built on the caller's stack (rage_scan_record 0x4335F716..)
    void*    vtable;         // 0x00 0x43470404 (slot 0 ShouldHitEntity; slots 1..4 are thunks via *0x43475B90;
                             //      autowall calls slot 2 (local) = set pass entity, slot 4 (0) (?))
    void*    skip[4];        // 0x04 zeroed (set through the vtable)
    uint32_t _14;            // 0x14 0
    uint32_t mask;           // 0x18 0x0600400B (& 0x40000000 CONTENTS_HITBOX enables player ray clipping 0x433F1FA6)
    uint32_t mask2;          // 0x1C 0x0600400B
    float    need_damage;    // 0x20 min_damage / g_hitgroup_dmg_mult[point hitgroup]; early-out 0 when
                             //      max(1, need_damage - 5) > winfo.damage
};
struct cgame_trace_t {       // stock CGameTrace, 0x54 bytes
    vec3 startpos, endpos; struct { vec3 normal; float dist; uint8_t type, signbits, pad[2]; } plane;
    float fraction; int contents; uint16_t dispFlags; bool allsolid, startsolid;
    float fractionleftsolid; const char* surf_name; int16_t surf_props; uint16_t surf_flags;
    int hitgroup; int16_t physicsbone; uint16_t worldSurfaceIndex; void* m_pEnt; int hitbox;
};
struct fire_bullet_data_t {
    uint8_t  allow_penetration; // 0x00 Automatic penetration (0x4346A3E0)
    uint8_t  _01[3];
    uint32_t flags;          // 0x04 out: 2 = crossed a special static prop (sets obj+0x1AC), 4 = stopped inside penetration
    float    damage;         // 0x08 out: final damage (0 = no hit)
    struct {                 // 0x0C 28 bytes from 0x433C8C4D (same block as ws+0x128)
        uint16_t item_id;    // +0x00 m_iItemDefinitionIndex
        uint16_t _pad;
        float    penetration;    // +0x04 CCSWeaponInfo+0x100
        float    range;          // +0x08 +0x10C
        float    range_modifier; // +0x0C +0x110
        float    armor_ratio;    // +0x10 (weapon vfunc, fed to ScaleDamage)
        float    damage;         // +0x14 (float)GetDamage()
        int32_t  bullets;        // +0x18 +0xFC
    } winfo;
    int32_t  pen_count;      // 0x28 4 if allow_penetration else 0
    cgame_trace_t trace;     // 0x2C (fraction at 0x58, surfaceProps at 0x6C, hitgroup at 0x70, m_pEnt at 0x78, hitbox at 0x7C)
    int32_t  impact_count;   // 0x80
    vec3     impacts[5];     // 0x84 one per wall entered (at most 1 + pen_count)
};
static_assert(offsetof(fire_bullet_data_t, trace) == 0x2C && offsetof(fire_bullet_data_t, impact_count) == 0x80);
// Calling it (on the game thread):
//   fire_bullet_data_t d; fbd_init(&d, ws->weapon, allow_pen);           // 0x433EB28B
//   aw_filter_t f{ (void*)0x43470404, {}, 0, 0x0600400B, 0x0600400B, need };
//   int dmg = autowall(local, &ws->eye, &point, &f, &d);                  // 0x43329D2B
//   then scale_damage_bullets 0x433E9ECD: d.winfo.bullets * (int)(d.damage * ScaleDamage(...))

struct rage_cfg_t {          // 40 bytes, copied to target+0xBC
    int32_t  accuracy_boost; // +0x00 obj+0xF4 (0 becomes 1; ws.class_flags & 1 forces 1)
    uint32_t hitboxes;       // +0x04 Target hitbox (0x434691CC) minus the safe-required ones
    uint32_t hitboxes_safe;  // +0x08 hitboxes that need safe point
    float    mp_scale;       // +0x0C
    uint32_t mp_mask;        // +0x10 obj+0xE0 while the Multi-point key (0x43469410) is active, else 0
    int32_t  min_damage;     // +0x14 final value
    float    hitchance;      // +0x18 0..1 (the DT value when obj+0x178 & 0x20)
    float    fov_cos;        // +0x1C cos(Maximum FOV)
    uint8_t  prefer_safe;    // +0x20 0x43468F78
    uint8_t  prefer_body;    // +0x21 0x43467D70 / taser / plist / R+0xF8 / Force body aim key
    uint8_t  delay_shot;     // +0x22 obj+0x108
    uint8_t  body_on_peek;   // +0x23 obj+0x16C
    uint8_t  override_active;// +0x24
    uint8_t  _25[3];
};
// Hitbox mask bits = 1 << hitgroup: head 0x2, chest 0x4, stomach 0x8, arms 0x30, legs 0xC0, feet 0x200.

struct target_t {            // 0x1190, pool at obj+0x1C8
    uint32_t flags;          // 0x000 4 extrapolated, 8 body alternative valid, 0x10 safe alternative valid
    int32_t  index;          // 0x004
    int32_t  health;         // 0x008 1..100 minus pending damage (<= 0 becomes 1000)
    point_t  best;           // 0x00C
    point_t  best_body;      // 0x044
    point_t  best_safe;      // 0x07C
    int32_t  tick;           // 0x0B4 record sim tick (-1 if the restore failed)
    int32_t  _B8;
    rage_cfg_t cfg;          // 0x0BC
    uint32_t sort_key;       // 0x0E4
    uint32_t key2;           // 0x0E8 tie-break
    uint8_t  _EC[4];
    uint8_t  record[0x10A0]; // 0x0F0 lag record copy
};
static_assert(sizeof(target_t) == 0x1190);

// lag record (0x10A0): +0x30 origin, +0x4C sim tick, +0x5C flags (8 / 0x20 shot or LBY,
//   0x40 bad side, 0x80 safe sets valid, 0x200 no extrapolation, 0x1800 sort bit),
//   +0x5F0 3 x 928 B desync variant sets
// lag_ring_t (at R+0x5D4): { int head; int count; record* ptr[32]; }

// player state R (0x1700) = g_player_state[idx & 63] (0x434797BC): see skeet_ragebot_re.md, plus
//   +0x04 round start time, +0x08 round-start yaw (float), +0x0C tick (1.6)
//   +0x10 + 0x24*side  mode byte; +0x18 + 8*m miss time, +0x1C + 8*m miss count
//   +0xA0 lock (1 freestand, 2 layer, 3 round start, 0 brute); +0xF8 int prefer-body countdown

struct plist_t {             // g_plist 0x4347BE00 + idx*32
    uint8_t shared_esp;      // +0x00 Allow shared ESP updates
    uint8_t _1[7];           // +0x01
    uint8_t whitelist;       // +0x08 Add to whitelist
    uint8_t disable_visuals; // +0x09 (skeet_visuals_re.md)
    uint8_t _A;
    uint8_t high_priority;   // +0x0B
    uint8_t force_pitch;     // +0x0C
    uint8_t force_body_yaw;  // +0x0D
    uint8_t correction;      // +0x0E
    uint8_t _F;
    int32_t body_yaw_value;  // +0x10
    int32_t pitch_value;     // +0x14
    int32_t prefer_body;     // +0x18 0 "-", 1 off, 2 on, 3 force
    int32_t safe_point;      // +0x1C 0 "-", 1 off, 2 on
};
static_assert(sizeof(plist_t) == 32);
static_assert(offsetof(ws_t, eye) == 0xDC && offsetof(ws_t, cone) == 0x160 && offsetof(ws_t, exploit_mode) == 0x1D4);
static_assert(offsetof(target_t, cfg) == 0xBC && offsetof(target_t, record) == 0xF0);
#pragma pack(pop)
```

### 2.3 Global values (`.data`, outside the CRC range)

Rage tab cfg vars. Values are at the listed address; the var header is at -0x10.

| address | type | name | hash |
|---|---|---|---|
| `0x43467224` | u8 | Enabled; hotkey var `0x43467F24` (state `0x43467F34`) | 23060EC5 / 861E7F9A |
| `0x434691CC` | u32 | Target hitbox | 5B900854 |
| `0x43469410` | hotkey state | Multi-point key (var `0x43469400`) | 29E2C8ED |
| `0x43468F78` | u8 | Prefer safe point | F5A00B3B |
| `0x434678E0` | hotkey state | Force safe point | 333C1DBE |
| `0x43467030` | u32 | Avoid unsafe hitboxes (moves these into the safe-required set) | ECBBD134 |
| `0x43468410` | u8 | Automatic fire (by behaviour: presses attack; needed for the DT second shot; AA faces the target on shot ticks) | 59BD212A |
| `0x4346A3E0` | u8 | Automatic penetration (by behaviour: autowall flag passed to `0x433EB28B`) | 64715C40 |
| `0x434693D4` | u8 | Automatic scope | 9E2B2E76 |
| `0x43467144` | u8 | Remove recoil (by behaviour) | 63660060 |
| `0x434671E0` | u8 | Quick stop; hotkey state `0x43469318` | C06FD8CC / 1AC79342 |
| `0x43467E40` | u32 | Quick stop options (2, 8 early, 0x20, 0x40) | 11195AD9 |
| `0x4346754C` | u8 | Anti-aim correction (gates the resolver, shot records, round-start feed) | A4D31376 |
| `0x43467D70` | u8 | Prefer body aim | 2B54548D |
| `0x4346A8D0` | u32 | Prefer body aim disablers (bit 8 adds head to the safe-required set) | 16C91A85 |
| `0x4346A300` | hotkey state | Force body aim | 02F59674 |
| `0x43467C8C` | hotkey state | Duck peek assist | D23ED2A7 |
| `0x434684E0` | u8 | Double tap | 86BFE317 |
| `0x43468D7C` | u8 | Double tap mode, second option | |
| `0x4346A4B0` | int | Double tap hit chance | 3F69C17C |
| `0x4346A674` | u32 | Double tap quick stop (by builder order) | 9FBDD0E6 |
| `0x434670C0` | u8 | **Reduce aim step**. It is bound right before Maximum FOV, matching the UI order. `0x433E3CF9` returns true when it is on, or on Valve servers (`sv_skirmish_id`, `game_type`, `game_mode` checks), and then fill_ctx sets `ws.flags |= 0x40` and `ws.max_angle_step`. | 4034958C |
| `0x4346709C` | int | aim step size (degrees per tick, the hidden value of Reduce aim step): `max_angle_step = value - RandomFloat(0, ~1)` (minstd RNG 0x43387E35) | 20E889DE |
| `0x4346A65C` | u8 | ESP activation hotkey state (visuals) | |
| `0x434685B8` | int | AA Body yaw (Off 0, Opposite 1, Jitter 2, Static 3) | 4D6D88C6 |
| `0x434683FC` | u8 | multithreading (hitchance jobs) | |

ConVar globals used by the ragebot (recovered as described in §0):

| global (key) | ConVar |
|---|---|
| `0x43467C3C` (`^0x211963A6`) | `mp_friendlyfire` |
| `0x43467084` (`^0x9C2756F5`) | `ff_damage_reduction_bullets` |
| `0x43468C90` (`^0x98D588D4`) | `ff_damage_bullet_penetration` |
| `0x4346A568` (`^0x9190E2E6`) | `mp_teammates_are_enemies` |
| `0x434685C8` | `ff_damage_reduction_other` |
| `0x4346A7EC` | `ff_damage_reduction_grenade` |
| `0x43469028` (`^0x0EFD12C6`) | `mp_damage_headshot_only` (server.dll) |
| `0x43467A78` (`^0x3AE06513`) | `cl_lagcompensation` |
| `0x43468EA4` (`^0xFCD2DA7A`) | `weapon_accuracy_nospread` |
| `0x4346794C` | `weapon_recoil_scale` |
| `0x43467A8C` | `game_type` |
| `0x43468528` | `sv_max_usercmd_future_ticks` (server.dll) |
| `0x4346A748` | `cl_interp` |
| `0x4346A448` / `0x43468A78` / `0x4346A6FC` / `0x43467588` | `cl_clock_correction*` (engine) |

The full list of 90 names is in `rage2/cv/cvnames.json`. Two singleton matches with an inconsistent
base (`0x4346A330`, `0x4346A850` as `mat_leafvis_*`, and `0x43467988`) are unreliable.

Other state:

| address | type | meaning |
|---|---|---|
| `0x4347BE00` | plist_t[65] | player list |
| `0x434797BC` | R*[64] | player / resolver state (`g_player_state`) |
| `0x4346DB1C` | int | at-targets target **EHandle** (-1), written by `aa_update_target` 0x4335BA8E, not by the ragebot (see 1.5b) |
| `0x434759C0` | u32 | movement / rage flags (8 stop, 0x10 wait for accuracy, 0x100, 0x11000 skip stop, 0x200 shot) |
| `0x434759C4` / `0x434759C8` / `0x434759CC` / `0x434759D0` | | last shot cmd / shot tick / target tick / target position |
| `0x43474540` | float[16] | hitgroup damage multipliers |
| `0x434749F0` / `0x434749B0` / `0x43474950` / `0x4346FC50` | | hitscan order / hitchance ray order / lag-comp budget int[5] / seed order |
| `*0x43467EB8` / `*0x4346A338` | float* | curtime / interval_per_tick |
| `0x4346A890` / `0x4346A514` | | IClientEntityList* / IVEngineClient* |
| `*0x434758DC` | object | skeet network (shared-ESP) client |

## 3. Recipes

Everything here avoids patching code inside the CRC range, except where a step says "inline".

### 3.1 Override min damage or hitchance per target

- **Global, per tick (vtable only).** Hook slot 4 of `0x43472A00`:
  - pre-call: save `obj+0x68` / `obj+0x2C` and write your values (`>= 100` means "HP + n");
  - post-call: restore them.
- **Per target (inline `rage_scan_record`).** In the detour:
  - read `t = arg7` (`[esp+0x1C]` at entry) and `player = arg4`;
  - before calling the original, write `t->cfg.min_damage` (final int), `t->cfg.hitchance` (0..1),
    and optionally `hitboxes`, `hitboxes_safe`, `mp_mask`, `mp_scale`, `prefer_body`, `prefer_safe`.
  - The scan and the final check only read these copies.
  - The detour may run on worker threads, so do not touch shared state without locking.
- **Veto (inline `rage_final_hitchance`).** Call the original, then decide from `*out_hc`.

### 3.2 Add a custom hitbox or point

- Inline `rage_scan_record`, post-call: `t->best`, `best_body` and `best_safe` (flags 8 / 0x10) are
  filled in.
- Compute your point and its damage, then overwrite `t->best`. Keep `hitgroup`, `hitbox`, `damage`,
  `flags`, `hitchance` and `key` consistent.
- Set `t->sort_key` (layout in `skeet_ragebot_re.md`, "Sort key"). Sorting happens after all scans.
- To reshape skeet's own points instead, change `t->cfg.mp_mask` / `mp_scale` pre-call, or the
  globals `obj+0xE0` / `obj+0xCC`.

### 3.3 Force or skip a target

- **Skip:** set `*(uint8_t*)(0x4347BE08 + idx*32) = 1` (whitelist) for the tick.
- **Prefer:** set `0x4347BE0B + idx*32` (high priority, sort bit 0x20000).
- **Hard force:** in a `rage_scan_record` post-hook, set `sort_key = 0xFFFFFFFF` for the wanted
  target, or zero `sort_key` on every other target.

### 3.4 Change the resolver mode per player

- **Data only:** `g_plist[idx].force_body_yaw = 1; body_yaw_value = deg`. It is applied after the
  resolver as `goal_feet = eye - value`.
- **Steer skeet's resolver:**
  - `R = ((char**)0x434797BC)[idx & 63]` (null until the player has been seen);
  - write `R[0x10 + 0x24*side] = mode` (0 = feet at eye, 1 = -max, 2 = +max), with `side = R[0xA1]`;
  - set `R[0xA0] = 3`, which blocks the freestanding source (the layer-match source can still run
    while the player moves);
  - set `g_plist[idx].correction = 1`.
- **Per frame:** hook vtable `0x43471D70` slot 2.

### 3.5 Run code after a shot

- **Vtable only.** In the slot-4 post-hook, test `*(uint32_t*)(obj+0x178) & 0x800`. Then:
  - the target is `g_rage_current_target`, or the pool entry whose `best.pos == ws->aimed_point`;
  - `*(int*)0x434759C4` is the shot's command number;
  - `ws->exploit_mode == 1` means a double-tap follow-up may come next tick.
- **Inline:** `0x4340C8C4` or `0x4341D449`, both `__fastcall(ws, target or slot, ...)` and called
  once per shot.
- Lua `aim_fire` / `aim_hit` / `aim_miss` already expose this.

## 4. Still open

- The exact model property tested by 0x4341DD0F (it decides when the static-prop flag 2 is set).
- What filter vtable slot 4 is.
- The meaning of `O+0xF8` (exploit combo).
- Menu labels come from builder order plus behaviour; the label hashes are not FNV of the text.

## 1.5b Calling the aimbot visualisation from the rebuild

### Call site and gates (Q1)

- One call site only: `0x4335773F`, near the end of `rage_createmove`, after the tickbase / curtime
  restore (confirmed).
  ```
  43357733 push [esp+28h]   ; a3 = cmd  (the effective cmd, see below)
  43357737 lea  ecx, [edi-8] ; edi = rage = obj+8  ->  ecx = obj
  4335773A push [esp+60h]   ; a2 = local (= [esp+5Ch] before the first push = [ebp+8])
  4335773E push esi         ; ws (the effective ws)
  4335773F call rage_predicted_target_scan   ; callee does retn 0Ch
  ```
- So it is `void __thiscall scan(obj_t* obj, ws_t* ws, C_CSPlayer* local, CUserCmd* cmd)`,
  `ecx = obj` (not obj+8), retn 0Ch (confirmed at `0x43335AD2`).
- `[esp+28h]` is set at `0x4334F714` to `[ebp+0Ch]` (cmd). `[esp+5Ch]` is set at `0x4334F744` to
  `[ebp+8]` (local). `esi` is `[esp+14h]` = ws (confirmed).
- With fake duck (`g_move_flags & 0x40`), `[esp+14h]` / `[esp+28h]` are swapped for the choked
  history snapshot with the highest eye (`obj+0x151C` ring, `0x4334F882..95`). So in that case the
  scan gets that snapshot ws and its cmd (confirmed). For the rebuild, pass the tick's own ws / cmd.
- The call itself is unconditional. `rage_createmove` reaches it on every tick where `ws+0xC`
  (weapon) is non-null; `0x4334F6E7` jumps past it otherwise (confirmed).
- All gates are inside the callee (confirmed):
  1. `byte 0x4346A65C` (the ESP activation hotkey state) != 0;
  2. then it resets the outputs: `obj+0x184 + 8*i` `.hittable = 0` for i < 4, and `obj+0x180 = -1`;
  3. `obj+0x11C || obj+0x144` (the two visualisation checkboxes);
  4. `ws+0xC` (weapon) != 0;
  5. `ws+0xD8` (item id) != 31 (taser);
  6. `item_is_firearm(*(u16*)(weapon + item id netvar))`;
  7. then `aa_update_target` 0x4335BA8E (see Q2);
  8. target = `entlist->GetClientEntityFromHandle(*0x4346DB1C)` (vfunc 4, `0x433321B3`), or null
     when -1. `sub_43358962(target)` must pass (non-null, alive, health > 0 (likely));
     the life-state byte must not be 8 / 10, and flag byte bit 0x40 must be clear (dormant (?));
  9. studio hdr (`0x433FD30D`) and the hitbox set must exist.

### What the scan reads that the native tick produces (Q2)

- **Target choice.** The scan does not use the ragebot's pick. At `0x43332186` it calls
  `aa_update_target` 0x4335BA8E itself (`ecx = local`, `edx = cmd`, push `ws+0x14`,
  `xmm0 = ws+0x11C`) (confirmed). That function re-picks once per `globals->framecount` (key
  `*0x434678F8` vs cached `0x4346DB14`; the same key animstate +0x70 uses) with `0x433269C4` or
  `0x433CC1A8` (by `weapon_accuracy_nospread`), and writes the **EHandle** to `0x4346DB1C` (see
  docs/skeet_antiaim_re.md, "At-targets target"). The scan then visualises that target.
- So `0x4346DB1C` is the anti-aim "at targets" target, not a ragebot output. The native
  `rage_createmove` only reads it (`0x4335044D`, `0x433519AC`, `0x43354490`, `0x4335629A`,
  `0x4335735D`) and refreshes it through the same call at `0x4334F9D2` (gated by rage enabled
  `0x43467224`) (confirmed). The table entry "current aimbot target entindex" in 2.3 is wrong: it is
  a handle (confirmed).
- **Rebuild bug.** `aimbot::Tick` writes `best_index` (an entindex) to `0x4346DB1C`. As a handle
  that has serial 0, so `GetClientEntityFromHandle` returns null (likely). If no
  `aa_update_target` has run yet this frame, the scan's own call overwrites it with the real handle,
  and the visualisation works. In a frame where it already ran (several commands in one frame: DT
  shift, choke recharge), the entindex stays: the scan finds no target and draws nothing, and the
  other handle readers break too (resolver `0x43411DDC`, ESP flag `0x43417744`, fake-duck gate
  `0x4335735D`, `0x433B7779`). The `movzx ax` readers (`0x4335629A`, `0x433519AC`, `0x43354490`,
  `0x4334841B`, `0x43411E4D`) still get the right index (confirmed from the code; runtime not checked).
- **obj+0x178 bits.** The scan builds its own per-target cfg (like `rage_scan`) and reads these
  bits, which `rage_createmove` rebuilds at its start (`0x4334F663..0x4334F6DA`) (confirmed):
  - `= 0`, then `0x20` if `ws.flags & 0x8000000`;
  - if `ws.flags & 0x4000`: `|= 4`; else `|= 0x10` when the min damage in use is > 0 (`0x20` set:
    `*0x4346A4B0 > 0`; else `obj+0x2C > 0`);
  - `|= 0x200` if `ws.flags & 8`;
  - `|= 0x400` if `mp_damage_headshot_only` is on.
  Scan uses: `0x400` (headshot only: the cfg bit 2 from prefer body `0x43467D70` and
  `0x4346A8D0 & 8` is added only when it is clear), `0x20` (min damage from
  `0x4346A4B0` instead of `obj+0x2C`), `0x10` (rebuild the spread table, see below), `4`
  (`0x43332ADF`, `0x43334310`, `0x43335440`), `0x200` (`0x43332D1B`). The rebuild only clears
  `0x800`, so these bits are stale from the last native tick (or 0). **Set them before the call.**
- **Spread table.** If `obj+0x178 & 0x10` and `obj+0x1C4 != ws+0xAC` (cmd_number), the scan rebuilds
  the 128-entry table at `obj+0x111C` itself and stores `obj+0x1C4 = ws+0xAC` (`0x4333264B..0x4333287A`)
  (confirmed). It needs only ws fields (`+0x124`, `+0x19C`, `+0x100`, `+0xC4`, `+0xD0`, `+0x160`). It
  does not depend on a native tick. The rebuild has its own table, so there is no clash.
- **Target pool.** The scan does not read `obj+0x1C8` / `obj+0x1CC` (no `+0x1C8` access in
  `0x433320D4..0x43335AD5`) and does not read `0x434759C4..D8` (confirmed).
- **ws.** It reads ws fields filled before the ragebot (prediction / exploit / weapon:
  `+0x0C`, `+0x14`, `+0x11C`, `+0x1A0`, `+0xD8`, `+0xAC`, eye), and `get_player_state(...)+0x5D8`
  (record count). It moves `ws->eye` and copies it back at the end (`0x43335AB4..C1`) (confirmed).
- **Writes.** Only `obj+0x180`, `obj+0x184..0x1A3`, `obj+0x111C..` / `obj+0x1C4` (spread table),
  `obj+0x178 &= ~1`, and what `aa_update_target` writes (`0x4346DB14..DB3C`) (confirmed for
  the scan body; the autowall / helpers were not walked).
- **Safe with the rebuild state?** Yes, if (a) the rebuild stops writing an entindex to
  `0x4346DB1C` (write the handle, or leave it to `aa_update_target`), and (b) the `obj+0x178` bits
  above are set first (likely safe even without (b), but the cfg can be off: wrong min damage,
  headshot-only, no spread table).

### What `rage_visualize_paint` reads (Q3)

- `void __thiscall rage_visualize_paint(obj_t* obj, a1, a2)`, retn 8, called from `0x4337F6BB`
  (`ecx = paint this - 0x10 = obj`) (confirmed).
- Gates, in order (confirmed): `byte 0x4346A65C` (ESP activation hotkey); a byte check on `a2`
  (the local (?), same encrypted field `sub_43358962` tests); `obj+0x11C || obj+0x144`;
  `obj+0x180 != -1`; `GetClientEntityFromHandle(obj+0x180)` non-null; `sub_43358962`; life state
  not 8 / 10; flag bit 0x40 clear; studio hdr and hitbox set present.
- If the entity checks fail it resets `obj+0x180 = -1` (`0x433D1898`).
- Then for the 4 entries `obj+0x184 + 8*i` (`{int hitbox, u32 bits}`): skip when `bits == 0`;
  `hitbox` must be < the set's count; draw the capsule (`sub_433AFDF0`) with color `obj+0x158` when
  `bits & 2`, else `obj+0x130` (confirmed). So the second dword is a bit set, not a bool: bit 1
  belongs to option `0x11C`, bit 2 to option `0x144` (likely).
- It reads nothing else: no `obj+0x178`, no target pool `obj+0x1C8`, no `0x434759D0`, no
  `0x4346DB1C` (confirmed for `0x433D12F7..0x433D18A4`). The scan's outputs are all it needs, and
  it re-resolves the handle every frame.
- `obj+0x178 & 1` is cleared by the scan's end (`0x43335AC6`). The only setter found is
  `0x433C15A3` on the object in `0x43475810` (feature #9; it is the rage obj, confirmed in 1.5c). The vis
  scan itself also sets it, at `0x433336F9`.
  Nothing in the paint reads it.
- **Other aim-point state fed by the native tick** (none of it is drawn by the paint):
  - `0x434759CC` = cmd_number and `0x434759D0..D8` = target best point (`target+0xC`), written
    when the ragebot has a point (`0x43354E00`, `0x43355185`); `0x434759C8` = cmd_number at
    `0x43355197` (revolver / delayed-shot path (?)). Reset at `0x433D664F`.
  - Readers: `pred_compute_shoot_pos` 0x433B5BC4 (`0x433B5D93`: head pose pitch aims at
    `0x434759D0` while `cmd# - 0x434759CC < 10`), and the function at `0x433B7772` (uses the
    `0x4346DB1C` target, its position `0x4346DB20` and `0x434759D0` against `ws->eye`) (?).
  - `0x4346DB1C..DB2C` (at-targets target) feeds the ESP flag at `0x43417744`
    (docs/skeet_visuals_re.md flag 12).

### Other native-tick outputs the rebuild does not reproduce (Q4)

Compared with `aimbot::Tick` (skeet/rage_aimbot.cpp) and `RageHook` (skeet/rage_hooks.cpp):
- **`aa_update_target` is not called.** Native calls it every tick at `0x4334F9D2` when rage is
  enabled (`0x43467224`). Without it, `0x4346DB1C..DB2C` refresh only when fake lag
  (`0x433A090F`, behind its own gates) or anti-aim (`0x4332D3CD`, gated) call it later in the
  command. Freestanding / at-targets / the fake-lag peek trigger / the resolver's "is the current
  target" test / the ESP flag can then see last frame's target (confirmed that it is not called;
  effect likely).
- **Entindex written as a handle** to `0x4346DB1C` (see Q2). Fix: don't write it, or write
  `GetRefEHandle()` (vfunc 2, then deref) of the target. Also `RageHook` / `last_rage_target`,
  `last_shot.target` and `DebugRecords(ws, target)` treat it as an index: in native mode they get a
  handle (index = `value & 0xFFF`, serial in the high bits) (confirmed by the writers at `0x433CC5EA`,
  `0x43327366`). `rage_sdk.hpp` `addr::current_target` comment "int entindex" is wrong.
- **`0x434759CC` / `0x434759D0..D8` (and `0x434759C8`) are not written.** `pred_compute_shoot_pos`
  then never poses the head pitch at the aim point for the 10 commands after a target point, and the
  feature at `0x433B7772` sees an old point (confirmed not written; effect on the server eye is small
  (?)). To match: when the rebuild has a point, `*(int*)0x434759CC = ws->cmd_number;
  *(vec3*)0x434759D0 = best.pos` (native writes it on the "has a point" path, even without a shot).
- **`obj+0x178` per-tick bits are not rebuilt** (`0x20`, `0x10`, `4`, `0x200`, `0x400` from the
  prologue; `2` fake duck; `8`, `0x80`, `0x100` from the fire / shot paths; `0x40` hitchance failed
  is set by `0x4341C9B5` in the scan helpers). The rebuild clears `0x800` only, so
  `last_rage_flags & 0x40` and any reader of the others see stale bits. Outside the ragebot and the
  scan, no other reader of `obj+0x178` was found in this pass (the `+0x178` hits in `0x4338322B`,
  `0x433606C2`, `0x433C321E` are other objects) (likely).
- Already reproduced by the rebuild (no gap): `g_move_flags` start mask / stop / duck / `0x200`,
  `0x434759C4`, ws flags `0x1000` / `0x2000000` / `0x20000000`, `ws->aimed_point`, `obj+0x178 & 0x800`,
  sendpacket on fire, `aim_fire` + `rage_record_shot`.

### Recipe (rebuild + visualisation)

```cpp
// after aimbot::Tick(object, ws, cmd) in RageHook, own_rage path
using ScanFn = void(__fastcall*)(void* obj, void* edx, ws_t* ws, void* local, void* cmd); // __thiscall, retn 0Ch
auto& f = At<std::uint32_t>(object, 0x178);
const std::uint32_t wsf = ws->flags;
std::uint32_t bits = (wsf & 0x8000000) ? 0x20u : 0u;
if (wsf & 0x4000) bits |= 4;
else if ((bits & 0x20) ? *reinterpret_cast<int*>(0x4346A4B0) > 0 : At<int>(object, 0x2C) > 0) bits |= 0x10;
if (wsf & 8) bits |= 0x200;
if (/* mp_damage_headshot_only */ headshot_only) bits |= 0x400;
f = (f & ~0x0634u) | bits;   // only the prologue bits; keep 0x800 / 0x40 from the tick
reinterpret_cast<ScanFn>(0x433320D4)(object, nullptr, ws, local, cmd);
```
- The scan does its own gating (hotkey, checkboxes, weapon) and picks its own target, so it can be
  called every tick. It costs autowall traces only while the hotkey is held.
- Do not leave an entindex in `0x4346DB1C` before the call.

### `aa_update_target` call setup and the headshot-only cvar (follow-up)

- Native call site (confirmed):
  ```
  4334F9AF cmp  byte_43467224, 0        ; rage enabled, the only gate
  4334F9B6 jz   skip
  4334F9B8 mov  edx, [ebp+0Ch]          ; cmd
  4334F9BB add  eax, 14h                ; eax = ws (effective: fake-duck snapshot or ws) -> &ws+0x14
  4334F9BE mov  ecx, [esp+5Ch]          ; local
  4334F9C2 push eax                     ; ADDRESS ws+0x14 (the CUserCmd copy, ws->cmd_copy)
  4334F9C3 mov  eax, [esp+0ACh]         ; original ws (after the push)
  4334F9CA movss xmm0, dword ptr [eax+11Ch] ; float ws+0x11C
  4334F9D2 call aa_update_target
  ```
  Inside the scan (`0x43332174..86`) it is the same: `movss xmm0,[ws+11Ch]`, `lea eax,[ws+14h]`,
  `edx = cmd`, `ecx = local`, `push eax`.
- `aa_update_target` ends `retn 4` (confirmed, 0x4335BB0F). Inputs: `ecx` local, `edx` cmd,
  `xmm0` float, one stack arg = `CUserCmd*` (pointer to the ws copy). It uses no other register
  args. It passes `ecx/edx/xmm0/arg` to `0x433269C4` (spills xmm0 at entry; no xmm1..3 read before
  write in the linear pass, (?) for one obfuscated block) or calls `0x433CC1A8` with `ecx` only.
  C++ (x86 MSVC): `using AaUpdateTargetFn = void(__vectorcall*)(void* local, void* cmd, float ws_11C, void* cmd_copy);`
  On x86 __vectorcall the first two integer args go to ecx / edx and vector args go to xmm0..5 in
  order, so this gives ecx = local, edx = cmd, xmm0 = float, `cmd_copy` on the stack, callee pops 4
  (same trick as `UpdateWrapFn` in rage_hooks.cpp). Call it as
  `fn(local, cmd, *(float*)((u8*)ws + 0x11C), (u8*)ws + 0x14)`.
- `mp_damage_headshot_only`: skeet keeps the ConVar* encrypted at `0x43469028`:
  `cv = *(u32*)0x43469028 ^ 0x0EFD12C6`; then follow `cv = *(cv+0x1C)` (m_pParent) until it points
  to itself; it is on when `*(u32*)(cv+0x30) != (u32)cv` (m_nValue is XORed with `this`)
  (confirmed, 0x4334F6C0..D8). Reading `ICvar::FindVar("mp_damage_headshot_only")->GetInt()` is the
  same.

## 1.5c Rage object flag bits (obj+0x178)

Offsets are from `obj` (the allocation). Code inside `rage_createmove` has `edi = obj+8`, so it writes
`[edi+170h]`; the scans and helpers have `ecx/esi = obj` and write `[reg+178h]`. Same dword.

### The holder global 0x43475810 (confirmed)

- `0x43475810` holds `obj` itself, not `obj+8`.
- Proof: its only other reference is `0x433F19F5` (`and [43475810h], 0`), which is the body of slot 0
  of the `obj+0x00` vtable `0x4346F95C` (the scalar deleting destructor). The destructor of the rage
  object clears it. Its one reader, `0x433C155F`, uses the same obj-relative offsets as the scan
  (`+0x178`, `+0x1C8` target pool).
- No direct writer of the global is in the code (no `A3`/`89 05` encoding). It is set by the VM or the
  ctor through a computed address (?).

### Who runs per command, in order

1. `rage_createmove` (feature #13 slot 4). Native: rebuilds the whole word (below).
2. Feature #9 slot 6 `0x43323284` (after slot 4, same command). It calls `0x433C155F` with
   `ecx = 0x43475810` (the rage obj). See "Feature #9" below. It reads the prologue bits that step 1
   left in the word.
3. Nothing else reads the word between commands (paint, Lua, AA, fake lag: none found; likely).

### Native life cycle of the word (confirmed)

- `0x4334F66C`: `obj+0x178 = 0` at the start of **every** `rage_createmove`, before the weapon check
  at `0x4334F6E4`. So every bit lives one command at most.
- `0x4334F67F..0x4334F6DA`: prologue bits `0x20`, `4` / `0x10`, `0x200`, `0x400` (see 1.5b).
- Then the per-tick bits below. Bits 1 and 8 are set and cleared inside one call.

### Bit 0x1: "secondary scan in progress"

- Writers (confirmed):
  - `0x433336F9` in `rage_predicted_target_scan` (visualisation): `|= 1` after the target is resolved
    and `get_player_state` returns, before the hitbox scan. Cleared at `0x43335AC6` on exit.
  - `0x433C15A3` at the start of `0x433C155F` (feature #9 scan): `|= 1` unless `ws.flags & 0x20000`
    or `ws.flags & 0x40`. Cleared at `0x433C63F5` on both exits (found / not found).
  - Reset to 0 by the native tick start.
- Readers (confirmed): all are "skip the main-tick side effects when this is a secondary scan":
  - `test 9` (bits 1 | 8): `0x433330F7` (vis scan: skip `R+0xF8--`, the prefer-body counter),
    `0x433C4138`, `0x433C4165`, `0x433C1C2A`, `0x433C24BB`, `0x433C3579`, `0x433C3EE1`, `0x433C5F77`
    (feature #9), `0x433606C2` in `rage_scan_record` (skip `|= 0x100`), and the copies inside
    `rage_createmove` (`0x4335034F`, `0x43350BEB`, `0x43351CB8`, `0x4335264D`, `0x43354797`,
    `0x43355626`; there bit 1 is always 0).
  - `test 1`: `0x433C301A`, `0x433C5A68`, `0x433C6014` (feature #9; skips the lag-comp newest-record
    refresh and the per-player bitset clear).
  - `0x433C5C6A`: builds the `rage_scan_record` mode arg `1 | (!(f & 1) << 2) | (f & 8)`.
  - `test 3` / `test 0x23` (with bit 2): see bit 2.
- Rebuild: nothing to set. It only needs the word reset each tick, so a scan that exits without
  clearing cannot leave it stuck (likely never happens; the clears cover every exit found).

### Bit 0x2: "ws taken from the fake-duck history" (confirmed)

- Only writer: `0x4334F991` in `rage_createmove`, `|= 2`. The earlier note "only setter may be
  0x43475810" was about bit 1; bit 2 has no other writer.
- Condition (`0x4334F7AE..0x4334F8C1`): `g_move_flags & 0x40` (fake duck active), weapon is a firearm,
  `ws->choked (+0x15C) >= ws->choke_limit (+0xFC)` and `> 0`, and among the choked commands
  (up to `obj+0x1520` history entries) a snapshot at `obj+0x1524 + ((obj+0x151C + j) & 15) * 0x1F4`
  matches `input->m_pCommands[(cmd# - 1 - j) % 150]` and has a larger `ws+0x84` (eye height) than the
  current one. The tick then uses that snapshot as ws and its cmd. Set once, at tick start.
- Readers:
  - `rage_createmove` only: `0x43355064` `test 0x23` (DT second shot needs `!(f & 0x23)`),
    the Early quick stop gate `!(f & 3)` (`0x43356265..`), the shots-to-kill block `!(f & 3)`.
  - Feature #9: `0x433C2729`, `0x433C514D` `test 3`: skip the shots-to-kill estimate
    (`target+0xD0`) when set. With bit 1 set there this is always skipped anyway (confirmed: bit 1 is
    set at entry), so bit 2 has no effect outside `rage_createmove`.
- Rebuild: keep 0. Set it only if the rebuild ever implements the history-ws fake duck shot, and then
  only for its own logic. No native reader outside `rage_createmove` depends on it.

### Bit 0x8: "final check on the stopped table" (confirmed)

- Writers, all inside `rage_createmove` (the old table row "set outside the ragebot" is wrong):
  - `0x433561E0`: `|= 8` before `rage_final_hitchance` in the standard quick stop check
    (quick stop `0x434671E0` on, its key active, `!(f & 0x80)`, a target). Cleared at `0x4335620C`
    right after the call.
  - `0x433563B5`: `|= 8` before the Early (predicted stop) rescan. Cleared at `0x43356E49`.
- So it is never set outside that block, and never set when another feature runs.
- Readers:
  - `rage_final_hitchance`: `0x4341B7A5` skip the teammate-in-cone rays; `0x4341BBCF` 32 seeds;
    `0x4341C661` (undefined code) the stopped table `obj+0x111C` instead of `obj+0xD1C`;
    `0x4341C85C` on failure return false at once (no 0x40, no body fallback).
  - `test 9` sites (see bit 1) and the `rage_scan_record` mode arg at `0x433C5C6A`.
- Rebuild: keep 0. If it were left set (it cannot be, natively), the feature #9 scan and the
  visualisation scan would use 32 seeds and the stopped table and never set 0x40.

### Bit 0x40: "hitchance failed this tick" (confirmed)

- Only writer: `0x4341C9B5` in `rage_final_hitchance`. It runs when the seed test fails
  (`*out_hc = hits/total < t->cfg.hitchance`, `0x4341C852`) and bit 8 is clear (`0x4341C85C`),
  after the accuracy-boost fallback block. Early returns (null entity, teammate in cone) go elsewhere
  and do not set it (likely).
- When: `rage_final_hitchance` is called per sorted target in the fire loop (only when `f & 0x10`),
  and also from the feature #9 scan (`0x433C6315`, `0x433C6364`, `0x433C639A`, in slot 6, after the
  tick). The feature #9 sets are wiped by the next native tick start.
- Readers:
  - `rage_createmove` quick stop decide: `0x4335727B`, `0x43357635`: with `f & 0x40` and on ground,
    `g_move_flags |= 0x10` when `|ws+0xC4 - min_inaccuracy| < 1e-4` (slow-walk instead of a full stop).
  - madrillasense itself: `last_rage_flags & 0x40` in `NativeSkeetState` (rage_hooks.cpp, the Lua
    `hc_failed` value).
  - No other reader in the binary (byte scan of every `[reg+170h]` / `[reg+178h]`, including code in
    undefined bytes; likely complete).
- Rebuild: the rebuild's QuickStop already does the 0x10 move-flag logic from `best.hitchance`, so
  only the Lua value needs the bit. Set `f |= 0x40` when `f & 0x10` and the shot gate on the chosen
  point fails: `best.hitchance < required_hc` right after `FinalHitchance(..., false)` in `Tick`.
  Clear it every tick (reset the word), or a feature #9 failure or an old native value stays forever.

### Bit 0x80: "a target is hittable" (confirmed)

- Writers, all in `rage_createmove`:
  - `0x4335615E`: on the fire path, right after `cmd.tick_count` is written (a shot is going out).
  - `0x43356206`: standard quick stop check passed (`|= 0x180`).
  - `0x43356E3F`: Early rescan passed (`|= 0x100`, `ws.flags |= 0x10000`, `|= 0x80`).
- Readers: `0x4335621F` (skip the quick stop checks when already set) and `0x43357002` (quick stop
  decide: request the stop). Both in `rage_createmove`. No outside reader.
- Rebuild: nothing reads it outside the native tick. Leave 0 (reset). Set it only for debugging.

### Bit 0x100: "want auto scope / stop" (confirmed)

- Writers:
  - `0x4335617E`: fire path, when `t->best.hitchance (+0x38) != 1.0` (the shot was not certain).
  - `0x43356206` / `0x43356E2F`: quick stop checks passed (with 0x80).
  - `0x433606CC` in `rage_scan_record`: a point reaches `t->cfg.min_damage` (`+0xD0`) but its estimate
    `< t->cfg.hitchance` (`+0xD4`), and `!(f & 9)` (not a secondary scan). Also marks the point `0x80`.
- Reader: `0x43356F06` in `rage_createmove`, the Automatic scope (`byte_434693D4`) block: with `f & 0x100`,
  not nospread, a zoomable weapon (or the SSG in-air case), clip > 0, not scoped, not already attacking:
  `cmd.buttons |= IN_ATTACK2`. No outside reader.
- Rebuild: it has its own auto scope. Leave 0 (reset).

### Bit 0x800: shot fired (already reproduced)

- Writer `0x43355E4E` (fire block). Readers: the tick-end tickbase restore and madrillasense
  (`last_rage_flags`, the on-shot path in `RageHook`). The rebuild sets it.

### No other bits

- Every write found: `= 0`, `|= 0x20 / 4 / 0x10 / 0x200 / 0x400` (prologue), `|= 2`, `|= 8`, `&= ~8`,
  `|= 0x80`, `|= 0x100`, `|= 0x180`, `|= 0x800`, `|= 0x40`, `|= 1`, `&= ~1`. Masks tested: 1, 3, 4, 8,
  9, 0x10, 0x20, 0x23, 0x40, 0x80, 0x100, 0x200, 0x400, 0x800. So bits 0x1000 and up are unused
  (likely). `0x4340BCDA` (vtable reset) writes `obj+0x170`, not this word.

### Feature #9: the outside reader of the prologue bits

- Slot 6 `0x43323284` (`ecx` = feature #9 object `F`, `edx` = ws) runs after the ragebot in the same
  command (slot 6 pass `0x433D5368`). It always copies ws into a 150 x 0x1F4 ring at `F+0x1B8`
  (`cmd# % 150`) when rage is on and `ws+0x1A0 == 0` (confirmed).
- Then it works only when (confirmed): rage enabled `0x43467224`, `!(ws.flags & 0x40)`, Double tap
  `0x434684E0` on, not a Valve server, `ws->choked > 0`, and (`*ws->sendpacket` or
  `choked >= ws+0xFC`).
- It walks a list at `F+8` (stride 0x48, count `F+4`) of entries with a cmd number in
  `(last_outgoing, cmd#)` and a player handle at `+0x28` (our recent shots (?)). For an entry whose
  player state changed (new record / sim values differ), and whose command in
  `input->m_pCommands` still has `IN_ATTACK`, it takes that command's ws snapshot, calls
  `0x433C155F` (`ecx` = snapshot ws, `eax` = `*0x43475810` = rage obj) and, when a target comes back,
  re-aims that **already fired, still choked** command: new angles, movement fix, clamp, recoil, new
  verified checksum (`0x43323A5F..0x4332405E`) (confirmed for the code; the list's meaning (?)).
- `0x433C155F` is a full rage pass: it fills the target pool `obj+0x1C8`, calls
  `rage_scan_record` (`0x433C349A`, `0x433C5EDD`) and `rage_final_hitchance` (`0x433C6315..639A`). It
  reads the prologue bits the tick left (confirmed): `0x400` (`0x433C1698`, `0x433C18C2`,
  `0x433C3F63`), `0x20` (`0x433C175D`), `0x10` (`0x433C1977`, and `0x433C62A5` / `0x433C62EB`: the
  hitchance check runs **only** when set), `4` (`0x433C1E44`, `0x433C2010`, `0x433C386D`, `0x433C3A25`),
  `0x200` (`0x433C20C1`, `0x433C3AD6`).
- **Effect with the rebuild.** The rebuild never resets the word, and `NativeVisualizeScan` sets the
  prologue bits only when `ws->weapon`. So feature #9 sees the bits from the last native tick or from
  the visualisation call:
  - `0x10` stale 0 (e.g. the word was 0 when the rebuild took over): feature #9 re-aims DT shots with
    **no hitchance check** (likely: the most visible effect);
  - `0x20` stale: wrong hitchance / min damage source (DT vs normal);
  - `0x400` stale: head-only or not; `4` stale: no-spread multipoint scaling and the spread table.
  The current `NativeVisualizeScan` already sets them every tick with a weapon, so in practice they
  are right whenever it runs (confirmed from the source). The gap is a tick without a weapon, and the
  bits must not depend on the visualisation call staying in.

### What the rebuild must do (recipe)

| bit | native writer | readers outside `rage_createmove` | rebuild |
|---|---|---|---|
| all | `= 0` at tick start `0x4334F66C` | | reset the word at the start of every own_rage tick |
| 0x1 | vis scan `0x433336F9`, feature #9 `0x433C15A3`; cleared by both | vis scan, feature #9, `rage_scan_record` (`test 9`) | nothing (reset covers it) |
| 0x2 | `0x4334F991` fake-duck history ws | none that matter (feature #9 `test 3` is masked by its own bit 1) | 0 |
| 0x4/0x10/0x20/0x200/0x400 | prologue `0x4334F67F..6DA` | vis scan, feature #9 (hitchance gate!), `rage_scan_record` | set every tick, weapon or not, before Tick |
| 0x8 | `0x433561E0` / `0x433563B5`, cleared right after | `rage_final_hitchance`, `rage_scan_record` mode | 0 |
| 0x40 | `rage_final_hitchance` `0x4341C9B5` | madrillasense Lua only | `|=` when the shot gate fails |
| 0x80 | fire `0x4335615E`, quick stop | none | 0 |
| 0x100 | fire, quick stop, `rage_scan_record` `0x433606CC` | none | 0 |
| 0x800 | fire `0x43355E4E` | madrillasense, tick-end restore | already done |

C++ (rage_hooks.cpp, own_rage path; `PrologueBits` is the bit part of `NativeVisualizeScan`):
```cpp
std::uint32_t PrologueBits(std::uint8_t* object, const ws_t* ws) noexcept   // rage_createmove 0x4334F663..0x4334F6DA
{
    std::uint32_t bits = (ws->flags & 0x8000000) ? 0x20u : 0u;
    if (ws->flags & 0x4000) bits |= 4;
    else if ((bits & 0x20) ? *reinterpret_cast<const int*>(addr::dt_hitchance) > 0 : At<int>(object, obj::hitchance) > 0) bits |= 0x10;
    if (ws->flags & 8) bits |= 0x200;
    if (HeadshotOnly()) bits |= 0x400;
    return bits;
}
...
if (own_rage)
{
    At<std::uint32_t>(object, obj::flags) = PrologueBits(object, ws); // native 0x4334F66C: whole word, every tick
    NativeTargetUpdate(ws, local, cmd);
    aimbot::Tick(object, ws, cmd);          // sets 0x800 on fire, 0x40 below
    LogStatus(ws, object, aimbot::LastStatus());
    NativeVisualizeScan(object, ws, local, cmd); // can drop its own bit code now; it sets / clears only bit 1
}
```
In `aimbot::Tick`, right after `best.hitchance = FinalHitchance(obj, ws, best, best_index, required_hc, false);`:
```cpp
auto& f = At<std::uint32_t>(obj, rage::obj::flags);
if ((f & 0x10) && best.hitchance < required_hc) f |= 0x40;   // rage_final_hitchance 0x4341C9B5
```
- Placement: the reset must come after the overrides are applied (native computes `0x10` from the
  hitchance in effect for this tick) and before `aimbot::Tick` (it ORs `0x800` / `0x40` into the word).
  The `&= ~0x800` at the top of `Tick` then becomes redundant but harmless.
- Order with the readers: the visualisation scan runs right after `Tick` in `RageHook`; feature #9 runs
  later in slot 6 of the same command. Both read only the prologue bits, so setting them before `Tick`
  covers both.
- `last_rage_flags` is captured at the end of `RageHook`, before feature #9 runs, so the Lua `hc_failed`
  value shows only the rebuild's own result (same as native: feature #9's 0x40 is wiped at the next
  tick start).

## Automatic scope byte readers (fire vs quick stop)

Static IDA pass on the dump (base 0x43310000). Goal: an "On hitchance fail" mode where only the fire /
hitchance decision and the auto scope `IN_ATTACK2` block see `byte_434693D4 = 0`, while quick stop keeps
the menu value.

### Q1. Every reader of `0x434693D4`

Method: IDA xrefs, plus a raw scan of the whole image for the bytes `D4 93 46 43` (code, data and undefined
bytes). Both give the same 4 hits, all `80 3D D4 93 46 43 00` = `cmp byte_434693D4, 0` (7 bytes). No data
pointer to the byte exists, so nothing reads it through the menu element. None of these sites is inside an
IDA function (the code is not defined as functions), so "function" below is the doc name of the region.

| # | address | region | what it decides | path |
|---|---|---|---|---|
| 1 | `0x433D3DDC` | createmove hook, `fill_ctx` **pre-prediction** | weapon `mode` arg for the base-inaccuracy vfunc: `zoom_levels ? (auto_scope ? 1 : zoomLevel != 0) : 0`. The result goes to **`ws+0x160` (cone)** = GetSpread + Stand/Crouch inaccuracy(mode) (ws at `esp+0x58`, store `0x433D3EA4`) | shared: fire and quick stop (see Q2) |
| 2 | `0x433D4B4A` | createmove hook, `fill_ctx` **post-prediction** | same code, overwrites `ws+0x160` with the predicted value (store `0x433D4C12`). This is the value rage sees | shared: fire and quick stop |
| 3 | `0x4335ADE1` | exploit slot 7 (DT shift, `0x43359E37`), per-shifted-command ws rebuild | same code, writes the rebuilt ws's `+0x160` (local ws at `esp+0x80`, store `0x4335AEA9`) for each extra shifted command | DT shift only (shared by whatever runs on the shifted cmds) |
| 4 | `0x43356EED` | `rage_createmove`, auto scope block | gate of the whole auto scope block: if 0, jump `0x43357002` (skip). Then `!(ws.flags & 0x4000)`, `obj+0x178 & 0x100` (`0x43356F06`), zoomable / clip / not scoped -> `cmd.buttons |= IN_ATTACK2` | auto scope `IN_ATTACK2` only |

What is **not** a reader (checked):
- Quick stop decide `g_move_flags |= 0x10` (`0x433572F2` and the second copy `0x433576AC`): min inaccuracy is
  recomputed there from weapon vfunc 435 / 436 with `mode = ws+0xB0` (the weapon mode netvar), not from the
  auto scope byte. Unaffected by the byte.
- `rage_final_hitchance` on the fire path (bit 8 clear) reads the **now** table `obj+0xD1C`, built from
  `ws+0xC4` (real GetInaccuracy) / `ws+0xD0`. It never reads `ws+0x160`. So the final fire hitchance is
  unaffected by the byte.
- Max speed: `accurate_speed` 0x433F0C03 and movement use GetMaxSpeed (slot 442, real zoom state). No byte read.

### Q2. Where `mode` is computed and where it goes

`mode` is computed inline at each of readers 1..3 (three copies of the same code, no shared helper):
```
if weapon vfunc(zoom levels) != 0:  mode = auto_scope ? 1 : (m_zoomLevel != 0)   else mode = 0
cone = GetSpread (already in ws+0xD0) + ((m_fFlags & 6) ? vfunc 436 Crouch(mode) : vfunc 435 Stand(mode))
```
It is **not** kept as an int. It is folded into one stored float: **`ws+0x160` (cone)**. The rage tick reads the
post-prediction value (reader 2, `0x433D4C12`). Readers of `ws+0x160` (scan of every `[reg+160h]` load in the
image, incl. undefined code):

| address | region | use | path |
|---|---|---|---|
| `0x4335017C` / `0x43350242` | `rage_createmove` table build `0x433500A1..0x433502C6` (once per command, `obj+0x1BC == ws+0xAC`) | **stopped table T2** `obj+0x1114` (`this+0x111C`): inacc = `ws+0x160 - ws+0xD0` | **shared** |
| `0x433503FF` / `0x43351E4B` | `rage_createmove`, target build (first / second attempt) | copied to a local, then `0x43350A50` / `0x43352496`: `x - dist * cone / k`, clamped (per-target distance scale) | fire scan |
| `0x4335D730` / `0x4335EB9D` | `rage_scan_record` | dynamic multipoint `thr = cone * D * s * s` | fire scan, and the Early quick stop rescan |
| `0x43332729`, `0x433327F8`, `0x43332982`, `0x43334157`, `0x43334747` | `0x433320D4` second scan path (knife / taser / boost) | own table + cone | that path only |
| `0x433C1A58`, `0x433C1B22`, `0x433C1CCF`, `0x433C3701` | feature #9 (slot 6, after the tick) | own scan copy | visual / feature #9 |

T2 readers:
- `rage_scan_record` estimate (`0x4335FAEF` / `0x433600F9`): point estimate, sets `obj+0x178 |= 0x100` and
  marks the point at `0x433606CC`. Runs in the fire scan **and** in the Early rescan.
- `rage_final_hitchance` only when `obj+0x178 & 8` (`0x4341C661`): the quick stop check (a) `0x433561E0` and the
  Early rescan `0x433563B5`. **Quick stop only.**

Not fed by the cone:
- the fire `rage_final_hitchance` (bit 8 clear): now table T1 `obj+0xD14` = `ws+0xC4` (real GetInaccuracy,
  already unscoped while unscoped);
- the quick stop `g_move_flags 0x10` test (`0x433572F2` / `0x433576AC`): recomputed with `mode = ws+0xB0`.

Answer: **one computed value (`ws+0x160`, then the per-tick T2 table) feeds both** the fire scan and quick
stop. It is not recomputed per caller inside the rage tick. Zeroing the byte for the whole rage tick changes
`ws+0x160` only if it is zero before `fill_ctx` (it is computed in the createmove hook before the features);
writing it inside `RageHook` changes only reader 4 (auto scope block) for that tick, plus slot 7 (reader 3)
if it is still 0 then. (Check: if madrillasense zeroes it in `RageHook`, the cone of that tick was already
computed with the menu value, so quick stop already plans scoped.)

**Order check (confirmed).** In the createmove hook, `fill_ctx` post-prediction (reader 2, `0x433D4B4A`, store
`0x433D4C12`) runs **before** the slot 4 pass `0x433D4E3F` (`call [eax+10h]`, `edx = &ws` = `esp+0x58`), which
calls `rage_createmove`. `RageHook` (rage_hooks.cpp, `scope_mode`) writes 0 on entry and the menu value back
before it returns. So for that tick `ws+0x160` and T2 were already built with the **menu value**. Inside the
native rage tick the zeroed byte reaches **only reader 4** (`0x43356EED`, skeet's own scope press). Slot 7
(reader 3) runs after the restore.

### Q3. Smallest patch

**Native path (`original_rage`): no patch needed.** The current `RageHook` toggle already gives the split you
want: quick stop (T2 final check `0x433561E0` / Early `0x433563B5`, Early rescan, the 0x10 test) sees the menu
value through `ws+0x160`, and only the auto scope block sees 0. The fire `rage_final_hitchance` never depended on
the byte: it uses the now table (`ws+0xC4`, real GetInaccuracy). If quick stop looks "unscoped", the cause is
elsewhere, not this byte:
- Early stop target speed `accurate_speed` 0x433F0C03 = `GetMaxSpeed() * 0.34 - 1`, and the 0x10 test (mode =
  `ws+0xB0`) use the real zoom state. Unscoped AWP = the unscoped max speed. Same with the byte on.
- `own_rage` (C++ rebuild) path: `aimbot::Tick` reads `cfg_auto_scope` itself (rage_aimbot.cpp:1634, "scope
  first, shoot later" with an early `return` before fire / tickbase). Its QuickStop does not read the byte.

**Optional: avoid writing the menu byte at all** (same effect, no window where the menu value is 0):
redirect reader 4 to a madrillasense-owned mirror byte.

| address | original bytes | len | new | regs | CRC range |
|---|---|---|---|---|---|
| `0x43356EED` | `80 3D D4 93 46 43 00` (`cmp byte_434693D4, 0`) | 7 | `80 3D <&mirror, LE32> 00` | none (only flags; `eax = 1` from `0x43356EEA` is untouched) | **inside** `0x4331E000..0x43423B12`: install from dllmain before `extra()` |

`mirror` = menu byte normally, 0 while "On hitchance fail" mode is on. Leave readers 1..3 alone.

**Splitting the cone for the fire scan (not recommended).** The scoped cone also drives the fire scan
(`rage_scan_record` estimate on T2, multipoint thr `0x4335D730` / `0x4335EB9D`, target scale `0x433503FF` /
`0x43351E4B`, all `F3 0F 10 xx 60 01 00 00`, 8 bytes). T2 is shared by the fire scan estimate and the quick
stop final check, so a clean split needs a second (unscoped) T2 table in the build at `0x4335017C` /
`0x43350242`. Do it only if the fire scan itself has to pick points with the unscoped cone.
