#include "player_preview.hpp"
#include "chams_extra.hpp"
#include "esp_styles.hpp"

void* PlayerPreview::Interface(const char* module, const char* name) noexcept {
	using CreateInterfaceFn = void*(__cdecl*)(const char*, int*);
	const HMODULE handle = GetModuleHandleA(module);
	auto create = handle ? reinterpret_cast<CreateInterfaceFn>(GetProcAddress(handle, _("CreateInterface"))) : nullptr;
	return create ? create(name, nullptr) : nullptr;
}

void PlayerPreview::TintMaterial(void* material, const unsigned char rgba[4]) noexcept {
	if (material == nullptr)
		return;
	Virtual<void(__thiscall*)(void*, float)>(material, MATERIAL_ALPHA_MODULATE)(material, rgba[3] / 255.f);
	Virtual<void(__thiscall*)(void*, float, float, float)>(material, MATERIAL_COLOR_MODULATE)(
		material, rgba[0] / 255.f, rgba[1] / 255.f, rgba[2] / 255.f);
}

bool PlayerPreview::Ready() noexcept {
	if (materialSystem == nullptr) {
		materialSystem = Interface(_("materialsystem.dll"), _("VMaterialSystem080"));
	}
	if (studioRender == nullptr) {
		studioRender = Interface(_("studiorender.dll"), _("VStudioRender026"));
	}
	if (modelRender == nullptr) {
		modelRender = Interface(_("engine.dll"), _("VEngineModel016"));
	}
	if (renderView == nullptr) {
		renderView = static_cast<RenderView*>(Interface(_("engine.dll"), _("VEngineRenderView014")));
	}
	if (memAlloc == nullptr) {
		if (const auto pointer = reinterpret_cast<void**>(GetProcAddress(GetModuleHandleA(_("tier0.dll")), _("g_pMemAlloc")))) {
			memAlloc = *pointer;
		}
	}
	if (mergedMdlCtor == nullptr) {
		void* client = GetModuleHandleA(_("client.dll"));
		mergedMdlCtor = reinterpret_cast<decltype(mergedMdlCtor)>(PatternScan(client, SIG_MERGED_MDL_CTOR));
		setMergedMdl = reinterpret_cast<decltype(setMergedMdl)>(PatternScan(client, SIG_SET_MERGED_MDL));
		setupBonesForAttachments =
			reinterpret_cast<decltype(setupBonesForAttachments)>(PatternScan(client, SIG_SETUP_BONES_FOR_ATTACHMENTS));
	}
	status = !materialSystem        ? _("no VMaterialSystem080")
		: !studioRender             ? _("no VStudioRender026")
		: !modelRender              ? _("no VEngineModel016")
		: !renderView               ? _("no VEngineRenderView014")
		: !memAlloc                 ? _("no g_pMemAlloc")
		: !mergedMdlCtor            ? _("signature: CMergedMDL ctor")
		: !setMergedMdl             ? _("signature: SetMergedMDL")
		: !setupBonesForAttachments ? _("signature: SetupBonesForAttachmentQueries")
									: _("");
	return *status == '\0';
}

bool PlayerPreview::Prepare() noexcept {
	step = _("FindTexture cubemap");
	if (cubemap == nullptr) {
		cubemap = Virtual<void*(__thiscall*)(void*, const char*, const char*, bool, int)>(materialSystem, MS_FIND_TEXTURE)(
			materialSystem, _("editor/cubemap.hdr"), _("CubeMap textures"), true, 0);
	}
	step = _("FindMaterial");
	for (std::size_t i = 0; i < std::size(MATERIALS); ++i) {
		if (material[i] == nullptr) {
			material[i] = Virtual<void*(__thiscall*)(void*, const char*, const char*, bool, const char*)>(materialSystem, MS_FIND_MATERIAL)(
				materialSystem, MATERIALS[i], _("Model textures"), true, nullptr);
		}
	}
	if (model == nullptr) {
		step = _("g_pMemAlloc->Alloc");
		void* memory = Virtual<void*(__thiscall*)(void*, std::size_t)>(memAlloc, MEMALLOC_ALLOC)(memAlloc, MERGED_MDL_SIZE);
		if (memory == nullptr) {
			status = _("g_pMemAlloc->Alloc failed");
			return false;
		}
		step = _("CMergedMDL ctor");
		mergedMdlCtor(memory);
		model = static_cast<MergedMdl*>(memory);
		step = _("SetMDL (vtable)");
		Virtual<void(__thiscall*)(void*, const char*, void*, void*)>(model, MERGED_SET_MDL_PATH)(model, ROOT_MODEL, nullptr, nullptr);
		step = _("SetMergedMDL player");
		setMergedMdl(model, PLAYER_MODEL, nullptr, nullptr, false);
		step = _("SetMergedMDL weapon");
		setMergedMdl(model, WEAPON_MODEL, nullptr, nullptr, false);
		At<int>(model, MDL_SEQUENCE) = IDLE_SEQUENCE;
		At<bool>(model, MDL_USE_SEQUENCE_FPS) = false;
		At<float>(model, MDL_TIME_BASIS) = At<float>(model, MDL_TIME);
		step = _("SetupBonesForAttachmentQueries");
		setupBonesForAttachments(model);
	}
	return true;
}

bool PlayerPreview::SkeetChams(void*& materialOut, unsigned char rgba[4], bool hidden) noexcept {
	auto* chams = *reinterpret_cast<std::uint8_t**>(CHAMS_OBJECT_POINTER);
	if (chams == nullptr)
		return false;
	std::size_t color = 0;
	if (hidden) {
		if (!At<std::uint8_t>(chams, CHAMS_HIDDEN))
			return false;
		color = CHAMS_HIDDEN_COLOR;
	} else if (At<std::uint8_t>(chams, CHAMS_VISIBLE)) {
		color = CHAMS_VISIBLE_COLOR;
	} else if (At<std::uint8_t>(chams, CHAMS_HIDDEN)) {
		color = CHAMS_HIDDEN_COLOR;
		hidden = true;
	} else {
		return false;
	}
	std::memcpy(rgba, chams + color, 4);
	const float row[3]{ rgba[0] / 255.f, rgba[1] / 255.f, rgba[2] / 255.f };
	Virtual<void(__thiscall*)(void*, const float*)>(studioRender, STUDIO_COLOR_MODULATION)(studioRender, row);
	materialOut = ChamsExtra::PreviewMaterial(hidden);
	if (materialOut == nullptr) {
		materialOut = reinterpret_cast<void*(__cdecl*)()>(ENEMY_CHAMS_MATERIAL)();
	}
	if (materialOut != nullptr) {
		const auto setFlag = Virtual<void(__thiscall*)(void*, int, bool)>(materialOut, MATERIAL_SET_VAR_FLAG);
		setFlag(materialOut, VAR_IGNOREZ, false);
		setFlag(materialOut, VAR_NOFOG, false);
	}
	return true;
}

void PlayerPreview::Render(
	const Rect_t& at, float yaw, int chams, const unsigned char ownRgba[4], int materialIndex, const unsigned char glow[4]) noexcept {
	const auto now = std::chrono::steady_clock::now();
	const float dt = lastFrame == decltype(lastFrame){} ? 0.f : std::min(0.1f, std::chrono::duration<float>(now - lastFrame).count());
	lastFrame = now;
	At<float>(model, MDL_TIME) += dt * ANIMATION_SPEED;

	step = _("GetRenderContext");
	void* context = Virtual<void*(__thiscall*)(void*)>(materialSystem, MS_RENDER_CONTEXT)(materialSystem);
	if (context == nullptr) {
		status = _("no render context");
		return;
	}
	renderContext = context;
	renderStage = 0;
	step = _("BeginRender");
	Virtual<void(__thiscall*)(void*)>(context, CTX_BEGIN_RENDER)(context);
	renderStage = 1;
	step = _("PushRenderTargetAndViewport");
	Virtual<void(__thiscall*)(void*)>(context, CTX_PUSH_RT_VIEWPORT)(context);
	renderStage = 2;
	step = _("BindLocalCubemap");
	Virtual<void(__thiscall*)(void*, void*)>(context, CTX_BIND_CUBEMAP)(context, cubemap);
	step = _("SetLightingOrigin");
	Virtual<void(__thiscall*)(void*, float, float, float)>(context, CTX_LIGHTING_ORIGIN)(context, CAMERA_X, 0.f, CAMERA_Z);

	alignas(16) std::uint8_t view[VIEW_SIZE]{};
	At<int>(view, VIEW_X) = at.x;
	At<int>(view, VIEW_Y) = at.y;
	At<int>(view, VIEW_WIDTH) = at.w;
	At<int>(view, VIEW_HEIGHT) = at.h;
	At<bool>(view, VIEW_ORTHO) = false;
	const float halfVertical = VERTICAL_FOV * 0.5f * 3.14159265f / 180.f;
	At<float>(view, VIEW_FOV) = 2.f * std::atan(std::tan(halfVertical) * at.w / at.h) * 180.f / 3.14159265f;
	At<float>(view, VIEW_ASPECT) = static_cast<float>(at.w) / at.h;
	const float origin[3]{ CAMERA_X, 0.f, CAMERA_Z }, angles[3]{};
	std::memcpy(&At<float>(view, VIEW_ORIGIN), origin, sizeof(origin));
	std::memcpy(&At<float>(view, VIEW_ANGLES), angles, sizeof(angles));
	At<float>(view, VIEW_NEAR) = NEAR_Z;
	At<float>(view, VIEW_FAR) = FAR_Z;
	At<bool>(view, VIEW_BLOOM) = false;

	auto& frustum = renderFrustum;
	std::memset(frustum, 0, sizeof(frustum));
	step = _("Push3DView");
	renderView->Push3DView(context, view, VIEW_CLEAR_COLOR | VIEW_CLEAR_DEPTH | VIEW_CLEAR_STENCIL, nullptr, frustum);
	renderStage = 3;
	step = _("ClearColor4ub / ClearBuffers");
	Virtual<void(__thiscall*)(void*, unsigned char, unsigned char, unsigned char, unsigned char)>(context, CTX_CLEAR_COLOR)(
		context, BACKGROUND, BACKGROUND, BACKGROUND, 255);
	Virtual<void(__thiscall*)(void*, bool, bool, bool)>(context, CTX_CLEAR_BUFFERS)(context, true, true, true);

	float ambient[6][4];
	for (int i = 0; i < 6; ++i) {
		ambient[i][0] = ambient[i][1] = ambient[i][2] = LIGHT[i];
		ambient[i][3] = 1.f;
	}
	step = _("SetAmbientLightCube");
	Virtual<void(__thiscall*)(void*, void*)>(context, CTX_AMBIENT_LIGHT_CUBE)(context, ambient);
	step = _("studio lights");
	Virtual<void(__thiscall*)(void*, const void*)>(studioRender, STUDIO_AMBIENT_LIGHT_COLORS)(studioRender, ambient);
	Virtual<void(__thiscall*)(void*, int, const void*)>(studioRender, STUDIO_LOCAL_LIGHTS)(studioRender, 0, nullptr);

	const auto suppress = Virtual<void(__thiscall*)(void*, bool)>(modelRender, MODEL_RENDER_SUPPRESS_LIGHTING);
	const auto overrideMaterial = Virtual<void(__thiscall*)(void*, void*, int, int)>(studioRender, STUDIO_FORCED_MATERIAL_OVERRIDE);
	void* chamsMaterial = nullptr;
	unsigned char rgba[4]{ 255, 255, 255, 255 };
	static constexpr unsigned char OWN_WHITE[4]{ 255, 255, 255, 255 };
	bool tinted = false;
	if (chams == 1) {
		chamsMaterial = material[std::clamp(materialIndex, 0, static_cast<int>(std::size(MATERIALS)) - 1)];
		std::memcpy(rgba, ownRgba, 4);
		tinted = chamsMaterial != nullptr;
	} else if (chams == 2 || chams == 3) {
		step = _("skeet chams material");
		tinted = SkeetChams(chamsMaterial, rgba, chams == 3);
	}
	step = _("chams override");
	if (tinted) {
		const float color[3]{ rgba[0] / 255.f, rgba[1] / 255.f, rgba[2] / 255.f };
		Virtual<void(__thiscall*)(void*, const float*)>(studioRender, STUDIO_COLOR_MODULATION)(studioRender, color);
		Virtual<void(__thiscall*)(void*, float)>(studioRender, STUDIO_ALPHA_MODULATION)(studioRender, rgba[3] / 255.f);
		if (chamsMaterial) {
			overrideMaterial(studioRender, chamsMaterial, 0, -1);
		}
	}

	step = _("SuppressEngineLighting");
	suppress(modelRender, true);
	step = _("CMDL colour");
	if (mdlColor == -1) {
		mdlColor = FindMdlColor();
	}
	const Matrix3x4_t root = YawMatrix(YAW_FACING_CAMERA + yaw);

	if (glow[3] != 0 && material[1] != nullptr && mdlColor >= 0) {
		step = _("glow");
		const auto flat = [&](const unsigned char c[4], const Matrix3x4_t& at) {
			std::memcpy(&At<std::uint8_t>(model, mdlColor), c, 4);
			TintMaterial(material[1], c);
			model->Draw(at);
		};
		overrideMaterial(studioRender, material[1], 0, -1);
		constexpr float RING_UNITS[3]{ 0.75f, 0.5f, 0.25f };
		constexpr float RING_ALPHA[3]{ 0.15f, 0.35f, 0.7f };
		constexpr float DIAGONAL = 0.7071f;
		constexpr float DIRECTIONS[8][2]{ { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { DIAGONAL, DIAGONAL }, { DIAGONAL, -DIAGONAL },
			{ -DIAGONAL, DIAGONAL }, { -DIAGONAL, -DIAGONAL } };
		for (int ring = 0; ring < 3; ++ring) {
			const unsigned char c[4]{ glow[0], glow[1], glow[2], static_cast<unsigned char>(glow[3] * RING_ALPHA[ring]) };
			for (const auto& d : DIRECTIONS) {
				Matrix3x4_t shifted = root;
				shifted.m[1][3] += d[0] * RING_UNITS[ring];
				shifted.m[2][3] += d[1] * RING_UNITS[ring];
				flat(c, shifted);
			}
		}
		if (EspStyles::GlowStyle() != 4) {
			const unsigned char fill[4]{ BACKGROUND, BACKGROUND, BACKGROUND, 255 };
			flat(fill, root);
		}
		overrideMaterial(studioRender, chamsMaterial, 0, -1);
		TintMaterial(material[1], OWN_WHITE);
	}

	if (mdlColor >= 0) {
		std::memcpy(&At<std::uint8_t>(model, mdlColor), tinted ? rgba : OWN_WHITE, 4);
	}
	if (tinted) {
		TintMaterial(chamsMaterial, rgba);
	}
	step = _("CMergedMDL::Draw");
	model->Draw(root);
	if (tinted) {
		TintMaterial(chamsMaterial, OWN_WHITE);
	}
	if (glow[3] != 0 && material[1] != nullptr && mdlColor >= 0 && EspStyles::GlowStyle() == 4) {
		step = _("full bloom");
		std::memcpy(&At<std::uint8_t>(model, mdlColor), glow, 4);
		TintMaterial(material[1], glow);
		overrideMaterial(studioRender, material[1], 0, -1);
		model->Draw(root);
		overrideMaterial(studioRender, chamsMaterial, 0, -1);
		TintMaterial(material[1], OWN_WHITE);
	}
	step = _("SuppressEngineLighting off");
	suppress(modelRender, false);

	step = _("reset override / modulation");
	if (chamsMaterial) {
		overrideMaterial(studioRender, nullptr, 0, -1);
	}
	const float one[3]{ 1.f, 1.f, 1.f };
	Virtual<void(__thiscall*)(void*, const float*)>(studioRender, STUDIO_COLOR_MODULATION)(studioRender, one);
	Virtual<void(__thiscall*)(void*, float)>(studioRender, STUDIO_ALPHA_MODULATION)(studioRender, 1.f);
	step = _("IVRenderView SetBlend / SetColorModulation");
	renderView->SetBlend(1.f);
	renderView->SetColorModulation(one);
	step = _("PopView");
	renderView->PopView(context, frustum);
	step = _("PopRenderTargetAndViewport / EndRender");
	Virtual<void(__thiscall*)(void*, void*)>(context, CTX_BIND_CUBEMAP)(context, nullptr);
	Virtual<void(__thiscall*)(void*)>(context, CTX_POP_RT_VIEWPORT)(context);
	Virtual<void(__thiscall*)(void*)>(context, CTX_END_RENDER)(context);
	renderStage = 0;
	Virtual<int(__thiscall*)(void*)>(context, CTX_RELEASE)(context);
}

bool PlayerPreview::RenderCleanup(void*) noexcept {
	void* context = renderContext;
	const int stage = renderStage;
	renderStage = 0;
	if (stage < 1 || context == nullptr)
		return true;
	Virtual<void(__thiscall*)(void*, void*, int, int)>(studioRender, STUDIO_FORCED_MATERIAL_OVERRIDE)(studioRender, nullptr, 0, -1);
	Virtual<void(__thiscall*)(void*, bool)>(modelRender, MODEL_RENDER_SUPPRESS_LIGHTING)(modelRender, false);
	if (stage >= 3) {
		renderView->PopView(context, renderFrustum);
	}
	if (stage >= 2) {
		Virtual<void(__thiscall*)(void*)>(context, CTX_POP_RT_VIEWPORT)(context);
	}
	Virtual<void(__thiscall*)(void*)>(context, CTX_END_RENDER)(context);
	Virtual<int(__thiscall*)(void*)>(context, CTX_RELEASE)(context);
	return true;
}

bool PlayerPreview::Guarded(bool (*body)(void*), void* arguments) noexcept {
	__try {
		return body(arguments);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

bool PlayerPreview::PrepareBody(void*) noexcept {
	return Prepare();
}

bool PlayerPreview::RenderBody(void* p) noexcept {
	const auto& a = *static_cast<RenderArguments_t*>(p);
	Render(a.at, a.yaw, a.chams, a.rgba, a.materialIndex, a.glow);
	return true;
}

void PlayerPreview::Paint() noexcept {
	Request_t asked;
	{
		std::lock_guard lock(swapLock);
		asked = request;
		paintThread = GetCurrentThreadId();
	}
	if (asked.texture < 0 || std::chrono::steady_clock::now() > asked.until) {
		std::lock_guard lock(swapLock);
		settled = 0;
		lastDrawn = false;
		return;
	}

	void* menu = *reinterpret_cast<void* const*>(MENU_POINTER_ADDRESS);
	const float alpha = menu ? std::clamp(At<float>(menu, MENU_ALPHA), 0.f, 1.f) : 0.f;
	Rect_t at{};
	if (menu != nullptr) {
		const int* pos = &At<int>(menu, MENU_POS);
		const int* size = &At<int>(menu, MENU_SIZE);
		const float scale = std::min({ MAX_SUPERSAMPLE, static_cast<float>(size[0] - 2 * SOURCE_MARGIN) / asked.width,
			static_cast<float>(size[1] - 2 * SOURCE_MARGIN) / asked.height });
		if (scale >= 1.f) {
			const int w = static_cast<int>(asked.width * scale), h = static_cast<int>(asked.height * scale);
			at = { pos[0] + size[0] - SOURCE_MARGIN - w, pos[1] + SOURCE_MARGIN, w, h };
		}
	}
	bool drawn = false;
	const auto crashed = [](const char* when) {
		std::snprintf(crashStatus, sizeof(crashStatus), _("crashed in %s: %s (preview off)"), when, step);
		status = crashStatus;
	};
	if (*crashStatus) {
		status = crashStatus;
	} else if (alpha <= 0.f) {
		status = _("menu closed");
	} else if (alpha < 0.999f) {
		status = _("menu fading");
	} else if (at.w == 0) {
		status = _("menu too small to hide the model");
	} else if (!HookFlush()) {
		status = _("flush hook failed");
	} else if (Ready()) {
		status = _("");
		if (!Guarded(&PrepareBody, nullptr)) {
			if (*status == '\0') {
				crashed(_("setup"));
			}
		} else {
			asked.arguments.at = at;
			if (!Guarded(&RenderBody, &asked.arguments)) {
				crashed(_("render"));
				Guarded(&RenderCleanup, nullptr);
			}
			drawn = *status == '\0';
		}
	}
	std::lock_guard lock(swapLock);
	swapTexture = asked.texture;
	const bool same = at.x == source.x && at.y == source.y && at.w == source.w && at.h == source.h;
	settled = drawn && same ? settled + 1 : 0;
	source = at;
	lastDrawn = drawn;
}

void __fastcall PlayerPreview::PaintTraverseHook(void* self, void*, unsigned panel, bool forceRepaint, bool allowForce) {
	originalPaintTraverse(self, panel, forceRepaint, allowForce);
	if (focusOverlay == 0) {
		const char* name = Virtual<const char*(__thiscall*)(void*, unsigned)>(self, PANEL_GET_NAME)(self, panel);
		if (name != nullptr && std::strcmp(name, _("FocusOverlayPanel")) == 0) {
			focusOverlay = panel;
		}
	}
	if (panel == focusOverlay) {
		Paint();
	}
}

bool PlayerPreview::HookPaint() noexcept {
	if (originalPaintTraverse != nullptr)
		return true;
	void* vguiPanel = Interface(_("vgui2.dll"), _("VGUI_Panel009"));
	if (vguiPanel == nullptr)
		return false;
	void** slot = *static_cast<void***>(vguiPanel) + PANEL_PAINT_TRAVERSE;
	DWORD oldProtection{};
	if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &oldProtection))
		return false;
	originalPaintTraverse = reinterpret_cast<PaintTraverseFn>(*slot);
	*slot = reinterpret_cast<void*>(&PaintTraverseHook);
	DWORD ignored{};
	VirtualProtect(slot, sizeof(void*), oldProtection, &ignored);
	return true;
}

void PlayerPreview::Capture(void* textures) noexcept {
	auto* backend = At<std::uint8_t*>(textures, 4);
	if (backend == nullptr || swapTexture < 0) {
		std::snprintf(flushStatus, sizeof(flushStatus), _("flush: no texture id yet"));
		return;
	}
	void* device = At<void*>(backend, BACKEND_DEVICE);
	auto* first = At<std::uint8_t*>(backend, BACKEND_TEXTURES_BEGIN);
	auto* last = At<std::uint8_t*>(backend, BACKEND_TEXTURES_END);
	const std::size_t entries = first ? static_cast<std::size_t>(last - first) / TEXTURE_ENTRY_SIZE : 0;
	if (device == nullptr || static_cast<std::size_t>(swapTexture) >= entries) {
		std::snprintf(
			flushStatus, sizeof(flushStatus), _("flush: texture %d OUT OF RANGE (%u)"), swapTexture, static_cast<unsigned>(entries));
		return;
	}
	std::uint8_t* entry = first + swapTexture * TEXTURE_ENTRY_SIZE;
	const int w = At<int>(entry, ENTRY_WIDTH), h = At<int>(entry, ENTRY_HEIGHT);
	if (w != request.width || h != request.height) {
		std::snprintf(
			flushStatus, sizeof(flushStatus), _("flush: texture %d is %dx%d, not %dx%d"), swapTexture, w, h, request.width, request.height);
		return;
	}
	if (At<std::uint8_t>(entry, ENTRY_DIRTY) || ownTexture == nullptr || At<void*>(entry, ENTRY_TEXTURE) != ownTexture) {
		void* texture = nullptr;
		if (Virtual<long(__stdcall*)(void*, unsigned, unsigned, unsigned, unsigned long, int, int, void**, void*)>(
				device, D3D_CREATE_TEXTURE)(device, w, h, 1, USAGE_RENDERTARGET, D3DFMT_X8R8G8B8, D3DPOOL_DEFAULT, &texture, nullptr) < 0 ||
			texture == nullptr) {
			std::snprintf(flushStatus, sizeof(flushStatus), _("flush: CreateTexture failed"));
			return;
		}
		Release(At<void*>(entry, ENTRY_TEXTURE));
		At<void*>(entry, ENTRY_TEXTURE) = texture;
		At<std::uint8_t>(entry, ENTRY_DIRTY) = 0;
		ownTexture = texture;
	}
	if (settled < SETTLE_FRAMES) {
		std::snprintf(flushStatus, sizeof(flushStatus), _("flush: settling"));
		return;
	}

	void* backBuffer = nullptr;
	void* target = nullptr;
	if (Virtual<long(__stdcall*)(void*, unsigned long, void**)>(device, D3D_GET_RENDER_TARGET)(device, 0, &backBuffer) >= 0 &&
		Virtual<long(__stdcall*)(void*, unsigned, void**)>(ownTexture, TEX_GET_SURFACE_LEVEL)(ownTexture, 0, &target) >= 0) {
		SurfaceDesc_t desc{};
		const RECT from{ source.x, source.y, source.x + source.w, source.y + source.h };
		const bool inside = Virtual<long(__stdcall*)(void*, SurfaceDesc_t*)>(backBuffer, SURF_GET_DESC)(backBuffer, &desc) >= 0 &&
			from.left >= 0 && from.top >= 0 && from.right <= static_cast<long>(desc.width) && from.bottom <= static_cast<long>(desc.height);
		if (inside) {
			Virtual<long(__stdcall*)(void*, void*, const RECT*, void*, const RECT*, int)>(device, D3D_STRETCH_RECT)(
				device, backBuffer, &from, target, nullptr, D3DTEXF_LINEAR);
		}
		std::snprintf(flushStatus, sizeof(flushStatus), inside ? _("flush: copied") : _("flush: source off screen"));
	}
	Release(target);
	Release(backBuffer);
}

void __fastcall PlayerPreview::FlushHook(void* textures, void*) {
	{
		std::lock_guard lock(swapLock);
		Capture(textures);
	}
	originalFlush(textures);
}

bool PlayerPreview::HookFlush() noexcept {
	if (originalFlush != nullptr)
		return true;
	auto** slot = reinterpret_cast<void**>(FLUSH_SLOT_ADDRESS);
	DWORD oldProtection{};
	if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &oldProtection))
		return false;
	originalFlush = reinterpret_cast<FlushFn>(*slot);
	*slot = reinterpret_cast<void*>(&FlushHook);
	DWORD ignored{};
	VirtualProtect(slot, sizeof(void*), oldProtection, &ignored);
	return true;
}

bool PlayerPreview::ReadNumber(void* luaState, int index, double& out) noexcept {
	using TypeFn = int(__cdecl*)(void*, int);
	if (reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS)(luaState, index) != LUA_TYPE_NUMBER)
		return false;
	const auto base = *reinterpret_cast<const double* const*>(static_cast<std::uint8_t*>(luaState) + 0x10);
	out = base[index - 1];
	return std::isfinite(out);
}

int __cdecl PlayerPreview::NativePlayerPreview(void* luaState) noexcept {
	double texture = -1, yaw = 0, chams = 0, materialIndex = 0, color[4]{ 255, 255, 255, 255 };
	if (!ReadNumber(luaState, 1, texture) || texture < 0)
		return 0;
	ReadNumber(luaState, 2, yaw);
	ReadNumber(luaState, 3, chams);
	for (int i = 0; i < 4; ++i) {
		ReadNumber(luaState, 4 + i, color[i]);
	}
	ReadNumber(luaState, 8, materialIndex);
	double width = DEFAULT_WIDTH, height = DEFAULT_HEIGHT;
	ReadNumber(luaState, 9, width);
	ReadNumber(luaState, 10, height);
	double glow[4]{ 0, 0, 0, 0 };
	for (int i = 0; i < 4; ++i) {
		ReadNumber(luaState, 11 + i, glow[i]);
	}
	width = std::clamp(width, 16.0, 1024.0);
	height = std::clamp(height, 16.0, 1024.0);

	void* menu = *reinterpret_cast<void* const*>(MENU_POINTER_ADDRESS);
	const float alpha = menu ? std::clamp(At<float>(menu, MENU_ALPHA), 0.f, 1.f) : 0.f;
	{
		std::lock_guard lock(swapLock);
		request.texture = static_cast<int>(texture);
		request.width = static_cast<int>(width);
		request.height = static_cast<int>(height);
		request.arguments = { {}, static_cast<float>(yaw), static_cast<int>(chams), {}, static_cast<int>(materialIndex) };
		for (int i = 0; i < 4; ++i) {
			request.arguments.rgba[i] = static_cast<unsigned char>(std::clamp(color[i], 0.0, 255.0));
		}
		for (int i = 0; i < 4; ++i) {
			request.arguments.glow[i] = static_cast<unsigned char>(std::clamp(glow[i], 0.0, 255.0));
		}
		request.until = std::chrono::steady_clock::now() + REQUEST_TIMEOUT;
		luaThread = GetCurrentThreadId();
	}
	if (!HookPaint()) {
		status = _("PaintTraverse hook failed");
	}

	char text[192];
	bool drawn = false;
	{
		std::lock_guard lock(swapLock);
		drawn = lastDrawn;
		std::snprintf(text, sizeof(text), _("%s%s%s | lua %s paint thread"), status, *status ? _(" | ") : _(""),
			*flushStatus ? flushStatus : _("flush: not run yet"),
			paintThread == 0               ? _("?")
				: luaThread == paintThread ? _("on")
										   : _("NOT on"));
	}
	PushNumber(luaState, drawn ? 1 : 0);
	reinterpret_cast<void(__cdecl*)(void*, const char*)>(LUA_PUSH_STRING_ADDRESS)(luaState, text);
	PushNumber(luaState, alpha);
	return 3;
}

int __cdecl PlayerPreview::NativePlayerPreviewSize(void* luaState) noexcept {
	PushNumber(luaState, DEFAULT_WIDTH);
	PushNumber(luaState, DEFAULT_HEIGHT);
	return 2;
}

bool PlayerPreview::HiddenRect(int out[4]) noexcept {
	std::lock_guard lock(swapLock);
	if (std::chrono::steady_clock::now() > request.until || source.w == 0)
		return false;
	out[0] = source.x;
	out[1] = source.y;
	out[2] = source.w;
	out[3] = source.h;
	return true;
}
