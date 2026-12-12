# skeet shared ESP — reverse engineering notes

Dump base 0x43310000 (raw 32-bit). plist_t at 0x4347BE00 + idx*32; "Allow shared ESP updates" is `+0x0A` (not `+0x00`, see section 1).
Python models of the cipher / a compatible sender were checked by round trip; nothing here was tested in game.

## 1. Transport

Note on the plist byte: `+0x00` is *not* "Allow shared ESP updates". `+0x00` is the slot identity (a
`player_info` field, compared and reset at 0x4337E5DC). The receive path tests **`+0x0A`**
(`cmp byte_4347BE0A[idx*32], 0` at 0x433D5F12, the only code reference to `+0x0A`), so `+0x0A` is
"Allow shared ESP updates" (`+0x09` is "Disable visuals", see skeet_visuals_re.md).

Shared-ESP state object: `ctx = *(void**)0x434758D0` (named `g_shared_esp` below). Fields used:

| ctx off | use |
|---|---|
| +0x34 | 32-bit cipher key K (both directions) |
| +0x48 | some keybind/condition object, `funcs_433226CD[[+0x48+0x14]]` must return true to send (0x43385008) |
| +0x70 | byte: if set, every candidate passes the extra filter `sub_4339EF8C` (0x4338523C) |
| +0x74 | 16-bit magic, put in word 1 of every packet and compared on receive (0x43385573 / 0x433D5EDA) |
| +0x78/+0x7C/+0x80 | a pointer patch: `*[+0x78] = [+0x80]` before sending, restored to `[+0x7C]` after (0x43385276 / 0x43385773) |
| +0x88 / +0x8C | CCLCMsg_VoiceData (CNetMessagePB) constructor / destructor (thiscall on `ctx+0xB8`) |
| +0x88..+0x94 | all four must be non-null or nothing runs (0x433D5C0C, 0x43385079) |
| +0x98 | round-robin cursor: last reported entity index |
| +0x9C | curtime of the last send |
| +0xA0 | IVEngineClient |
| +0xA4 / +0xA8 / +0xAC | ConVars (value = `[cv+0x30] ^ cv`): AC must not be 6 (inferred `game_type`, 6 = Danger Zone); A4 or A8 must be non-zero (inferred voice-enable cvars) |
| +0xB8 | 0x200-byte scratch where the outgoing message is constructed |

**Fields that carry data.** Only the protobuf scalar fields; `voice_data` is empty.

Send (CCLCMsg_VoiceData, CNetMessagePB at `ctx+0xB8`, 0x43385714..0x43385740):
- `xuid` low = block dword 0, `xuid` high = block dword 1 (`+0x18`, `+0x1C`)
- `section_number` = dword 2 (`+0x28`), `sequence_bytes` = dword 3 (`+0x24`), `uncompressed_sample_offset` = dword 4 (`+0x2C`)
- `format` = 0 (VOICEDATA_FORMAT_STEAM, `+0x20`)
- has-bits `|= 0x3E` (xuid, format, sequence_bytes, section_number, uncompressed_sample_offset; **no** `data` bit)

Receive (CSVCMsg_VoiceData `m`, 0x433D5D57..0x433D5D84): block dword 0/1 = `m+0x10/+0x14` (xuid), dword 2 = `m+0x28`
(section_number), dword 3 = `m+0x24` (sequence_bytes), dword 4 = `m+0x2C` (uncompressed_sample_offset). So the 20-byte
block is `xuid(8) | section_number(4) | sequence_bytes(4) | uncompressed_sample_offset(4)` on both sides.

**Hooks / functions.**
- Send: `shared_esp_send` **0x43384FD6** (`push ebp` frame; `ecx` = ctx). Callers: the CreateMove tail at 0x433D59E1
  calls it when `[esi+4] % 3 == 0` (esi is the command, inferred `command_number`), i.e. every 3rd command; and a
  thunk 0x433E3C96 (vtable 0x4346FE30 slot 6, `retn 8`). Sending goes through
  `IVEngineClient::GetNetChannelInfo` (`[engine]+0x138`, slot 78) and a netchannel vfunc whose offset is
  decrypted at 0x43385743 (`((0x20A3AFF3 ^ 0x5FEA3268) rol 11) ^ 0x4CECDB5A`), called with `(msg, 0, 0)`
  = `SendNetMsg(msg, bForceReliable=false, bVoice=false)`.
- Receive: `shared_esp_recv` **0x433D5BCF** (`ecx` = CSVCMsg_VoiceData). Called from the
  `CClientState::SVCMsg_VoiceData` hook body at 0x433FD2C5: if `shared_esp_recv` returns true the hook returns 1
  without calling the game's handler (the packet is swallowed, never played as voice); otherwise it calls the
  original through the decrypted vtable slot.

**Rate.** Besides the every-3rd-command gate, `shared_esp_send` returns unless
`|curtime - ctx[+0x9C]| >= 0.0625` (`dword_4346FF6C`, 0x43385024..0x43385042), so at most one packet per 62.5 ms
(16 Hz), one player per packet (round robin, see section 4).

**What triggers a send** (all at 0x43384FFB..0x43385145): ctx non-null; `byte_43467F98` set (the "Shared ESP"
checkbox, also required on receive at 0x433D5EF3); the `ctx+0x48` condition; the rate limit; game_type cvar != 6;
a voice cvar on; `[0x434757DC]` (deref) == 0 and `sub_433DF22C()` false (not traced). Then a candidate player
must be found (section 4); if none, nothing is sent.

## 2. Packet format

Constants are set in the ctx constructor **0x43485DC9** (ctx allocated with `HeapAlloc(..., HEAP_ZERO_MEMORY, 0x2B8)`
at 0x4348DA7D, stored to `0x434758D0` by the int3-emulated `mov` at 0x4348DA91):
- `ctx+0x34` **K = 0xC8EAC742** (0x43485E40) — block-cipher key, a compile-time constant.
- `ctx+0x74` **magic = 0x2424** (0x43485E6C).
- `ctx+0x78 = &off_4346890C`, `+0x7C = sub_433D7328`, `+0x80 = sub_43400CA0` (0x43485E65..0x43485E7C), see layer 3.

### Plaintext block (20 bytes = 5 little-endian dwords d0..d4)

Built by `shared_esp_send` at 0x43385276..0x433855DE (`[esp+28h]` = d0 .. `[esp+38h]` = d4):

| dword | bits | content (sender) | wire field |
|---|---|---|---|
| d0 | 0..15 | random salt (`rdtsc` mix `* 0x1041`, 0x43385553) — never encrypted | xuid low |
| d0 | 16..31 | magic 0x2424 | xuid low |
| d1 | 0..31 | tick = `(int)(engine->GetLastTimeStamp() / globals->interval_per_tick + 0.5)` (`[engine]+0x38`, 0x43385548) | xuid high |
| d2 | 0..6 | target entity index **minus one** (`([esp+3Ch]-1) & 0x7F`, 0x43385592..0x433855A7) | section_number |
| d2 | 7..15 | `angle9`: 0..359 degrees, or 0x1FF = none (see below) | section_number |
| d2 | 16..31 | X code bits 0..15 | section_number |
| d3 | 0..5 | X code bits 16..21 | sequence_bytes |
| d3 | 6..27 | Y code bits 0..21 | sequence_bytes |
| d3 | 28..31 | Z code bits 0..3 | sequence_bytes |
| d4 | 0..17 | Z code bits 4..21 | uncompressed_sample_offset |
| d4 | 18..31 | 0 | uncompressed_sample_offset |

**Coordinate code (22 bits)**, encoder at 0x43385372 (Z = origin.z), 0x43385414 (Y), 0x433854A7 (X):
```
n = (int)fabs(c)                        // integer part
f = abs((int)(c * 32.0f)) & 31          // 1/32 fraction
bit0 = n != 0
bit1 = f != 0
bit2 = c <= -0.03125f                   // sign (comiss -1/32)
bits 3..16  = n ? (n - 1) & 0x3FFF : random
bits 17..21 = f ? f : random
```
Decoder (receiver, three inlined copies at 0x433D5F55, 0x433D5FC0, 0x433D6044), literally:
```
b0 = d & 1; b1 = (d >> 1) & 1
if (!b0 && !b1) v = 0
else {
    i = b0 ? ((d >> 3) & 0x3FFF) + 1 : 0
    v = (b1 ? (d >> 17) [& 0x1F for Y] : i) + b1 * (1/32.0)   // cmovz eax, ecx at 0x433D5F86
}
if (d & 4) v = -v
```
Confirmed from the bytes (`f2 0f 2a c3` = `cvtsi2sd xmm0, ebx` with ebx = b1, then `cmovz eax, ecx`): when bit1 is
set the decoder **drops the integer part** and returns `frac + 1/32`. So only codes with bit1 = 0 decode to the
intended value: **integer coordinates, |v| = 1..16383**, sign in bit2 (`v = 0` when bit0 = bit1 = 0). A skeet
sender sets bit1 for any non-integer coordinate, so its positions decode wrongly (inferred bug).

**angle9** (0x43385318..0x4338536E): default 0x1FF. If `player_state[+0x0C] != -1` and `player_state[+0]` bit 7
is clear (the value was observed locally, not received), skeet sets bit 7 and, when `player_state[+4]` equals the
round start time, sends `(int)((u16)(int)(state[+8] * 182.0444) * 0.0054931641)` = the float at `state+8` as
0..359 degrees. Meaning of `state+8` not traced (inferred: resolver yaw info shared between skeet users). Send
0x1FF when you have nothing.

### Layer 1: identity XOR (sender 0x433855E2..0x43385613, receiver 0x433D5E64..0x433D5EC0)
If `engine->GetPlayerInfo(idx)` succeeds (sender: idx = own entity index; receiver: see the quirk below):
`d0 ^= pinfo.xuid_low (pinfo+0x08)`, `d1 ^= pinfo.userid (pinfo+0x90)`, `d2 ^= idx`.
(player_info_t: +0x08 xuid low, +0x90 userid.)

### Layer 2: 16-bit block cipher, CBC over word pairs
Encrypt at 0x43385617..0x433856A0, decrypt at 0x433D5D8B..0x433D5E5E. Words are u16 of the block (`w[k]` = bytes
2k..2k+1). Pairs `(w[i+1], w[i+2])` for i = 0, 2, 4, 6, 8, i.e. **words 1..10**; word 0 (the salt) is never
encrypted. A 20-byte block has only words 0..9, so **word 10 is the low half of the stack dword after the block**:
the sender's loop variable (target index, `[esp+3Ch]`) and the receiver's sender index (`[esp+1A0h]` = client+1).
Encrypt (python, K = 0xC8EAC742; verified round trip):
```python
def encrypt(w, K):                      # w: list of 11 u16
    pa = pb = 0
    for i in range(0, 9, 2):
        k = ror32(K, 1)
        A = ((w[i+1] ^ pa) + K) & 0xFFFF
        B = ((w[i+2] ^ pb) + k) & 0xFFFF
        k = ror32(k, 1)
        for _ in range(15):
            A = (rol16(A ^ B, B & 15) + k) & 0xFFFF; k = ror32(k, 1)
            B = (rol16(B ^ A, A & 15) + k) & 0xFFFF; k = ror32(k, 1)
        w[i+1], w[i+2] = A, B
        pa, pb = A, B                   # CBC on the ciphertext pair

def decrypt(w, K):                      # receiver's exact loop
    key = rol32(K, 1); pd = pe = 0
    for i in range(0, 9, 2):
        d, a = w[i+1], w[i+2]; cd, ca = d, a; k = key
        for _ in range(15):
            a = ror16((a - k) & 0xFFFF, d & 15) ^ d; k = rol32(k, 1)
            d = ror16((d - k) & 0xFFFF, a & 15) ^ a; k = rol32(k, 1)
        d = ((d - rol32(k, 1)) & 0xFFFF) ^ pd
        a = ((a - k) & 0xFFFF) ^ pe
        w[i+1], w[i+2] = d, a
        pd, pe = cd, ca
```
(The sender's ciphertext word 10 is written into its loop variable and lost; it is then saved as the round-robin
cursor `ctx+0x98`, 0x433856EA / 0x43385780.)

### Layer 3: RC4 (send only)
After layer 2, the sender calls `*off_4346890C(ctx, block, 0x14)` (0x433856AE). For the duration of the send that
pointer is `sub_43400CA0` (swapped at 0x43385276, restored to `sub_433D7328` at 0x43385773): **RC4, 16-byte key at
`ctx+0x24`, drop the first 128 bytes, XOR all 20 bytes**. Nothing ever writes `ctx+0x24..+0x33` that I could find,
and ctx is zero-allocated, so the key is inferred to be 16 zero bytes, giving the constant mask
`58 7f 08 db 33 95 5c db cb ad 9b 10 f5 3f c4 e5 2c 59 15 65`. (`sub_433D7328`, never actually called, is an LCG
`x = x*0x41C64E6D + 0x3039` XOR of bytes 4..19 seeded by d0.)

**The receiver (0x433D5BCF) has no RC4 step**, and `sub_43400CA0` is the only RC4 in the image (single reference,
from the ctor). So the wire format that skeet *accepts* is layers 1+2 only; packets skeet *sends* are RC4'd on top
and (together with the word-10 overflow) would not pass its own magic check (inferred: skeet-to-skeet shared ESP is
broken in this build).

No checksum beyond the 16-bit magic.

### Wire summary (what the receiver parses)
`xuid = d0 | d1<<32`, `section_number = d2`, `sequence_bytes = d3`, `uncompressed_sample_offset = d4`,
`format = 0`, `voice_data` empty, after layer 1 XOR and layer 2 encryption.

### Worked example (checked by round trip in Python against the receiver model)
Hypothetical sender: entity index S = 3, `xuid_low` = 0x0BADF00D, `userid` = 0x123. Target 7, tick 0x12345,
salt 0x5A5A, angle9 = 0x1FF, position (-1234, 567, 89), built with the compatible-sender recipe of section 4
(cy salt bits = 0, which happened to admit a word 9):
```
plain       d0..d4  24245A5A 00012345 268DFF87 10046C40 0000002C
after XOR   d0..d4  2F89AA57 00012266 268DFF84 10046C40 0000002C   (^xuid_low, ^userid, ^S)
wire        d0..d4  1D81AA57 07296445 3EC59861 52A893A0 3E68EB3A   (layer 2, word 9 searched)
xuid = 0x072964451D81AA57  section_number = 0x3EC59861
sequence_bytes = 0x52A893A0  uncompressed_sample_offset = 0x3E68EB3A
```
Receiver model (decrypt words 1..10 with word 10 = S, `G` = 3, undo XOR, magic 0x2424, tick 0x12345) decodes
target 7, angle9 0x1FF, (-1234.0, 567.0, 89.0). Word 0 (0xAA57) passes through unencrypted; d4 bits 16..31 on the
wire are the searched word 9, not zero. An arbitrary 11-word vector also survives `decrypt(encrypt(w))`.
Script: scratchpad `esp_example.py` (not in the repo).

## 3. Receive-side validation and use

`shared_esp_recv` **0x433D5BCF** (`ecx` = CSVCMsg_VoiceData `m`; returns al: 1 = swallow, 0 = let the game handle
it). In order:

1. ctx non-null, `dword_43475808` (local player) non-null, ctx+0x88..+0x94 non-null (0x433D5BEE..0x433D5C36), else 0.
2. `engine[+0x148]()` (slot 82, inferred IsPlayingDemo) and `engine[+0x174]()` (slot 93, inferred IsHLTV) both
   false; game_type cvar != 6; one of the voice cvars on (0x433D5C3C..0x433D5CD1), else 0.
3. Message shape (0x433D5CD7..0x433D5D0E), `has = m+0x34`: if `voice_data` present (bit 4) its size must be 0;
   `format` present (bit 6) and `m+0x20 == 0` (STEAM); `(has & 0x185) == 0x185` (client, xuid, sequence_bytes,
   section_number present). `uncompressed_sample_offset` is not required (absent = 0). Else 0.
4. `S = m.client + 1`; if `S == engine->GetLocalPlayer()` return **1** (own echo swallowed) (0x433D5D14..0x433D5D38).
5. Copy the 5 dwords, decrypt words 1..10 (section 2). Word 10 is the low half of S, so after decryption
   `G = (S & 0xFFFF0000) | plain_w10` (0x433D5E2E writes into `[esp+1A0h]`).
6. If `engine->GetPlayerInfo(G)` succeeds: `d0 ^= xuid_low(G)`, `d1 ^= userid(G)`, `d2 ^= G` (0x433D5E64..0x433D5EC0).
7. **Magic:** `(d0 >> 16) != 0x2424` -> `sub_433E90B7(m)` (hands the packet to the Lua `voice` event through the
   event dispatcher `sub_433BA445`), return 0 so the game plays it (0x433D5ED0..0x433D5EE7).
8. `byte_43467F98` ("Shared ESP") off -> return 0.
9. **Restrict / plist:** if `byte_43468598` (inferred "Restrict shared ESP updates") is on and `m.client <= 63`
   and `plist[G].+0x0A` ("Allow shared ESP updates") == 0 -> return 1 (dropped). Note the plist index is **G**, the
   decrypted word 10, not S (0x433D5EF3..0x433D5F19). With Restrict off every sender is accepted.
10. Decode (section 2): `t = d2 & 0x7F`, `angle9 = (d2 >> 7) & 0x1FF`, X/Y/Z.
11. `1 <= t <= 64` (0x433D60E9); X, Y, Z not NaN, not inf, and `-16384 < v < 16384` strictly (0x433D60FB..0x433D61B5).
12. **Freshness:** `now = (int)(engine->GetLastTimeStamp() / globals->interval_per_tick + 0.5)`;
    require `now - (int)(1/interval_per_tick + 0.5) <= d1 <= now` (one second window, 0x433D61BB..0x433D6214).
13. `angle9 <= 360` or `== 0x1FF` (0x433D621A).
14. `ent = entitylist->GetClientEntity(t)` non-null; `st = get_player_state(t)`; `ent->IsPlayer()` (vfunc 0x278);
    `sub_433F1E5F(ent)` (player valid/alive check, not fully traced); **`is_enemy(local, ent)`** (`sub_433E4E4E`:
    team compare, Danger Zone aware) (0x433D622E..0x433D629B).
15. Use (0x433D62A1..0x433D63A7):
    - **ent dormant** (`ent+8` vfunc 0x24): if `d1 > st[+0x1E8]` (strictly newer tick than the last shared update
      for that target): `sub_4341AF4A(st+0x1E8, ent, &pos)` stores the position (raw at `st+0x208`, box center =
      pos + (mins.z+maxs.z)/2 at `st+0x1FC..+0x204`), `st[+0x1EC] = 1.0f`, `st[+0x1E8] = d1`.
    - **ent not dormant**: if `angle9 == 0x1FF` nothing; else if `d1 > st[+0x0C]`: `st[+4] = round start time`,
      `st[+8] = angle9` wrapped to [-180, 180], `st[+0x0C] = d1`, `st[+0] = (st[+0] & ~0x40) | 0x80` (marks it
      as received so it is not re-shared).
    - return 1.

What is **not** checked: the sender's team (only the *target* must be an enemy of the receiver), distance or
plausibility of the position (only finite and inside +-16384), how often a sender sends (only "tick strictly newer
than the last accepted update for that target", per target, not per sender). Updates about players other than the
sender are the normal case: the target is any player index.

Storage: skeet's per-player state `get_player_state(idx)`: `+0x1E8` last shared tick, `+0x1EC` weight/alpha set to
1.0, `+0x1FC..+0x210` positions. All 64 slots' `+0x1E8/+0x1EC` are zeroed by `sub_433B531F` (event handler
registered by the ctor under hash 0xF03E64E8, inferred map/round reset), which also sets `ctx+0x84 = 2.0f`
(a timer decremented by frametime in `0x43398A4D`). How long the dormant box stays drawn (decay of `+0x1EC`) is
handled by the dormant-ESP code, not traced here.

## 4. Send side

`shared_esp_send` 0x43384FD6 (gates in section 1). One packet reports **one** player:

1. **Round robin** (0x43385159..0x43385271): start at `esi = ctx[+0x98] + 1`, try up to `maxClients - 1`
   indices, wrapping to 1 when `esi >= maxClients`. A candidate `ent = GetClientEntity(esi)` must pass:
   non-null; `IsPlayer()` (vfunc 0x278); a netvar byte (encrypted slot `dword_43468BF8`) == 0 (inferred
   `m_lifeState`, alive); **not dormant**; another netvar byte (slot `dword_43468E78`) == 0 (not traced);
   a vfunc at 0x1E8 > 0 (inferred health); plist "Add to whitelist" (`+0x08`) == 0, but read from a pointer
   that starts at `plist[1]` and steps with the loop counter, not with `esi` (0x4338517A / 0x43385255, inferred
   bug); and, unless `ctx+0x70` is set, `sub_4339EF8C(arg, ent)` (not traced; probably an enemy/visibility test).
   No candidate -> nothing sent.
2. **Position** (0x4338529E..0x43385314): `st = get_player_state(esi)`. If `st[+0x5D8]` (lag-record count) != 0
   and the newest record is current (simtime tick vs `st[+0x168]`), use the newest record's origin
   (`record + 0x30`, ring `st[+0x5D4] & 31` at `st + 0x5DC`); else the entity origin through the encrypted
   offset `dword_434670CC ^ dword_43468BCC ^ 0xA9EE6062` (inferred `m_vecOrigin`). Raw origin (feet), not the box
   center; the receiver adds the box center itself.
3. **angle9** as in section 2 (from `st+8`, else 0x1FF).
4. Build d0..d4 (section 2): salt + magic, tick, `target-1 | angle9<<7 | X`, X/Y/Z codes with random filler in
   unused bits, then XOR with own `xuid_low` / `userid` / own entity index, block-cipher words 1..10, RC4.
5. Construct CNetMessagePB<CCLCMsg_VoiceData> in `ctx+0xB8` (memset 0x200, `ctx[+0x88]` ctor), set xuid / section /
   sequence / offset, `format = 0`, has-bits `|= 0x3E`, `netchan->SendNetMsg(msg, false, false)`, destroy with
   `ctx[+0x8C]`. Save cursor `ctx[+0x98]` and `ctx[+0x9C] = curtime`.

Skeet's own packets therefore carry `target - 1`, non-integer coordinate codes, an RC4 layer the receiver does not
remove and a lost word 10. Every one of these breaks acceptance by `shared_esp_recv` (inferred from the code; not
tested in game). The receiver is what matters for madrillasense users (they all run this image), so match the
receiver, not the sender.

### Compatible sender (verified against a Python model of the receiver)

Send a CCLCMsg_VoiceData with **empty data** (no `data` has-bit, or size 0), `format = 0`, and xuid / section_number /
sequence_bytes / uncompressed_sample_offset all set, at most a few per second per target, built as:

```
S      = own entity index (= own client slot + 1), pi = own player_info
tick   = (int)(GetLastTimeStamp() / interval_per_tick + 0.5)        // must be in [now-tickrate, now] on arrival
code(c)= n = round(|c|) (1..16383): 1 | ((n-1) << 3) | (c < 0 ? 4 : 0);  n == 0: 0      // bit1 = 0 always
d0 = rand16 | 0x2424 << 16
d1 = tick
d2 = target | angle9 << 7 | (cx & 0xFFFF) << 16        // target = entity index 1..64, NOT minus one; angle9 = 0x1FF
d3 = (cx >> 16) & 0x3F | cy << 6 | (cz & 0xF) << 28    // cy bits 17..21 are free (salt)
d4 = (cz >> 4) & 0x3FFFF
d0 ^= pi.xuid_low; d1 ^= pi.userid; d2 ^= S
w[0..9] = u16 words of d0..d4, w[10] = 0; encrypt(w, 0xC8EAC742)   // words 1..8 are final
then pick w[9] in 0..0xFFFF such that decrypt([w0..w9, S & 0xFFFF]) gives word 10 == S & 0xFFFF
  (about 63% of salts have one; otherwise change the cy salt bits and redo). No RC4.
xuid = d0 | d1 << 32 (from the final words), section_number = d2, sequence_bytes = d3, uncompressed_sample_offset = d4
```

Picking `w[9]` this way makes the receiver's `G == S`, so GetPlayerInfo and the XORs use the sender's own
identity and the plist check uses the sender's own "Allow shared ESP updates" entry. Z's code bits 20..21 come out
of that search arbitrary, but they are fraction bits, ignored because bit1 = 0.

The receiver then puts the target's dormant ESP at the given position if: Shared ESP is on, Restrict is off or the
receiver allowed the sender in its player list, the target is an enemy of the receiver and dormant for it, the
coordinates are integers inside +-16383, the tick is within the last second and newer than the last update for
that target. **A position chosen by the sender is accepted**: there is no distance, line-of-sight or consistency
check against anything the receiver knows.

## 5. Summary for madrillasense

- **Transport:** CCLCMsg_VoiceData with empty `data`, `format = 0`; the 20-byte block rides in `xuid` (8),
  `section_number`, `sequence_bytes`, `uncompressed_sample_offset`. The server relays it as CSVCMsg_VoiceData with
  `client` = sender slot; skeet's hook swallows it (returns 1) once the magic matches.
- **Accept path** (`shared_esp_recv` 0x433D5BCF): layer 2 decrypt (K = 0xC8EAC742, word 10 = sender index), layer 1
  XOR with the identity of the decrypted word 10, magic 0x2424, "Shared ESP" on, Restrict off or plist `+0x0A` set,
  target 1..64, enemy of the receiver, integer coordinates inside +-16383, tick within the last second and newer than
  the last update for that target. No RC4 on receive.
- **Skeet's own sender** (0x43384FD6) does not produce packets its receiver accepts (target - 1, fractional coordinate
  codes, RC4 layer, lost word 10); inferred from code, not tested in game.
- **Can madrillasense send?** Yes: the section 4 recipe (worked example in section 2) yields packets the receiver
  model accepts, and the position is entirely the sender's choice; nothing checks it against what the receiver sees.
  It only shows on receivers whose target is dormant (otherwise only angle9 is used) and who either leave Restrict
  off or allowed the sender. Not tested in game.
