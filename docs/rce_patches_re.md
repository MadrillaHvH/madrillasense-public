# RCE patches: verification against the installed build

Verified 2026-12-06 with a pefile+capstone script (IDA MCP was not connected). Files in
`Counter-Strike Global Offensive\bin\`, VAs at preferred image base:

| file | sha256 |
|---|---|
| engine.dll | bcca98731eab8b72d1ef34fa5fe420f26ac98e8dd1d91698171d0ecd9935faa6 |
| datacache.dll | c1161837897b2abe82153dde957eb5c561caacf7b8bd032ae4f266a9d0837542 |
| vaudio_celt.dll | 4a31eb40…a3fff1 (the community patch's "original" hash) |

## 1. datacache.dll: studiohdr2index bounds check (message.txt): VERIFIED, applied
- Sig `8B 8F 90 01 00 00 ?? ?? ?? ?? ?? 68 ?? ?? ?? ?? FF 15`: 1 hit at 0x1000AC67, in the
  model-load function at 0x1000AB80 (strings "Model %s not a .MDL format file!",
  "Model %s doesn't have a studiohdr2…").
- `ebx` = model buffer (`[ebx]` data, `[ebx+4]` size, already checked `>= 0x198`), `edi` = data.
  `ecx = hdr->studiohdr2index` ([edi+0x190]), then `mov [ecx+edi+0x30], eax`: a 4-byte write at
  an attacker-controlled offset from the model buffer, which is the RCE.
- Hook at +6 (0x1000AC6D, bytes `85 C9 75 1A 56`). Write path = +0x1E = 0x1000AC8B ✓, reject path
  = +5 = 0x1000AC72 (after `push esi`, which the stub re-executes) ✓.
- Stub rejects idx==0 or idx > size-0x34 (unsigned, so negative indexes are rejected too), so the
  write ends at `idx+0x34 <= size`. Only eax is clobbered, and both targets overwrite it. Legit
  models (idx inside the file) are unaffected.

## 2a. engine.dll CPlugin::Load → `xor eax,eax; ret 4`: VERIFIED, applied
- Sig: 1 hit at 0x101B7BC0 (function start). It references "Cannot load plugins from UNC paths."
  and "Failed to load plugin \"%s\"". Thiscall with 1 stack arg (epilogues are `ret 4`), so `ret 4`
  is correct. Only `plugin_load` / listen-server addon plugins go through it, and the client
  doesn't need either.

## 2b. engine.dll ProcessConnectionlessPacket redirect skip: SIG OK, PATCH BYTES WRONG
- Sig `0F 84 ?? ?? ?? ?? 8D 8F`: 1 hit at 0x10093BC4, right after the parse of
  "ConnectRedirectAddress:" (0x10093BAD) in the connect-reject handling (`[edi+0xFC]==1`).
- Original `je 0x10093D59` (rel32 0x18F) → `COM_ExplainDisconnection(1, "%s", reason)`, the
  normal "show the reject reason" path. Fall-through = parse the address, disconnect, reconnect
  there (the redirect).
- **patch.txt hardcodes `E9 D8 00 00 00 90`** → target 0x10093CA1, which is inside
  `mov eax,[eax+30h]` at 0x10093C9F: it would crash on the first redirect. That offset is from a
  different build. The implementation instead writes `E9 (rel32+1) 90`, jumping to the je's own
  target, so a redirect is shown as a plain connection rejection.
- patch.txt's "already patched" sig (`E9 D8 00 00 00 00 8D 8F`) is also wrong (byte 6 is 0x90
  after patching). Not used.
- Effect: servers can no longer bounce you to another IP. Normal connects never take this path.

## 2c. engine.dll ShouldPreventServerCommand maxclients check: VERIFIED SAFE, now logs "applied" (2026-12-07)
- Function 0x101DCB60. Decompiled (BN + pefile/capstone, agree):
  `if (state==4) { ecx=localSvState@0x107c1b04; sp = ecx<2 ? cl.maxclients==1 : sv.maxclients<=1;
   if ((!sp || ecx<2) && cmd && !IsFlagSet(FCVAR_SERVER_CAN_EXECUTE)) return PREVENT; } return ALLOW;`
- A remote server faking cl.maxclients==1 gives sp=1 but ecx<2 (no local server), so `(!sp || ecx<2)` stays true
  and the FCVAR_SERVER_CAN_EXECUTE check still runs. The maxclients=1 bypass is dead on this build.
- patch.txt sig `0F 94 C0 84 C0 75 ? 85 D2` = the OLD vulnerable layout (sete;test;jne;test edx). 0 hits here, which
  is why the old code logged "not found" (looked like a failure). The 2023 guard shape
  `0F 94 C0 84 C0 74 ? 83 F9 02 7D ? 85 D2` matches exactly once at 0x101DCB93.
- security_patches.cpp now: if the vulnerable sig is present (old build) -> patch sete->`B0 00 90`; else if the
  2023 guard sig is present -> log "applied (build already gates ... no byte patch needed)"; else "not found".
  So an up-to-date build correctly reports this protection as handled, not missing.

## 3. vaudio_celt.dll: VERIFIED, applied on disk + in memory
- File 0xE2D = VA 0x10001A2D, in the codec `Init(int quality, int* frameSize)` at 0x10001A20:
  `cmp eax,4; jge fail; mov [esi+10h],eax; lea eax,[eax+eax*2]; mov ecx,[eax*4+10029794h]`.
- The signed compare lets a negative quality (server-sent voice init) index before the mode table,
  so the codec is set up from attacker-chosen pointers (celt_mode_create / encoder / decoder).
  `0F 8D`→`0F 83` (jge→jae) makes negatives fail as huge unsigned values. Qualities 0–3 behave
  exactly as before, so voice works the same.

## 4. client.dll "item crash" (hackvshack thread 4935): VERIFIED, hooked (2026-12-07)
- Malformed `CS_UM_SendPlayerItemFound` (user message 63) from a server crashes the client.
- VClient018 = static object 0x14DFFE80 (createFn 0x1025F330), vtable 0x10BBF924. Slot 38 = 0x10262130:
  init a function-local static, then `jmp 0x10377DA0` = CUserMessages::DispatchUserMessage
  (string "CUserMessages::DispatchUserMessage:  Unknown msg type %i", `ret 0x10` = 4 args).
- Fix: slot 38 → hook that returns true for type 63 (logged as BLOCKED, first 20 per session) and passes
  everything else through. Only cost: no "X has found an item" chat line.

## Forum sweep 2026-12-07 (nothing else client-side)
- 15413 "Do not play any Source 1 games": same code as patches/patch.txt + the CELT thread. IoC from the
  older 2018 chain: `%TEMP%\dc_ctf_exfil.log` (not present on this PC).
- 13964 Hydra: server-side SourceMod commands (crash/lag/forced prediction error). Can't fix on the client.
- 5560 "RCE issue 2018": no technical details. 14584 Bridge: server auth plugin, not a vuln.

## 5. engine.dll server command/cvar lockdown (2026-12-07)
- A server can only run client commands/cvars flagged FCVAR_SERVER_CAN_EXECUTE (0x10000000). ShouldPreventServerCommand
  at 0x101DCB60 tests it via IsFlagSet (vslot 2, `push 0x10000000` at 0x101DCBA7).
- vstdlib VEngineCvar007 (static obj 0x1003D310, vtable 0x1002EC08): slot 14 = FindCommandBase(name).
  ConCommandBase flags at +0x14 (`test [ecx+0x14], eax` in IsFlagSet at vstdlib 0x10011520); a ConVar's live flags
  are on its parent at +0x1C.
- StripServerExecute() clears the flag on a hardcoded list of dangerous commands/cvars (exec, bind, con_logfile,
  map/connect/retry/redirect, plugin_load, rcon*, cl_downloadfilter/allowdownload/allowupload, writecfg, record,
  quit...). Belt-and-braces with the redirect byte patch; a legit client never needs a server to run these.
- Logs each one it actually had to strip. Non-destructive: only removes a flag, so normal local use is unaffected.

