# Skeet native quick-peek circle — recovered evidence

## Result
The native quick-peek marker was found. Earlier searches examined the wrong movement interface; its no-op slot did not establish absence. The actual marker callback is 0x43384B72, referenced by movement alternate-interface vtable 0x43470424. This report supersedes the preliminary absence finding.

## Implementable visual specification

- Horizontal world-space disc at the saved quick-peek position.
- Fixed radius 24 world units (float at 0x4346FF74).
- 16 triangles, 48 screen vertices. Angular step pi/8 (float at 0x43470760).
- Configured ABGR color at each triangle's center vertex; same RGB with alpha zero at both rim vertices. Linear interpolated radial alpha, not a uniform fill or an outlined ring.
- Default ABGR 0x4D0000FF = RGBA(255,0,0,77).
- No outline, pulse, expanding radius, temporal fade, or shot-dependent color change in the recovered callback/primitive.
- If center or any perimeter projection fails the near-plane test, abandon the complete draw. No partial ring or behind-camera stitching.
- Painter requires native feature enabled, hotkey active, and a valid saved origin. It has no separate on-ground rendering gate.

## Native call chain

0x43384B72 movement alternate callback -> marker draw call at 0x43384C78 -> 0x4337DCA0 angle-to-plane basis wrapper -> 0x43397246 projected gradient triangle fan -> renderer vfunc +0x34.

The alternate interface is stored at movement object M+0x10 by constructor instruction 0x4348FABD (vtable 0x43470424). Movement object M+8 owns another interface whose first callback is RET4; that was the initial misleading lead.

At 0x43384C27..0x43384C78, callback-relative this = M+0x10:

| Field | Callback-relative offset | Complete movement M offset |
|---|---:|---:|
| Feature enabled value | 0x1E8 | 0x1F8 |
| Hotkey object | 0x1FC | 0x20C |
| Color value | 0x238 | 0x248 |
| Saved vector | 0x25C | 0x26C |
| Saved vector valid | 0x268 | 0x278 |

The callback constructs angles (-90,0,0), passes saved position, configurable color and radius24. Its local-player invalid/dead reset branch clears optional validity at 0x43384BB9. Netvar decoding is obfuscated; exact dead-property name is inferred from context, not established by the raw offset alone.

## Geometry evidence

0x43397246 reserves a vertex buffer; center projection uses matrix globals 0x434798E0 onward and clip row at 0x43479910. The supplied color is copied at 0x4339730E and one copy has alpha cleared at 0x4339731C. Center vertices use the unmodified color; rim writes at 0x4339758C and 0x43397649 use zero-alpha copy. Loop at 0x433973A7 multiplies integer index by pi/8 and calls sin/cos. Termination at 0x43397658 compares to16. Submission at 0x43397669 pushes48 then calls renderer+0x34. Projection failure branches jump to the exit before submission.

For horizontal orientation, use the normal XY-plane circle. Wrapper 0x4337DCA0 computes the two basis vectors from Euler angles; the exact basis rotation is immaterial to the symmetric disc but determines its 16-sided tessellation orientation.

## Defaults and identity

Movement constructor passes M+0x1E8 to subobject constructor 0x43402969 at 0x4348FD05. Constructor registers:

- Toggle hash0x141C9037, value S+0x10.
- Hotkey hash0xEC178029, object S+0x14.
- Slider hash0x4F67FC33, default3.
- Color hash0xC9FCBE4B, default0x4D0000FF (push0x434029A2, color registration0x434029AF), value S+0x60.
- Slider hash0x4CB8E4AA, default201.

Menu labels are hashed and not recovered as strings; feature identity is supported by saved-origin/return-state behavior and its activation-linked ground disc, rather than a decoded quick-peek label.

## Saved-origin lifecycle

Movement main 0x4336F912 eventually selects subobject S=M+0x1E8 at0x433701A2. S+0x84 is an optional Vec3, with valid byte at S+0x90.

- Disabled toggle/key branch at0x43370271..0x4337028C jumps to0x43371D29; helper0x43419DF8 clears optional validity.
- Initialization checks S+0x90 at0x4337036B. If already valid, it retains the saved origin.
- Initial position comes from local entity vfunc+0x28 at0x4337037C. Grounded command history can substitute a prior recorded position; subsequent ground tracing selects its final anchor.
- At0x4337073E the code passes S+0x84 to helper0x43386F8A. The helper copies three floats and sets valid byte+0xC at0x43386F98.
- The later return-state path compares saved origin against current local origin at0x43370906 onward.

The complete movement return policy was not ported or required for the requested circle. Integrate the recovered renderer with Divinity's existing native autopeek anchor/valid state. Do not replace movement behavior merely to display the visual.

## Target, method, limitations

Read-only IDA MCP investigation of already-open skeet.bin, raw x86 mapping around0x43310000. Followed the REA skill's evidence-first native workflow through the existing IDA connector; no database definitions, types, comments, names or patches changed. Used Capstone from the existing IDA Python environment to decode bytes independently of missing IDA instruction heads and raw E8 scans to recover unindexed callers. No target execution or injection.

This artifact also contains double tap, desync and roll documented in the supplied notes, so it is not established as a 2018 game revision. The recovered visual is independent of those mechanics and can be adapted to Divinity's 2018 renderer. Missing CC runs and obfuscated null-branches remain in the dump; they do not obstruct the recovered marker call chain, radius, default color or gradient topology. Exact pixel parity requires runtime verification of Divinity's texture sampling/blending against the original per-vertex-color renderer.

## Additional exact ground-anchor recovery

At0x4337052E, the code subtracts float200 at0x434723F8 from candidate Z. The trace ray/hull thus runs from the selected activation/history position A to A-(0,0,200), using local collision bounds fetched through GetCollideable (entity vfunc+0xC then collideable+4/+8). Trace call0x433706F6. Optional anchor is populated only if fraction<1, startsolid, or allsolid, checked0x43370703/0x4337070D/0x43370717; it copies trace endpos at0x43370721. No collision means anchor remains invalid and marker remains hidden. Projection clip threshold at0x43470000 is0.001f.

This down-sweep and prior-command choice belong to original anchor initialization. A port tied directly to Divinity's native autopeek position preserves Divinity's existing movement behavior but may differ in initial marker placement when activated airborne; document that adaptation or compute a separate visual ground anchor if exact airborne placement is desired.

## VGUI adaptation note

The original submits per-vertex color. A2x1 texture containing white-alpha255 and white-alpha0, sampled with linear filtering at center UV(.25,.5) and rim UV(.75,.5), reproduces linear alpha interpolation within each triangle while applying picker tint. With nearest-neighbor filtering it would create a hard cutoff, so sampler mode requires checking. Runtime pixel comparison remains unperformed.

## Divinity implementation status

The native port uses the recovered 24-unit, sixteen-triangle topology and default red alpha77. A separate visual anchor uses a 200-unit downward player-hull sweep from Divinity's existing return point, preserving its return movement destination. Key release, respawn and map changes clear the visual anchor. The VGUI gradient uses a 256-step white-alpha ramp sampled at texel centers, preserving a smooth fade with linear filtering and avoiding the two-texel hard cutoff with nearest filtering (at most one alpha step). Exact live pixel parity remains untested.
