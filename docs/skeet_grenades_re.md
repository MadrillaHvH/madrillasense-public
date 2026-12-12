# skeet grenade code: reverse-engineering notes

Static only (Binary Ninja on `skeet/Binary/skeet.bin`, raw x86, base `0x43310000`). Names below are
also applied in the BN database.

## Obstacles

- **Encrypted field offsets.** Every entity field is read as `*(*slot) ^ key ^ k`. In every case
  seen, `key == k`, so the offset is `*(*slot)`. `*slot` points into heap memory that skeet fills
  at runtime (netvar init); the dump only has placeholders (e.g. `*0x434670EC = 0xDDC7460A`), and
  no code in the image writes the slots (VM-protected init). Offsets therefore have to be
  identified from how each field is used.
- **Junk code.** Functions contain junk instructions and fake branches (HLIL shows `__insd`,
  `adc`, `ror` on odd addresses, a phantom direction flag `d`). Read around them.
- **Fragmented functions.** BN auto-created functions in the middle of real ones; remove those
  (`remove_user_function`) before decompiling.

## Field slots seen (meaning inferred from use)

| slot | use | likely field |
|---|---|---|
| `0x434670CC` | 12-byte vector added to positions | `m_vecOrigin` |
| `0x4346A8E4` | 12-byte vector, squared-length checks | `m_vecVelocity` |
| `0x43468A34` | 12-byte vector added to abs origin | `m_vecViewOffset` |
| `0x43468BF8` | byte flag picking eye-pos path | (to identify) |
| `0x43468E28` | int > 0, loop count over fire points | `m_fireCount` (inferno) |
| `0x43467D4C` | byte per fire point | `m_bFireIsBurning` |
| `0x434671E8` / `0x43468A58` / `0x43469058` | int per fire point, added to origin | `m_fireXDelta` / `m_fireYDelta` / `m_fireZDelta` |
| `0x43467AA4` | float compared with 0 | (to identify) |
| `0x434670EC` | byte array indexed by weapon/entity | (to identify) |

## Functions

| address | name | role |
|---|---|---|
| `0x4338AD80` | `grenade_createmove` | per-usercmd grenade logic (36 KB). `arg5` = `CUserCmd` (+0x04 command_number, +0x30 buttons; `0x801` = IN_ATTACK\|IN_ATTACK2). Reads the previous command from the 150-entry input ring (`(cmd-1) % 150`, stride `0x64`). Walks a tracked-grenade list (`+0xB4..+0xB8`, 9 dwords each, state at `[5]`: 0 = trajectory vs players with traces mask `0x46004003`, 1 = entities within a 166 u sphere, 2 = distance / health). Contains two throw-velocity computations (`0x4338EE01`, `0x4339388D`). Auto release lives here. |
| `0x433BA5DF` | `grenade_draw_big` | walks entities whose weapon id is a grenade (`0x2B`-`0x30`, `0x52`, `0x53`), including players holding one: eye position (`sub_43367C8B`), movement extrapolation loop (`sub_433D7606`, latency compensation), throw velocity (`0x433BABE8`), then simulates and draws (triangles, circles, polygon circles, text). |
| `0x4336DA23` | `grenade_resolve_fly_collision` | stock `ResolveFlyCollisionCustom`: reflect with overbounce 2, zero components < 0.1, elasticity * 0.45 clamped to 0.9, stop on floor (normal z > 0.7) under 20 u/s or after > 20 bounces; smoke (id 45) traces down with mask `0x200400B`. |
| `0x433B7093` | (sim step, unconfirmed) | the bounce function's caller is in the function after this one (call at `0x433B7591`). |
| `0x433AC5E2` / `0x433AC635` / `0x433D0330` / `0x433C95CE` | menu / renderer | see menu_anim.cpp |

## Simulation (recovered)

Simulation object (`this`): `+0x1C` weapon id (short), `+0x20` velocity, `+0x2C` position,
`+0x38` normal, `+0x44` current time, `+0x48` detonate time, `+0x4C` next think tick,
`+0x1E` bounce counter, `+0x58..+0x5D` state bytes (detonated / hit / touched).

| address | name | logic |
|---|---|---|
| `0x433684B2` | `grenade_sim_init(id, time @xmm2, start_time @xmm3, pos, vel)` | detonate time: smoke `0x2D` / decoy `0x2F` / `0x52` = FLT_MAX; molotov `0x2E` / inc `0x30` = `molotov_throw_detonate_time` + start; else start + 1.5. Runs up to 5.0 s of ticks: stop when all velocity components < 0.01; smoke / decoy / 0x52 also stop when speed <= 0.1; stop past the detonate time. Each tick: `grenade_sim_tick`, record callback (`vtable+4`), time += interval_per_tick. Think: next think = time + 0.2. |
| `0x433B7469` | `grenade_sim_tick` | `move = vel * dt` (x, y); `vz' = vz - gravity * 0.4 * dt`; z move = `(vz + vz') * 0.5 * dt`; push via `sub_433F541B` (hull trace + move); on hit: count bounce (`+0x1E`), `sub_43369A20` (breakable check), then `grenade_resolve_fly_collision`. |
| `0x43369342` | `grenade_sim_run` (post) | HE (`0x2C`): trace from pos + 8 up to pos - 32 down, mask `0x600400B`; end = hit + normal * 0.6. Molotov / inc: `molotov_spread`. |
| `0x433B5158` | `molotov_spread` | molotov landing: trace from pos + 10 to pos - N down, mask `0x200400B`; if hit and not sky (surface flag 4): fire position = hit, normal = plane normal. |
| `0x4338F1A0..` | local throw (in `grenade_createmove`) | start = eye - dir * 6 (after a hull trace forward, mask `0x208400B`); velocity = dir * throw_speed + player_velocity * 1.25 (player speed < 10 treated as 0); then `grenade_sim_init` + `grenade_sim_run`; if HE (0x2C), damage evaluation follows (auto release). |

## Drawing (recovered, `grenade_draw_big` 0x433BA5DF)

Renderer slots used: `+0x2C` filled circle `(x, y, color, radius, ...)`, `+0x30` circle outline
`(x, y, color, radius, rotation, percentage, thickness)`, `+0x3C` text, `+0x48` screen size,
`+0x5C` texture, `+0x98` vertex list `(points {x, y, color}, count/flags)`. Colors are ABGR
(`0xAABBGGRR`).

### Tracer (local throw, 0x433BF2F2..0x433BF4A4)

- **Path:** the simulated points, projected to the screen (vector at `this+0xC8/+0xCC`, 8 bytes per
  point), each given one color, drawn as one connected line through `+0x98`. Color = settings
  `+0x78` normally, `+0x8C` when the throw would hit (damage / flash > 0).
- **Bounces:** at each bounce point: filled circle r = 3, `0x3C000000` (black, a 60); then filled
  circle r = 2, `0xA0FFFFFF` (white, a 160).
- **Landing point:** filled circle r = 3 `0x3C000000`, then r = 2 in `0xFF28FF00` (green) if the
  throw does damage, else `0xFF2800FF` (red).
- **Label** at (x - 4, y - 8), color `0xC8FFFFFF`, flags `0x18`:
  - flash: `"%d%%"`, percent = `clamp(base * factor * strength * 0.6 / 5.1, 0, max) * 100`, where
    factor = 2.5 / 1.75 / 0.5 by the target's view dot (>= threshold / >= 0.3 / > -0.2), as the
    engine's flashbang falloff;
  - other (via `sub_4338385A`): `"%.1f ft"` = distance / 12, color `0xC8FFFFFF` or `0xFF15C28F`
    when flagged.

### Grenade warning (thrown grenades, 0x433BF4AF..0x433BFDB1)

Feature object `G` (ctor ~`0x4348675E`): vtables at `G+0x08` (`0x4346F0AC`, slot 4 =
`grenade_createmove`, `this = G+8`), `G+0x18` (`0x4346FE58`, slot 0 = `grenade_draw_big`,
`this = G+0x18`), `G+0x20` (`0x4346DC78`, slot 1 = tracker `0x43337BC0`). Enable byte `G+0xB8`;
tracked list `G+0xBC..+0xC4` (std::vector, 0x24-byte entries). Same list as `this+0xA4` in the
draw and `this+0xB4` in createmove.

Entry: `+0x00` entity handle, `+0x04..+0x0C` predicted end point, `+0x10` danger value,
`+0x14` kind (0 = HE projectile, 1 = molotov/incendiary projectile, 2 = burning inferno),
`+0x18` weapon id (short: 0x2C HE, 0x2E molotov and inferno), `+0x1A` byte "extinguished by
smoke", `+0x1C` start time, `+0x20` end time.

**Tracker** (`0x43337BC0`, runs per network update; arg = entity update list, count at `+0x4044`,
8-byte items from `+0x44`). Needs a local player and (`G+0xB8` or `byte_43467CD4`).
- Purge entries whose handle was set to -1 (draw / createmove set it when the entity is gone).
- Existing kind 0/1 entries: skip dormant, exploded (`0x43467210` != 0), `EF_NODRAW`, thrower
  invalid. If speed^2 > 900, re-simulate (`grenade_sim_init` + `grenade_sim_run`, HE end z + 1)
  and replace the end point when it moved more than 64 u.
- New entities (index > 64, not already tracked):
  - `CBaseCSGrenadeProjectile` (`0x43468E30`) with `m_DmgRadius` (`0x434674EC`) == 350 -> HE,
    fuse 1.5 s (flashbangs are excluded by the 350 check);
  - `CMolotovProjectile` (`0x43467E88`) -> id 0x2E, kind 1, fuse `molotov_throw_detonate_time`;
  - `CInferno` (`0x434674E8`) -> kind 2, id 0x2E, end point = origin, start =
    `m_nFireEffectTickBegin * interval`, end = start + 7.0. Pushed via `sub_433D75C5`.
  - Projectiles: elapsed = round((`m_vecInitialVelocity.z` - `m_vecVelocity.z`) /
    (sv_gravity * 0.4 * interval)) * interval; dropped if elapsed >= fuse. start =
    `m_flSimulationTime` - elapsed; simulate from the current origin / velocity; end point /
    end time = simulation result (molotov dropped if it never lands on a non-sky surface).
    Pushed via `sub_43400F6D`.
  - Owner filter: own molotov skipped; own HE only when the self-damage convar
    (`0x4346A4FC`, likely `ff_damage_reduction_grenade_self`) != 0. Teammate (same
    `m_iTeamNum`, `mp_teammates_are_enemies` off): skipped unless `mp_friendlyfire` and the
    matching reduction convar (HE `0x4346A7EC` / fire `0x434685C8`) are non-zero. Dead or
    invalid owner: kept.
- Danger value: HE = estimated damage to the local player (below); molotov = 100 if the local
  player is within 150 u (3D) of the end point and smoke does not cover it, else 0; inferno =
  100 if any burning fire point is within 150 u, else 0. Recomputed every tick in
  `grenade_createmove`.
- HE damage (`grenade_createmove` 0x4338AF1C..): local origin extrapolated by velocity *
  clamp(time_to_detonate, 0.2, 1.6) (when 2D speed^2 > 400, hull-traced); 0 beyond 350 u;
  sampled points traced for visibility; dmg = 99 * exp(-d^2 / 27222.22) (sigma = 350 / 3) *
  visible fraction; * 0.6 with armor (`m_ArmorValue` > 0); friendly-fire scaling by convar.
- Smoke check for molotovs: entities within 166 u (flagged by `0x4346A530`) whose height
  difference is in (-64, 120); radius^2 = 22500 shrunk by height (> 72: -12500 * t^2,
  t = (dz - 72) / 48; < 18: -6116 * t^2, t = (dz - 12) / -76); inside -> `+0x1A` = 1.

**Draw** (`grenade_draw_big` 0x433BF4A8..). Off when `G+0xB8` == 0. The list is cleared (not
drawn) when the engine is playing a demo / HLTV (engine vfuncs 0x148 / 0x174) or `sub_433DF22C`.
Local player must have `0x43468E78` == 0 (life state) and not (`0x43468BD4` == 10 and
`0x4346A6CC` in {4, 5}) (observer in-eye / chase). Per entry:
- Skip: handle invalid (-> handle = -1), `EF_NODRAW`, kind 0/1 and already exploded, `+0x1A` set.
- **Distance:** local origin (`vfunc 0x28`) to the end point; kind 2: min over burning fire
  points (`m_fireCount` `0x43468E28`, `m_bFireIsBurning` `0x43467D4C`, deltas `0x434671E8` /
  `0x43468A58` / `0x43469058`). Shown when distance <= 400.
- **Position:** `world_to_screen` (`0x433AB8BD`; `w` = row 3; behind camera: `w = -w`, flag 0).
  x clamped to [50, W - 50], y to [50, H - 50]; behind the camera, y = H - 50 (pinned to the
  bottom edge). No arrow, no fade, no alpha animation.
- **Radius** r = roundf(50 - (clamp(dist, 36, 200) - 36) * 20 / 164) (`0x4341AD12`, half away
  from zero): 50 px close, 30 px at 200+.
- 1. **Background:** filled circle (slot `+0x2C`), radius r, `0xD2000000`.
- 2. **Danger disc** (if value > 0 and local health > 0): t = clamp(value / min(50, health),
  0, 1); color = `color_lerp_hsv(0xBE323232, 0xBE0000FF, sqrt(t))` (`0x433CF469`: RGB -> HSV,
  lerp, back). Vertex list (slot `+0x98`, type 3, 128 vertices): strip alternating center
  (color, full alpha) and rim (same RGB, alpha 0), 62 segments, step 0.1013417 rad (2 pi / 62),
  radius r - 4. A radial fade from center to edge.
- 3. **Fuse ring** (when 0 < end - start < 8): outline (slot `+0x30`) radius r - 1, color
  `0xC8FFFFFF`, thickness 2, rotation 0, percentage = 1 - clamp((now - start) / (end - start),
  0, 1), now = (tick - 1 + globals->interpolation_amount) * interval.
- 4. **Icon:** weapon id 0x2C -> `g_tex_hegrenade_svg` (`0x43468E3C`), anything else ->
  `g_tex_inferno_svg` (`0x4346842C`). Size from slot `+0xA0`; drawn (slot `+0x5C`) at native
  size, top-left (cx - w / 2, cy - h / 2 - 10), color `0xC8FFFFFF`; then cy += h / 2. If the
  id is -1: `"!"` at (cx, cy - 10), color `0xC828FFFF`, flags `0x12`; then cy += 10.
- 5. **Number** at (cx, cy), `0xC8FFFFFF`, flags `0x11`, `"%d"`: HE = (int) damage (truncated),
  others = round(dist / 12) (feet).
- Text flags: font slot from bit 1 / 2 / 4 (bit 0x100 = no DPI scaling); bit 0x10 centers.

**Icon textures** (`init_grenade_icon_textures` 0x433283A5): XOR-decoded paths
`materials/panorama/images/icons/equipment/hegrenade.svg`, `.../equipment/inferno.svg` and
`materials/panorama/images/icons/ui/bomb_c4.svg` (`0x43467DA8`). `load_svg_texture` (0x433B0C29):
read the file through the game filesystem (`sub_433D25A8`), decode with the game's own panorama
SVG decoder (`0x4346D68C`, resolved at runtime; run on the panorama thread by `0x4332B8B2`;
width / height 0 = native size, scale -1), swap RGBA -> BGRA, then texture manager
(`0x4347690C`) slot 19 (+0x4C) create, or slot 20 (+0x50) update. No pixels are embedded in
skeet. Native sizes: hegrenade 19.438 x 32, inferno 30.093 x 28.944 (white fill `#FFFFFF`).

## Auto release (recovered, in `grenade_createmove`, 0x43393440..0x433934E6)

After the local throw is simulated (`grenade_sim_init` + `grenade_sim_run`, 0x4338F371..):

- **Flash:** value = predicted blind percent (same falloff as the tracer label); good when > 75.
- **HE:** `he_damage_eval` (0x4338385A): over all players, the nearest one to the predicted
  explosion point (squared distance from the player origin); if the nearest is within range,
  `sub_4337D0DA` checks smokes in the way (returns early if blocked); value = distance; good when
  option `+0x58` is on, distance < 150, and the height difference is within bounds (constants
  `0x4347222C` / `0x43470044`).
- **Release:** if value > 0 and good: `cmd->buttons &= ~(IN_ATTACK | IN_ATTACK2)` (`0xFFFFF7FE`),
  copy the whole command (0x64 bytes) to `state + 0x170`, store `globals->tickcount` at
  `state + 0x178`.
- Follow-up (0x433935C5..): while the previous command still had attack held and this one does
  not, the attack bits are carried from the previous command (`(cmd-1) % 150`), so the throw is not
  cut short; send-packet handling via `*(state + 8)`.

## Super toss

Not found as native skeet code. The only angle writes near the throw are the general "restore the
shot angles on the firing tick" (`state + 0x184/0x188`, within a tick window of `state + 0x180`) and
recoil compensation (`angles -= aim_punch * weapon_recoil_scale`, `sub_433AE483`, option `+0x68`),
both shared with guns. None of the 1.25 / atan2 sites solve a throw angle. Gamesense super toss is
normally a Lua script; port it from the engine math instead: solve the view angle so that
`dir * throw_speed + player_velocity * 1.25` points along the wanted direction.

## Constants

- Throw speed: `clamp(speed * 0.9, 15, 750) * (strength * 0.7 + 0.3)` (stock), at `0x4338EE01`,
  `0x4339388D`, `0x433BABE8`. Constants: 750 at `0x43472614`, 0.9 at `0x43472738`.
- Elasticity 0.45 at `0x43470804`.

## So far

Physics (throw speed, bounce) is the stock engine logic, same as divinity's
`GrenadeSimulation`. What differs must be in setup and control: start position / eye position,
latency extrapolation (`sub_433D7606`), trace filter, auto-release decision in
`grenade_createmove`, and super toss (not located yet; expected near the throw-angle code, using
the 1.25 player-velocity factor).

## Next

1. Fix fragmentation in `grenade_createmove` and decompile the parts after `0x4338EA46` (local
   player holding a grenade): throw setup, auto-release condition, button writes.
2. Locate super toss: search for 1.25 (`0x3FA00000`) and view-angle writes to the command
   (`cmd + 0x0C/0x10`) near the throw code.
3. Decompile `sub_43367C8B`, `sub_433D7606`, `sub_433B0D5C`, and the real sim-step function.
4. Write equivalent C++ for divinity.

## Local prediction: world landing point (IDA)

IDA on `skeet.bin.i64` (base `0x43310000`). Stack offsets below are as IDA prints them inside the
named function (`esp+X` at that instruction, or `var_X` of a frame of size `0x18A4`).

### 1. Which simulation object the local held grenade uses

There is no persistent sim object. Every user is a **stack local**, built per call by
`grenade_sim_ctor` `0x4338A122` (thiscall, `retn 8`, args `(owner, 0x0D)`): `[+0x00]` = vtable
`0x434708E4`, `+0x04 = +0x10 = 0x0D`, `+0x08` = filter vtable `0x4346DCEC`, `+0x0C` = owner
(player passed in), `+0x50 = -1`, `+0x1E/+0x44/+0x54/+0x58/+0x5C` zeroed. Size is at least
`0x60` (base) / `0x64 + 0xB0` (draw derivative, below).

- **`grenade_createmove`** (local throw): object at `esp+0x308` (ctor at `0x4338EA5F`, `lea ecx,
  [esp+310h]` after two pushes; `grenade_sim_init` `0x4338F3A2`, `grenade_sim_run` `0x4338F3AE`;
  weapon id read back at `esp+0x324` = obj+0x1C, landing at `esp+0x334` = obj+0x2C). Vtable stays
  the base `0x434708E4`. Only reached while the attack buttons are held (`cmd+0x30 & 0x801`,
  `0x4338EA05`) and a per-weapon option bit is set (`[state+0x1D4 + (id>>5)*4]`, `0x4338E9E2`),
  i.e. only for auto release. Not usable as a general per-frame source.
- **`grenade_draw_big`** (the tracer, this = `G+0x18`): object at `var_C00` (ctor `0x433BA87A`,
  args `(player, 0x0D)`), then the vtable is overwritten with the **derived** vtable
  `0x4346F6D0` (`0x433BA886`), `obj+0x60` = `&G->path_screen` (`G+0xE0`, `0x433BA891`), and
  `obj+0x64` is an inline small vector (ctor `0x4332C3AB`: begin/end/cap at +0x64/+0x68/+0x6C,
  inline storage +0x74, 0xA0 bytes = 20 points of 8 bytes). `grenade_sim_init` `0x433BB1AC`,
  `grenade_sim_run` `0x433BB1B8`. The player is `sub_43359AFA()` (`0x433BA6BC`): the local
  player `dword_43475808`, or its observer target when the local player is dead and spectating in
  eye / chase (obs mode 4 / 5).
- The tracker (`0x43337BC0`) and other callers of `grenade_sim_run` (`0x43337EA9`, `0x433383F9`,
  `0x4338053A`, `0x43380568`) use their own stack objects, so nothing is shared between the local
  throw and other players' grenades.

Base vtable `0x434708E4`: slot 0 `0x433C95B7` (`retn 4`, no-op), slot 1 `0x433CCE8E` (record
callback: `retn`, no-op), slot 2 `0x43369342` (`grenade_sim_run`). Derived vtable `0x4346F6D0`:
slot 0 `0x4337CF74`, slot 1 `0x43396CE8` (record callback, below), slot 2 `0x43369342`.

### 2. Record callback (`vtable+4`, called from `grenade_sim_init` at `0x433686A0`)

Called once per simulated tick right after `grenade_sim_tick` (`0x43368695`), thiscall, `ecx` =
sim object, no stack args, plain `retn`.

- createmove object: `0x433CCE8E` = `retn`, records nothing.
- draw object: `0x43396CE8` (`draw_record_point`). Reads the world position `obj+0x2C/+0x30/+0x34`,
  projects it with the cached view matrix (`xmmword_434798E0` / `..F0` / `..910` = rows 0, 1, 3;
  screen half size `dword_43479920` / `dword_434798DC`), drops the point when `w < 0.001`
  (`0x43396D38`), and pushes the **screen** point `{float x, float y}` (8 bytes) into the vector
  `*(obj+0x60)` = `G+0xE0` (begin `G+0xE0`, end `G+0xE4`, cap `G+0xE8`; grow via
  `sub_433C1258`). No world point and no bounce flag is stored anywhere.
- Bounce markers are a second list of screen points in the stack object's inline vector
  `obj+0x64..+0x6C` (drawn at `0x433BF384..0x433BF3FC`); not written by the record callback
  (written elsewhere per bounce, inferred, not traced).

### 3. World landing point after `grenade_sim_run`

- It is `obj+0x2C/+0x30/+0x34` of the stack object after `grenade_sim_run` returns (run applies
  the HE floor fix / molotov spread to `+0x2C` in place). Nothing copies it to `G`.
- draw: landing = `var_BD4` (= `var_C00 + 0x2C`). For HE (`0x2C`) the draw adds `+1.0`
  (`dword_43470514`) to z (`0x433BB215..0x433BB234`; `0x433BE378..0x433BE3AB` on the other
  branch); then it is projected to the screen into `var_17F4` (`0x433BB1C9`, `unk_4336E5A8`) and
  used for the distance label / damage eval (`he_damage_eval` `0x4338385A` with `ecx` = the sim
  object, `0x433BF207`) and the landing circle (`0x433BF42D..0x433BF496`).
- createmove: landing = `esp+0x334`; HE also gets `+= [esp+0x10]` on z (`0x4338F3D9`).
- **Lifetime:** both are stack frames, gone when the function returns. The only things that
  survive the draw call are screen-space: path `G+0xE0..+0xE4` (`{x, y}` floats, cleared at the
  start of every draw, `0x433BA877`) and the renderer vertex copy built from it
  (`[var_1860+0xD8]`, `{x, y, color}` 12 bytes, `0x433BF30E..0x433BF365`; whether `var_1860` is
  `G+0x18` is inferred, not confirmed). The draw writes no other field of `G` (scan of
  `0x433BA840..0x433BF4A8`: only the vector clear and the vertex copy).
- Other players' grenades never touch this object: the warning tracker / createmove HE list use
  their own stack sim objects and store only their end point in the tracked-list entry
  (`G+0xBC` vector, entry `+0x04..+0x0C`), which is for thrown projectiles, not the held one.

### 4. Does `grenade_draw_big` re-simulate the local throw?

Yes, every frame, independently of createmove (`0x433BA845..0x433BB1B8`): own eye position,
latency extrapolation (`movement_sim_init` / `movement_sim_tick`, `0x433BA9DC..0x433BAA2D`),
throw velocity, then `grenade_sim_init` + `grenade_sim_run` on `var_C00`. Gates on the way: the
trajectory option `G+0x7C` (`[this+0x64]`, `0x433BA6B0`), player from `sub_43359AFA` alive / not
observer 10, holding a grenade id (`0x2B..0x30`, `0x52`, `0x53`); local player: skipped when the
weapon int at slot `0x4346828C` == `0xBE` (field unidentified); non-local (spectated): skipped when
the weapon float at slot `0x43467AA4` > 0 (likely `m_fThrowTime`). Pin pulled is not required.
The world points exist only transiently: each tick's `obj+0x2C` while `draw_record_point`
(`0x43396CE8`) runs, before it projects them. There is no world-space buffer.

### 5. How to read the local landing point every frame

(a) is not possible: no field of `G` holds a world point after the call. Use a hook.

**Recommended: call-site redirect of `grenade_sim_run` in the draw** (5-byte `call rel32`, no
trampoline):
- Site `0x433BB1B8`: `E8 85 E1 FA FF` (`call 0x43369342`), preceded by `8D 8C 24 A4 0C 00 00`
  (`lea ecx, [esp+0xCA4]` = the sim object). Signature for the `grenade_sim_init` call 12 bytes
  before it: `E8 ? ? ? ? 8D 8C 24 ? ? ? ? E8 ? ? ? ? A1` (unique, at `0x433BB1AC`; the target
  call is at match + 12).
- `grenade_sim_run` `0x43369342`: `__thiscall`, `ecx` = sim object, no stack args, plain `retn`,
  preserves `ebx/esi/edi` (prologue `55 8B EC 83 E4 F0 81 EC E4 00 00 00`).
- Wrapper: `void __fastcall hk(void* sim, void*) { orig(sim); landing = *(vec3*)(sim+0x2C);
  if (*(short*)(sim+0x1C) == 0x2C) landing.z += 1.0f; owner = *(void**)(sim+0x0C); id =
  *(short*)(sim+0x1C); }`. Compare `owner` with the local player to drop the spectated case.
  The value is that frame's prediction; it is skipped (stale) on frames where the draw gates
  above fail, so stamp it with the frame count.

**For the path (world points):** swap slot 1 of the derived vtable: `0x4346F6D4` holds
`0x43396CE8` (record callback, `__thiscall`, `ecx` = sim object, no args, plain `retn`, prologue
`55 8B EC 51 51 F3 0F 10 61 30`). Our replacement reads `*(vec3*)(ecx+0x2C)` (world point of this
tick) and `*(short*)(ecx+0x1E)` (bounce count, increments on a bounce tick), then calls the
original. Start a new path when `*(float*)(ecx+0x44)` (sim time) is at its start value, or reset
it from the `grenade_sim_init` site (`0x433BB1AC`). The vtable is only used by the draw object, so
other callers are unaffected. The image is a manual map: `VirtualProtect` the slot before
writing (page rights unknown statically).

### 6. Getting `G`

`G` is heap-allocated (`operator new(0x2A8)` + ctor `0x4348675E`, factory at `0x43481EDA`); the
store of the returned pointer is stripped (5-byte `int3` placeholders), so there is **no static
global holding `G`**. It is reachable through the feature lists its ctor registers into
(`push_back` `0x433F1665`, std::vector `{begin, end, cap}`):
- draw list `0x43475A9C` (begin) / `0x43475AA0` (end): entries are `G+0x18`; find the entry whose
  vtable `*(DWORD*)e == 0x4346FE58`, then `G = e - 0x18`. Registered by `0x433D20B5`, iterated by
  the paint dispatcher at `0x433AD5FC`: signature `8B 35 ? ? ? ? 53 8B 1D ? ? ? ? EB` (bytes
  `8B 35 9C 5A 47 43 53 8B 1D A0 5A 47 43 EB 11`), `begin` ptr at match + 2, `end` ptr at match +
  9.
- createmove list `0x434757A0` (begin) / `0x434757A4` (end): entries are `G+0x08`, vtable
  `0x4346F0AC`, `G = e - 8` (registered by `feature_register` `0x43345EBC`).
- `G` itself: vtable `0x4346F8B0` at `G+0`. Useful fields: `G+0x7C` trajectory enable,
  `G+0xB8` warning enable, `G+0xBC..` tracked list, `G+0xE0/+0xE4/+0xE8` screen path vector.
  Not needed for the hook in 5.
