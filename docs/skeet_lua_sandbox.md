# skeet Lua (LuaJIT) sandbox: what it does, what it costs

Question: can de-sandboxing skeet's LuaJIT make scripts faster? Written as findings come in.
Sources: reconstruction (`makavtoJJ1/Skeet-hook-source`, read only, addresses match the dump),
IDA on the dump (background agent, notes in the side-session folder), and in-game benchmarks
through madrillasense-mcp `lua_exec`.

## Parts of the sandbox (from the reconstruction, to be verified in IDA)

| Part | Where | Runs when |
|---|---|---|
| JIT engine mode | `ensure_state` 0x433C05F9 calls `luaJIT_setmode(L, 0, mode)` (0x43432B61); `mode` 0x100 = JIT on | state creation |
| `jit.on` / `jit.off` wrappers | compat module (Lua): only act when given a function argument, and then flip the **whole** engine on or off (`jit.off(fn)` turns JIT off for every script) | script call |
| Per-script environment | `setmetatable({_NAME=name}, {__index=_G})`, `setfenv(0, env)` during load | load; global reads fall through a table `__index`, which JIT traces handle |
| ffi call whitelist | RTL_BITMAP 0x4346D638, one bit per 128 KB (`addr >> 17`); image pages set in `initialize_process` 0x4347EA9D | each ffi C call |
| `allow_unsafe` (menu "Allow unsafe scripts", 0x43475798) | gates `client` unsafe natives and panorama | per call of those natives |
| Bytecode gate | `lj_load.c`: binary chunks refused unless built-in | load |
| `jit.util`, `lua_sethook`, `lua_getlocal`... | stripped from the image | n/a (our `lua_loadstring_guard.cpp` re-adds `debug.sethook` by writing the hook fields directly; a script that sets a hook stops JIT traces while the hook is on) |

## In-game measurements (2026-11-24, `client.timestamp`, ns per loop iteration)

`jit.status()` at baseline: `true SSE2 SSE3 SSE4.1 BMI2 fold cse dce fwd dse narrow loop abc sink fuse`:
the JIT is on with every optimization. No debug hook is active (traces run, see below).

| Benchmark | JIT on | JIT off (interpreter) |
|---|---|---|
| tight Lua loop `s=s+i%7` | 1.78 | 3.59 |
| ffi read `vtable[0][12]` | 2.94 | 260.7 |
| ffi call `GetLocalPlayer` (whitelisted) | 1.73 | 46.6 |
| `entity.get_prop(me, "m_iHealth")` | 83-111 | 79 |
| `entity.get_prop` vector / array | 116 | n/a |
| `entity.is_alive` | 47.6 | n/a |
| `globals.realtime()` (bare native) | 11.3 | n/a |
| `math.sqrt` (fast function, compiled) | 2.9 | n/a |

What this means:
- **The sandbox costs nothing measurable on the hot paths.** A JIT-compiled ffi read takes 2.9 ns and an ffi call 1.7 ns.
  Neither does a per-access `VirtualQuery` (~200+ ns) nor a whitelist check that would show up.
  The RTL_BITMAP check only applies when a call is interpreted or recorded, not once it runs in compiled code.
- **Native API calls** (`entity.*`, `globals.*`) cost 11 ns to cross into C. Beyond that the time goes into skeet's own work, for example the netvar lookup in `get_prop`.
  The sandbox has nothing to do with it. A script that needs speed should cache netvar offsets and read them through ffi (3 ns instead of about 100 ns).
- **The one real slowdown: `jit.off(fn)`.** skeet's compat wrapper ignores `jit.on()`/`jit.off()` without arguments.
  With a function argument it calls the original with no arguments, which turns the **whole engine** on or off for every loaded script.
  `cs2_tab_animations.lua` (in the CS:GO folder) calls `pcall(jit.off, scan_for_menu_instance)`.
  While it is loaded, every script runs interpreted: plain Lua is 2× slower, ffi calls 27× slower, ffi reads 89× slower.
  Measured: `jit.off(f)` sets `jit.status()` to false.

## Change made: per-function `jit.on` / `jit.off`

`skeet/jit_lib.cpp` `InstallJitMode`: on every script load (after the compat module has run), it replaces
`jit.on`/`jit.off` with natives that call `luaJIT_setmode(L, 1, LUAJIT_MODE_FUNC | on/off)`
(`LUAJIT_MODE_ALLFUNC` when the second argument is `true`), as stock LuaJIT does. They affect only that function's prototype.
With no function argument they do nothing, matching skeet's behaviour without arguments,
so no script can turn the shared engine off. It has no toggle: the old behaviour only slowed everyone down.

`luaJIT_setmode` 0x43432B61 is stock (checked in IDA): FUNC/ALLFUNC resolve `idx > 0` from `L->base`, and `setptmode` / `setptmode_all`.

Measured after the change (same `lua_exec` test, ns per iteration):

| | before | after |
|---|---|---|
| `jit.off(f)`: `jit.status()` | false (engine off) | true |
| `f` itself while off | 3.7 | 3.7 (interpreted, as intended) |
| other Lua loop while `f` is off | 3.5 | 1.82 |
| other ffi call while `f` is off | 46.6 | 3.2 |
| other ffi read while `f` is off | 260.7 | 6.0 |

The ffi numbers vary between runs and game states (1.7-3.2 ns calls, 2.9-6.0 ns reads). Right after a map load the first runs were twice as slow, so measure once the game has settled.
As in stock LuaJIT, `jit.on(f)` after `jit.off(f)` does not recompile loops that were already blacklisted.

Not changed, and why:
- **ffi call whitelist / `ffi.C`**: costs nothing measurable when compiled (1.7 ns per call). Removing it would gain no speed
  and would let any loaded script call arbitrary native code, so it stays.
- **Per-script environments, `__index=_G`**: table `__index` is compiled into traces with no measurable cost.
- **Native API overhead**: about 11 ns to cross into C, plus skeet's own work per native. That is not a sandbox cost.

## IDA verification (dump, read only; raw notes in the side-session folder `ida_lua_sandbox.md`)

The IDB has no imports. WinAPI is reached by absolute calls, and RtlTestBit 0x77C7F880 / NtQueryVirtualMemory 0x77C66DA0 are inferred.

- **Whitelist**: the only reader of the bitmap 0x4346D638 is checker 0x43397CB9: `fp && (fp == 0x43416B44 || RtlTestBit(&bm, fp >> 17))`.
  Its only caller is `lj_ccall_func` 0x4342DA20, the interpreter's ffi call. The JIT call recorder never checks it
  (inferred: **compiled ffi calls bypass the whitelist**, which matches the 1.7 ns call).
  Cdata reads and writes are not checked at all. `ffi.cast("int*", p)[0]` is a raw dereference with no SEH. There is no per-access
  VirtualQuery: the one NtQueryVirtualMemory call (0x433C8845) is skeet cleanup. The reconstruction's checks are its own invention.
- **"cannot call this C function"** (msg 3716) is raised at 0x4342DB86 when the whitelist check fails. It is also raised in `ccall_set_args` for
  unsupported ctypes (stock NYI). **`ffi.C`**: clib index 0x434286C1 has no symbol lookup. Anything that isn't a declared
  constant gives "missing declaration", so `ffi.C.func` always fails.
- **JIT mode**: `ensure_state` passes `dword_43475A80` to `luaJIT_setmode`. Only an init stub writes it, setting 0x100 (ENGINE|ON) at
  0x4337F07F, and no menu option touches it. The only other `setmode` caller is the jit.on/off library function 0x43449D61. Nothing forces JIT off.
- **Hooks**: `lua_sethook` is stripped, so nothing writes `hookf` (g+0xC8). There is no count or line hook and no Lua watchdog.
- **Callback dispatch** 0x433BA445: one guard frame ('jlsg') plus setjmp per event, then `lua_pcall(L, n, 0, 0)` per callback with
  no error handler, traceback or setfenv. Errors are printed by 0x433319AE. This is cheap and not a sandbox cost.
- **Netvar lookup**: 0x433412C1 walks client classes linearly, and 0x43322A25 searches RecvTables recursively with strlen plus a hash and no cache.
  This matches the ~100 ns `get_prop`. The API wrappers themselves are virtualized, so whether `get_prop` caches is unknown.

Note: the reconstruction's LuaJIT also checks **every ffi pointer read/write** with `VirtualQuery`
(`skeet_lua_ffi_access`, `src/script/lua_runtime_bindings.cpp`). That is the reconstruction's own
safety layer; whether the original dump does anything per access is being checked in IDA.
