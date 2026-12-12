# Skeet resolver fixes — RE notes (static, IDA, base 0x43310000)

## Q1 — miss attribution gate in shot_miss_analyze (DONE)

`shot_miss_analyze` = **0x433866BD** (IDA has no function defined there; 0x43386CB0 is mid-body).
`__thiscall(ecx = owner, [ebp+8] shot, [ebp+0Ch] origin, [ebp+10h] direction)`, `retn 0Ch`.
Frame: `push ebp; mov ebp,esp; and esp,-16; sub esp,268h; push esi; push edi`. esi = shot for the whole body.

### Reason (edi) and how it is produced
| path | reason (edi) | ray test ran? |
|---|---|---|
| 433866DC `jz 43386C63` origin == NULL (also the 0.5 s timeout path, origin=dir=NULL) | 0 | no |
| 43386721 dist(origin, shot+24h) > 0.5 -> 43386723 `push 2; pop edi` | 2 | no |
| 4338672D `jz 43386C63` direction == NULL | 0 | no |
| 4338674B `jnz 43386C63` weapon_accuracy_nospread on (cvar g_cv_weapon_accuracy_nospread, `[cv+30h] != cv`) = ray tests disabled | 0 | no |
| 433868C3/DC/EE model / hitbox set missing -> 43386BF2 -> edi=1 | 1 | partly |
| hitbox loop (count = min(19,n)), no clip hit -> 43386BF4 edi=1 (+ spread-miss log) | 1 | yes |
| **43386BC0 `0F 89 9B 00 00 00` jns 43386C61** (clip_hitbox sub_4339FA8E >= 0) -> `xor ecx,ecx; mov edi,ecx` | 0 | **yes, verified intersection** |

So reason==0 is ambiguous at the gate; the only verified path is the `jns` at 0x43386BC0.

### Gate / resolver writes
```
43386C65  f60620           test byte [esi],20h          ; shot.flags & 0x20
43386C68  750c             jnz  43386C76
43386C6A  8bd7 / 8bce      mov edx,edi ; mov ecx,esi
43386C6E  e833c3fbff       call sub_43342FA6            ; notify_miss(shot, reason)
43386C73  830e20           or   dword [esi],20h
43386C76  85ff             test edi,edi                 ; <== HOOK B (8 bytes, 43386C76..43386C7D)
43386C78  0f855e010000     jnz  43386DDC                ; if (reason) return
43386C7E  8b8694000000     mov  eax,[esi+94h]           ; target index  <== "continue" address
43386C88..C97              (jnz over 12 junk bytes) mov ecx,eax ; call 433B8A2B (target state) ; mov ecx,[4346A334] (now ptr) ; mov edi,eax
43386CB0  c6800ebe474301   mov  byte [eax+4347BE0Eh],1  ; plist[idx].correction_active (plist base 0x4347BE00, 0x20/entry, field +0x0E)
43386CB7  inc word [edi+0A8h] ; 43386CC0 mov [edi+1A0h],now ; 43386CC6 mov [edi+0A4h],0
43386CCC  mode=[esi+1D8h], attempt=[esi+1D9h]; slot = edi+10h+mode*24h, [slot+attempt*8+0Ch]=now, ++[slot+attempt*8+10h]
43386D1F  test byte [esi],40h -> else call resolver_next_mode sub_4337CB8A(ecx=target, edx=shot, origin, dir)
...
43386DDC  5f 5e 8be5 5d c20c00   pop edi; pop esi; mov esp,ebp; pop ebp; retn 0Ch   <== "skip" address (return value unused)
```
Offsets from the shot pointer (esi), confirmed in resolver_next_mode 0x4337CCA4..CCBE which reads the same fields:
- shot.flags = `[esi+0]` (dword; 0x20 notified, 0x40 no-advance, 0x1E = validation flags 2/4/8/0x10)
- shot_flags = `[esi+0C4h]`
- target index = `[esi+94h]`
- embedded lag record at `esi+180h`: resolver_index `+1D8h`, resolver_mode `+1D9h`, resolver_state `+1DAh`, **header flags `[esi+1DCh]`** (&4 = matrices valid)

### Patch plan (two detours, both into madrillasense code; one global byte g_verified)
**Hook A — mark verified intersection**: `0x43386BC0`, original `0F 89 9B 00 00 00` (jns 0x43386C61, 6 bytes),
replace with `E9 <rel32 to stubA> 90`. Flags from `test eax,eax` at 43386BBE are still live (jmp does not touch them).
```
stubA: jns  hit
       jmp  0x43386BC6          ; no hit: continue the hitbox loop
hit:   mov  byte [g_verified],1
       jmp  0x43386C61          ; original verified path (xor ecx,ecx; mov edi,ecx)
```
**Hook B — gate**: `0x43386C76`, original `85 FF 0F 85 5E 01 00 00` (8 bytes), replace with `E9 <rel32 to stubB> 90 90 90`.
Live there: esi = shot, edi = reason, ebp frame (args at [ebp+8/0Ch/10h]). eax/ecx/edx/flags are dead (all rewritten
before use after 43386C7E). Every path of the function goes through 43386C76, so clearing g_verified here suffices.
```
stubB: movzx eax, byte [g_verified]
       mov   byte [g_verified],0
       test  edi,edi            ; reason != 0 -> native return
       jnz   skip
       test  eax,eax            ; (a) ray test ran and intersected
       jz    skip
       test  byte [esi+1DCh],4  ; (b) lag record matrices valid
       jz    skip
       test  byte [esi],1Eh     ; (c) shot.flags & 0x1E == 0
       jnz   skip
       jmp   0x43386C7E         ; continue: resolver writes
skip:  jmp   0x43386DDC         ; epilogue (pop edi/esi, mov esp,ebp, pop ebp, retn 0Ch)
```
Neither patch range is a jump target except their first byte (checked xrefs). notify_miss / `flags |= 0x20` still run
before the gate, as in the reconstruction.

Single-hook alternative (B only): verified = reason==0 && [ebp+0Ch]!=0 && [ebp+10h]!=0 && nospread off. Equivalent
except it must replicate the obfuscated nospread cvar read (43386733..4338674B); HvH servers often run nospread=1,
so don't drop that term. Hook A avoids it.

## Q2 — freestanding probe both-sides-blocked (DONE)

The probe is inlined into `sub_4334832C` (prologue `push ebp; mov ebp,esp; and esp,-16; sub esp,4B4h; push ebx/esi/edi`,
epilogue at 0x43349E47 `pop edi/esi/ebx; mov esp,ebp; pop ebp; ret`). Runtime esp is constant through the body
(all callees are thiscall and purge their args; IDA's sp-delta display drifts by 8, ignore it). Raw esp offsets below.

Sample loop (side loop over edi = 0/1, step loop over [esp+30h] < 3):
```
43348EC9  8b01             mov  eax,[ecx]
43348ECB  ff5004           call [eax+4]               ; point_contents(sample, 1)  (thiscall, ret 8)
43348ECE  a801             test al,1
43348ED0  0f84ab000000     jz   43348F81              ; not solid -> penetration traces
43348ED6  c6443c1c01       mov  byte [esp+edi+1Ch],1  ; blocked[side]=1
43348EDB  807c241c00       cmp  byte [esp+1Ch],0      ; blocked[0]
43348EE0  740b             jz   43348EED
43348EE2  807c241d00       cmp  byte [esp+1Dh],0      ; blocked[1]
43348EE7  0f850f010000     jnz  43348FFC              ; BOTH BLOCKED -> direction=local eye ([esp+74..7C]), selected
```
43348FFC copies local eye (+7C/+78 -> +54/+58) and `jmp 43349119`, which continues with the "selected" direction.

Not-selected return path = 0x43349E27 (same one native uses when damage[0]==damage[1]: `43348F37 0f84ea0e0000 jz 43349E27`,
also reached from 433490ED/433491BC/...):
```
43349E27  mov ecx,[esp+98h] ; test ecx,ecx ; jz 43349E3B ; mov al,[esp+9Ch] ; mov [ecx],al   ; restore saved byte flag (set up at 4334872A)
43349E3B  lea ecx,[esp+17Ch] ; call byteflag_restore
43349E47  pop edi ; pop esi ; pop ebx ; mov esp,ebp ; pop ebp ; ret
```
Stack consistency: 43348EE7 and 43348F37 are in the same loop nest with no outstanding pushes (point_contents and the
penetration helpers purge their args), so esp is identical; the exit only reads [esp+98h]/[esp+9Ch]/[esp+17Ch] (initialized
before the loop) and needs no registers (epilogue restores esp from ebp).

**Patch (6 bytes, retarget the jnz):**
- address `0x43348EE7` (RVA 0x38EE7), inside CRC range
- original `0F 85 0F 01 00 00`  (jnz 0x43348FFC)
- new      `0F 85 3A 0F 00 00`  (jnz 0x43349E27; rel32 = 0x43349E27 - 0x43348EED = 0xF3A)
