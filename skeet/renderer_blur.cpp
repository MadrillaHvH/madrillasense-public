#include "renderer_blur.hpp"
#include "lua_loadstring_guard.hpp"
#include "config_scripts.hpp"
#include "config_files.hpp"
#include "security_patches.hpp"
#include "menu_anim.hpp"

void __fastcall RendererBlur::QueueBlur(void* context, void*, int x, int y, int w, int h) noexcept {
	const auto begin = At<std::uintptr_t>(context, CONTEXT_RECTS_BEGIN);
	const auto end = At<std::uintptr_t>(context, CONTEXT_RECTS_END);
	if ((end - begin) / sizeof(Rect_t) >= MAX_QUEUED)
		return;
	QUEUE_BLUR(context, x, y, w, h);
}

void __fastcall RendererBlur::PaintUi(void* renderer, void* frame) noexcept {
	LuaGuard::KeepStateAlive();
	ConfigScripts::RefreshScriptListOnChange();
	ConfigFiles::Tick();
	PAINT_UI(renderer, frame);
	auto* const context = *reinterpret_cast<void**>(BLUR_CONTEXT_ADDRESS);
	if (context == nullptr)
		return;
	auto*& begin = At<Rect_t*>(context, CONTEXT_RECTS_BEGIN);
	auto*& end = At<Rect_t*>(context, CONTEXT_RECTS_END);
	{
		std::scoped_lock lock(rectsMutex);
		try {
			latestRects.assign(begin, end);
		} catch (...) {
			latestRects.clear();
		}
		latestGlass.swap(pendingGlass);
	}
	pendingGlass.clear();
	end = begin;
}

void RendererBlur::Log(const char* message) noexcept {
	char path[MAX_PATH]{};
	if (!GetTempPathA(MAX_PATH, path) || std::strlen(path) + 32 >= MAX_PATH)
		return;
	std::strcat(path, _("madrillasense_glass.log"));
	if (FILE* file = std::fopen(path, _("a"))) {
		std::fputs(message, file);
		std::fputc('\n', file);
		std::fclose(file);
	}
}

IDirect3DPixelShader9* RendererBlur::Compile(IDirect3DDevice9* device, const char* source) noexcept {
	const HMODULE compiler = LoadLibraryA(_("d3dcompiler_47.dll"));
	const auto compile = compiler ? reinterpret_cast<D3DCompileFn>(GetProcAddress(compiler, _("D3DCompile"))) : nullptr;
	if (compile == nullptr) {
		Log(_("d3dcompiler_47.dll / D3DCompile not found"));
		return nullptr;
	}
	for (const char* profile : { _("ps_2_0"), _("ps_2_b"), _("ps_2_a") }) {
		ID3DBlob* code = nullptr;
		ID3DBlob* errors = nullptr;
		IDirect3DPixelShader9* shader = nullptr;
		HRESULT hr = compile(source, std::strlen(source), nullptr, nullptr, nullptr, _("main"), profile, 0, 0, &code, &errors);
		if (SUCCEEDED(hr)) {
			hr = device->CreatePixelShader(static_cast<const DWORD*>(code->GetBufferPointer()), &shader);
		}
		if (code != nullptr) {
			code->Release();
		}
		if (errors != nullptr) {
			Log(profile);
			Log(static_cast<const char*>(errors->GetBufferPointer()));
			errors->Release();
		}
		if (shader != nullptr)
			return shader;
		char line[64];
		std::snprintf(line, sizeof(line), _("%s failed: hr 0x%08lX"), profile, static_cast<unsigned long>(hr));
		Log(line);
	}
	return nullptr;
}

IDirect3DPixelShader9* RendererBlur::BlurShader(IDirect3DDevice9* device) noexcept {
	if (blurShaderDevice == device && (blurShader != nullptr || blurShaderFailed))
		return blurShader;
	if (blurShader != nullptr) {
		blurShader->Release();
	}
	if (glassShader != nullptr) {
		glassShader->Release();
	}
	blurShaderDevice = device;
	blurShader = Compile(device, BLUR_SHADER_SOURCE);
	glassShader = blurShader ? Compile(device, GLASS_SHADER_SOURCE) : nullptr;
	glassState = glassShader ? 1 : -1;
	blurShaderFailed = blurShader == nullptr;
	return blurShader;
}

void RendererBlur::DrawQuad(
	IDirect3DDevice9* device, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1) noexcept {
	const Vertex_t quad[4]{
		{ x0 - 0.5f, y0 - 0.5f, 0.f, 1.f, u0, v0 },
		{ x1 - 0.5f, y0 - 0.5f, 0.f, 1.f, u1, v0 },
		{ x0 - 0.5f, y1 - 0.5f, 0.f, 1.f, u0, v1 },
		{ x1 - 0.5f, y1 - 0.5f, 0.f, 1.f, u1, v1 },
	};
	device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(Vertex_t));
}

void RendererBlur::SetStates(IDirect3DDevice9* device) noexcept {
	device->SetVertexShader(nullptr);
	device->SetFVF(VERTEX_FORMAT);
	device->SetRenderState(D3DRS_ZENABLE, FALSE);
	device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
	device->SetRenderState(D3DRS_STENCILENABLE, FALSE);
	device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
	device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
	device->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
	device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
	device->SetRenderState(D3DRS_FOGENABLE, FALSE);
	device->SetRenderState(D3DRS_LIGHTING, FALSE);
	device->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
	device->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
	device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
	device->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
	device->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
	device->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
	device->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
	device->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, FALSE);
	device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
	device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
	device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
	device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
	device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
	device->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
}

void RendererBlur::BlurPass(IDirect3DDevice9* device, IDirect3DPixelShader9* shader, IDirect3DTexture9* source, IDirect3DTexture9* target,
	int width, int height, bool horizontal) noexcept {
	IDirect3DSurface9* surface = nullptr;
	if (FAILED(target->GetSurfaceLevel(0, &surface)))
		return;
	device->SetRenderTarget(0, surface);
	surface->Release();
	const float step[4]{ horizontal ? 1.f / width : 0.f, horizontal ? 0.f : 1.f / height, 0.f, 0.f };
	device->SetPixelShader(shader);
	device->SetPixelShaderConstantF(0, step, 1);
	device->SetTexture(0, source);
	DrawQuad(device, 0.f, 0.f, static_cast<float>(width), static_cast<float>(height), 0.f, 0.f, 1.f, 1.f);
}

void RendererBlur::DrawBlur(IDirect3DDevice9* device, const std::vector<Rect_t>& rects, const std::vector<Glass_t>& glass) noexcept {
	IDirect3DSurface9* backBuffer = nullptr;
	if (FAILED(device->GetRenderTarget(0, &backBuffer)))
		return;
	D3DSURFACE_DESC desc{};
	backBuffer->GetDesc(&desc);
	const int width = std::max(1, static_cast<int>(desc.Width) / DOWNSCALE);
	const int height = std::max(1, static_cast<int>(desc.Height) / DOWNSCALE);

	IDirect3DStateBlock9* state = nullptr;
	IDirect3DTexture9* blurred = nullptr;
	IDirect3DTexture9* scratch = nullptr;
	IDirect3DSurface9* blurredSurface = nullptr;
	const bool beganScene = SUCCEEDED(device->BeginScene());

	if (SUCCEEDED(device->CreateStateBlock(D3DSBT_ALL, &state)) &&
		SUCCEEDED(device->CreateTexture(width, height, 1, D3DUSAGE_RENDERTARGET, desc.Format, D3DPOOL_DEFAULT, &blurred, nullptr)) &&
		SUCCEEDED(device->CreateTexture(width, height, 1, D3DUSAGE_RENDERTARGET, desc.Format, D3DPOOL_DEFAULT, &scratch, nullptr)) &&
		SUCCEEDED(blurred->GetSurfaceLevel(0, &blurredSurface)) &&
		SUCCEEDED(device->StretchRect(backBuffer, nullptr, blurredSurface, nullptr, D3DTEXF_LINEAR))) {
		SetStates(device);
		if (IDirect3DPixelShader9* const shader = BlurShader(device)) {
			for (int i = 0; i < BLUR_ITERATIONS; ++i) {
				BlurPass(device, shader, blurred, scratch, width, height, true);
				BlurPass(device, shader, scratch, blurred, width, height, false);
			}
		}

		device->SetRenderTarget(0, backBuffer);
		device->SetPixelShader(nullptr);
		device->SetTexture(0, blurred);
		device->SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE);
		const float screenW = static_cast<float>(desc.Width);
		const float screenH = static_cast<float>(desc.Height);
		for (const Rect_t& rect : rects) {
			if (rect.w <= 0 || rect.h <= 0)
				continue;
			const float x0 = rect.x, y0 = rect.y;
			const float x1 = x0 + rect.w, y1 = y0 + rect.h;
			DrawQuad(device, x0, y0, x1, y1, x0 / screenW, y0 / screenH, x1 / screenW, y1 / screenH);
		}

		if (glassShader != nullptr && !glass.empty()) {
			device->SetPixelShader(glassShader);
			device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
			device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
			device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
			const float screen[4]{ screenW, screenH, 1.f / screenW, 1.f / screenH };
			device->SetPixelShaderConstantF(2, screen, 1);
			for (const Glass_t& g : glass) {
				const float rect[4]{ g.x, g.y, g.w, g.h };
				const float params[4]{ g.radius, g.rim, g.refraction, g.band };
				const float tint[4]{ g.r, g.g, g.b, g.tint };
				device->SetPixelShaderConstantF(0, rect, 1);
				device->SetPixelShaderConstantF(1, params, 1);
				device->SetPixelShaderConstantF(3, tint, 1);
				const float x0 = g.x - 1, y0 = g.y - 1, x1 = g.x + g.w + 1, y1 = g.y + g.h + 1;
				DrawQuad(device, x0, y0, x1, y1, x0 / screenW, y0 / screenH, x1 / screenW, y1 / screenH);
			}
		}
	}

	device->SetRenderTarget(0, backBuffer);
	if (state != nullptr) {
		state->Apply();
		state->Release();
	}
	if (beganScene) {
		device->EndScene();
	}
	if (blurredSurface != nullptr) {
		blurredSurface->Release();
	}
	if (scratch != nullptr) {
		scratch->Release();
	}
	if (blurred != nullptr) {
		blurred->Release();
	}
	backBuffer->Release();
}

void RendererBlur::Disc(std::vector<ColorVertex_t>& v, float x, float y, float r, D3DCOLOR center, D3DCOLOR edge, int sides) {
	for (int i = 0; i < sides; ++i) {
		const float a0 = i * 6.2831853f / sides, a1 = (i + 1) * 6.2831853f / sides;
		Tri(v, x, y, x + std::cos(a0) * r, y + std::sin(a0) * r, x + std::cos(a1) * r, y + std::sin(a1) * r, center, edge, edge);
	}
}

void RendererBlur::MenuDecorations(std::vector<ColorVertex_t>& v, float x, float y, float w, float t) {
	const D3DCOLOR snow = D3DCOLOR_ARGB(255, 242, 248, 255), shade = D3DCOLOR_ARGB(255, 205, 220, 240);
	constexpr D3DCOLOR BULBS[]{ D3DCOLOR_ARGB(255, 235, 40, 50), D3DCOLOR_ARGB(255, 60, 210, 90), D3DCOLOR_ARGB(255, 255, 200, 50),
		D3DCOLOR_ARGB(255, 70, 140, 255) };
	const float hook = 70.f, sag = 9.f, wireY = y + 4.f;
	auto wire = [&](float px) {
		const float f = std::fmod(px - x, hook) / hook;
		return wireY + std::sin(f * 3.1415926f) * sag;
	};
	for (float px = x; px < x + w; px += 4.f) {
		const float nx = std::min(px + 4.f, x + w);
		const float y0 = wire(px), y1 = wire(nx - 0.01f);
		Tri(v, px, y0, nx, y1, nx, y1 + 1.2f, D3DCOLOR_ARGB(255, 30, 70, 35), D3DCOLOR_ARGB(255, 30, 70, 35),
			D3DCOLOR_ARGB(255, 30, 70, 35));
		Tri(v, px, y0, nx, y1 + 1.2f, px, y0 + 1.2f, D3DCOLOR_ARGB(255, 30, 70, 35), D3DCOLOR_ARGB(255, 30, 70, 35),
			D3DCOLOR_ARGB(255, 30, 70, 35));
	}
	int n = 0;
	for (float px = x + 14.f; px < x + w - 6.f; px += 23.f, ++n) {
		const D3DCOLOR c = BULBS[n % 4];
		const float on = 0.45f + 0.55f * (0.5f + 0.5f * std::sin(t * 2.6f + (n % 4) * 1.57f));
		const int r = static_cast<int>(((c >> 16) & 0xFF) * on), g = static_cast<int>(((c >> 8) & 0xFF) * on),
				  b = static_cast<int>((c & 0xFF) * on);
		const float by = wire(px) + 5.f;
		Quad(v, px - 1.5f, by - 5.f, px + 1.5f, by - 2.5f, D3DCOLOR_ARGB(255, 60, 60, 60));
		Disc(v, px, by + 1.f, 11.f, D3DCOLOR_ARGB(static_cast<int>(90 * on), r, g, b), D3DCOLOR_ARGB(0, r, g, b));
		Disc(v, px, by, 3.f, D3DCOLOR_ARGB(255, std::min(r + 60, 255), std::min(g + 60, 255), std::min(b + 60, 255)),
			D3DCOLOR_ARGB(255, r, g, b), 10);
		Disc(v, px, by + 2.f, 2.6f, D3DCOLOR_ARGB(255, r, g, b), D3DCOLOR_ARGB(255, r, g, b), 10);
	}
	for (int i = 0; i * 11.f < w; ++i) {
		if (Hash(i + 500) < 0.45f)
			continue;
		const float ix = x + 6.f + i * 11.f + Hash(i + 900) * 4.f;
		if (ix > x + w - 4.f)
			break;
		const float len = 5.f + Hash(i + 700) * 13.f, half = 2.f + Hash(i + 800) * 1.5f;
		Tri(v, ix - half, y + 1.f, ix + half, y + 1.f, ix, y + 1.f + len, D3DCOLOR_ARGB(235, 225, 240, 255),
			D3DCOLOR_ARGB(235, 225, 240, 255), D3DCOLOR_ARGB(120, 170, 210, 255));
	}
	Quad(v, x - 5.f, y - 5.f, x + w + 5.f, y + 2.f, snow);
	Quad(v, x - 5.f, y + 1.f, x + w + 5.f, y + 3.f, shade);
	for (int i = 0; i * 14.f < w + 10.f; ++i) {
		const float cx = x - 3.f + i * 14.f + Hash(i) * 6.f;
		if (cx > x + w + 3.f)
			break;
		const float r = 6.f + Hash(i + 100) * 6.f;
		Disc(v, cx, y - 4.f, r, snow, snow, 14);
	}
	Disc(v, x - 4.f, y - 1.f, 5.f, snow, snow);
	Disc(v, x + w + 4.f, y - 1.f, 5.f, snow, snow);
}

void RendererBlur::DrawSnow(IDirect3DDevice9* device) noexcept {
	const int want = snowCount.load();
	LARGE_INTEGER now{}, frequency{};
	QueryPerformanceCounter(&now);
	QueryPerformanceFrequency(&frequency);
	const float dt = snowLast.QuadPart ? std::min(static_cast<float>(now.QuadPart - snowLast.QuadPart) / frequency.QuadPart, 0.1f) : 0.f;
	snowLast = now;
	const int decoW = menuW.load();
	if (want <= 0) {
		flakes.clear();
	}
	if (want <= 0 && decoW <= 0)
		return;

	IDirect3DSurface9* backBuffer = nullptr;
	if (FAILED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &backBuffer)) || backBuffer == nullptr) {
		snowResult = -1;
		return;
	}
	D3DSURFACE_DESC desc{};
	backBuffer->GetDesc(&desc);
	const float w = static_cast<float>(desc.Width), h = static_cast<float>(desc.Height);
	const float t = static_cast<float>(static_cast<double>(now.QuadPart) / frequency.QuadPart);

	constexpr int SIDES = 8;
	std::vector<ColorVertex_t> vertices;
	try {
		if (decoW > 0) {
			MenuDecorations(vertices, static_cast<float>(menuX.load()), static_cast<float>(menuY.load()), static_cast<float>(decoW), t);
		}
		while (flakes.size() < static_cast<std::size_t>(std::max(want, 0))) {
			flakes.push_back(NewFlake(w, h, true));
		}
		flakes.resize(std::max(want, 0));
		vertices.reserve(flakes.size() * SIDES * 3);
		for (Flake_t& f : flakes) {
			f.y += f.speed * dt;
			if (f.y > h + 5 || f.x > w) {
				f = NewFlake(w, h, false);
			}
			const float x = f.x + std::sin(t * 0.8f + f.phase) * f.sway;
			const D3DCOLOR center = D3DCOLOR_ARGB(static_cast<int>(110 + f.size * 50), 255, 255, 255);
			const D3DCOLOR edge = D3DCOLOR_ARGB(0, 255, 255, 255);
			for (int i = 0; i < SIDES; ++i) {
				const float a0 = i * 6.2831853f / SIDES, a1 = (i + 1) * 6.2831853f / SIDES;
				vertices.push_back({ x, f.y, 0.f, 1.f, center });
				vertices.push_back({ x + std::cos(a0) * f.size * 1.4f, f.y + std::sin(a0) * f.size * 1.4f, 0.f, 1.f, edge });
				vertices.push_back({ x + std::cos(a1) * f.size * 1.4f, f.y + std::sin(a1) * f.size * 1.4f, 0.f, 1.f, edge });
			}
		}
	} catch (...) {
		backBuffer->Release();
		return;
	}

	IDirect3DStateBlock9* state = nullptr;
	if (FAILED(device->CreateStateBlock(D3DSBT_ALL, &state))) {
		backBuffer->Release();
		snowResult = -2;
		return;
	}
	const bool beganScene = SUCCEEDED(device->BeginScene());
	SetStates(device);
	device->SetRenderTarget(0, backBuffer);
	const D3DVIEWPORT9 viewport{ 0, 0, desc.Width, desc.Height, 0.f, 1.f };
	device->SetViewport(&viewport);
	device->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
	device->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
	device->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
	device->SetPixelShader(nullptr);
	device->SetTexture(0, nullptr);
	device->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
	device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
	device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
	device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
	device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
	device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
	device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
	device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	device->SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE);
	if (!vertices.empty()) {
		snowResult =
			device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, static_cast<UINT>(vertices.size() / 3), vertices.data(), sizeof(ColorVertex_t));
	}
	snowVertices = static_cast<int>(vertices.size());
	++snowFrames;
	state->Apply();
	state->Release();
	if (beganScene) {
		device->EndScene();
	}
	backBuffer->Release();
}

void __cdecl RendererBlur::ReplayOverlay() noexcept {
	SecurityPatches::ApplyLate();
	{
		std::scoped_lock lock(rectsMutex);
		drawnRects = latestRects;
		drawnGlass = latestGlass;
	}
	static bool scanned = false;
	if (deviceSlot == nullptr && !scanned && GetModuleHandleA(_("shaderapidx9.dll"))) {
		scanned = true;
		deviceSlot = FindDeviceSlot();
	}
	IDirect3DDevice9* device = deviceSlot ? *deviceSlot : nullptr;
	if (device == nullptr) {
		device = static_cast<IDirect3DDevice9*>(MenuAnim::Device());
	}
	if (device != nullptr && (!drawnRects.empty() || !drawnGlass.empty())) {
		DrawBlur(device, drawnRects, drawnGlass);
	}
	REPLAY_OVERLAY();
	if (device != nullptr) {
		DrawSnow(device);
	}
}

bool RendererBlur::WriteCode(std::uintptr_t address, const std::uint8_t* bytes, std::size_t size) noexcept {
	auto* target = reinterpret_cast<std::uint8_t*>(address);
	DWORD oldProtection{};
	if (!VirtualProtect(target, size, PAGE_EXECUTE_READWRITE, &oldProtection))
		return false;
	std::memcpy(target, bytes, size);
	DWORD ignored{};
	VirtualProtect(target, size, oldProtection, &ignored);
	FlushInstructionCache(GetCurrentProcess(), target, size);
	return true;
}

bool RendererBlur::WriteCall(CallPatch_t& patch, const void* destination) noexcept {
	std::array<std::uint8_t, CALL_SIZE> call{ 0xE8 };
	const auto relative = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(destination) - (patch.address + CALL_SIZE));
	std::memcpy(call.data() + 1, &relative, sizeof(relative));
	std::memcpy(patch.original.data(), reinterpret_cast<const void*>(patch.address), CALL_SIZE);
	return WriteCode(patch.address, call.data(), CALL_SIZE);
}

IDirect3DDevice9** RendererBlur::FindDeviceSlot() noexcept {
	const HMODULE module = GetModuleHandleA(_("shaderapidx9.dll"));
	if (module == nullptr)
		return nullptr;
	std::uint8_t* const code = PatternScan(module, DEVICE_SIGNATURE);
	return code ? *reinterpret_cast<IDirect3DDevice9***>(code + 1) : nullptr;
}

double RendererBlur::Number(void* luaState, int index, double fallback) noexcept {
	if (reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS)(luaState, index) != LUA_TYPE_NUMBER)
		return fallback;
	const double value = (*reinterpret_cast<const double* const*>(static_cast<std::uint8_t*>(luaState) + 0x10))[index - 1];
	return std::isfinite(value) ? value : fallback;
}

HFONT RendererBlur::FontFor(const std::wstring& face, int height, int weight) noexcept {
	for (const FontKey_t& key : fonts) {
		if (key.height == height && key.weight == weight && key.face == face) {
			return key.font;
		}
	}
	HFONT font = CreateFontW(-height, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
		ANTIALIASED_QUALITY, DEFAULT_PITCH, face.c_str());
	if (font == nullptr)
		return nullptr;
	try {
		fonts.push_back({ face, height, weight, font });
	} catch (...) {
	}
	return font;
}

int __cdecl RendererBlur::NativeGlass(void* luaState) noexcept {
	Glass_t g{};
	g.x = static_cast<float>(Number(luaState, 1, 0));
	g.y = static_cast<float>(Number(luaState, 2, 0));
	g.w = static_cast<float>(Number(luaState, 3, 0));
	g.h = static_cast<float>(Number(luaState, 4, 0));
	g.radius = static_cast<float>(std::clamp(Number(luaState, 5, 8), 0.0, std::min<double>(g.w, g.h) / 2));
	g.r = static_cast<float>(Number(luaState, 6, 20) / 255);
	g.g = static_cast<float>(Number(luaState, 7, 24) / 255);
	g.b = static_cast<float>(Number(luaState, 8, 32) / 255);
	g.tint = static_cast<float>(std::clamp(Number(luaState, 9, 140) / 255, 0.0, 1.0));
	g.rim = static_cast<float>(std::clamp(Number(luaState, 10, 0.12), 0.0, 1.0));
	g.refraction = static_cast<float>(std::clamp(Number(luaState, 11, 10), 0.0, 64.0));
	g.band = static_cast<float>(std::clamp(Number(luaState, 12, 12), 1.0, 64.0));
	const bool ok = IsInstalled() && glassState.load() != -1 && g.w > 0 && g.h > 0 && pendingGlass.size() < MAX_GLASS;
	if (ok) {
		try {
			pendingGlass.push_back(g);
		} catch (...) {
		}
	}
	reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS)(luaState, ok ? 1 : 0);
	reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS)(luaState, ok ? 0 : !IsInstalled() ? 1 : glassState.load() == -1 ? 2 : 3);
	return 2;
}

int __cdecl RendererBlur::NativeSnow(void* luaState) noexcept {
	snowCount = static_cast<int>(std::clamp(Number(luaState, 1, 0), 0.0, 2000.0));
	menuX = static_cast<int>(std::clamp(Number(luaState, 2, 0), -10000.0, 10000.0));
	menuY = static_cast<int>(std::clamp(Number(luaState, 3, 0), -10000.0, 10000.0));
	menuW = static_cast<int>(std::clamp(Number(luaState, 4, 0), 0.0, 10000.0));
	const auto push = reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS);
	push(luaState, IsInstalled() ? 1 : 0);
	push(luaState, snowFrames.load());
	push(luaState, snowVertices.load());
	push(luaState, static_cast<double>(snowResult.load()));
	return 4;
}

int __cdecl RendererBlur::NativeCursor(void* luaState) noexcept {
	POINT point{};
	static HWND window = nullptr;
	if (window == nullptr || !IsWindow(window)) {
		window = FindWindowA(_("Valve001"), nullptr);
	}
	if (!GetCursorPos(&point) || (window != nullptr && !ScreenToClient(window, &point)))
		return 0;
	const auto push = reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS);
	push(luaState, point.x);
	push(luaState, point.y);
	return 2;
}

int __cdecl RendererBlur::NativeProcAddress(void* luaState) noexcept {
	std::size_t size = 0;
	const char* moduleName = reinterpret_cast<ToLStringFn>(LUA_TO_LSTRING_ADDRESS)(luaState, 1, &size);
	const char* procName = reinterpret_cast<ToLStringFn>(LUA_TO_LSTRING_ADDRESS)(luaState, 2, &size);
	if (moduleName == nullptr || procName == nullptr)
		return 0;
	const HMODULE module = GetModuleHandleA(moduleName);
	const FARPROC proc = module ? GetProcAddress(module, procName) : nullptr;
	if (proc == nullptr)
		return 0;
	reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS)(luaState, static_cast<double>(reinterpret_cast<std::uintptr_t>(proc)));
	return 1;
}

int __cdecl RendererBlur::NativeGlyph(void* luaState) noexcept {
	std::size_t faceSize = 0;
	const char* faceUtf8 = reinterpret_cast<ToLStringFn>(LUA_TO_LSTRING_ADDRESS)(luaState, 1, &faceSize);
	if (faceUtf8 == nullptr || faceSize == 0 || faceSize > 64)
		return 0;
	const int height = static_cast<int>(std::clamp(Number(luaState, 2, 13), 6.0, 96.0));
	const int weight = static_cast<int>(std::clamp(Number(luaState, 3, 400), 100.0, 900.0));
	const auto codePoint = static_cast<std::uint32_t>(Number(luaState, 4, 0));
	if (codePoint == 0 || codePoint > 0x10FFFF)
		return 0;

	wchar_t face[65]{};
	if (MultiByteToWideChar(CP_UTF8, 0, faceUtf8, static_cast<int>(faceSize), face, 64) <= 0)
		return 0;
	wchar_t text[2]{};
	int length = 1;
	if (codePoint > 0xFFFF) {
		text[0] = static_cast<wchar_t>(0xD800 + ((codePoint - 0x10000) >> 10));
		text[1] = static_cast<wchar_t>(0xDC00 + ((codePoint - 0x10000) & 0x3FF));
		length = 2;
	} else {
		text[0] = static_cast<wchar_t>(codePoint);
	}

	constexpr int SS = 3;
	std::scoped_lock lock(fontsMutex);
	HFONT font = FontFor(face, height * SS, weight);
	if (font == nullptr)
		return 0;
	HDC dc = CreateCompatibleDC(nullptr);
	if (dc == nullptr)
		return 0;
	HGDIOBJ oldFont = SelectObject(dc, font);
	TEXTMETRICW metrics{};
	GetTextMetricsW(dc, &metrics);
	SIZE size{};
	GetTextExtentPoint32W(dc, text, length, &size);
	const int pad = height / 4 + 1;
	const int w = std::max<int>(1, (size.cx + SS - 1) / SS + pad * 2), h = std::max<int>(1, (metrics.tmHeight + SS - 1) / SS);
	const int bw = w * SS, bh = h * SS;

	BITMAPINFO info{};
	info.bmiHeader.biSize = sizeof(info.bmiHeader);
	info.bmiHeader.biWidth = bw;
	info.bmiHeader.biHeight = -bh;
	info.bmiHeader.biPlanes = 1;
	info.bmiHeader.biBitCount = 32;
	info.bmiHeader.biCompression = BI_RGB;
	void* bits = nullptr;
	HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
	int results = 0;
	if (bitmap != nullptr && bits != nullptr) {
		HGDIOBJ oldBitmap = SelectObject(dc, bitmap);
		std::memset(bits, 0, static_cast<std::size_t>(bw) * bh * 4);
		SetBkMode(dc, TRANSPARENT);
		SetTextColor(dc, RGB(255, 255, 255));
		TextOutW(dc, pad * SS, 0, text, length);
		GdiFlush();
		try {
			std::string rgba(static_cast<std::size_t>(w) * h * 4, '\xFF');
			const auto* source = static_cast<const std::uint8_t*>(bits);
			for (int y = 0; y < h; ++y) {
				for (int x = 0; x < w; ++x) {
					int sum = 0;
					for (int sy = 0; sy < SS; ++sy) {
						for (int sx = 0; sx < SS; ++sx) {
							const std::uint8_t* p = source + ((y * SS + sy) * bw + x * SS + sx) * 4;
							sum += std::max({ p[0], p[1], p[2] });
						}
					}
					const double c = std::pow(sum / (255.0 * SS * SS), 0.8);
					rgba[(static_cast<std::size_t>(y) * w + x) * 4 + 3] = static_cast<char>(static_cast<int>(c * 255 + 0.5));
				}
			}
			reinterpret_cast<PushLStringFn>(LUA_PUSH_LSTRING_ADDRESS)(luaState, rgba.data(), rgba.size());
			const auto push = reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS);
			push(luaState, w);
			push(luaState, h);
			push(luaState, static_cast<double>(size.cx) / SS);
			push(luaState, pad);
			results = 5;
		} catch (...) {
		}
		SelectObject(dc, oldBitmap);
	}
	if (bitmap != nullptr) {
		DeleteObject(bitmap);
	}
	SelectObject(dc, oldFont);
	DeleteDC(dc);
	return results;
}

bool RendererBlur::Install() noexcept {
	std::scoped_lock lock(patchState.mutex);
	if (patchState.installed)
		return true;
	if (!HasBytes(BLUR_CALL_ADDRESS - BLUR_CALL_OFFSET, BLUR_CALL_SITE) ||
		!HasBytes(PAINT_UI_CALL_ADDRESS - PAINT_UI_CALL_OFFSET, PAINT_UI_CALL_SITE) ||
		!HasBytes(REPLAY_OVERLAY_CALL_ADDRESS - REPLAY_OVERLAY_CALL_OFFSET, REPLAY_OVERLAY_CALL_SITE))
		return false;
	deviceSlot = FindDeviceSlot();

	if (!WriteCall(patchState.blurCall, reinterpret_cast<const void*>(&QueueBlur)))
		return false;
	if (!WriteCall(patchState.paintUiCall, reinterpret_cast<const void*>(&PaintUi))) {
		RestoreCall(patchState.blurCall);
		return false;
	}
	if (!WriteCall(patchState.replayOverlayCall, reinterpret_cast<const void*>(&ReplayOverlay))) {
		RestoreCall(patchState.paintUiCall);
		RestoreCall(patchState.blurCall);
		return false;
	}
	patchState.installed = true;
	return true;
}

void RendererBlur::Remove() noexcept {
	std::scoped_lock lock(patchState.mutex);
	if (!patchState.installed)
		return;
	RestoreCall(patchState.replayOverlayCall);
	RestoreCall(patchState.paintUiCall);
	RestoreCall(patchState.blurCall);
	patchState.installed = false;
}

bool RendererBlur::IsInstalled() noexcept {
	std::scoped_lock lock(patchState.mutex);
	return patchState.installed;
}
