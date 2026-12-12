# Red square on wounded players: the glow manager's health rect (client.dll)

Static RE of `csgo/bin/client.dll` (image base 0x10000000, PE timestamp 1697062949). All addresses are RVAs.
The hypothesis is right: the square is `dev/glow_health_color`, drawn by the glow manager, and full bloom removes its
stencil mask.

## 1. What is drawn

`dev/glow_health_color` has one use: `0x2CAB0B`, inside `CGlowObjectManager::ApplyEntityGlowEffects` = **0x2CA010**
(only caller: RenderGlowEffects 0x2C8FB0, call at 0x2C90B1). The rect loop is 0x2CAB34..0x2CB5CC, one iteration per glow object.
`S` = `mgr->objects[i]`, `P` = the player entity.

Call (0x2CB5AB, `IMatRenderContext` vtable +0x1C8 = DrawScreenSpaceRectangle):
`DrawScreenSpaceRectangle(mat, x, y, size, size, 0,0,0,0, 1,1, NULL, 1,1)`, all integers (cvttss2si), hence whole pixels.

- `o` = screen pos of `P->GetAbsOrigin()` (vtable +0x28)
- `h` = screen pos of origin + z `(100 - lastHealth) * 0.01 * 72` (55 instead of 72 if `P+0x104 & 2`, ducking) (0x2CAEE4..0x2CAF57)
- `size = max(dist2d(o, screen(origin + z 100)), dist2d(o, screen(origin + x 100)))` (0x2CB4C1..0x2CB527)
- `x = h.x - size/2`, `y = h.y` (top edge)

So the top edge is the "damage line" (near the feet for light damage, higher for more) and everything from there down is
covered; the stencil is supposed to cut the square to the body. Size = a projected 100 units, i.e. 1.4x a standing player
seen head on, about 1.8x a crouched one, more when the vertical axis is foreshortened.

Material (pak01 `materials/dev/glow_health_color.vmt`): `UnlitGeneric { $color "[220 0 0]" }`. `[]` is a 0..1 scale, so 220
saturates to pure red. No `$additive`: with the alpha below 1 this should be ordinary alpha blending (inferred from
shader rules; the shader is not in client.dll), so red over the scene with green/blue dimmed, not strictly additive.
No colour comes from the glow object.

Alpha (0x2CAD23..0x2CAD80, `IMaterial::AlphaModulate`, vtable +0x6C):
`alpha = (0.56 + 0.4 * sin(curtime * (30 - 0.2 * health))) * envelope`
(period 0.63 s at 100 hp, 0.52 s at 90, 0.31 s at 50).

State is in the player entity, not netvars, and these are all the code references (whole .text):

| field | meaning | written at |
|---|---|---|
| P+0x104A8 int | stencil ref of this player's silhouette | 0x2CAA4C only (read 0x2CAC2A only) |
| P+0x104AC float | health at the last glow frame | ctor 0x3D8A04 = 100, 0x2CAD15 |
| P+0x104B0 float | pulse envelope | ctor 0x3D8A0E = 0; -= 0.4 * frametime at 0x2CACBD; = 1.0 at 0x2CACE9 when GetHealth() != P+0x104AC |

So any health change starts a pulse that fades linearly over 2.5 s.

## 2. Conditions

Rect loop, every one must hold or the object is skipped:

| RVA | condition |
|---|---|
| 0x2C8FC3 | convar `glow_outline_effect_enable` != 0 (whole effect, all glow) |
| 0x2CAB36 | slot in use (S+0 == -2) |
| 0x2CAB44 | S+4 entity not null |
| 0x2CAB50 / 0x2CAB55 | S+0x34 == -1 or == current split screen slot |
| 0x2CAB5E / 0x2CAB65 | S+0x28 occluded or S+0x29 unoccluded set |
| 0x2CAB79 | entity's renderable ShouldDraw (entity+4, vtable +0xC) |
| 0x2CAB85 | **S+0x30 style == 0** |
| 0x2CABA6 | IsPlayer (vtable +0x278) |
| 0x2CAC0E | entity is not the local player, or the player being watched in first person (observer mode 4) |
| 0x2CAC20 | IsAlive (vtable +0x270) |
| 0x2CAD07 / 0x2CAD1D | envelope P+0x104B0 > 0 |
| 0x2CAE2B, 0x2CB025 | origin and damage line in front of the camera (w >= 0.001) |
| 0x2CB548 | size < 2 * screen height |

**S+0x2A (full bloom), S+0x2C, colour and alpha are not looked at here.** No team check, no convar of its own.

## 3. Stencil

Struct order: enable, fail op, zfail op, pass op, compare, ref, test mask, write mask (SetStencilState = vtable +0x200).
Ops 1 KEEP, 3 REPLACE; compare 3 EQUAL, 8 ALWAYS.

Rect (0x2CAC2A..0x2CAC90): enabled, KEEP/KEEP/KEEP, **EQUAL**, **ref = P+0x104A8**, test mask 0xFFFFFF, write mask 0.
Depth test and depth write are off (0x2CAAEA).

Passes before it, same function, style 0 objects only, both drawn with alpha 0 (stencil only):

1. 0x2CA800 loop: skipped if full bloom (**0x2CA85C**). occluded only: zfail REPLACE ref 1 (hidden body parts = 1).
   occluded + unoccluded: pass and zfail REPLACE ref 1. unoccluded only: a ref 2 / mask variant at 0x2CA8E3.
2. 0x2CA970 loop, the one that makes the rect's mask: skipped if full bloom (**0x2CA9CC**), if not occluded (0x2CA9D7), or if
   unoccluded (0x2CA9E2). Pass REPLACE, ALWAYS, ref = running counter from 4 (0x2CA958), stored in P+0x104A8 at 0x2CAA4C. Visible
   body pixels = this player's own id.

After the rects the blurred glow is put on screen with stencil EQUAL ref 0 (0x2CB7A4..0x2CB805), i.e. only where no silhouette
was written. That is the whole implementation of full bloom: nothing writes the silhouette, so the bloom is not cut out of the body.

- **occluded=1, unoccluded=0, fullbloom=0**: pass 2 gives the player id N >= 4 and writes N on his visible pixels; the rect passes only
  where stencil == N, i.e. his visible silhouette.
- **same with fullbloom=1**: pass 2 is skipped. No id in the stencil and P+0x104A8 is not updated. If the player never had a normal
  glow it is still 0, and the rect tests `stencil == 0`, which is true on the whole screen outside other silhouettes: the full
  unmasked square. If he had a normal glow before, the old id stays: the rect is invisible, or clipped to whichever other
  player currently owns that id.
- occluded=1 + unoccluded=1 with style 0 has the same bug (pass 2 skips it too).

Why 0 is the initial id: C_CSPlayer is memset to 0 on creation (0x3D5E66..0x3D5E6E, 0x11D10 bytes) and the ctor does not touch 0x104A8.
Why the stencil is 0 around the player: the full screen bloom composite itself only passes where stencil == 0, so wherever the bloom shows,
a ref 0 rect passes too. (The frame's stencil clear was not traced.)

## 4. Fix

**Set the player's stencil ref to a value nothing writes: `*(int*)(player + 0x104A8) = 0xFF`**, for every player given full bloom, before the
glow is drawn (next to the S+0x2A write in ApplyGlowStyle). The rect is still issued but fails the EQUAL test on every pixel.
Full bloom is untouched: the composite uses a constant ref 0, and nothing else reads the field.

- Refs written by the glow code are 1, 2, and 4 + n for the n-th player, so 0xFF is never reached. It fits the 8-bit stencil; do not use
  0x100 or more.
- The only writer is pass 2, which skips full bloom objects, so the value sticks; a write every frame covers new entities. No undo needed:
  a normal (occluded only) glow gets a fresh id every frame before the rect loop.
- Field offset by signature: `8B 87 ? ? ? ? 8D 94 24 AC 00 00 00` (one match, 0x2CAC2A; offset = dword at +2).

Not usable:
- Glow object fields: only style != 0 (or occluded = unoccluded = 0) skips the rect, and both also drop the object from the bloom pass
  (0x2C9525, 0x2C94FE). S+0x2C "stencil test value" is never read by the glow code in this build.
- Convars: only `glow_outline_effect_enable`, which turns off all glow.
- Masking the rect properly with full bloom: not possible by data. The mask needs a non-zero stencil on the body, and the composite
  skips every non-zero pixel, which is exactly what turns full bloom back into an outline. A second, normal glow object on the
  same player has the same effect.
- Keeping P+0x104B0 at 0 also skips the rect (0x2CAD1D), but health changing between the write and the draw sets it to 1 again for a frame.

Fallback patch (kills the rect for everybody, also the masked one on normal glow): 0x2CAB28 `0F 8E A7 0A 00 00` (jle 0x2CB5D5) ->
`90 E9 A7 0A 00 00`. Signature `83 7F 0C 00 89 44 24 10 C7 44 24 28 00 00 00 00 0F 8E` (one match, 0x2CAB18; patch at +0x10).

Confidence: very high on the mechanism (the geometry, pulse, decay and the missing mask all come from the code and match what is seen).
High on the 0xFF fix, not run in game. The remaining doubt is some other system leaving 0xFF in the stencil; if that ever shows, any other
value from about 0x80 up works. The material has no `$additive`, so "additive" in the report is probably alpha blended red.
