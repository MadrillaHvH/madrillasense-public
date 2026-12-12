# Grenade camera (picture-in-picture) RE — CS:GO final 2023 build, 32-bit

Files analysed (copied to scratchpad): `csgo/bin/client.dll` (16,377,192 B), `bin/engine.dll`,
`bin/materialsystem.dll`, `bin/studiorender.dll`. All imagebase 0x10000000 on disk; RVAs below.
Tools: own PE loader + capstone. Live session via debug API: client.dll base 0x52BF0000,
materialsystem.dll base 0x65EB0000 (bases change per launch; use RVAs).

## 1. Global IViewRender / CViewRender instance

RTTI:
- `.?AVCViewRender@@` -> COL rva 0xd5ef08 -> vtable **rva 0xbf4540**
- `.?AVCCSViewRender@@` -> COL rva 0xd64ce0 -> vtable **rva 0xc1abb4** (the live object's class)

Static object `g_ViewRender` (CCSViewRender) lives at **rva 0x52632c8**. Its dynamic initializer
(rva 0x46380 -> base ctor rva 0x3a0380) does `mov [0x152632c8], 0x10bf4540` then
`mov [0x152632c8], 0x10c1abb4`.

Global pointer `IViewRender* view` is at **rva 0x5344950**; set once in CHLClient::Init:

```
rva 0x25fa51  A1 C8322615            mov eax, [g_ViewRender]        ; vtable
rva 0x25fa56  B9 C8322615            mov ecx, offset g_ViewRender
rva 0x25fa5b  C7 05 50493415 C8322615 mov [view], offset g_ViewRender
rva 0x25fa65  FF 10                  call [eax]                     ; view->Init()
```

**Signature (unique in .text, 1 hit at rva 0x25fa51):**
`A1 ? ? ? ? B9 ? ? ? ? C7 05 ? ? ? ? ? ? ? ? FF 10`
- `+0x0C` -> address of `view` (IViewRender**): `view = **(IViewRender***)(sig + 0xC)`
- `+0x06` -> address of the object itself (no deref needed): `view = *(IViewRender**)(sig + 6)`
  (both are equivalent; +6 avoids depending on Init having run).

Live check (debug API, client base 0x52BF0000):
- bytes at base+0x25fa51 = `a1 c832e557 b9 c832e557 c705 5049f357 c832e557 ff10` (relocated)
- `[base+0x5344950]` = 0x57E532C8 = base+0x52632c8 (the object)
- `[0x57E532C8]` = 0x5380ABB4 = base+0xc1abb4 = CCSViewRender vtable. Confirmed.

## 2. CViewRender::RenderView vtable index + convention

Both vtables (CViewRender rva 0xbf4540, CCSViewRender rva 0xc1abb4) share slot 6 -> **rva 0x3a5280**
(CCSViewRender does not override it).

**`RenderView` = IViewRender vtable index 6**, `__thiscall` (ecx = view), 4 stack args, callee
cleans: epilogue `ret 0x10` at rva 0x3a6116.
`void __thiscall RenderView(const CViewSetup& view, const CViewSetup& hud, int nClearFlags, int whatToDraw)`
-> hook as `void __fastcall hk(void* ecx, void* edx, const CViewSetup& v, const CViewSetup& h, int clear, int what)`.

Verified:
- `CViewRender::Render` (index 5, rva 0x38dc50; references string "CViewRender::Render" at rva 0xbefc98)
  calls it at rva 0x38e377: `push whatToDraw; push nClearFlags; push &hudView; push view; mov ecx,esi; call [eax+0x18]`.
- Body matches source: copies `view` into `this+0x180` (m_CurrentView, copy helper rva 0x260f40) at entry;
  `test byte [ebp+0x14],4` (RENDERVIEW_SUPPRESSMONITORRENDERING) guards `DrawMonitors(view)` at rva 0x3a546e;
  `whatToDraw & 1` (RENDERVIEW_DRAWVIEWMODEL) is passed to the viewmodel draw at rva 0x3a57dc..0x3a57ee;
  `test byte [ebp+0x14],2` (RENDERVIEW_DRAWHUD) at rva 0x3a5ef8 guards the HUD/2D part.

Other IViewRender slots seen in passing: 10 = GetFrustum (DrawOneMonitor calls `[vt+0x28]` and passes the result
to Push3DView).

### Simpler internal path (monitor cameras) — exists, but non-virtual
- `CViewRender::DrawMonitors(const CViewSetup&)` rva **0x3a7460** (thiscall, `ret 4`). Walks the point_camera list
  (head ptr at rva 0x5334710, next at ent+0x9f8), gets `_rt_Camera` via GetCameraTexture rva 0x35a3f0
  (`IMaterialSystem::FindTexture` = vt+0x16c, idx 91), then calls DrawOneMonitor.
- `CViewRender::DrawOneMonitor` rva **0x3a70a0** (thiscall, `ret 0x24`, 9 args:
  pRenderTarget, cameraNum, pCameraEnt, cameraView, localPlayer, x, y, width, height). Its core is exactly the
  recipe we want (rva 0x3a73bf..0x3a741f):
  ```
  render->Push3DView(ctx, monitorView, 3 /*CLEAR_COLOR|CLEAR_DEPTH*/, pRenderTarget, view->GetFrustum()); // IVRenderView vt+0xb0 = idx 44
  this->ViewDrawScene(false, 2 /*SKYBOX_2DSKYBOX_VISIBLE*/, monitorView, 0, 2 /*VIEW_MONITOR*/, ...); // rva 0x3a1970, LTCG custom conv
  render->PopView(ctx, view->GetFrustum());                                                             // IVRenderView vt+0xb8 = idx 46
  ```
  (`render` = IVRenderView* global at client rva 0x5334834.) ViewDrawScene (rva 0x3a1970) is a non-virtual
  member with a compiler-specialised arg list (3 extra uninitialised stack slots via `sub esp,0xc`), so calling it
  directly is fragile. **Recommendation: don't use DrawOneMonitor/ViewDrawScene; call RenderView (idx 6).**
  Requires a `point_camera` entity anyway, which competitive maps don't have.

Engine side (confirms render target behaviour, used in section 5):
`CVRenderView` vtable engine rva 0x49e2f0; idx 44 Push3DView (rva 0x179460) forwards to
`CRender::Push3DView` (CRender vtable rva 0x4984d4 slot 23, rva 0x128c10). At rva 0x128d3b..0x128d63:
`if (!pRenderTarget) pRenderTarget = ctx->GetRenderTarget();  /* ctx vt+0x1c, idx 7 */`
`ctx->PushRenderTargetAndViewport(pRenderTarget, pDepth, view.x, view.y, view.width, view.height); /* ctx vt+0x1d0, idx 116 */`
So RenderView (which passes NULL internally) renders into **whatever render target is current** when it is
called, with viewport = the CViewSetup's x/y/width/height.

## 3. CViewSetup (size 0x14C)

Size: DrawOneMonitor copies it with `mov ecx,0x53; rep movsd` (0x53 dwords = **0x14C**) at rva 0x3a7106.

| off | field | type | evidence |
|---|---|---|---|
| 0x00 | x | int | Push3DView pushes `[edi]` as viewport x (engine rva 0x128d5f); DrawOneMonitor writes 0 |
| 0x04 | m_nUnscaledX (old x) | int | inferred (layout gap, SDK order) |
| 0x08 | y | int | Push3DView `[edi+8]`; DrawOneMonitor writes 0 |
| 0x0C | m_nUnscaledY | int | inferred |
| 0x10 | width | int | Push3DView `[edi+0x10]`; DrawOneMonitor writes arg width; aspect calc |
| 0x14 | m_nUnscaledWidth | int | inferred |
| 0x18 | height | int | Push3DView `[edi+0x18]`; DrawOneMonitor writes arg height |
| 0x1C | m_nUnscaledHeight | int | inferred |
| 0x20 | m_bOrtho | bool | SetUpViews `mov byte [ebx+0x20],0` (rva 0x38caa6); DrawOneMonitor writes 0 |
| 0x24..0x30 | m_OrthoLeft/Top/Right/Bottom | float x4 | inferred (SDK order, between 0x20 and 0x34) |
| 0x34 | m_bCustomViewMatrix | bool | ctor rva 0x21c9d0 `mov byte [ecx+0x34],0` |
| 0x38 | m_matCustomViewMatrix | matrix3x4 | inferred |
| 0x68 | m_bCustomProjMatrix | bool | ctor `mov byte [ecx+0x68],0` |
| 0x6C | m_matCustomProjMatrix | VMatrix | inferred |
| 0xAC | m_pCSMVolumeCuller | ptr | ctor writes 0 |
| 0xB0 | fov | float | SetUpViews rva 0x38ca97; CalcView(&fov) arg; DrawOneMonitor writes cam FOV |
| 0xB4 | fovViewmodel | float | SetUpViews `fstp [ebx+0xb4]` rva 0x38d04b (GetViewModelFOV) |
| 0xB8 | origin | Vector | CalcView(&origin) arg rva 0x38cb59; DrawOneMonitor writes GetAbsOrigin |
| 0xC4 | angles | QAngle | CalcView arg rva 0x38cb52; DrawOneMonitor writes GetAbsAngles |
| 0xD0 | zNear | float | SetUpViews `fstp [ebx+0xd0]` rva 0x38ca00; engine Push3DView reads 0xd0 |
| 0xD4 | zFar | float | SetUpViews rva 0x38c9e7; DrawOneMonitor overrides with fog end |
| 0xD8 | zNearViewmodel | float | SetUpViews `mov [ebx+0xd8],1.0f` rva 0x38ca06 |
| 0xDC | zFarViewmodel | float | SetUpViews rva 0x38c9f1 |
| 0xE0 | m_flAspectRatio | float | ctor writes 0; Push3DView: if 0 -> width/height (engine rva 0x128ca4..0x128cd7); DrawOneMonitor writes 0/1.0 |
| 0xE4..0xF8 | DoF near blur/near focus/far focus/far blur depth, near/far blur radius | float x6 | ctor 20,100,250,1000,10,5 |
| 0xFC | m_nDoFQuality | int | ctor 0 |
| 0x100 | m_nMotionBlurMode | int | ctor 2 (MOTION_BLUR_GAME) |
| 0x104..0x147 | off-center rect / shutter etc. | | not touched by ctor; leave as copied |
| 0x148 | bitfield | bits | ctor sets byte 0x148 = 4 and clears bit0 of 0x149 |

Bitfield at 0x148 (byte): bit0 m_bOffCenter, bit1 m_bRenderToSubrectOfLargerScreen, **bit2 m_bDoBloomAndToneMapping**
(ctor default 1), bit3 m_bDoDepthOfField, bit4 m_bHDRTarget, **bit5 m_bDrawWorldNormal** (RenderView tests
`[view+0x148] & 0x20` at rva 0x3a54eb), bit6 m_bCullFrontFaces, bit7 m_bCacheFullSceneState; byte 0x149 bit0
m_bRenderFlashlightDepthTranslucents. Bit order is inferred from the ctor defaults + SDK declaration order; bits 2
and 5 are confirmed by code.

There is no separate "2D" flag in CViewSetup; 2D/HUD is controlled by RenderView's `whatToDraw` (section 5).
Functions read: ctor rva 0x21c9d0, CViewRender::SetUpViews region rva 0x38c900..0x38d290,
DrawOneMonitor rva 0x3a70a0, engine CRender::Push3DView rva 0x128c10.

**Practical recipe:** copy the game's current view (`view->GetPlayerViewSetup()` or the `v` arg in the hook) to a
local 0x14C buffer, then overwrite x=y=0, the 4 unscaled copies, width=height=256, origin, angles, fov,
aspect=1.0f, and clear bits 2 and 3 of byte 0x148 (no bloom/tonemap, no DoF).

## 4. Render target creation outside the init window (materialsystem.dll)

`CMaterialSystem` (IMaterialSystem, VMaterialSystem080) vtable **rva 0x9a80c**; static object `g_MaterialSystem`
at rva 0xe2ac8 (ctor rva 0x1738e writes the vtable). Live: `[matsys_base+0xe2ac8]` = 0x65F4A80C =
base+0x9a80c. Confirmed (so the VMaterialSystem080 pointer *is* `this` for these slots).

**`ForceBeginRenderTargetAllocation` / `ForceEndRenderTargetAllocation` do not exist in this build.**
No vtable slot (0..181) has that behaviour; the RT-allocation-related slots are:

| idx | rva | function | behaviour (from code) |
|---|---|---|---|
| 94 | 0x1ee00 | BeginRenderTargetAllocation() | if `this+0x2c18` (m_bGameStarted) -> prints "Tried BeginRenderTargetAllocation after game startup..." (str rva 0x9cf90) and returns; else `++this+0x2c14` |
| 95 | 0x1ee20 | EndRenderTargetAllocation() | if game started -> return; else `--count`, and at 0 (if slot 141 says the device can download) calls `[0x100fd6e8]->vt[0](1)` + `vt[1]()` = **ReleaseResources/ReacquireResources of everything** (the "alt-tab"), then texture-manager vt+0x10 |
| 96 | 0x1ec60 | CreateRenderTargetTexture(w,h,sizeMode,fmt,depth) | -> idx 97 with name NULL, flags 0xC, rtFlags 0; `ret 0x14` |
| **97** | **0x1ecd0** | **CreateNamedRenderTargetTextureEx(name,w,h,sizeMode,fmt,depth,texFlags,rtFlags)** | maps depth -> RenderTargetType, calls CTextureManager::CreateRenderTargetTexture (texmgr vt+0x18, rva 0x56f00), then `tex->IncrementReferenceCount()` (ITexture vt+0x28). **No allocation-block check and no End/restore call.** `ret 0x20` |
| 98 | 0x1ec90 | CreateNamedRenderTargetTexture(name,w,h,sizeMode,fmt,depth,bClamp,bAutoMip) | -> idx 97 (bClamp?0xC:0, bAutoMip?2:0) |
| 99 | 0x1ed40 | CreateNamedRenderTargetTextureEx2(same 8 args) | -> idx 97 then `tex->DecrementReferenceCount()` (vt+0x2c) |
| 136 | 0x1ee70 | FinishRenderTargetAllocation() | sets `this+0x2c18 = 1` (unless `-tools` / +0x2b94) |
| 137 | 0x1eea0 | ReEnableRenderTargetAllocation_IRealizeIfICallThis...() | sets `this+0x2c18 = 0` |
| 147 | 0x1ed80 | (another RT creator, 8 args) | refuses unless `this+0x2c14 != 0`, string "Tried to create render target outside of ... block" (rva 0x9cf18) |

Live state: `this+0x2c14` (alloc nesting count) = 0, `this+0x2c18` (game started) = 1. The Oversee-style
"DisableRenderTargetAllocationForever" bool is this same `this+0x2c18`.

CTextureManager::CreateRenderTargetTexture (rva 0x56f00, `ret 0x24`): FindOrCreate texture by name (rva 0x56380),
`InitRenderTarget(...)` (CTexture vt[0]) and then **`Download(NULL, 0)`** (CTexture vt+0x34) — i.e. the D3D
surface is allocated immediately, not deferred to EndRenderTargetAllocation. A NULL name takes a different
branch (rva 0x56f73), so always pass a unique name.

**Conclusion / recommendation:** call **idx 97 directly, with no Begin/End/Finish/ReEnable around it.** In this
build Begin is a no-op after startup anyway, and End/the `0x2c18=0` trick is exactly what triggers the full
release/reacquire that froze the picture in `skeet/player_preview.cpp` (see its comment at line 31). Calling 97
alone skips that. *Inferred from code, not tested live* (I did not call anything). Do it once, lazily, on the
main thread before first use (e.g. first time in the RenderView hook, before you push the RT).

Parameters for a 256x256 RGBA RT with its own depth buffer:
```
ITexture* rt = matsys->vt[97](
    "msense_nadecam",          // unique name; NULL takes another path
    256, 256,
    0,                          // RT_SIZE_NO_CHANGE
    12,                         // IMAGE_FORMAT_BGRA8888 (-> D3DFMT_A8R8G8B8, always RT-capable). RGBA8888 = 0 also exists
    1,                          // MATERIAL_RT_DEPTH_SEPARATE -> RenderTargetType 2 (RENDER_TARGET_WITH_DEPTH), from the switch at rva 0x1ecd3
    0x4 | 0x8,                  // TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT (same as idx 96 uses); add 0x100 NOMIP / 0x800 NOLOD if wanted
    0);                         // CREATERENDERTARGETFLAGS: none (1 = HDR, 2 = AUTOMIPMAP)
// __thiscall, 8 stack args, returns ITexture* with one reference held (keep it forever; don't Release on unload
// unless you call tex->DecrementReferenceCount(), ITexture vt 11).
```
Depth enum mapping read from rva 0x1ecd3: depth 1 -> 2, 2 -> 3 (no depth), 3 -> 4 (depth only), 0/other -> 1
(shared depth). Format/flag constant values are the SDK enums (not separately verified in code).
Optional alternative: `FindTexture("_rt_Camera", "RenderTargets")` (idx 91) — the game's own monitor
RT (size not checked) used by DrawMonitors (client rva 0x35a3f0) — avoids creating anything, but it shares depth with the main
view (DEPTH_SHARED) and any point_camera on the map would overwrite it. Prefer our own RT.

## 5. Where to issue the extra RenderView

### IMatRenderContext slots used below (checked by `ret N` in CMatRenderContext vt rva 0x9ed88 and CMatQueuedRenderContext vt rva 0x9a414 — GetRenderContext returns the queued one with mat_queue_mode 2, same slots)
| idx | function | evidence |
|---|---|---|
| 6 | SetRenderTarget(ITexture*) | `ret 4`, forwards to SetRenderTargetEx(0, tex) (vt+0x208) |
| 7 | GetRenderTarget() | `ret 0`; engine Push3DView calls it when its RT arg is NULL |
| 114 | DrawScreenSpaceRectangle(mat, dx,dy,w,h, sx0,sy0,sx1,sy1, sw,sh, renderable, xdice, ydice) | `ret 0x38` (14 args) in both contexts |
| 116 | PushRenderTargetAndViewport(tex, depthTex, x, y, w, h) | `ret 0x18`; the overload engine Push3DView uses (vt+0x1d0) |
| 117 | PushRenderTargetAndViewport(tex, x, y, w, h) | `ret 0x14` |
| 118 | PushRenderTargetAndViewport(tex) | `ret 4`; viewport = whole texture (0,0,-1,-1 const) |
| 119 | PushRenderTargetAndViewport() | duplicates the top entry (CMatRenderContext rva 0x3a450; queued `ret 0`) — your known 119 |
| 120 | PopRenderTargetAndViewport() | `ret 0` |

### Recommended: hook `IViewRender::RenderView` (vt idx 6 of the object at client rva 0x52632c8) and render the camera FIRST, then the main view
```
static int g_depth = 0;                          // re-entrancy guard
void __fastcall hkRenderView(void* self, void*, const CViewSetup& v, const CViewSetup& hud, int clear, int what)
{
    if (g_depth == 0 && nade_cam_active && rt) {
        ++g_depth;
        alignas(16) unsigned char cam[0x14C]; memcpy(cam, &v, 0x14C);   // start from the real view
        *(int*)(cam+0x00) = *(int*)(cam+0x04) = 0;      // x, unscaled x
        *(int*)(cam+0x08) = *(int*)(cam+0x0C) = 0;      // y, unscaled y
        *(int*)(cam+0x10) = *(int*)(cam+0x14) = 256;    // width
        *(int*)(cam+0x18) = *(int*)(cam+0x1C) = 256;    // height
        *(float*)(cam+0xB0) = 90.f;                     // fov (horizontal)
        memcpy(cam+0xB8, &cam_origin, 12); memcpy(cam+0xC4, &cam_angles, 12);
        *(float*)(cam+0xE0) = 1.f;                      // aspect
        *(int*)(cam+0x100) = 0;                         // motion blur off
        cam[0x148] &= ~(0x04 | 0x08 | 0x02);            // no bloom/tonemap, no DoF, not "subrect of larger screen"
        ctx = matsys->GetRenderContext();               // idx 115
        ctx->PushRenderTargetAndViewport(rt);           // idx 118
        orig(self, cam, cam /*hud = cam too!*/, 0x23 /*COLOR|DEPTH|STENCIL*/, 4 /*SUPPRESSMONITORRENDERING*/);
        ctx->PopRenderTargetAndViewport();              // idx 120
        ctx->Release();                                 // idx 1
        --g_depth;
    }
    ++g_depth; orig(self, v, hud, clear, what); --g_depth;
}
```
Why each piece (from the code read in sections 2/3):
- **Render target pickup:** RenderView passes no RT itself; engine `CRender::Push3DView` (engine rva 0x128d3b) does
  `if (!rt) rt = ctx->GetRenderTarget()` and pushes it with viewport = CViewSetup x/y/w/h. So pushing our RT
  before the call is enough; nothing else needs patching. Same for the 2D view.
- **hud arg must be our 256x256 setup too:** RenderView uses `hudViewSetup` unconditionally, not only for the HUD:
  `m_CurrentView = hud` (rva 0x3a5ea0), `render->Push2DView(ctx, hud, 0, rt, frustum)` (IVRenderView vt+0xb4, idx 45,
  rva 0x3a5ee4) and `this->vt[39](hud)` (Render2DEffectsPreHUD, CCS override rva 0x4376b0) run regardless of
  `whatToDraw`. Passing the game's full-screen hud setup would push a full-screen viewport into a 256x256 RT.
- **whatToDraw = 4:** bit0 (1) = draw viewmodel (rva 0x3a57dc), bit1 (2) = draw HUD (rva 0x3a5ef8), bit2 (4) =
  suppress DrawMonitors (rva 0x3a5465). 4 = plain world, no viewmodel, no HUD, no point_camera recursion.
- **nClearFlags:** VIEW_CLEAR_COLOR 1, VIEW_CLEAR_DEPTH 2, VIEW_CLEAR_FULL_TARGET 4, VIEW_NO_DRAW 8 (Push3DView reads
  `(flags>>3)&1` at engine rva 0x128c85 — confirms bit 3), VIEW_CLEAR_OBEY_STENCIL 0x10, VIEW_CLEAR_STENCIL 0x20.
  DrawOneMonitor uses 3. Use 0x23 (or 3). Other bit values are SDK values, only bit 3 checked in code.
- **Re-entrancy (real, not theoretical):** RenderView calls *itself through the vtable* at rva 0x3a5d34
  (`call [eax+0x18]` with a copy of `this+0x2fc` as view, when `this+0x450` is set, then restores m_CurrentView)
  — so the hook does get nested calls from the game. The depth counter makes the camera render only at depth 0
  and makes our own `orig(cam)` not recurse into another camera render. Also guard your DrawModelExecute / glow /
  chams hooks with the same flag if they should not apply inside the camera.
- **Camera first, main view second — state restore for free:** RenderView writes `this+0x180` (m_CurrentView) at
  entry and leaves it = its `view` at exit (rva 0x3a60d4); the engine's `WorldToScreenMatrix` (IVEngineClient
  idx 37 -> CRender vt slot 14, engine rva 0x128800) returns a cached matrix (`CRender+0x9c`) when the view stack
  is down to 1. Rendering the camera before the main call means every such global is rewritten by the main
  view afterwards, so ESP/W2S, m_CurrentView, frustum, CurrentViewOrigin etc. end the frame as the player's.
  (*Inferred*: I did not trace who writes CRender+0x9c; rendering after the main view could leave ESP using
  the camera matrix — avoid that order.)
- Things that still run twice per frame (cost, not correctness): world/vis build, model setup, shadows,
  particles draw, Render2DEffectsPreHUD (a flashbang white-out would also tint the camera). Throttle (e.g. every
  2nd frame) if FPS matters.
- **PVS caveat:** world visibility follows the camera origin (SetupVis uses the CViewSetup), but the server only
  networks entities in the *player's* PVS, so players near a far-away grenade may simply not exist client-side.
  Area portals are also the player's networked state.

### Not recommended
- `IBaseClientDLL::FrameStageNotify`: runs outside CViewRender::Render (no 3D frame, view stack empty, render
  context not inside the frame's BeginRender) — RenderView there is not safe.
- `PaintTraverse`: happens after the 3D view inside the VGUI pass; calling RenderView there leaves view globals
  (m_CurrentView, W2S cache) as the camera's for the rest of the frame (ESP drawn later in the same traverse would
  use them). Use PaintTraverse only for the *display* (section 6).
- DrawOneMonitor / ViewDrawScene directly (section 2): non-virtual, LTCG-specialised args.

## 6. Getting the render target's pixels on screen

**Recommended (simplest robust): draw the RT with a material through the render context, in the same
RenderView hook, right after the main `orig(...)` call.**
```
// once, after creating the RT (section 4) — you already use IMaterialSystem::CreateMaterial (idx 83) for chams:
//   "UnlitGeneric" { "$basetexture" "msense_nadecam"  "$ignorez" "1"  "$nofog" "1"  "$model" "0"  "$vertexcolor" "0" }
IMaterial* cam_mat = matsys->CreateMaterial("msense_nadecam_mat", kv);
// $basetexture resolves by name through FindTexture, which finds our RT because it was created with that name.

// every frame, after orig(self, v, hud, clear, what) for the main view:
ctx = matsys->GetRenderContext();                                       // idx 115
ctx->DrawScreenSpaceRectangle(cam_mat, dst_x, dst_y, 256, 256,           // idx 114, 14 args, ret 0x38
                              0.f, 0.f, 255.f, 255.f,                    // src texel rect (inclusive)
                              256, 256, nullptr, 1, 1);
ctx->Release();                                                          // idx 1
```
Why this route:
- Everything (camera render into the RT, then the quad onto the backbuffer) goes through the same render context,
  so with mat_queue_mode 2 the order is preserved on the render thread. No GPU sync, no readback, no D3D handles.
- The RT is owned by the material system's texture manager, so device reset / alt-tab / resolution change
  re-creates it (the release/reacquire path in EndRenderTargetAllocation, section 4, covers managed RTs). A raw
  D3D9 texture of ours would not get that for free.
- Where it lands: after the 3D world, before VGUI/Panorama HUD and before skeet's own overlay (which draws on top).
  The quad's src coords are srcx1/srcy1 = size-1 (SDK convention; DrawScreenSpaceRectangle's 14-arg layout is
  confirmed by `ret 0x38`, argument meaning is SDK knowledge).
- Same call works from the PaintTraverse hook instead (still inside the frame, same queued context) if you want
  it positioned with your other drawing; then don't call RenderView there, only the draw.

**If the picture must live inside skeet's own UI (its renderer, its textures):** reuse the existing pipeline
instead of reading the RT: draw the quad above at the spot your player_preview/menu_anim code already copies from
(hidden under the menu), and let the existing backbuffer -> own D3D9 texture copy (StretchRect in the flush hook)
pick it up. That needs no new D3D code.

**Not recommended: reading the RT back directly.** ITexture does not expose its IDirect3DTexture9 (it is a
ShaderAPI texture handle inside shaderapidx9; would need more RE), and with the queued material system the RT
contents only exist later on the render thread, so a main-thread readback in the hook would see stale/empty data.

## Summary of key values
- `view` signature (client.dll): `A1 ? ? ? ? B9 ? ? ? ? C7 05 ? ? ? ? ? ? ? ? FF 10` (1 hit, rva 0x25fa51);
  object = `*(void**)(hit+6)`, or `**(void***)(hit+0xC)` via the `view` global (rva 0x5344950). Object rva 0x52632c8,
  live 0x57E532C8 this session.
- IViewRender: 5 Render, **6 RenderView** (thiscall, ret 0x10), 10 GetFrustum.
- CViewSetup 0x14C: x 0x00, y 0x08, w 0x10, h 0x18 (unscaled copies +4 each), ortho 0x20, fov 0xB0, fovVM 0xB4,
  origin 0xB8, angles 0xC4, zNear 0xD0, zFar 0xD4, zNearVM 0xD8, zFarVM 0xDC, aspect 0xE0, motion blur 0x100,
  flag byte 0x148 (bit2 bloom, bit3 DoF, bit5 draw world normal).
- IMaterialSystem: no Force*RTAllocation; 94 Begin, 95 End, **97 CreateNamedRenderTargetTextureEx**, 99 Ex2,
  136 Finish, 137 ReEnable; game-started flag at this+0x2c18. Call 97 alone.
- IMatRenderContext: 1 Release, 6 SetRenderTarget, 7 GetRenderTarget, 114 DrawScreenSpaceRectangle,
  116/117/118/119 PushRenderTargetAndViewport overloads (tex,depth,x,y,w,h / tex,x,y,w,h / tex / none), 120 Pop.
- IVRenderView: 44 Push3DView, 45 Push2DView, 46 PopView. IVEngineClient 37 WorldToScreenMatrix.
