# primordial: tickbase / shifted curtime (initial RE notes)

Source: `primordial.bin.i64` (flat x86 image, 0x40xxxxxx addresses), static analysis in IDA.
These are the first-pass findings. The full write-up and C++ port go in `primordial_tickbase_fix.md`.

## Addresses

| addr | suggested name | role |
|---|---|---|
| `0x401A8AD0` | `local_curtime` | `return local->m_nTickBase (+0x3440) * interval_per_tick` (`MEMORY[0x20]` = gpGlobals->interval_per_tick) |
| `0x401EA140` | `local_shifted_curtime(int shift_req)` | curtime minus the pending DT shift (below) |
| `0x401D2A40` | `max_shift_ticks` | 8 on Valve DS; otherwise derived from a convar (hash `2373630`, *likely* `sv_maxusrcmdprocessticks`); fallback 16 |
| `0x40485BE0` | `local_build_cmd_bones` | caller: `globals->curtime = local_shifted_curtime(6)` when DT is active and `*(float*)(local+0x3058) != curtime` |
| `dword_407A5F40` | DT bind | checked via `MEMORY[0x24](&bind)` (*likely* keybind-active) |
| `dword_407A4F90` | HS (hide shots) bind | same check |
| `dword_40CA0780` | shift state A | default shift amount when `shift_req == -1` (*uncertain*) |
| `dword_40CA0788` | shift state B | clamp bound for the shift (*uncertain*) |
| `dword_40CA022C` / `dword_40CA0230` | convar cache | written by `max_shift_ticks` (cached ConVar* + init flag) |

## local_curtime (0x401A8AD0), exact

```c
float local_curtime() {
    return local->m_nTickBase * gpGlobals->interval_per_tick;
}
```

## local_shifted_curtime (0x401EA140), cleaned

```c
float local_shifted_curtime(int shift_req) {
    bool dt = bind_active(&dt_bind);           // dword_407A5F40
    bool hs = bind_active(&hs_bind);           // dword_407A4F90
    if ((!dt && !hs) || hs)                    // only DT shifts curtime; HS (or nothing) uses the plain one
        return local_curtime();

    int max   = max_shift_ticks();             // 0x401D2A40
    int req   = (shift_req != -1) ? shift_req : g_shift_a;   // dword_40CA0780
    // uncertain: the clamp is tangled in Hex-Rays. Roughly shift = min(max, clamp(req vs g_shift_b)), with negatives treated as 0
    int shift = /* clamp(req, g_shift_b dword_40CA0788, max) */;
    if (shift == 0)
        return local_curtime();
    return (local->m_nTickBase - shift) * gpGlobals->interval_per_tick;
}
```

## max_shift_ticks (0x401D2A40), cleaned

```c
int max_shift_ticks() {
    if (gamerules && gamerules->m_bIsValveDS /* +0x7C */)
        return 8;
    static ConVar* cv = find_convar_by_hash(2373630);   // likely sv_maxusrcmdprocessticks
    if (cv->GetInt() > 0)                               // vfunc 13
        return MEMORY[0x34]();                          // unresolved: likely GetInt() - 2 (or similar)
    return 16;
}
```

## Notes / open points

* **Corrected (see `primordial_tickbase_fix.md`):** primordial **does** write `m_nTickBase`. It always goes through the netvar global `dword_40CCA134`, which is why the `[reg+3440h]` scan found nothing. The fix is a per-cmd tickbase ring (`0x40CE90D8`) that is applied in RunCommand. The shifted curtime below is only the can-fire part of it.
* To do (in progress in the full doc): writers of `dword_40CA0780`/`0788`, the DT state machine (`sub_401EAF00`, `sub_401EBE00`, `sub_401EA240`, `sub_401EA100`, `sub_401EA2A0`), the RunCommand/CL_Move detours in `0x40216xxx–0x4021CCxx`, and the remaining callers of `0x401EA140`/`0x401A8AD0`.

## divinity (current state, for comparison)

`divinity/features/combat/tickbase.cpp`: a 14-tick shift by looping `original_cl_move` in the CL_Move hook (`core/hooks.cpp` ~L27-31). Charging works by skipping CL_Move (`ShouldSkipMove`), with a 0.4 s recharge delay. `OnCommand` (`core/client.cpp:549`) arms the shift on `g_cl.m_shot`. There is **no** tickbase or curtime correction: can-fire checks use unshifted curtime (`ReadyBeforeShift` subtracts the 14 ticks manually, only for the arm decision).

### Hook map (paths relative to `divinity\divinity\`)

* **Nothing writes `m_nTickBase`.** Accessor: `int& Player::m_nTickBase()` (`sdk/entity.h:2470`), which is writable.
* **Frame order:**
  * CL_Move hook (`core/hooks.cpp:16-32`): `NET_ProcessSocket`, then `prediction->Update`, then `ShouldSkipMove` (charging means no cmd is made), then the original, then `RunShift`, which runs `original_cl_move` 14 times with `m_shifting` set. The engine choke clamp is patched to 60 (`core/csgo.cpp:341`).
  * The original calls CreateMove (`sdk/clientmode.cpp:49`), which calls `g_cl.OnTick` (`client.cpp:837`).
  * OnTick runs `StartMove` (322), then `DoMove` (401).
  * Inside `DoMove`: `g_inputpred.store/predict` (443-445; sets curtime = tickbase*interval at `pred.cpp:69`, reads tickbase only), `CanFireWeapon` (512), aimbot `think` (541; sets `m_shot` at `aimbot.cpp:913`), then `g_tickbase.OnCommand()` (549).
  * After `DoMove`: `EndMove`, `restore` (866), then on send `m_sent_cmds.push_back` (870).
* **Engine RunCommand hook** (`features/movement/prediction.cpp:64-207`): calls the original, then `g_netdata.StoreAnims(cmd)`, which stores `m_timebase = curtime` (`netdata.cpp:26`).
* **PostNetworkDataReceived hook** (`prediction.cpp:46-58`): the natural place for a server-tickbase fix-up.
* **PacketStart** (`sdk/clientstate.cpp:48-68`): rewrites the ack to the oldest sent cmd.
* **Hooks that don't exist:** PacketEnd, PhysicsSimulate, RunSimulation, WriteUsercmdDeltaToBuffer.
* **Per-cmd storage:** `g_netdata.m_prediction_data[cmd % MULTIPLAYER_BACKUP]` (`netdata.h:26`). It has `m_timebase` but **no tickbase slot**.
* **Readers that assume the server tickbase** (wrong right after a shift):
  * lagcomp: `lagcomp.cpp:274` (`LagRecord::valid`), `:813` (extrapolation), `:1143` (`valid_interp`, has a commented `m_pre_shift_ticks` correction at 1139)
  * LBY timing: `hvh.cpp:2073`, `movement.cpp:562`
  * `server_animation.cpp:184`
  * aimbot: `aimbot.cpp:1950` (`TryOldCmd`), `:709` (autostop)
  * can-fire: `CanFireWeapon` (`client.cpp:920-939`)
