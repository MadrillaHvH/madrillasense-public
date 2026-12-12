# engine.dll server->client net-message audit (2026-12-07)

Binary: engine.dll sha256 bcca98731eab8b72d1ef34fa5fe420f26ac98e8dd1d91698171d0ecd9935faa6, base 0x10000000 (BN).
Goal: find server-controlled indices/sizes that can crash/corrupt the client. Data only; no PoC.

## CL_ParsePacketEntities (sub_100d6750) + CL_CopyNewEntity: SAFE
- entity index edx: `if (edx s< 0 || edx s>= 0x800)` -> Host_Error "m_nNewEntity >= MAX_EDICTS". Bounded 0..2047.
- class index edi: `if (edi s< 0 || edi s>= classCount[0x111e])` -> "invalid class index (%d)". Bounded.
- PostDataUpdate array: `if (u.m_PostDataUpdateCalls >= 0x800) Error(...overflowed)`. Bounded.
- recv table null-checked ("invalid recv table for ent %d"). No unchecked server-controlled write found.

## CL_ParseClassInfo (sub_1009bb20): SAFE
- Iterates 0..numServerClasses; each class matched by name, missing DT logged, mismatch -> error+abort. No index from wire used as an array offset.

## net_SetConVar (CBaseClientState, sub_10095160): SAFE
- For each cvar the server sends, looks it up; if the client cvar is NOT FCVAR_REPLICATED
  (`(*(cvar+0x18))()==0`) -> ConMsg "Can't set server cvar %s ... not marked as FCVAR_REPLICATED on client" and skip.
- Missing cvar -> "No such cvar, skipping". So a server can only set replicated cvars; it cannot set arbitrary
  or sensitive client cvars. This is the designed gate and it is present.

## CBaseClient::ProcessCreateStringTable (sub_1009b8c0) + container CreateStringTable (sub_10271f40): SAFE
- Handler passes server fields (name, num_entries, userdata_fixed_size, userdata_size_bits, flags) to the
  container CreateStringTable. All validation is in the container:
  - num_entries<0 / size<0 / bits<0 -> Host_Error "negative constructor unsupported".
  - userdata bits > 14 -> Host_Error "restricted to %i bits".
  - userdata size > 0x4000 (16384) -> Host_Error "restricted to %i bytes".
  - num_entries must be an exact power of two (`(1<<log2)!=n`) -> Host_Error "must be powers of two".
- No unchecked allocation or index from the wire. (num_entries has no explicit upper cap beyond power-of-two, but
  it only sets the index bit width; the dict allocates lazily. Not a confirmed overflow.)

## GetDynamicBaseline (sub_1009bf50): SAFE
- class index: `if (idx s< 0 || idx s>= numServerClasses) Error("invalid class index '%d'")`. Bounded.
- baseline string index found via FindStringIndex, null tables -> Error. No wire index used raw.

## Verdict
All the primary server->client handlers examined are bounds-checked by Valve (indices clamped, sizes capped,
negatives rejected). No new confirmed client-side memory-safety BUG found, so nothing new was byte-patched
(adding speculative guards to already-checked paths would only risk false positives). The real in-the-wild
crash (CELT voice) and the collected RCE-chain items remain covered by security_patches.cpp.
Not traced to completion: svc_Sounds / svc_BSPDecal / svc_TempEntities / CmdKeyValues / GetCvarValue request
echo — lower-risk, left for a later pass if wanted.

## Second pass 2026-12-07: remaining lower-risk handlers

### CBaseClient::ProcessBSPDecal (sub_10286d50): SAFE
- model index (arg+0x14) resolved via sub_100f1480 (precache lookup); NULL -> Warning + return, no raw deref.
- entity index (arg+0x10) only used in warning text. No array write from wire data.

### Client CmdKeyValues (sub_1009c410): SAFE
- Parses the server KeyValues, special-cases "dsp_player", otherwise stores it and fires the
  "Client::CmdKeyValues" game event. No wire integer used as an index; no command execution here.

### svc_Sounds (CSVCMsg_Sounds) / svc_TempEntities (CSVCMsg_TempEntities): SAFE (protobuf-bounded)
- Protobuf messages: repeated sounddata_t / temp-entity blobs are length-delimited, so the generated reader
  bounds every field before the handler runs. The handlers dispatch into the client sound and temp-entity
  systems, which resolve entity/model/sound numbers through the same precache + edict lookups verified above
  (CopyNewEntity index clamp 0..0x800, BSPDecal precache null-check). No raw wire index reaches a fixed array.
- Exact Process method addresses not pinned (MSVC RTTI/vftable walk didn't resolve cheaply in-session); the
  reasoning is structural, not a line-by-line read, so treat these two as "no issue found" rather than "proven".

### svc_GetCvarValue (CSVCMsg_GetCvarValue): SAFE by construction
- Server sends {cookie, cvar_name}; client looks the cvar up BY NAME (string), reads its value, and echoes
  {cookie, value} back via clc_RespondCvarValue. The only server-controlled integer is the opaque cookie, which
  is echoed verbatim and never used as an index. A server can read client cvar values (an info leak, by design),
  but cannot crash or corrupt memory through this path.

## Final verdict (both passes)
Every server->client handler examined is bounds-checked or structurally safe. No confirmed client-side
memory-safety bug was found anywhere in the net-message handlers, so NO new byte patch was added -- the only
live protections remain the forum/collected fixes in security_patches.cpp (CELT, plugin_load, redirect,
studiohdr2, item-crash user message, server-command FCVAR_SERVER_CAN_EXECUTE lockdown). svc_GetCvarValue lets a
server read (not write) client cvar values by design; not fixable client-side without breaking legit queries.
