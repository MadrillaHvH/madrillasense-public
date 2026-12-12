#include "menu_anim.hpp"
#include "ui_tabs.hpp"
#include "player_preview.hpp"

void MenuAnim::DrawAnimations(void* menu, IRenderer* renderer) noexcept {
	if (menu == nullptr || renderer == nullptr || !(At<std::uint32_t>(menu, MENU_STATUS) & 1u))
		return;

	auto** tabs = At<void**>(menu, MENU_TABS_BEGIN);
	auto** tabsEnd = At<void**>(menu, MENU_TABS_END);
	const auto count = tabsEnd - tabs;
	const int current = At<int>(menu, MENU_CURRENT_TAB);
	if (tabs == nullptr || count <= 0 || count > 64 || current < 0 || current >= count)
		return;
	void* tab = tabs[current];
	void* first = tabs[0];
	if (tab == nullptr || first == nullptr)
		return;

	const auto now = std::chrono::steady_clock::now();
	const float dt = lastFrame == decltype(lastFrame){} ? 0.f : std::min(0.1f, std::chrono::duration<float>(now - lastFrame).count());
	lastFrame = now;

	const Vec2_t pos = At<Vec2_t>(menu, MENU_POS);
	const Vec2_t size = At<Vec2_t>(menu, MENU_SIZE);
	const Vec2_t tpos = At<Vec2_t>(tab, TAB_POS);
	const Vec2_t tsize = At<Vec2_t>(tab, TAB_SIZE);

	const float targetY = static_cast<float>(tpos.y);
	if (barY < 0.f) {
		barY = targetY;
	}
	if (current != lastTab) {
		barFrom = barY;
		lastTab = current;
	}
	Approach(barY, targetY, BAR_SPEED, dt);
	const float distance = std::abs(targetY - barFrom);
	const float content = distance < 1.f ? 1.f : 1.f - std::abs(targetY - barY) / distance;

	const Vec2_t frame = At<Vec2_t>(first, TAB_POS);
	const int left = pos.x + tpos.x + tsize.x;
	const int top = pos.y + frame.y;
	const int right = pos.x + size.x - frame.x;
	const int bottom = pos.y + size.y - frame.x;

	if (DIVINITY_TAB_EFFECTS && content < 1.f && right > left && bottom > top) {
		const float cover = 1.f - content;
		const int texture = At<int>(menu, MENU_BACKGROUND);
		if (texture > 0) {
			renderer->Texture(texture, left, top, static_cast<int>(WithAlpha(0xFFFFFFFFu, cover)), 0, 0, right - left, bottom - top,
				TEXTURE_FLAG_REPEAT, 1.f);
		} else {
			renderer->Rect(left, top, right - left, bottom - top, static_cast<int>(WithAlpha(FALLBACK_BACKGROUND, cover)));
		}
	}

	if constexpr (DIVINITY_TAB_EFFECTS) {
		const auto accent = *reinterpret_cast<const std::uint32_t*>(ACCENT_COLOR_ADDRESS);
		renderer->Rect(pos.x + tpos.x, pos.y + static_cast<int>(barY), BAR_WIDTH, tsize.y, static_cast<int>(WithAlpha(accent, 1.f)));
	}

	if constexpr (DEBUG_RECTS) {
		renderer->Rect(left, top, right - left, 1, static_cast<int>(0xFF0000FFu));
		renderer->Rect(left, bottom - 1, right - left, 1, static_cast<int>(0xFF0000FFu));
		renderer->Rect(left, top, 1, bottom - top, static_cast<int>(0xFF0000FFu));
		renderer->Rect(right - 1, top, 1, bottom - top, static_cast<int>(0xFF0000FFu));
		renderer->Rect(pos.x + tpos.x, pos.y + tpos.y, tsize.x, 1, static_cast<int>(0xFF00FF00u));
	}
}

bool MenuAnim::FindPreview(void* menu, Rect4_t& out, bool skinsShown) noexcept {
	if (!(At<float>(menu, MENU_ALPHA) > 0.f))
		return false;
	void* child = UiTabs::PreviewContainer();
	void* skins = At<void*>(menu, 0xC4);
	if (child == nullptr || skins == nullptr || !At<std::uint8_t>(child, OBJECT_VISIBLE) || !skinsShown)
		return false;
	const Vec2_t mpos = At<Vec2_t>(menu, MENU_POS);
	const Vec2_t cpos = At<Vec2_t>(child, OBJECT_POS);
	const Vec2_t csize = At<Vec2_t>(child, OBJECT_SIZE);
	out = { mpos.x + cpos.x + PREVIEW_INSET_X, mpos.y + cpos.y + PREVIEW_INSET_TOP, csize.x - 2 * PREVIEW_INSET_X,
		csize.y - PREVIEW_INSET_TOP - PREVIEW_INSET_BOTTOM - PREVIEW_CAPTION_HEIGHT };
	return out.w >= PREVIEW_MIN_SIZE && out.h >= PREVIEW_MIN_SIZE;
}

MenuAnim::Rect4_t MenuAnim::PlaceSource(void* menu, const Rect4_t& model) noexcept {
	const Vec2_t mpos = At<Vec2_t>(menu, MENU_POS);
	const Vec2_t msize = At<Vec2_t>(menu, MENU_SIZE);
	const int w = model.w * PREVIEW_SUPERSAMPLE, h = model.h * PREVIEW_SUPERSAMPLE;
	const int left = mpos.x + PREVIEW_HIDE_MARGIN, top = mpos.y + PREVIEW_HIDE_MARGIN;
	const int right = mpos.x + msize.x - PREVIEW_HIDE_MARGIN - w, bottom = mpos.y + msize.y - PREVIEW_HIDE_MARGIN - h;

	int screenW = 0, screenH = 0;
	if (const HWND window = GetForegroundWindow()) {
		RECT client{};
		if (GetClientRect(window, &client)) {
			screenW = client.right;
			screenH = client.bottom;
		}
	}
	const auto clearOfCentre = [&](const Rect4_t& r) {
		if (screenW <= 0)
			return true;
		const int cx = screenW / 2, cy = screenH / 2;
		return r.x + r.w < cx - CROSSHAIR_MARGIN || r.x > cx + CROSSHAIR_MARGIN || r.y + r.h < cy - CROSSHAIR_MARGIN ||
			r.y > cy + CROSSHAIR_MARGIN;
	};

	int player[4]{};
	const bool hasPlayer = PlayerPreview::HiddenRect(player);
	const auto clearOfPlayer = [&](const Rect4_t& r) {
		return !hasPlayer || r.x + r.w <= player[0] || r.x >= player[0] + player[2] || r.y + r.h <= player[1] ||
			r.y >= player[1] + player[3];
	};

	if (right >= left && bottom >= top) {
		for (const Rect4_t corner :
			{ Rect4_t{ left, top, w, h }, Rect4_t{ right, top, w, h }, Rect4_t{ left, bottom, w, h }, Rect4_t{ right, bottom, w, h } }) {
			if (clearOfCentre(corner) && clearOfPlayer(corner)) {
				return corner;
			}
		}
	}
	return model;
}

void MenuAnim::DrawCaption(IRenderer* renderer, const Rect4_t& model) noexcept {
	if (captionWeapon.empty())
		return;
	const std::wstring parts[3] = { captionWeapon + _(L"  "), _(L"\u2022"), _(L"  ") + captionSkin };
	int size[3][2]{};
	int total = 0;
	for (int i = 0; i < 3; ++i) {
		renderer->MeasureText(size[i], parts[i].c_str(), parts[i].size(), CAPTION_FLAGS);
		total += size[i][0];
	}
	const auto accent = *reinterpret_cast<const std::uint32_t*>(ACCENT_COLOR_ADDRESS) | 0xFF000000u;
	int x = model.x + (model.w - total) / 2;
	const int y = model.y + model.h + (PREVIEW_CAPTION_HEIGHT - size[0][1]) / 2;
	for (int i = 0; i < 3; ++i) {
		renderer->Text(CAPTION_FLAGS, x, y, static_cast<int>(i == 1 ? accent : CAPTION_COLOR), 0, parts[i].c_str(), parts[i].size());
		x += size[i][0];
	}
}

void MenuAnim::DrawPreview(void* menu, IRenderer* renderer, bool skinsShown, int yOffset) noexcept {
	Rect4_t rect{};
	const bool visible = FindPreview(menu, rect, skinsShown);
	std::lock_guard lock(previewLock);
	previewValid = visible;
	if (!visible) {
		settledFrames = 0;
		return;
	}
	preview = rect;
	menuSteady = At<float>(menu, MENU_ALPHA) >= 0.999f;
	const Rect4_t placed = PlaceSource(menu, rect);
	const bool same = placed.x == source.x && placed.y == source.y && placed.w == source.w && placed.h == source.h;
	settledFrames = same && menuSteady && PreviewWanted() ? settledFrames + 1 : 0;
	source = placed;
	if (!PreviewWanted())
		return;

	if (previewTexture < 0 || textureW != rect.w || textureH != rect.h) {
		std::vector<unsigned char> black(static_cast<std::size_t>(rect.w) * rect.h * 4, 0);
		if (previewTexture < 0) {
			previewTexture = renderer->AddTexture(black.data(), rect.w, rect.h, black.size(), 0, 0);
		} else {
			void* textures = reinterpret_cast<std::uint8_t*>(renderer) + 4;
			Virtual<UpdateTextureFn>(textures, SLOT_UPDATE_TEXTURE)(textures, previewTexture, rect.w, rect.h, black.data(), black.size());
		}
		textureW = rect.w;
		textureH = rect.h;
		if (previewTexture < 0)
			return;
	}
	rect.y += yOffset;
	renderer->Texture(previewTexture, rect.x, rect.y, -1, 0, 0, rect.w, rect.h, 0, 1.f);
	DrawCaption(renderer, rect);
}

void MenuAnim::CapturePreview(void* textures) noexcept {
	std::lock_guard lock(previewLock);
	if (!previewValid || previewTexture < 0 || !PreviewWanted())
		return;
	auto* backend = At<std::uint8_t*>(textures, 4);
	if (backend == nullptr)
		return;
	void* device = At<void*>(backend, BACKEND_DEVICE);
	auto* first = At<std::uint8_t*>(backend, BACKEND_TEXTURES_BEGIN);
	auto* last = At<std::uint8_t*>(backend, BACKEND_TEXTURES_END);
	if (device == nullptr || first == nullptr ||
		static_cast<std::size_t>(previewTexture) >= static_cast<std::size_t>(last - first) / TEXTURE_ENTRY_SIZE)
		return;
	std::uint8_t* entry = first + previewTexture * TEXTURE_ENTRY_SIZE;
	const int w = At<int>(entry, ENTRY_WIDTH), h = At<int>(entry, ENTRY_HEIGHT);
	if (w != preview.w || h != preview.h)
		return;

	if (At<std::uint8_t>(entry, ENTRY_DIRTY) || ownTexture == nullptr || At<void*>(entry, ENTRY_TEXTURE) != ownTexture) {
		void* texture = nullptr;
		if (Virtual<CreateTextureFn>(device, D3D_CREATE_TEXTURE)(
				device, w, h, 1, USAGE_RENDERTARGET, D3DFMT_X8R8G8B8, D3DPOOL_DEFAULT, &texture, nullptr) < 0 ||
			texture == nullptr)
			return;
		Release(At<void*>(entry, ENTRY_TEXTURE));
		At<void*>(entry, ENTRY_TEXTURE) = texture;
		At<std::uint8_t>(entry, ENTRY_DIRTY) = 0;
		ownTexture = texture;
	}

	void* backBuffer = nullptr;
	void* target = nullptr;
	if (Virtual<GetRenderTargetFn>(device, D3D_GET_RENDER_TARGET)(device, 0, &backBuffer) >= 0 &&
		Virtual<GetSurfaceLevelFn>(ownTexture, TEX_GET_SURFACE_LEVEL)(ownTexture, 0, &target) >= 0) {
		SurfaceDesc_t desc{};
		const RECT from{ source.x, source.y, source.x + source.w, source.y + source.h };
		if (Virtual<GetDescFn>(backBuffer, SURF_GET_DESC)(backBuffer, &desc) >= 0 && menuSteady && settledFrames >= PREVIEW_SETTLE_FRAMES &&
			from.left >= 0 && from.top >= 0 && from.right <= static_cast<long>(desc.width) &&
			from.bottom <= static_cast<long>(desc.height)) {
			Virtual<StretchRectFn>(device, D3D_STRETCH_RECT)(
				device, backBuffer, &from, target, nullptr, source.w == w ? D3DTEXF_NONE : D3DTEXF_LINEAR);
		}
	}
	Release(target);
	Release(backBuffer);
}

void __fastcall MenuAnim::FlushHook(void* textures, void*) {
	if (auto* backend = At<std::uint8_t*>(textures, 4)) {
		skeetDevice = At<void*>(backend, BACKEND_DEVICE);
	}
	CapturePreview(textures);
	originalFlush(textures);
}

MenuAnim::Rect4_t MenuAnim::Intersect(const Rect4_t& a, const Rect4_t& b) noexcept {
	const int x1 = std::max(a.x, b.x), y1 = std::max(a.y, b.y);
	const int x2 = std::min(a.x + a.w, b.x + b.w), y2 = std::min(a.y + a.h, b.y + b.h);
	if (x2 <= x1 || y2 <= y1)
		return { -16, -16, 1, 1 };
	return { x1, y1, x2 - x1, y2 - y1 };
}

void __fastcall MenuAnim::SetBoundsHook(void* self, const int* bounds) {
	if (!clipping)
		return originalSetBounds(self, bounds);
	const Rect4_t r = Intersect(*reinterpret_cast<const Rect4_t*>(bounds), clip);
	originalSetBounds(self, &r.x);
}

void __fastcall MenuAnim::ResetBoundsHook(void* self, bool reset) {
	if (clipping && !reset)
		return originalSetBounds(self, &clip.x);
	originalResetBounds(self, reset);
}

bool MenuAnim::PatchBounds() noexcept {
	auto** vtable = reinterpret_cast<void**>(RENDERER_VTABLE);
	getBounds = reinterpret_cast<GetBoundsFn>(vtable[SLOT_GET_BOUNDS]);
	boundsPresent = reinterpret_cast<BoundsPresentFn>(vtable[SLOT_BOUNDS_PRESENT]);
	DWORD oldProtection{};
	if (!VirtualProtect(vtable + SLOT_SET_BOUNDS, 3 * sizeof(void*), PAGE_READWRITE, &oldProtection))
		return false;
	originalSetBounds = reinterpret_cast<SetBoundsFn>(vtable[SLOT_SET_BOUNDS]);
	originalResetBounds = reinterpret_cast<ResetBoundsFn>(vtable[SLOT_RESET_BOUNDS]);
	vtable[SLOT_SET_BOUNDS] = reinterpret_cast<void*>(&SetBoundsHook);
	vtable[SLOT_RESET_BOUNDS] = reinterpret_cast<void*>(&ResetBoundsHook);
	DWORD ignored{};
	VirtualProtect(vtable + SLOT_SET_BOUNDS, 3 * sizeof(void*), oldProtection, &ignored);
	return true;
}

void* MenuAnim::TabByIndex(void* menu, int index) noexcept {
	auto** tabs = At<void**>(menu, MENU_TABS_BEGIN);
	auto** end = At<void**>(menu, MENU_TABS_END);
	if (tabs == nullptr || end - tabs <= 0 || end - tabs > 64)
		return nullptr;
	for (auto** tab = tabs; tab != end; ++tab) {
		if (*tab != nullptr && At<int>(*tab, TAB_INDEX_FIELD) == index) {
			return *tab;
		}
	}
	return nullptr;
}

bool MenuAnim::ContentRect(void* menu, void* tab, Rect4_t& out) noexcept {
	void* first = TabByIndex(menu, 0);
	if (first == nullptr) {
		first = *At<void**>(menu, MENU_TABS_BEGIN);
	}
	if (first == nullptr)
		return false;
	const Vec2_t pos = At<Vec2_t>(menu, MENU_POS), size = At<Vec2_t>(menu, MENU_SIZE);
	const Vec2_t tpos = At<Vec2_t>(tab, TAB_POS), tsize = At<Vec2_t>(tab, TAB_SIZE), frame = At<Vec2_t>(first, TAB_POS);
	out = { pos.x + tpos.x + tsize.x, pos.y + frame.y, 0, 0 };
	out.w = pos.x + size.x - frame.x - out.x;
	out.h = pos.y + size.y - frame.x - out.y;
	return out.w > 0 && out.h > 0;
}

bool MenuAnim::UpdateSlide(void* menu, void* current, Slide_t& out) noexcept {
	const auto now = std::chrono::steady_clock::now();
	if (current != shownTab) {
		if (shownTab != nullptr && current != nullptr) {
			slideDown = At<int>(shownTab, TAB_INDEX_FIELD) < At<int>(current, TAB_INDEX_FIELD);
			slideFrom = shownTab;
			slideStart = now;
		}
		shownTab = current;
	}
	if (slideFrom == nullptr || current == nullptr)
		return false;
	const float t = std::chrono::duration<float>(now - slideStart).count();
	if (t >= SLIDE_DURATION) {
		slideFrom = nullptr;
		return false;
	}

	Rect4_t area{};
	if (!ContentRect(menu, current, area))
		return false;
	const float eased = 1.f - std::pow(2.f, -10.f * (t / SLIDE_DURATION));
	const float direction = slideDown ? 1.f : -1.f;
	out.from = slideFrom;
	out.to = current;
	out.fromY = -eased * area.h * direction;
	out.toY = (1.f - eased) * area.h * direction;
	const float fade = std::min(1.f, t / SLIDE_FADE_DURATION);
	const float sineIn = 1.f - std::cos(fade * 1.5707963f);
	out.toAlpha = sineIn;
	out.fromAlpha = 1.f - sineIn;
	clip = area;
	return true;
}

void MenuAnim::DrawTabChildren(void* tab, IRenderer* renderer, Vec2_t origin) noexcept {
	auto** first = At<void**>(tab, TAB_CHILDREN_BEGIN);
	auto** last = At<void**>(tab, TAB_CHILDREN_END);
	if (first == nullptr || last - first <= 0 || last - first > 64)
		return;
	for (auto** child = last; child != first;) {
		--child;
		if (*child != nullptr && At<std::uint8_t>(*child, OBJECT_VISIBLE)) {
			(*reinterpret_cast<ChildRenderFn**>(*child))[4](*child, renderer, &origin);
		}
	}
}

void MenuAnim::SetChildrenVisible(void* tab, std::vector<std::uint8_t>* saved, bool restore) noexcept {
	auto** first = At<void**>(tab, TAB_CHILDREN_BEGIN);
	auto** last = At<void**>(tab, TAB_CHILDREN_END);
	if (first == nullptr || last - first <= 0 || last - first > 64)
		return;
	std::size_t i = 0;
	for (auto** child = first; child != last; ++child, ++i) {
		if (*child == nullptr) {
			if (!restore) {
				saved->push_back(0);
			}
			continue;
		}
		auto& flag = At<std::uint8_t>(*child, OBJECT_VISIBLE);
		if (restore) {
			if (i < saved->size()) {
				flag = (*saved)[i];
			}
		} else {
			saved->push_back(flag);
			flag = 0;
		}
	}
}

void __fastcall MenuAnim::RenderHook(void* menu, void*, IRenderer* renderer) {
	if (menu == nullptr || renderer == nullptr)
		return originalRender(menu, renderer);
	void* current = TabByIndex(menu, At<int>(menu, MENU_CURRENT_TAB));
	void* skins = At<void*>(menu, MENU_SKINS_TAB);
	const float menuFade = std::clamp(At<float>(menu, MENU_ALPHA), 0.f, 1.f);

	Slide_t slide{};
	const bool sliding = originalSetBounds != nullptr && menuFade > 0.f && UpdateSlide(menu, current, slide);
	frameSlide = sliding ? slide : Slide_t{};
	if (!sliding) {
		originalRender(menu, renderer);
		DrawPreview(menu, renderer, current != nullptr && current == skins, 0);
		DrawAnimations(menu, renderer);
		if (overlay) {
			overlay(menu, renderer);
		}
		return;
	}

	std::vector<std::uint8_t> saved;
	SetChildrenVisible(slide.to, &saved, false);
	originalRender(menu, renderer);
	SetChildrenVisible(slide.to, &saved, true);

	const Vec2_t origin = At<Vec2_t>(menu, MENU_POS);
	const bool hadBounds = boundsPresent(renderer);
	Rect4_t previous{};
	if (hadBounds) {
		int scratch[4]{};
		std::memcpy(&previous, getBounds(renderer, scratch), sizeof(previous));
	} else {
		originalResetBounds(renderer, true);
	}
	originalSetBounds(renderer, &clip.x);
	clipping = true;

	const int fromY = static_cast<int>(slide.fromY), toY = static_cast<int>(slide.toY);
	renderer->SetAlpha(menuFade * slide.fromAlpha);
	DrawTabChildren(slide.from, renderer, { origin.x, origin.y + fromY });
	if (slide.from == skins) {
		DrawPreview(menu, renderer, true, fromY);
	}
	renderer->SetAlpha(menuFade * slide.toAlpha);
	DrawTabChildren(slide.to, renderer, { origin.x, origin.y + toY });
	if (slide.to == skins) {
		DrawPreview(menu, renderer, true, toY);
	}
	renderer->SetAlpha(menuFade);

	clipping = false;
	if (hadBounds) {
		originalSetBounds(renderer, &previous.x);
	} else {
		originalResetBounds(renderer, false);
	}
	DrawAnimations(menu, renderer);
	if (overlay) {
		overlay(menu, renderer);
	}
}

void MenuAnim::WriteJump(std::uint8_t* source, const void* destination) noexcept {
	source[0] = 0xE9;
	*reinterpret_cast<std::uint32_t*>(source + 1) =
		static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(destination) - reinterpret_cast<std::uintptr_t>(source + 5));
}

int __cdecl MenuAnim::NativePreviewRect(void* luaState) noexcept {
	using TypeFn = int(__cdecl*)(void*, int);
	using ToLStringFn = const char*(__cdecl*)(void*, int, std::size_t*);
	auto readText = [luaState](int index) {
		std::wstring out;
		if (reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS)(luaState, index) != 4)
			return out;
		std::size_t length = 0;
		const char* text = reinterpret_cast<ToLStringFn>(LUA_TO_LSTRING_ADDRESS)(luaState, index, &length);
		if (text == nullptr || length == 0 || length > 256)
			return out;
		const int wide = MultiByteToWideChar(CP_UTF8, 0, text, static_cast<int>(length), nullptr, 0);
		out.resize(wide > 0 ? wide : 0);
		if (wide > 0) {
			MultiByteToWideChar(CP_UTF8, 0, text, static_cast<int>(length), out.data(), wide);
		}
		return out;
	};
	std::wstring weapon = readText(1), skin = readText(2);
	Rect4_t rect{};
	{
		std::lock_guard lock(previewLock);
		captionWeapon = std::move(weapon);
		captionSkin = std::move(skin);
		previewWantedUntil = std::chrono::steady_clock::now() + PREVIEW_REQUEST_TIMEOUT;
		if (!previewValid || !menuSteady || originalFlush == nullptr)
			return 0;
		rect = source;
	}
	const auto pushNumber = reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS);
	pushNumber(luaState, rect.x);
	pushNumber(luaState, rect.y);
	pushNumber(luaState, rect.w);
	pushNumber(luaState, rect.h);
	return 4;
}

void MenuAnim::SetOverlay(OverlayFn fn) noexcept {
	overlay = fn;
}

bool MenuAnim::TabSlide(void* tab, int& yOffset, float& alpha, int clipRect[4]) noexcept {
	yOffset = 0;
	alpha = 1.f;
	if (tab == nullptr || (tab != frameSlide.from && tab != frameSlide.to))
		return false;
	const bool incoming = tab == frameSlide.to;
	yOffset = static_cast<int>(incoming ? frameSlide.toY : frameSlide.fromY);
	alpha = incoming ? frameSlide.toAlpha : frameSlide.fromAlpha;
	std::memcpy(clipRect, &clip.x, sizeof(int) * 4);
	return true;
}

void* MenuAnim::Device() noexcept {
	return skeetDevice.load();
}

bool MenuAnim::Install() noexcept {
	constexpr std::size_t N = MENU_RENDER_PROLOGUE.size();
	auto* target = reinterpret_cast<std::uint8_t*>(MENU_RENDER_ADDRESS);
	if (originalRender != nullptr)
		return true;
	PatchBounds();
	auto** flushSlot = reinterpret_cast<void**>(FLUSH_SLOT_ADDRESS);
	if (*flushSlot == reinterpret_cast<void*>(FLUSH_FUNCTION)) {
		DWORD oldSlot{};
		if (VirtualProtect(flushSlot, sizeof(void*), PAGE_READWRITE, &oldSlot)) {
			originalFlush = reinterpret_cast<FlushFn>(*flushSlot);
			*flushSlot = reinterpret_cast<void*>(&FlushHook);
			DWORD ignored{};
			VirtualProtect(flushSlot, sizeof(void*), oldSlot, &ignored);
		}
	}
	if (std::memcmp(target, MENU_RENDER_PROLOGUE.data(), N) != 0)
		return false;

	auto* trampoline = static_cast<std::uint8_t*>(VirtualAlloc(nullptr, N + 5, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
	if (trampoline == nullptr)
		return false;
	std::memcpy(trampoline, target, N);
	WriteJump(trampoline + N, target + N);

	DWORD oldProtection{};
	if (!VirtualProtect(target, N, PAGE_EXECUTE_READWRITE, &oldProtection)) {
		VirtualFree(trampoline, 0, MEM_RELEASE);
		return false;
	}
	originalRender = reinterpret_cast<RenderFn>(trampoline);
	WriteJump(target, reinterpret_cast<const void*>(&RenderHook));
	std::memset(target + 5, 0x90, N - 5);
	DWORD ignored{};
	VirtualProtect(target, N, oldProtection, &ignored);
	FlushInstructionCache(GetCurrentProcess(), target, N);
	return true;
}
