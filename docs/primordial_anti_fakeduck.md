# primordial: fake-duck handling (RE notes)

Source: `primordial.bin` (flat x86 image, base 0x40000000), static analysis in IDA only.
Netvar offsets are pre-filled in the dump as globals (`dword_40CCxxxx`). The values are listed below.

## TL;DR

primordial has **two separate pieces of code** about fake duck. Only the first one does anything to enemies:

1. **Enemy fake-duck correction (this is the part to port).**
   * Detection `pd_is_fakeducking` @ `0x401A3BC0`: the **3 newest lag records** all have `m_flDuckAmount` strictly inside `(0, 1)` and equal to each other within `FLT_EPSILON`.
   * Correction in `player_get_eye_position` @ `0x4047F0D0`: for a detected non-local player, eye z = `origin.z + 64` (standing view height). Normally it is `origin.z + 64 - 18*duck`, i.e. it would interpolate between standing (64) and crouched (46).
   * The same detector drives the ESP flag `"FD"` (`sub_401FE5A0` @ `0x401FEC73`).
   * Nothing else is overridden: no anim, no bones, no record or tick changes.
2. **"anti fakeduck" log string** (`"activating anti fakeduck {} {} {} {}\n"`, `anti_fakeduck_bullrush_detect` @ `0x40224710`).
   * This is **not** an enemy feature. It is self-protection for primordial's *own* fake duck. The cheat ORs `IN_BULLRUSH` (1<<22) into `cmd->buttons` while fake ducking. This code detects a server that strips that bit, and then stops sending it.
   * It is documented in its own section below, in case you want it too.

Separate from both of these, the generic anim fix (`player_update_animations_records` @ `0x40486890`) linearly interpolates duck amount across choked ticks. That runs for every player and has no fake-duck-specific logic.

---

## 1. Enemy fake-duck detection

### Addresses

| addr | name (renamed in IDB) | role |
|---|---|---|
| `0x401A3BC0` | `pd_is_fakeducking` | detector (`__fastcall`, ecx = player_data*) |
| `0x401A0F10` | `get_player_data` | entity -> per-player data (`dword_4097B6C0 + idx*0xC5F0`), null if idx not in 1..64 or slot invalid |
| `0x4047F0D0` | `player_get_eye_position` | `__thiscall(player, Vector* out, matrix3x4* bones)`; about 200 call sites (aimbot, autowall, anti-aim/freestand traces, etc.) |
| `0x401FE5A0` (@`0x401FEC73`) | ESP flags | draws `"FD"` when the ESP-flag cfg `byte_408E0BA4[team*0x158]` is on and the detector is true |
| `0x401980F0` | record store | copies netvars into the record; duck amount goes to `record+0x16C` |
| `0x40486890` | `player_update_animations_records` | anim update per record (uses the same ring buffer) |

### Per-player state used (inside player_data)

Lag-record ring buffer (pointer array):

| offset | meaning |
|---|---|
| `+0x9134` | `record_t** buf` |
| `+0x9138` | capacity (power of two, `mask = cap-1`) |
| `+0x913C` | start (oldest) index |
| `+0x9140` | count |

* newest = `buf[(start + count - 1) & mask]`
* previous = `buf[(start + count - 2) & mask]`

Record fields that matter here: `+0x16C` duck amount (float), `+0x160` flags, `+0x24D74` (150772) choked ticks, `+0x24D78` sim time.
Records are created once per received server update (new simtime). *Uncertain:* I did not fully trace the push site, but the anim code treats them that way.

### Cleaned pseudo-code (exact)

```c
bool pd_is_fakeducking(player_data* pd) {             // 0x401A3BC0
    uint32_t n = pd->rec_count;                        // +0x9140
    if (n < 3) return false;
    uint32_t mask = pd->rec_cap - 1;                   // +0x9138
    uint32_t i    = pd->rec_start - 1 + n;             // newest
    float newest  = pd->rec_buf[i & mask]->duck_amount;// +0x16C
    for (int k = 0; k < 3; ++k, --i) {                 // newest, newest-1, newest-2
        float d = pd->rec_buf[i & mask]->duck_amount;
        if (!(d > 0.0f)) return false;                 // comiss 0,d ; jnb
        if (!(d < 1.0f)) return false;                 // comiss d,1 ; jnb
        if (fabsf(d - newest) > FLT_EPSILON) return false; // 0x34000000
    }
    return true;
}
```

Constants: `0.0f`, `1.0f` (`xmmword_4070F1E8`), `FLT_EPSILON = 1.1920929e-7f` (`dword_40655014 = 0x34000000`), abs mask `0x7FFFFFFF`, window = 3 records.

The detector does **not** look at `m_flDuckSpeed`, `FL_DUCKING`, on-ground state or choke count. It works because a fake-ducker's networked duck amount freezes at a mid value across consecutive server updates. A legit player crouching or uncrouching is either moving (values change) or at 0/1.

### Correction: eye position (exact)

```c
Vector* player_get_eye_position(C_CSPlayer* p, Vector* out, matrix3x4_t* bones) { // 0x4047F0D0
    if (!p) { *out = {0,0,0}; return out; }
    if (p == local) { ... origin + m_vecViewOffset, then head-bone clamp (unrelated) ... }
    player_data* pd = get_player_data(p);
    if (!pd)                       z = 64.0f;
    else if (pd_is_fakeducking(pd)) z = 64.0f;                         // <- correction
    else                           z = 64.0f - p->m_flDuckAmount * 18.0f;
    *out = { p->m_vecOrigin.x, p->m_vecOrigin.y, p->m_vecOrigin.z + z };
    return out;
}
```

* Netvars: `m_vecOrigin` = `0x138`, `m_flDuckAmount` = `0x2FBC` (global `dword_40CCA214`). Note that the eye function reads the duck amount directly at `+12220` = `0x2FBC`.
* `64.0f` = `VEC_VIEW.z`. `18.0f` = `VEC_VIEW.z - VEC_DUCK_VIEW.z` (64 - 46).
* For enemies, the eye position is built from origin plus a synthetic view height. `m_vecViewOffset` is not used for them.

Pipeline position: this is not a hook. It is the cheat's own enemy eye-pos helper, called wherever enemy eye position is needed. The detection is evaluated lazily each call, from records that the record/anim stage already built (the `FRAME_NET_UPDATE_END` / anim-fix pipeline).

### Related: generic duck interpolation in the anim fix (all players)

From `0x40486890`, when a previous record exists and neither record is on ground (`flags & FL_ONGROUND == 0` on both):

```c
// before the per-tick sim loop:
player->m_flDuckAmount = prev->duck_amount;
// each simulated choked tick i (0..choked-1):
player->m_flDuckAmount += (cur->duck_amount - prev->duck_amount) / choked;
// last tick:
player->m_fFlags = cur->flags; player->m_flDuckAmount = cur->duck_amount;
```

*Uncertain:* the ground gating in the decompile is tangled (the `+0x160 & 1` checks guard the flag re-sim, not obviously the duck lerp). I did not see fake-duck special-casing here.

### Standalone C++ port

```cpp
#include <cfloat>
#include <cmath>
#include <deque>

struct LagRecord { float sim_time; float duck_amount; int flags; int choked; /* ... */ };

struct PlayerTrack {
    std::deque<LagRecord> records;   // newest at back, push once per new simtime
};

// primordial 0x401A3BC0
inline bool is_fakeducking(const PlayerTrack& t) {
    if (t.records.size() < 3) return false;
    const float newest = t.records.back().duck_amount;
    for (size_t k = 0; k < 3; ++k) {
        const float d = t.records[t.records.size() - 1 - k].duck_amount;
        if (!(d > 0.f) || !(d < 1.f) || std::fabs(d - newest) > FLT_EPSILON)
            return false;
    }
    return true;
}

// primordial 0x4047F0D0 (enemy branch)
inline Vector enemy_eye_position(Player* p, const PlayerTrack* t) {
    constexpr float VIEW_STAND = 64.f, VIEW_DUCK_DELTA = 18.f;
    float z = VIEW_STAND;
    if (t && !is_fakeducking(*t))
        z = VIEW_STAND - p->duck_amount() * VIEW_DUCK_DELTA;
    Vector o = p->origin();
    return { o.x, o.y, o.z + z };
}
// Use enemy_eye_position() anywhere you need enemy shoot pos (autowall-from-enemy,
// freestanding traces, ESP "FD" flag = is_fakeducking()).
```

Porting notes:
* Push records only on a new `simulation_time`. The "3 equal records" test depends on that (otherwise one update would count three times).
* primordial uses a 3-record window and exact equality. If you want a faster trigger you could add `duck_speed()` or a `choked > 0` check, but **primordial does not do that**.

---

## 2. "anti fakeduck": server IN_BULLRUSH-strip detection (own fake duck)

### Addresses (names applied in the IDB)

| addr | name | role |
|---|---|---|
| `0x40224710` | `anti_fakeduck_bullrush_detect` | `cdecl(void* a, void* b, int field_off)` detector. **Caller not resolvable statically** (see below). |
| `0x401AC570` | `anti_fakeduck_allow_bullrush` | `return !g_anti_fakeduck_active;` |
| `0x401AD040` | createmove movement | ORs `IN_BULLRUSH` while the key is held (see 2.3) |
| `0x401D1890` | `fakeduck_createmove` | the fake duck; key `g_fakeduck_key` (`dword_408CD710`) |
| `0x401D2B30` | `fakelag_createmove` | normal fakelag; skipped entirely when key held + anti-FD active |
| `0x401D1810` | `fakeduck_get_view_z` | `optional<float>` view-offset z override (camera stays at 64) |
| `0x401D1870` | `is_valve_ds` | `gamerules && gamerules->m_bIsValveDS` (`+0x7C`) |
| `0x401D1860` | `fakeduck_is_running` | returns `g_fd_running` |
| `0x401A8B10` | `get_prepred_snapshot` | newest pre-prediction snapshot: `+0x00` flags, `+0x68` **m_flDuckSpeed**, `+0x6C` m_flDuckAmount, `+0x74` original cmd buttons (filled in `0x401A90C0`) |
| `0x4048DC60` | `player_spawn` handler | `g_bullrush_strip_counter = 0` on local spawn |
| `0x4017F570` | level init (detour `0x216EF0`) | `g_anti_fakeduck_active = 0` |

Globals: `g_anti_fakeduck_active` `byte_4092D7AC`, `g_bullrush_strip_counter` `dword_4079E55C`, `g_fd_running` `byte_40CA01B8`, `g_fd_force_duck` `byte_40CA01C0`, `g_fd_reached_unduck` `byte_40CA01C1`, `g_fd_last_active_time` `dword_40CA01CC`, `g_fd_view_z` `dword_40CA01C4`, `g_features_suspended` `byte_4079EC24` (key-toggled / lua-set global "suspend" flag, 53 readers; meaning *likely* panic/suspend), `cfg_bullrush_always` `byte_40920894` (config bool, only read, never written in plaintext code; *uncertain* meaning). Client-state `+0x4D30` = `m_nChokedCommands` (decoded from the xor pairs).

Readers of `g_anti_fakeduck_active` (all 5 xrefs): the detector (read + set), level-init (clear), `0x401AD040` (gate), `anti_fakeduck_allow_bullrush` (used by `fakeduck_createmove` @`0x401D1C35` and `fakelag_createmove` @`0x401D2B95`). Nothing reads it to change duck timing.

### 2.1 The caller of 0x40224710 (resolved as far as static analysis allows)

* No abs, rva, rel32 (E8/E9), xor-pair (any two dwords within 48 bytes), add-pair, not, neg, bswap or rol/ror-encoded reference exists anywhere in the 18 MB image.
* It is not in femordial's `Hooks.hpp` (detour rvas there are `0x216xxx-0x21CC60` and `0x48xxxx-0x49xxxx`), and it is not in `AddressTable.hpp` / `InlinedAddresses.hpp` (the only `0x2248xx` entries are the detector's *own* inlined logger calls).
* It sits in a run of hook detours `0x4021CCC0..0x402248F0` that also have no xrefs and whose originals live in slots `0x40CBF8B8..0x40CBFA00` (e.g. `0x40220A00` -> `dword_40CBF904`, `0x402216E0` -> `dword_40CBF914`). None of those slots are in femordial's hook table either, so **this whole group is never installed in femordial**. The original primordial loader installs them from a server-sent list that the dump does not contain.
* Directly before the detector is a **0x2AAB-byte encrypted blob** (`0x40221C65..0x4022470F`, Shannon entropy 7.97; 19 such blobs exist in .text). The caller is either the loader-installed hook or code inside that blob. Neither can be recovered statically.
* The detector itself never calls an original. So it is either a full replacement for an empty/stub game function or a callback that something else invokes. It does **not** match RecvProxy (`(CRecvProxyData*, void*, void*)`), `WriteUsercmd` (fastcall) or `FN_FIELD_COMPARE`.

Practical consequence: **in femordial `g_anti_fakeduck_active` is never set**, so primordial always injects `IN_BULLRUSH`.

What `a`/`b`/`off` are (*inferred, unverified*): two copies of the same structure, read at the same dword offset, which is a buttons field (the bit tested is `IN_BULLRUSH`). `b` (edi) is "ours" and `a` (esi) is "theirs". The trigger is `b` has the bit and `a` does not: we sent or predicted `IN_BULLRUSH`, but the authoritative copy lacks it. The per-field `off` argument suggests a table-driven field compare (prediction / netvar compare: "networked vs predicted", one callback per field). Other caveat: `m_nButtons` is not a networked netvar in CS:GO, so the server value must reach the client through something primordial's server-side component or loader provides. That part cannot be confirmed.

### 2.2 Detector (exact)

```c
void anti_fakeduck_bullrush_detect(void* a, void* b, int off) {   // 0x40224710, SEH-wrapped
    uint32_t theirs = *(uint32_t*)((char*)a + off);   // esi
    uint32_t ours   = *(uint32_t*)((char*)b + off);   // edi
    if (g_anti_fakeduck_active) return;
    C_CSPlayer* lp = local();
    if (!lp || !lp->is_alive()) return;
    if (player_time_since_spawn(lp) < 5.0f) return;   // 0x4047F410, const 0x40A00000
    if (!engine->IsActiveApp()) return;               // IVEngineClient vfunc 196 (+0x310)
    if (lp->m_fFlags & FL_FROZEN) return;             // 0x104 & 0x40
    if (!(ours & IN_BULLRUSH) || (theirs & IN_BULLRUSH)) return;
    if (++g_bullrush_strip_counter < 16) return;      // counter reset on local spawn only
    g_anti_fakeduck_active = true;                     // sticky until next level init
    log("activating anti fakeduck {} {} {} {}\n", time_since_spawn, IsActiveApp(), ours, theirs);
}
```

The counter is **not** reset between hits, only on spawn. So it is 16 mismatches per life, not 16 in a row.

### 2.3 What the flag changes (exact)

1. `0x401AD040` (every createmove):
   `if (!anti && !g_features_suspended && (fakeduck_key.active() || cfg_bullrush_always)) cmd->buttons |= IN_BULLRUSH;`
   So IN_BULLRUSH is sent the whole time the key is **held**, not only while the fake duck is cycling.
2. `fakeduck_createmove` running branch: `if (anti_fakeduck_allow_bullrush()) cmd->buttons |= IN_BULLRUSH;`
3. `fakelag_createmove` @`0x401D2B30`: `if (fakeduck_is_running()) return;` then `if (fakeduck_key.active() && !anti_fakeduck_allow_bullrush()) return;`. When the key is held but the fake duck could not start (or is between cycles), normal fakelag is **disabled** while anti-FD is active.

That is all. **No alternate timing, no duck-speed-aware pattern, no self-disable.** The fake duck keeps running with identical timing and only stops sending `IN_BULLRUSH`. Because the start condition requires `m_flDuckSpeed == 8.0` (below), the fake duck refuses to *start* again until the server lets duck speed fully recover. While the key is held and it is not running, it holds `IN_DUCK` whenever `duck_speed < 8`. That is the only "stamina" handling, and it applies with or without the flag.

### 2.4 fakeduck_createmove (0x401D1890), cleaned

`pre` = `get_prepred_snapshot()` (values before engine prediction of this cmd). `choked` = `clientstate->m_nChokedCommands`. `cmd` = current cmd. `ocmd` = `*(CUserCmd**)0x4079E4B8` = `g_prev_cmd`, the **previous** tick's finalized cmd (not the original of this one; see section 5). The B9/BA/BB/BC helpers and their inputs are resolved in section 5.

```c
bool key = fakeduck_key.active();
if (!key) g_fd_running = false;
if (g_features_suspended) { g_fd_running = false; view_z = local->m_vecViewOffset.z; return; }

if (g_fd_running && choked == 0) g_fd_running = false;    // only (re)start on a sent tick
if (!g_fd_running && key
    && !(cmd->buttons & IN_DUCK)                           // user not manually ducking
    && pre.duck_speed == 8.0f                              // FULL duck stamina required to start
    && !stub_401EA240() && !stub_401EA100()                // both return 0 in this build
    && (!is_valve_ds() || local->m_flDuckAmount >= 0.5f)
    && local->m_MoveType == MOVETYPE_WALK
    && !(pre.buttons & IN_JUMP)
    && (local->m_fFlags & FL_ONGROUND)) {
    g_fd_running = true; g_fd_force_duck = false; g_fd_reached_unduck = false;
}
if (g_fd_running) {
    static ConVar* cv = find_convar_by_hash(0x4B480A8E);   // name unknown
    if (cv->GetFloat() + local->flt_3058 > globals->curtime) // netvar @0x3058, unknown "last ... time"
        g_fd_force_duck = true;
}
int orig = cmd->buttons;

if (!g_fd_running) {
    if (key) {                                             // held but cannot start
        view_z = (cmd->buttons & IN_DUCK) ? local->m_vecViewOffset.z : 64.0f;
        if (pre.duck_speed < 8.0f || is_valve_ds()) cmd->buttons |= IN_DUCK; // wait crouched for stamina
        if (cmd->buttons != orig) repredict();             // 0x401A94E0
    } else if (globals->interval_per_tick * 8.0f + g_fd_last_active_time > globals->curtime) {
        view_z = 64.0f;                                    // keep cam 8 ticks after release
    } else view_z = none;
    return;
}

/* running */
g_fd_last_active_time = globals->curtime;
view_z = 64.0f;                                            // standing camera
if (!g_anti_fakeduck_active) cmd->buttons |= IN_BULLRUSH;
fakelag_request(1, is_valve_ds() ? 9 : 14, 0);             // 0x401D33F0: choke limit

/* shot hold-back helpers (B9/BA/BB/BC), unrelated to anti-FD */
if (opt_4079E4E1 && weapon && weapon->m_iItemDefinitionIndex != id_4097CCC4) { cmd->buttons &= ~IN_ATTACK; queued_attack = true; }
if (opt_4079E5CD) queued_attack = hold_attack = false;
if (obj_4079E4D0 && !(cmd->buttons & IN_ATTACK) && (ocmd->buttons & IN_ATTACK)
    && obj_4079E4D0->field_C8 == 9 && globals->curtime >= local->m_flNextAttack)
    { cmd->buttons |= IN_ATTACK; hold_attack = true; }
else if (hold_attack) cmd->buttons |= IN_ATTACK;

/* duck pattern */
bool duck;
if (is_valve_ds()) duck = (pre.duck_amount <= 0.1f) || g_fd_reached_unduck;
else               duck = (choked >= 7);                   // 7 ticks up, 7 ticks down, send at 14
if (duck) cmd->buttons |= IN_DUCK; else cmd->buttons &= ~IN_DUCK;
if (g_fd_force_duck) cmd->buttons |= IN_DUCK;

int shot_tick = is_valve_ds() ? 3 : 7;
if (choked == shot_tick) {
    if (queued_attack) { cmd->buttons |= IN_ATTACK; queued_attack = false; }
    else if (queued_weaponselect) { cmd->weaponselect = queued_weaponselect; queued_weaponselect = 0; }
}
if (choked == 0 && hold_attack && globals->curtime >= local->m_flNextAttack)
    { cmd->buttons &= ~IN_ATTACK; hold_attack = false; }
if (cmd->buttons != orig) repredict();
if (local->m_flDuckAmount <= 0.1f) g_fd_reached_unduck = true;
if (choked == shot_tick) g_shot_view_z = local->m_vecViewOffset.z;  // flt_40768428; visuals only, NOT the ragebot (see section 3)
```

Constants: `8.0` (duck-speed start requirement and the 8-tick camera tail), `0.5` (valve DS start duck amount), `0.1` (valve DS un-duck threshold), choke `14` / `9` (community / valve DS), duck split at `choked >= 7`, shot tick `7` / `3`, camera z `64.0` (`0x42800000`).

### 2.5 What the server plugin presumably does

Inferred from the code: the plugin **strips `IN_BULLRUSH`** from `buttons` in `OnPlayerRunCmd` (the common "anti fakeduck" fix). CS:GO's duck code skips the `m_flDuckSpeed` penalty when `IN_BULLRUSH` is held, so without it every duck toggle drains duck speed. primordial does not try to kick-proof, rate-limit or duck-speed-adapt. Nothing in its code suggests the plugin forces duck speed or kicks. Its only reaction is to stop sending a bit that has no effect anymore, presumably so it does not look suspicious or get logged. After that, the fake duck still works but stops restarting until `m_flDuckSpeed` is back at 8.

### 2.6 C++ port

```cpp
// (a) IN_BULLRUSH injection. Call in createmove after your fake duck logic.
inline bool g_anti_fd = false;          // clear on level init
inline int  g_bullrush_strips = 0;      // clear on local spawn

void fd_inject_bullrush(CUserCmd* cmd, bool fd_key_held, bool fd_running) {
    if (g_anti_fd || cheat_suspended()) return;
    if (fd_key_held || fd_running) cmd->buttons |= IN_BULLRUSH;   // primordial: key held
}

// (b) strip detector. primordial feeds it "ours" vs "authoritative" buttons; the real
// source is unresolved (see 2.1). Feed it whatever you have that reflects the server's
// view of the cmd's buttons (e.g. a server-echoed copy). UNCERTAIN data source.
void fd_on_buttons_compare(uint32_t theirs, uint32_t ours) {
    if (g_anti_fd) return;
    C_CSPlayer* lp = local();
    if (!lp || !lp->is_alive()) return;
    if (lp->m_flSimulationTime() - lp->m_flSpawnTime() < 5.f) return;
    if (!interfaces::engine->IsActiveApp()) return;
    if (lp->m_fFlags() & FL_FROZEN) return;
    if ((ours & IN_BULLRUSH) && !(theirs & IN_BULLRUSH) && ++g_bullrush_strips >= 16)
        g_anti_fd = true;
}

// (b') NOT primordial: an observable substitute you can actually feed on a stock client.
// With IN_BULLRUSH honoured, m_flDuckSpeed stays ~8 during fake duck; if the server strips
// it, the networked duck speed drops below the predicted one. Call from your netvar-compare /
// PostNetworkDataReceived for the local player while fake ducking with IN_BULLRUSH sent.
void fd_on_duckspeed_compare(float networked, float predicted, bool sent_bullrush) {
    if (sent_bullrush && predicted - networked > 0.5f)   // ponytail: threshold is a guess, tune
        fd_on_buttons_compare(0, IN_BULLRUSH);           // reuse gating + 16-count
}

// (c) fallback behaviour (exactly primordial): keep the same fake duck timing, just stop
// sending IN_BULLRUSH; refuse to START unless duck speed is full; while the key is held and
// not running, hold IN_DUCK when duck speed < 8 so stamina recovers crouched;
// disable normal fakelag while key held and g_anti_fd.
bool fd_can_start(const PrePred& pre, CUserCmd* cmd, C_CSPlayer* lp) {
    return !(cmd->buttons & IN_DUCK) && pre.duck_speed >= 8.f   // primordial: == 8.0
        && (!is_valve_ds() || lp->m_flDuckAmount() >= .5f)
        && lp->m_MoveType() == MOVETYPE_WALK && !(pre.buttons & IN_JUMP)
        && (lp->m_fFlags() & FL_ONGROUND);
}
```

For madrillasense (skeet fake duck needs `m_flDuckSpeed >= 6`): the skeet gate already plays the role of primordial's `== 8` start gate. Porting (a) + (c) gives the same behaviour as primordial: send `IN_BULLRUSH` while fake ducking, and once flagged stop sending it and keep the existing duck-speed gate. (b) is only worth wiring if you have a buttons echo. Otherwise (b') is the closest observable signal, but it is a guess and not primordial.

---

## 3. Local shoot position during fake duck

### TL;DR

The ragebot does **not** special-case fake duck for its own eye. On every command (the shot tick `choked == 7` included) it aims from:

```
eye = m_vecOrigin + m_vecViewOffset        // predicted values, after fakeduck_createmove's repredict of this cmd
eye.z = ModifyEyePosition(eye.z, head_z)   // head bone from bones rebuilt THIS cmd (per-cmd animstate update)
```

`g_shot_view_z` (`flt_40768428`), `fakeduck_get_view_z` and `g_fd_view_z` are **never read by the ragebot**. They only feed the camera (via `fakeduck_get_view_z`), the crosshair autowall damage indicator and grenade prediction.

**Formula to use on the shot tick:** `origin.z + m_vecViewOffset.z` taken from the prediction of the shot cmd itself (the one with `IN_DUCK` freshly set at `choked == 7`), **then clamped** with the CS:GO `ModifyEyePosition` rule. Use a head bone from a setup built for that same cmd (animstate updated with that cmd's angles and predicted duck amount):

```
head_z = head_bone.z + 1.7
if ((animstate.m_bLanding || animstate.m_flAnimDuckAmount != 0 || !ground) && eye.z > head_z) {
    t = clamp((|eye.z - head_z| - 4) / 6, 0, 1)
    eye.z += (head_z - eye.z) * (3t^2 - 2t^3)
}
```

During fake duck, `m_flAnimDuckAmount != 0` is basically always true, so the clamp is effectively always evaluated. Whether it actually moves the eye depends on how far the eye is above head+1.7. Near standing (choked 7 is the start of the down-phase) the eye is about 64 above the origin, while the head bone is lower. So expect a few units of pull-down, as on the server.

### Addresses (renamed in IDB)

| addr | name | role |
|---|---|---|
| `0x4047F0D0` | `player_get_eye_position` | local branch below |
| `0x40482BF0` | `local_cmd_bones` | `return g_local_cmd_bones_valid ? g_local_cmd_bones : 0` (`0x40CE4C10`, valid `0x40CE7C10`) |
| `0x40482AE0` | `local_anim_snapshot_bones` | `return byte_40CDEBE0 ? 0x40CDBBE0 : 0` (bones of `g_local_anim_snapshot` `0x40CDB550` +0x690). Default when the caller passes `bones = 0`. **Hex-Rays shows `return 0` here, which is wrong; it is a `cmovz`.** |
| `0x40485BE0` | `local_build_cmd_bones` | per-cmd local animstate update + SetupBones into `g_local_cmd_bones` |
| `0x401C3DC0` | `ragebot_createmove` | aim eye @`0x401C547C` and @`0x401C5949` (`player_get_eye_position(local, local_cmd_bones())`, then calc-angle into `cmd->viewangles`) |
| `0x40482FB0` | `local_animation_update` | the "real" local anim (cmd queue, snapshots `0x40CDB550` / `0x40CCEE60`). Clears `g_local_cmd_bones_valid` at entry. No fake-duck references. |
| `0x404874C0` | `local_anim_snapshot_build` | builds a snapshot: bones go to `snap+0x690`, valid flag at `snap+0x3690` |
| `0x401D17C0` | `fakeduck_get_shot_view_z` | `return fabs(g_shot_view_z)` (CRT thunk `0x4052FF25`, *likely* `fabs`. It is also used as fabs in `0x4019D230`). Initial value of `g_shot_view_z` is **63.0**, and it is never reset. |
| `0x401D17F0` | `fakeduck_ticks_until_send` | `return 14 - clientstate->m_nChokedCommands` |
| `0x40181EA0` | `crosshair_autowall_indicator` | reads `fakeduck_get_view_z` + `g_shot_view_z` |
| `0x40206B00` | `grenade_prediction_local` | reads `fakeduck_get_view_z` + `fakeduck_is_running` + `g_shot_view_z` |

Createmove hook order (`0x4048EF70`): ... `repredict` @`f743` -> `fakelag_request` -> **`fakeduck_createmove` @`0x4048F762`** -> **`local_build_cmd_bones` @`f767`** -> **`ragebot_createmove` @`f76c`** -> ... -> `local_animation_update` @`0x4048FAEA`. The ragebot therefore sees the origin, view offset and bones *after* the fake duck changed `IN_DUCK` and re-ran prediction for this cmd.

### player_get_eye_position, local branch (exact)

```c
// p == local
Vector eye = p->m_vecOrigin /*0x138*/ + p->m_vecViewOffset /*0x108*/;
CCSGOPlayerAnimState* as = *(void**)(p + 0x9960);
if (!bones) bones = local_anim_snapshot_bones();          // 0x40482AE0
if (as && bones) {
    if (as->byte_109 /*landing / in hit-ground anim*/ || as->flt_A4 /*m_flAnimDuckAmount*/ != 0.f
        || !ground_entity_from_handle(p->m_hGroundEntity /*0x150*/)) {   // import unresolved, *likely*
        int h = p->LookupBone("head_0");                  // string built on stack
        if (h != -1) {
            float head_z = bones[h].m[2][3] /*+0x2C*/ + 1.7f;
            if (eye.z > head_z) {
                float t = clamp((fabsf(eye.z - head_z) - 4.f) / 6.f, 0.f, 1.f);
                eye.z += (head_z - eye.z) * (t*t*3.f - t*t*2.f*t);
            }
        }
    }
}
return eye;
```

Constants: `1.7`, `4.0` (`0x40800000`), `6.0` (`0x40C00000`), `3.0` (`0x40400000`). IDA shows the last three as `dword_40800000` / `unk_40400000` because the float immediates look like image addresses. There are **no reads** of `g_fd_view_z`, `fakeduck_get_view_z`, `g_shot_view_z` or `fakeduck_is_running` in this function.

Nearly all local callers (~90 sites) pass `bones = 0`, so they clamp with the snapshot bones of the last `local_animation_update`. The ragebot is the exception: it passes `local_cmd_bones()`.

### local_build_cmd_bones (0x40485BE0), cleaned

```c
if (sub_401EA2A0()) return;                            // stub/flag (*uncertain*)
backup: layers (local+0x29A0, 0x2D8), poses (local+0x2774, 0x60), animstate (local+0x9960, 0x348),
        gpGlobals[0x00..0x40)
mdlcache_lock(local)->field_16 = 1                     // sub_401A0EA0, *likely* "allow bone setup"
as->m_iLastUpdateFrame (+0x70) = 0;
as->m_flLastUpdateTime (+0x6C) = globals->curtime - globals->interval_per_tick;   // force one tick
CCSGOPlayerAnimState::Update(as, cmd->viewangles.y, cmd->viewangles.x);           // usercall @ xor-decoded addr
if (exploit_active && ...) globals->curtime = sub_401EA140(6);   // DT/shift time fix, unrelated
setup_bones(tmp, local, &local->m_vecOrigin, GetRenderAngles?, &cmd->viewangles,
            layers, poses, 0x300 /*hitbox|attachment*/, 1.0f, 0);                  // 0x40488590
if (tmp.valid) { memcpy(g_local_cmd_bones, tmp, 0x3000); g_local_cmd_bones_valid = 1; }
restore everything (animstate via sub_40152BB0, layers, poses, globals)
```

This is the only fake-duck-relevant "local animation" work. The animstate is stepped **once per cmd** with that cmd's predicted `m_flDuckAmount`, the bones are built from it, and then **everything is restored**. The duck amount is not forced, no specific duck amount is used for the eye, and nothing is gated on `fakeduck_is_running`. I found no fake-duck reference anywhere in `0x40482350..0x40485A00` (the local anim system). The eye-clamp gate (`+0x109`, `+0xA4`) is read from the *restored* animstate, i.e. the state from the last `local_animation_update`. Because fake duck keeps anim duck amount > 0, the gate passes anyway.

### All readers of the fake-duck view globals

| symbol | reader | use |
|---|---|---|
| `g_shot_view_z` `0x40768428` | `fakeduck_createmove` @`0x401D1F19` | **write**: `= m_vecViewOffset.z` when `choked == shot_tick` (7 / 3 on Valve DS), after repredict |
| | `fakeduck_get_shot_view_z` @`0x401D17C4` | only reader, returns `fabs(g_shot_view_z)` |
| `fakeduck_get_shot_view_z` | `crosshair_autowall_indicator` @`0x40181FDE` | if `fakeduck_get_view_z()` has a value (key held / running / 8-tick tail): start = `m_vecOrigin + (0,0,shot_z)`, **no clamp**. Else `player_get_eye_position(local, 0)`. Then trace + autowall, draws the "{}-{} (HP {})"-style damage text. |
| | `grenade_prediction_local` @`0x40206CD8` | if has value **and** `fakeduck_is_running()`: start = `GetRenderOrigin + (vo.x, vo.y, shot_z)`, else `GetRenderOrigin + m_vecViewOffset`. Then the CS:GO throw formula `z += throwStrength*12 - 12` and a 2x2x2 hull trace. |
| `g_fd_view_z` `0x40CA01C4` (+has_value `0x40CA01C8`) | `fakeduck_get_view_z` @`0x401D1842` | returns the optional when the local player is alive and not suspended. Written only by `fakeduck_createmove` (64.0 / viewoffset.z / none, see 2.4). |
| `fakeduck_get_view_z` | `0x40181FBE`, `0x40206CC1` | the two visuals above |
| | `sub_401F9F50` @`0x401FA397`, `sub_40214BF0` @`0x40214D2B`, `sub_40217250` @`0x4021741D` | *not decompiled in detail.* These are in the visuals/hook range, *likely* OverrideView / CalcView camera z = 64 (the doc's "camera stays at 64"). None is in the ragebot path. |
| `fakeduck_is_running` `0x401D1860` | `0x4019D230`, `0x401A0FE0` (x3), `0x401A1CD0`, `0x401A24C0` (x2), `ragebot_createmove` @`0x401C513C`, `0x401D7430`, `0x401DAB10` | all do the same thing: `ticks += fakeduck_ticks_until_send()` (`14 - choked`) in lag-comp record validity / target-time / extrapolation tick math, because the shot reaches the server only at send. **Not eye related.** |
| | `fakelag_createmove` @`0x401D2B75` | early-out (section 2.3) |
| | `grenade_prediction_local` @`0x40206CCF` | above |
| | `sub_401C5E50` @`0x401C66EA` | indicator text (color `0xFF787878`) |
| | `sub_401EAF00` @`0x401EB23A` | when running: calls `sub_401EBE00` and returns early. *Likely* suspends the DT/exploit tick handling. |
| | `j_fakeduck_is_running` `0x4023FC70` <- `sub_4023F290` | Lua API registration |

### Uncertain

* ~~Whether the ragebot can fire on a non-shot tick.~~ **Resolved in section 5: it can.** The hold-back only ever catches manual `IN_ATTACK`. Rage shots go out on whatever choked tick the ragebot finds a hit.
* `GetRenderAngles?` argument of the setup-bones call: it is renderable vfunc 2 (`+8`).
* The ground test in the clamp gate is an unresolved import (`MEMORY[0x10]` on `m_hGroundEntity`).

### Porting note

For madrillasense: on the fake duck shot tick, aim from `origin + view_offset` of the **predicted shot cmd** (after you set `IN_DUCK` for that cmd and re-run prediction). Then apply the ModifyEyePosition clamp with a head bone built for that cmd: update the local animstate once with the cmd angles, SetupBones, then restore. Do **not** use the 64-unit camera height or the stored `g_shot_view_z` equivalent for the ragebot. primordial uses those only for visuals.

---

## 4. local_build_cmd_bones port

### 4.0 Game build

The fixup RVAs match, byte for byte, the installed `csgo/bin/client.dll` (`steam.inf`: `PatchVersion=1.38.8.1`, `ClientVersion=2000258`, `SourceRevision=8413246`, `VersionDate=Oct 12 2023`). This is the final CS:GO build (legacy branch). I checked every function below at its RVA in that file, and every signature is unique in its `.text`. The primordial image itself has no version string.

### 4.1 Functions (renamed in IDB)

| primordial | role |
|---|---|
| `0x40485BE0` `local_build_cmd_bones` | the routine (no args, uses globals) |
| `0x40488590` `setup_bones_wrapper` | `(out[0x3004], player, origin*, render_angles*, eye_angles*, layers*, poses*, mask, interp, flag)` |
| `0x4047F5C0` `invalidate_bone_cache` | inlined InvalidateBoneCache variant |
| `0x40152BB0` `animstate_copy` | field-wise `operator=` over 0x348 bytes (same as memcpy) |
| `0x40216440` `hk_animstate_update` | detour of client `0x43E9E0` (Update), original ptr `0x40CBF650` |
| `0x4021AFD0` `hk_setup_bones` | detour of client `0x3E8480` (renderable SetupBones), original `0x40CBF7E4` |
| `0x4021A740` `hk_build_transformations` / `0x40488330` | BuildTransformations override. A no-op for this call (interp = 1.0, flag = 0) |
| `0x4021A6F0` `hk_unk_bone_fn_not_installed` / `0x40488030` | overrides `m_vecOrigin`/abs origin and `m_angEyeAngles` (yaw normalised) from `g_sbw_*` during bone setup. Its original ptr `0x40CBF7FC` is **not** in Femordial's `Hooks.hpp` and nothing writes it, so in this dump the hook is **never installed**. Target unknown (thiscall, 2 args). |
| `0x40216350` `hk_modify_eye_position` | detour of client `0x43EEA0` (*likely* `CCSGOPlayerAnimState::ModifyEyePosition`: `this+0x60` check, `cmp [this+0x109]`). It skips the original when called from one specific return address (dword `0xCE8BCB8B` at the return site), i.e. primordial disables the game's own clamp at one call site and does the clamp itself (section 3). |
| `0x401A0EA0` `player_data_by_index` | primordial per-player data (stride 0xC5F0). `+4 = player`, `+0x16 = "allow animstate update"` byte, which `hk_animstate_update` checks |

Game functions (client.dll, 1.38.8.1):

| function | RVA | conv / args | signature (unique) | primordial ref |
|---|---|---|---|---|
| `CCSGOPlayerAnimState::Update` | `0x43E9E0` | vectorcall: `ecx=this`, `xmm1=yaw`, `xmm2=pitch`, 1 stack dword `bForce=0` (`retn 4`). primordial also zeroes `edx` and `xmm0`. | `55 8B EC 83 E4 F8 83 EC 18 56 57 8B F9 F3 0F 11 54 24` | inlined `0x485D6D` (xor-decoded `0x5469E9E0`), table `0xCCC15C` |
| `C_BaseEntity::SetAbsOrigin` | `0x1EA790` | thiscall `(player, const Vector*)` | `55 8B EC 83 E4 F8 51 53 56 57 8B F1 E8 ? ? ? ? 8B 7D 08 F3 0F 10 07 0F 2E 86 A0 00 00 00` (the short form also matches `0x8340E0`) | `0x4886C6`, table `0xCCBF4C` |
| `C_BaseEntity::SetAbsAngles` | `0x1EA950` | thiscall `(player, const QAngle*)` | `55 8B EC 83 E4 F8 83 EC 64 53 56 57 8B F1 E8` | `0x4886F7`, table `0xCCBF54` |
| `C_BaseAnimating::GetModelPtr` | `0x197EF0` | thiscall `(player)` -> `CStudioHdr*`. Lazily loads `player+0x2950`. | not unique (15 inlined copies). Read `*(CStudioHdr**)(player+0x2950)` instead. | `0x4885EC`, table `0xCCBFC4` |
| renderable `SetupBones` | `0x3E8480` | vtable idx 13 (`+0x34`) of `player+4`: `bool (this=player+4, matrix3x4_t* out, int max, int mask, float time)` | `55 8B EC 56 8B F1 51 8D 4E FC E8 ? ? ? ? F3 0F 10 45 14` | hooked |
| `C_BaseAnimating::LookupBone` | `0x1CF8F0` | thiscall `(player, const char*)` -> int | `55 8B EC 53 56 8B F1 57 83 BE ? ? ? ? 00 75 14` | in `player_get_eye_position`, `0x47F289` |
| `GetRenderOrigin` / `GetRenderAngles` | vtable | `player+4` vtable idx 1 (`+4`) / idx 2 (`+8`), return `const Vector&` / `const QAngle&` | n/a | |
| `entindex` | vtable | `player+8` vtable idx 10 (`+0x28`) | n/a | |

### 4.2 Offsets (decoded xor immediates / netvar globals as read in the IDB)

| what | offset | note |
|---|---|---|
| `m_PlayerAnimStateCSGO*` | player `+0x9960` | xor `0xAE8DAB30^0xAE8D3250` etc. |
| legacy `m_PlayerAnimState*` | player `+0x995C` | the Update hook calls a different original on it when client-side anim is off |
| `m_bClientSideAnimation` (*likely*) | player `+0x9B14` (netvar global `0x40CCAB50`=0x9B0C, +8) | the Update hook only runs the CSGO animstate when this is set |
| anim layers ptr | player `+0x29A0` (`CAnimationLayer*`) | 13 x 0x38 = **0x2D8** bytes |
| `m_flPoseParameter` | player `+0x2778` (global `0x40CCB370`) | 24 floats = **0x60** bytes |
| `m_vecOrigin` | `+0x138` | origin passed to SetAbsOrigin |
| `m_fEffects` | `+0xF0` (global `0x40CCA41C`) | `|= 8` (EF_NOINTERP) during setup, then restored |
| `m_flSimulationTime` | `+0x268` (global `0x40CCA3FC`) | the time SetupBones really gets (see 4.4) |
| `m_angEyeAngles` | `+0x117D0` (global `0x40CCA9EC`) | only touched by the not-installed hook |
| `m_nTickBase` | `+0x3440` | DT curtime branch only |
| bone accessor `m_pBones` | `+0x26A8` (global `0x40CCB36C`=0x274C, -0xA4) | redirected to a stack buffer, then restored |
| `m_iPrevBoneMask` (*likely*) | `+0x269C` | `= 0`, not restored |
| `m_iAccumulatedBoneMask` (*likely*) | `+0x26A0` | `= 0`, not restored |
| `m_iMostRecentModelBoneCounter` | `+0x2690` | `= 0`, not restored |
| `m_flLastBoneSetupTime` | `+0x2928` | `= -FLT_MAX` (`0xFF7FFFFF`), not restored |
| `m_pStudioHdr` | `+0x2950` | |
| `+0x9F0` (*uncertain*) | | `= 0`, not restored |
| `+0xA24` (*likely m_nCustomBlendingRuleMask*) | | `= -1`, not restored |
| `+0xA28` (*likely m_nAnimLODflags / occlusion flags*) | | `= 0`, not restored |
| `+0xA30` (*likely m_nComputedLODframe / occlusion framecount*) | | `= gpGlobals->framecount`, not restored |
| `+0xA68` (*uncertain*) | | `= 0`, not restored |
| `CStudioHdr::m_boneFlags.Base()` | hdr `+0x30` | `&= ~0x80000` (BONE_ALWAYS_PROCEDURAL) for every bone, **permanently** |
| `studiohdr_t::numbones` | `*(hdr+0) + 0x9C` | |
| `studiohdr_t::numikchains` | `*(hdr+0) + 0x11C` | only zeroed by the not-installed hook when interp < 1 or flag |
| animstate `m_pPlayer` | `+0x60` | |
| animstate `m_flLastUpdateTime` | `+0x6C` | `= curtime - interval_per_tick` |
| animstate `m_nLastUpdateFrame` | `+0x70` | `= 0` (also re-zeroed inside the Update hook) |
| animstate `m_flAnimDuckAmount` / `m_bLanding` | `+0xA4` / `+0x109` | read by the eye clamp (section 3), from the **restored** animstate |
| animstate size | `0x348` | |
| `CGlobalVarsBase` | `+0x10` curtime, `+0x20` interval_per_tick, `+0x04` framecount | first 0x40 bytes backed up and restored |
| `CUserCmd` | `+0x0C` pitch, `+0x10` yaw (`viewangles` at `+0x0C`) | |

### 4.3 What it does, exact order

```
if (stub_401EA2A0()) return;                    // always returns 0
local = GetClientEntity(GetLocalPlayer());
backup layers   = memcpy(*(local+0x29A0), 0x2D8)
backup poses    = local+0x2778, 0x60
backup animstate= memcpy(*(local+0x9960), 0x348)
backup globals  = gpGlobals[0x00..0x40)
pd = player_data_by_index(local->entindex()); pd->player = local; pd->allow_update = 1;   // primordial-internal, unlocks its Update hook
as->m_nLastUpdateFrame = 0;
as->m_flLastUpdateTime = gpGlobals->curtime - gpGlobals->interval_per_tick;          // force exactly one tick of delta
CCSGOPlayerAnimState::Update(as, cmd->viewangles.y, cmd->viewangles.x, false);       // cmd angles as they are BEFORE the ragebot
if (dt_bind_active && !hs_bind_active(?) && exploit_ready() && *(float*)(local+0x3058) != curtime)
    gpGlobals->curtime = (local->m_nTickBase - shift(6)) * interval;                 // DT only, *uncertain* binds
setup_bones_wrapper(tmp, local, &local->m_vecOrigin, &local->GetRenderAngles(), &cmd->viewangles,
                    *(local+0x29A0) /*post-update layers*/, local+0x2778 /*post-update poses*/,
                    0x300, 1.0f, false);
if (tmp.valid) { memcpy(g_local_cmd_bones, tmp, 0x3000); g_local_cmd_bones_valid = 1; }
pd->allow_update = 0; pd->player = 0;
restore layers, poses, animstate (animstate_copy), globals[0x00..0x40)
```

`setup_bones_wrapper` (`0x40488590`):

```
memset(buf, 0, 0x3000)                          // 256 bones
if (!player || g_skip[idx]) goto out;           // byte_40CE7C90, set elsewhere
hdr = GetModelPtr(player); if (!hdr) goto out;
ro = GetRenderOrigin(); ra = GetRenderAngles();  // backups (copied by value)
backup layers 0x2D8, poses 0x60, m_fEffects, bone accessor m_pBones (+0x26A8)
SetAbsOrigin(*origin);                           // = m_vecOrigin
SetAbsAngles({0, render_angles->y, 0});
memcpy(*(player+0x29A0), layers, 0x2D8); poses <- poses arg   // same data here, they are already the post-Update ones
m_fEffects |= EF_NOINTERP (8);
invalidate_bone_cache: +0x2928 = -FLT_MAX, +0x2690 = 0;
+0xA68 = 0; +0x9F0 = 0; +0xA24 = -1; +0xA28 = 0; +0xA30 = gpGlobals->framecount; +0x269C = 0; +0x26A0 = 0;
for (i < hdr->studio->numbones) hdr->boneFlags[i] &= ~BONE_ALWAYS_PROCEDURAL;
m_pBones (+0x26A8) = buf;                        // game writes bones into buf
g_sbw_active[idx] = 1; g_sbw_eye_angles[idx] = *eye_angles; g_sbw_origin[idx] = *origin;
g_sbw_interp[idx] = 1.0f; g_sbw_flag2[idx] = 0;
renderable->SetupBones(nullptr, 256, 0x300, -1.0f);   // hk_setup_bones replaces time with m_flSimulationTime
g_sbw_active[idx] = 0;
SetAbsOrigin(ro); SetAbsAngles(ra); restore layers, poses, m_fEffects, m_pBones;
out: memcpy(out, buf, 0x3000); out[0x3000] = 1;      // valid is set even on early-out (zero bones)
```

### 4.4 Answers

1. **Calls**: Update (`0x43E9E0`, vectorcall, `ecx=as`, `xmm1=yaw`, `xmm2=pitch`, `push 0`), SetAbsOrigin (`0x1EA790`), SetAbsAngles (`0x1EA950`), GetModelPtr (`0x197EF0`), renderable SetupBones (vtable `+0x34`, client `0x3E8480`), GetRenderOrigin/GetRenderAngles (vtable `+4`/`+8` of `player+4`). InvalidateBoneCache is inlined (`+0x2928`/`+0x2690`). There is no game call for layers or poses: they are plain memcpys.
2. **Fields**: see 4.2.
3. **Backup/restore**: layers 0x2D8, poses 0x60, animstate 0x348, globals 0x40 (only curtime is changed, and only on the DT path; frametime, realtime, framecount and interp are untouched). The wrapper also restores abs origin/angles, `m_fEffects` and `m_pBones`. The bone-cache invalidation, LOD/occlusion fields and BONE_ALWAYS_PROCEDURAL clear are **left changed**.
4. **Head bone**: `LookupBone("head_0")` (client `0x1CF8F0`), in `player_get_eye_position`. It uses `bones[h].m[2][3]` (+0x2C). Bones: max 256, buffer 0x3000. Mask `0x300` = BONE_USED_BY_HITBOX | BONE_USED_BY_ATTACHMENT. Time: `-1.0f` is passed, and the SetupBones hook replaces it with `m_flSimulationTime` (`+0x268`).
5. **Call site**: only `0x4048F767` in the createmove hook `0x4048EF70`. The order is: repredict if the cmd changed (`sub_401A94E0` @`f743`), `sub_401AC260`, `sub_401D33F0(0,-1,0)`, `fakeduck_createmove`, **`local_build_cmd_bones`**, `ragebot_createmove`, ... then `local_animation_update` at the end. Inputs: `g_cmd` (`0x4079E4BC`) `viewangles` (pitch `+0x0C`, yaw `+0x10`) as they are before the ragebot writes its aim, i.e. the user/view angles at that point. Duck amount: nothing is passed. Update reads the player's predicted `m_flDuckAmount` (`+0x2FBC`) itself, so it is whatever prediction (re-run by fakeduck_createmove) left on the entity. The base animstate is the one from the previous `local_animation_update`.
6. **Build**: 1.38.8.1 / 2000258 (Oct 12 2023), see 4.0.

### 4.5 C++ port (madrillasense, x86 MSVC)

Call it from the skeet rage-tick hook after prediction and before the aim, with the predicted local player and the cmd being built.

```cpp
#include <cstdint>
#include <cstring>
#include <cfloat>

namespace cmd_bones
{
    struct vec3 { float x, y, z; };
    struct matrix3x4 { float m[3][4]; };

    // client.dll 1.38.8.1 RVAs (resolve once: base + rva, or by the signatures in 4.1)
    constexpr std::uintptr_t rva_update        = 0x43E9E0;
    constexpr std::uintptr_t rva_set_abs_origin = 0x1EA790;
    constexpr std::uintptr_t rva_set_abs_angles = 0x1EA950;
    constexpr std::uintptr_t rva_lookup_bone    = 0x1CF8F0;

    // player
    constexpr int o_animstate = 0x9960, o_layers = 0x29A0, o_poses = 0x2778, o_origin = 0x138,
                  o_effects = 0xF0, o_simtime = 0x268, o_studiohdr = 0x2950, o_bones_ptr = 0x26A8,
                  o_bone_counter = 0x2690, o_last_bone_time = 0x2928, o_prev_mask = 0x269C, o_accum_mask = 0x26A0;
    // animstate
    constexpr int as_last_time = 0x6C, as_last_frame = 0x70, as_size = 0x348;
    constexpr int layers_size = 13 * 0x38, poses_size = 24 * 4;

    inline matrix3x4 g_bones[256];
    inline bool g_valid = false;

    template <class T> T& at(void* p, int o) { return *reinterpret_cast<T*>(static_cast<std::uint8_t*>(p) + o); }

    inline void update_animstate(void* as, float yaw, float pitch, std::uintptr_t fn)
    {
        __asm {
            push 0              // bForce
            mov ecx, as
            xor edx, edx
            xorps xmm0, xmm0
            movss xmm1, yaw
            movss xmm2, pitch
            call fn
        }
    }

    // globals: CGlobalVarsBase*; cmd_angles: &cmd->viewangles (pitch, yaw, roll)
    inline void build(void* local, std::uint8_t* globals, const float* cmd_angles, std::uintptr_t client)
    {
        g_valid = false;
        void* as = at<void*>(local, o_animstate);
        void* layers = at<void*>(local, o_layers);
        if (!as || !layers) return;

        alignas(16) std::uint8_t b_layers[layers_size], b_poses[poses_size], b_as[as_size], b_globals[0x40];
        std::memcpy(b_layers, layers, layers_size);
        std::memcpy(b_poses, &at<std::uint8_t>(local, o_poses), poses_size);
        std::memcpy(b_as, as, as_size);
        std::memcpy(b_globals, globals, 0x40);

        float& curtime = *reinterpret_cast<float*>(globals + 0x10);
        const float interval = *reinterpret_cast<float*>(globals + 0x20);

        // ponytail: skeet's own Update hook (if any) must let this call through; primordial needed its pd+0x16 unlock flag
        at<int>(as, as_last_frame) = 0;
        at<float>(as, as_last_time) = curtime - interval;
        update_animstate(as, cmd_angles[1], cmd_angles[0], client + rva_update);
        // primordial's DT curtime override would go here (only with an active tickbase shift)

        // --- setup_bones_wrapper ---
        using vfn0 = void* (__thiscall*)(void*);
        void* rend = static_cast<std::uint8_t*>(local) + 4;
        auto vt = *reinterpret_cast<void***>(rend);
        const vec3 ro = *static_cast<vec3*>(reinterpret_cast<vfn0>(vt[1])(rend));   // GetRenderOrigin
        const vec3 ra = *static_cast<vec3*>(reinterpret_cast<vfn0>(vt[2])(rend));   // GetRenderAngles

        void* hdr = at<void*>(local, o_studiohdr);                 // GetModelPtr() in primordial
        if (!hdr) { std::memcpy(layers, b_layers, layers_size); goto restore; }
        {
            const int effects = at<int>(local, o_effects);
            void* bones_ptr = at<void*>(local, o_bones_ptr);

            using set_vec = void(__thiscall*)(void*, const vec3*);
            const vec3 org = at<vec3>(local, o_origin);
            const vec3 ang{ 0.f, ra.y, 0.f };
            reinterpret_cast<set_vec>(client + rva_set_abs_origin)(local, &org);
            reinterpret_cast<set_vec>(client + rva_set_abs_angles)(local, &ang);

            at<int>(local, o_effects) |= 8;                        // EF_NOINTERP
            at<float>(local, o_last_bone_time) = -FLT_MAX;
            at<int>(local, o_bone_counter) = 0;
            at<int>(local, 0xA68) = 0;                             // (?) as primordial
            at<int>(local, 0x9F0) = 0;                             // (?)
            at<int>(local, 0xA24) = -1;                            // likely m_nCustomBlendingRuleMask
            at<int>(local, 0xA28) = 0;                             // likely LOD / occlusion flags
            at<int>(local, 0xA30) = *reinterpret_cast<int*>(globals + 0x04);   // framecount
            at<int>(local, o_prev_mask) = 0;
            at<int>(local, o_accum_mask) = 0;

            const int nbones = at<int>(*static_cast<void**>(hdr), 0x9C);
            auto* flags = at<std::uint32_t*>(hdr, 0x30);
            for (int i = 0; i < nbones; ++i) flags[i] &= ~0x80000u; // BONE_ALWAYS_PROCEDURAL, never restored (as primordial)

            static matrix3x4 tmp[256];
            std::memset(tmp, 0, sizeof(tmp));
            at<void*>(local, o_bones_ptr) = tmp;

            // primordial: time -1 is swapped for m_flSimulationTime by its SetupBones hook. Pass it directly.
            using setup_fn = bool(__thiscall*)(void*, matrix3x4*, int, int, float);
            reinterpret_cast<setup_fn>(vt[13])(rend, nullptr, 256, 0x300, at<float>(local, o_simtime));
            // ponytail: goes through skeet's SetupBones hook if it vtable/detour-hooks it; call client+0x3E8480 directly if that interferes

            reinterpret_cast<set_vec>(client + rva_set_abs_origin)(local, &ro);
            reinterpret_cast<set_vec>(client + rva_set_abs_angles)(local, &ra);
            at<int>(local, o_effects) = effects;
            at<void*>(local, o_bones_ptr) = bones_ptr;

            std::memcpy(g_bones, tmp, sizeof(g_bones));
            g_valid = true;
        }
        std::memcpy(layers, b_layers, layers_size);
    restore:
        std::memcpy(&at<std::uint8_t>(local, o_poses), b_poses, poses_size);
        std::memcpy(as, b_as, as_size);
        std::memcpy(globals, b_globals, 0x40);
    }

    // ModifyEyePosition clamp (section 3) with g_bones. animstate = the restored one.
    inline float clamp_eye_z(void* local, float eye_z, bool on_ground, std::uintptr_t client)
    {
        void* as = at<void*>(local, o_animstate);
        if (!g_valid || !as) return eye_z;
        if (!(at<bool>(as, 0x109) || at<float>(as, 0xA4) != 0.f || !on_ground)) return eye_z;
        using lookup_fn = int(__thiscall*)(void*, const char*);
        static int head = -1;
        if (head < 0) head = reinterpret_cast<lookup_fn>(client + rva_lookup_bone)(local, "head_0");
        if (head < 0) return eye_z;
        const float head_z = g_bones[head].m[2][3] + 1.7f;
        if (eye_z <= head_z) return eye_z;
        float t = ((eye_z - head_z) - 4.f) / 6.f;
        t = t < 0.f ? 0.f : (t > 1.f ? 1.f : t);
        return eye_z + (head_z - eye_z) * (t * t * (3.f - 2.f * t));
    }
}
```

Notes for the port:

* Primordial does not use the `head` cache. It calls `LookupBone("head_0")` every time. The cache above is safe only while the model doesn't change (*reset on model change*).
* The not-installed hook (`0x40488030`) would also force `m_angEyeAngles = cmd angles` (yaw normalised to [-180, 180]) and `m_vecOrigin` during bone setup. It is not active in this dump, so the port leaves it out.
* Uncertain: names of `+0x9F0`, `+0xA24`, `+0xA28`, `+0xA30`, `+0xA68`, `+0x269C`, `+0x26A0` (the values written are exact). The DT branch bind objects (`0x407A5F40`, `0x407A4F90`) and `exploit_ready` (`sub_401EA2B0`) are not resolved.
* `GetRenderAngles().y` for the local player after this Update is *likely* the animstate foot yaw (`+0x80`). primordial uses the vfunc, and so does the port.

---

## 5. Fake duck shot timing

### TL;DR

* **Rage shots are never held back.** `fakeduck_createmove` runs *before* `ragebot_createmove` in the same cmd. The ragebot fires (`cmd->buttons |= IN_ATTACK`) on **any** choked tick where it finds a hit from that cmd's predicted eye (section 3). It has no `choked == 7`, `fakeduck_is_running` or `g_fd_*` gate. Its only fake-duck awareness is `+= 14 - choked` in lag-comp tick math. It also does not rewrite an earlier cmd like skeet does.
* **The hold-back is for manual shots only.** User `IN_ATTACK` with the gun ready (`g_attacking`) is stripped on every running tick and re-inserted once at `choked == shot_tick` (7 community / 3 Valve DS). The revolver is exempt. The queue is dropped if the ragebot had a target on the previous tick, and also whenever the fake duck is not running.
* **Grenades:** a released throw is held (`IN_ATTACK` kept) until the next `choked == 0`, then released. CS:GO throws about 0.1 s after release, which is about 6-7 ticks at 64 tick, so it lands around the high-eye tick (*inferred*).
* **Weapon switch queue is dead.** `g_fd_queued_weaponselect` is read at the shot tick but never written non-zero in plaintext code.
* None of the "opt_" globals are menu items. They are per-tick runtime state (table below).

### 5.1 Addresses (renamed in IDB)

| addr | name | what it is |
|---|---|---|
| `0x4079E4B8` | `g_prev_cmd` (was `ocmd`) | `CUserCmd*` of the **previous** tick (its final buttons, after all features). Set in `createmove_main` @`0x4048F05C`: `g_prev_cmd = g_cmd; g_cmd = this_cmd`. Also the `this` of `get_local_player`, so the context struct starts here. |
| `0x4079E4BC` | `g_cmd` | current cmd |
| `0x4079E4CC` | `g_local_weapon` | active weapon (`ctx_update_weapon_and_attacking`) |
| `0x4079E4D0` | `g_local_weapon_info` (was `obj_4079E4D0`) | `CCSWeaponInfo*`. **`+0xC8` = weapon type, 9 = `WEAPONTYPE_GRENADE`** (0 = knife is tested the same way in `update_can_fire`). |
| `0x4079E4D4` | `g_can_fire` (byte) | weapon ready to shoot this cmd, from `update_can_fire` `0x401A8600`: next attack / next primary / clip / burst / revolver cock time / shot-delay counter. Grenades have clip -1, so this is false for them (*inferred*). |
| `0x4079E4E0` | `g_burst_shot_pending` | burst weapon with `m_iBurstShotsRemaining > 0` and its burst time reached |
| `0x4079E4E1` | `g_attacking` (was `opt_4079E4E1`) | **"this cmd fires a shot"**, see 5.2. Not a menu item. |
| `0x4079E5CD` | `g_rage_shot_this_tick` (was `opt_4079E5CD`) | **"the ragebot engaged a target this tick"**. Cleared at `ragebot_createmove` entry (`0x401C3DF2`) and set at `0x401C4549` (target selected, entering the aim/fire stage), `0x401C5BC4` (fire) and `0x401C255A`/`0x401C27C5` (secondary aim routine `0x401C2110`). `fakeduck_createmove` therefore sees the **previous** tick's value. Not a menu item. |
| `0x4097CCC4` | `g_itemdef_revolver` (was `id_4097CCC4`) | item def looked up by the xor-decrypted name `"weapon_revolver"` (`0x4046F262`), i.e. 64 |
| `0x40CA01B9` | `g_fd_queued_attack` | manual shot waiting for the shot tick |
| `0x40CA01BA` | `g_fd_hold_attack` | grenade throw being held |
| `0x40CA01BB` | `g_fd_unused_bb` | only ever zeroed |
| `0x40CA01BC` | `g_fd_queued_weaponselect` | only zeroed or read: dead |
| `0x401808A0` | `ctx_update_weapon_and_attacking(bool calc_attacking, ...)` | refreshes weapon / weapon info. With `calc_attacking` it also computes `g_attacking`. |
| `0x4021AF60` | `hook_pred_weapon_postframe` | detour of `client+0x20DC70` (femordial `Hooks.hpp`). While `g_in_engine_prediction` (`0x40C9F8F0`, set by `engine_prediction_run` `0x401A8E60`) is set, it calls `ctx_update_weapon_and_attacking(1)` and then `weapon->vfunc[0x1E4/4]` (*identity of the hooked function uncertain*) |
| `0x401A9530` | `update_can_fire_and_predict` | `update_can_fire()`, Lua callbacks, `engine_prediction_run(1)` |
| `0x401D33F0` | `fakelag_request(bool choke, int limit, bool force)` | `g_fakelag_choke` (`0x40CA01E9`) `= choke && choked < min(limit, max)`. The max is clamped (`sub_401D2A40`: 8 on Valve DS, else a convar, *likely* `sv_maxusrcmdprocessticks`-related). |
| `0x40210E90` | `manual_shot_recoil_comp` | `if (g_attacking && !g_rage_shot_this_tick && cfg_ragebot_enabled) viewangles -= aimpunch * weapon_recoil_scale` |
| `0x4079F308` | `cfg_ragebot_enabled` | keybind/bool object (vtable `0x4063F3AC`, `+0x24` = active). Gates `ragebot_createmove` (`0x401C3F57`). *Name inferred from usage; label string not decrypted.* |
| `0x4079F5F4` | `cfg_rage_autofire` | if 0 and `!g_attacking`, the ragebot does nothing (`0x401C40AA`). *Name inferred.* |
| `0x4048EF70` | `createmove_main` | the CreateMove detour (`client+0x305740`) |

### 5.2 Who sets what, per cmd (order inside `createmove_main`)

1. `g_prev_cmd = g_cmd; g_cmd = cmd` (`0x4048F05C`). Then `ctx_update_weapon_and_attacking(0)` refreshes the weapon pointers only.
2. Movement features (`0x401AD040`: user buttons, `IN_BULLRUSH`, etc.).
3. `update_can_fire_and_predict` (`0x4048F184`): computes `g_can_fire` / `g_burst_shot_pending`, then runs engine prediction of this cmd. Inside prediction the hook computes:
   ```c
   g_attacking = g_burst_shot_pending
              || (g_can_fire && ((cmd->buttons & IN_ATTACK)
                  || (def == REVOLVER && (cmd->buttons & IN_ATTACK2)
                      && !(cfg_ragebot_enabled.active() && !g_features_suspended))));
   ```
   So it reflects the **user's** buttons for this cmd (plus burst continuation). If the hook does not run (prediction skipped), the value from the last tick is kept (*edge case*).
4. Repredict if changed, then `fakelag_request(0, -1, 0)`.
5. **`fakeduck_createmove`** (`0x4048F762`): sees `g_attacking` from step 3 and `g_rage_shot_this_tick` from the **previous** tick.
6. `local_build_cmd_bones` (`0x4048F767`).
7. **`ragebot_createmove`** (`0x4048F76C`): clears `g_rage_shot_this_tick`. On a shot it does `if (!g_attacking) { cmd->buttons |= IN_ATTACK; g_attacking = 1; } g_rage_shot_this_tick = 1;` (`0x401C5BA4`).
8. Later features read the final state. `0x401CEDE0`: `g_rage_shot_this_tick || g_attacking` latches on-shot flags. `0x401CA340` (AA / fakelag manager): skips on `g_attacking`. `fakelag_createmove` returns early while the fake duck is running, so a shot never forces a send during the cycle. `manual_shot_recoil_comp`.

### 5.3 The ragebot while fake ducking (exact)

* No fire gate on the fake duck. All `fakeduck_is_running` callers in the aim path (`0x401C513C`, `0x4019D230`, `0x401A0FE0`, `0x401A1CD0`, `0x401A24C0`, `0x401D7430`, `0x401DAB10`) only do `arrival_tick += fakeduck_ticks_until_send()` (`14 - choked`). This is for record validity and extrapolation, because the shot reaches the server only when the packet is sent.
* The only `choked` test in `ragebot_createmove` is `0x401C4475`. **It is not fake-duck related:** `if (aa_key 0x408CCE90 && aa_mode 0x408D5544 && g_last_exploit_choke 0x40CA01F0 > 0 && choked < 1) { if (g_attacking) { cmd->buttons &= ~IN_ATTACK; g_attacking = 0; } skip; }`. `0x40CA01F0` is written only by the exploit module (`0x401EB6D0`). Side effect: with that AA/exploit setup active, the ragebot never fires on `choked == 0`, fake duck or not.
* The IN_ATTACK for a rage shot comes from the ragebot itself, in the same cmd, together with `cmd->viewangles` (aim minus recoil) and `cmd->tick_count`. Nothing queues or moves it.
* Consequence: a rage shot goes out on the first tick of the cycle where the predicted eye sees a hit. In practice that is usually during the rise (`choked` 0..6) or the start of the descent.

### 5.4 fakeduck_createmove shot block (exact, running branch only)

```c
// after fakelag_request(1, valve ? 9 : 14, 0)
if (g_attacking && g_local_weapon && weapon->m_iItemDefinitionIndex != g_itemdef_revolver) {
    cmd->buttons &= ~IN_ATTACK;
    g_fd_queued_attack = 1; g_fd_unused_bb = 0; g_fd_queued_weaponselect = 0; g_fd_hold_attack = 0;
}
if (g_rage_shot_this_tick /* previous tick */) {
    g_fd_queued_attack = 0; g_fd_unused_bb = 0; g_fd_queued_weaponselect = 0; g_fd_hold_attack = 0;
}
if (g_local_weapon_info && !(cmd->buttons & IN_ATTACK) && (g_prev_cmd->buttons & IN_ATTACK)
    && g_local_weapon_info->type == WEAPONTYPE_GRENADE && globals->curtime >= local->m_flNextAttack) {
    cmd->buttons |= IN_ATTACK;                    // user let go: keep the pin in
    g_fd_hold_attack = 1; g_fd_queued_weaponselect = 0; g_fd_queued_attack = 0;
} else if (g_fd_hold_attack) cmd->buttons |= IN_ATTACK;

/* duck pattern (2.4) */

int shot_tick = is_valve_ds() ? 3 : 7;
if (choked == shot_tick) {
    if (g_fd_queued_attack) { cmd->buttons |= IN_ATTACK; g_fd_queued_attack = 0; }
    else if (g_fd_queued_weaponselect) { cmd->weaponselect = g_fd_queued_weaponselect; g_fd_queued_weaponselect = 0; } // dead
}
if (choked == 0 && g_fd_hold_attack && globals->curtime >= local->m_flNextAttack) {
    cmd->buttons &= ~IN_ATTACK; g_fd_hold_attack = 0;   // release -> throw ~0.1 s later
}
```
Not-running branch: all four (`queued`, `hold`, `bb`, `weaponselect`) are zeroed every tick. `choked` = `clientstate->m_nChokedCommands` **before** this cmd (0 = first cmd after a send).

### 5.5 Per-tick timeline (community: choke limit 14, cycle of 15 cmds)

| choked | IN_DUCK | send | manual IN_ATTACK (gun ready) | rage | grenade |
|---|---|---|---|---|---|
| 0 | off | no | stripped + queued | fires if it can hit | held throw released here |
| 1..6 | off (eye rising) | no | stripped + queued | fires if it can hit | held |
| **7** | on (first down tick) | no | **queued shot inserted** (a click on this tick also passes) | fires if it can hit | held |
| 8..13 | on | no | stripped + queued for the **next** cycle's 7 | fires if it can hit | held |
| 14 | on | **yes** | stripped + queued | fires if it can hit | held |

Valve DS: limit 9 (further clamped to 8 by `sub_401D2A40`, *uncertain* effective value), duck while `pre.duck_amount <= 0.1 || g_fd_reached_unduck`, shot tick 3. `g_shot_view_z` is sampled on the shot tick (visuals only, section 3).

Per weapon:
* **Rifle / pistol / sniper, manual:** one shot per cycle, at tick 7. Holding the button gives one `IN_ATTACK` tick per cycle, i.e. one bullet per 15 cmds. The queue is cancelled if the ragebot engaged a target on the previous tick, so a manual click and a rage shot never both fire.
* **Rage:** fires on any tick (5.3).
* **Revolver:** exempt from the strip, so the user's `IN_ATTACK` passes on every tick (the cock needs a continuous hold). Manual revolver shots are therefore *not* moved to tick 7.
* **Burst (Glock / FAMAS burst):** follow-up burst rounds set `g_attacking`, so `IN_ATTACK` gets stripped and queued. The engine fires burst rounds from `m_fNextBurstShot` regardless of the button, so the strip does nothing and the queue adds one extra click at tick 7 (*inferred from SDK behaviour*).
* **Grenade:** `g_can_fire` is false for grenades (clip -1), so no strip. Pulling the pin passes through. The release is held to the next `choked == 0`.
* **Weapon switch:** not delayed (the queue is dead).
* **Edge case (*inferred from static flow, untested*):** with `cfg_rage_autofire` off, the ragebot only works while the user holds attack. The fake duck strips that `IN_ATTACK`. The ragebot sees `g_attacking == 1`, so it does not add it back, but it still sets `g_rage_shot_this_tick`. Next tick that cancels the queue. While a target stays engaged, the manual shot never fires during the cycle.

### 5.6 Port recipe

#### Lua (`setup_command`, before skeet's ragebot), plugs into `step()` of `madrillasense/lua/anti_fakeduck_bypass.lua`

Put it in the running branch, **after** the `cmd.in_duck` line. It is primordial-exact for manual shots and grenades. It does nothing to rage shots, and neither does primordial.

```lua
local queued, hold, prev_attack = false, false, false
local rage_prev, rage_now = false, false -- primordial g_rage_shot_this_tick, one tick late on purpose
client.set_event_callback("aim_fire", function() rage_now = true end) -- runs after setup_command, same cmd

local function can_fire(lp, wpn, curtime) -- approximation of update_can_fire (no burst / revolver cock)
    local clip = entity.get_prop(wpn, "m_iClip1") or -1
    return clip > 0 and curtime >= (entity.get_prop(lp, "m_flNextAttack") or 0)
        and curtime >= (entity.get_prop(wpn, "m_flNextPrimaryAttack") or 0)
end
local grenade_def = { [43]=1, [44]=1, [45]=1, [46]=1, [47]=1, [48]=1, [68]=1 } -- flash he smoke molotov decoy inc TA

-- in step(): call every tick (also when not running)
local function shot_timing(cmd, lp, running, choked, valve)
    rage_prev, rage_now = rage_now, false
    if not running then queued, hold = false, false; prev_attack = held(cmd.in_attack); return end
    local wpn = entity.get_player_weapon(lp)
    local curtime = globals.curtime()
    if wpn then
        local def = bit.band(entity.get_prop(wpn, "m_iItemDefinitionIndex") or 0, 0xFFFF)
        if held(cmd.in_attack) and can_fire(lp, wpn, curtime) and def ~= 64 then
            cmd.in_attack = 0; queued, hold = true, false
        end
        if rage_prev then queued, hold = false, false end
        if not held(cmd.in_attack) and prev_attack and grenade_def[def]
            and curtime >= (entity.get_prop(lp, "m_flNextAttack") or 0) then
            cmd.in_attack = 1; hold, queued = true, false
        elseif hold then cmd.in_attack = 1 end
    end
    local shot_tick = valve and 3 or 7
    if choked == shot_tick and queued then cmd.in_attack = 1; queued = false end
    if choked == 0 and hold and curtime >= (entity.get_prop(lp, "m_flNextAttack") or 0) then
        cmd.in_attack = 0; hold = false
    end
    prev_attack = held(cmd.in_attack)
end
```

Differences from primordial (all small):
* `aim_fire` only fires on an actual shot. primordial's flag is set as soon as the ragebot engages a target. So the Lua cancels the manual queue less often.
* `prev_attack` is the Lua-side final `in_attack`, without skeet's rage `IN_ATTACK`. This only matters for grenades, and the ragebot does not throw them, so it is equivalent.
* `can_fire` ignores burst follow-ups and the revolver cock (the revolver is exempt anyway).
* Lua cannot repredict. This assumes skeet predicts after `setup_command`, so its ragebot sees the new `in_duck` (the existing script relies on the same thing).

Turn skeet's **Duck peek assist off**. The script is the fake duck. Otherwise skeet's own shot handling on top changes the timing.

#### C++ (madrillasense), after skeet's ragebot: `rage_createmove` vtable `0x43472A00` slot 4

**primordial-exact: do not touch rage shots.** All the hook should do is tell the Lua (or a C++ port of the block above) whether skeet's ragebot fired this cmd, which is a better `rage_now` than `aim_fire`:

```cpp
// wrap slot 4: snapshot buttons, call original, compare
int before = cmd->buttons;
o_rage_createmove(thisptr, ...);
g_fd_rage_shot_this_tick = (cmd->buttons & IN_ATTACK) && !(before & IN_ATTACK); // consumed next tick
// (re-choke on shot already exists: skeetsdk.rage_hold_choke; primordial never sends on a shot mid-cycle either)
```

**Optional, NOT primordial: rage fires only on the shot tick.** This is for when you want every rage shot from the highest eye:

```cpp
if (fd_running && g_fd_rage_shot_this_tick && choked != shot_tick) {
    cmd->buttons &= ~IN_ATTACK;
    cmd->viewangles = viewangles_before;   // snapshot before o_rage_createmove: hide the aim on a non-shot cmd
    cmd->tick_count = tick_count_before;
}
```
Skeet re-aims every cmd, so it simply fires again on tick 7 if the target is still hittable from tick 7's eye. *Uncertain:* skeet's internal shot bookkeeping (the `aim_fire` event, shot counter, miss reasons, on-shot AA state) will believe a shot happened on the stripped tick. Expect phantom `aim_fire` / "?" misses unless that state is also reset.

### 5.7 Uncertain

* `client+0x20DC70` (the function `hook_pred_weapon_postframe` replaces) is not identified. `weapon->vfunc[0x1E4/4]` is *likely* `UpdateAccuracyPenalty`.
* Config labels for `cfg_ragebot_enabled` / `cfg_rage_autofire` / `0x408CCE90` / `0x408D5544` are not decrypted. The names come from usage only.
* The grenade throw delay (0.1 s) comes from the CS:GO SDK, not this binary.
* The effective Valve DS choke limit (9 requested, clamp unknown).

## Netvar/offset table (from the dump)

| name | offset | global |
|---|---|---|
| m_fFlags | 0x104 | dword_40CCA1C0 |
| m_vecViewOffset | 0x108 | dword_40CCA120 |
| m_vecOrigin | 0x138 | dword_40CCA410 (also direct) |
| m_flSimulationTime | 0x268 | (direct) |
| m_MoveType | 0x25C | dword_40CCA4C4 |
| m_lifeState | 0x25F | (direct) |
| m_flDuckAmount | 0x2FBC | dword_40CCA214 |
| m_flDuckSpeed | 0x2FC0 | dword_40CCA218 (only used in local fake duck / prediction) |
| m_flNextAttack | 0x2D80 | dword_40CCB32C |
| m_iItemDefinitionIndex | 0x2FBA | dword_40CCBB20 |
| unknown float time (fake duck force-duck) | 0x3058 | dword_40CCA084 |
| gamerules m_bIsValveDS | 0x7C | dword_40CCA7EC |
| clientstate m_nChokedCommands | 0x4D30 | (xor-encoded imm) |
| m_flSpawnTime (likely) | 0x103C0 | (direct) |
| CUserCmd::buttons | 0x30 | |
| IN_DUCK / IN_BULLRUSH | 1<<2 / 1<<22 | |
| FL_ONGROUND / FL_FROZEN | 1<<0 / 1<<6 | |
