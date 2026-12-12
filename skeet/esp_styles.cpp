#include "esp_styles.hpp"

int EspStyles::Setting(SLOT s) noexcept {
	return static_cast<int>(settings[s]);
}

std::uint32_t __fastcall EspStyles::FilterFlags(void* player) noexcept {
	return reinterpret_cast<std::uint32_t(__fastcall*)(void*)>(FLAGS_MASK_FUNCTION)(player) & flagMask;
}

void EspStyles::Rect(void* r, int x, int y, int w, int h, std::uint32_t color) noexcept {
	if (w <= 0 || h <= 0)
		return;
	using Fn = void(__thiscall*)(void*, int, int, int, int, std::uint32_t);
	(*reinterpret_cast<Fn**>(r))[0x10 / 4](r, x, y, w, h, color);
}

void EspStyles::Outline(void* r, int x, int y, int w, int h, std::uint32_t color) noexcept {
	using Fn = void(__fastcall*)(void*, int, int, int, int, int, std::uint32_t);
	(*reinterpret_cast<Fn**>(r))[0xA4 / 4](r, 1, x, y, w, h, color);
}

void EspStyles::Line(void* r, int x1, int y1, int x2, int y2, std::uint32_t color) noexcept {
	using Fn = void(__thiscall*)(void*, int, int, int, int, std::uint32_t);
	(*reinterpret_cast<Fn**>(r))[0x20 / 4](r, x1, y1, x2, y2, color);
}

std::uint32_t EspStyles::Abgr(int r, int g, int b, int a) noexcept {
	auto c = [](int v) {
		return static_cast<std::uint32_t>(std::clamp(v, 0, 255));
	};
	return c(a) << 24 | c(b) << 16 | c(g) << 8 | c(r);
}

std::uint32_t EspStyles::Lerp(std::uint32_t a, std::uint32_t b, float t) noexcept {
	std::uint32_t out = 0;
	for (int shift = 0; shift < 32; shift += 8) {
		const float x = static_cast<float>(a >> shift & 0xFF), y = static_cast<float>(b >> shift & 0xFF);
		out |= static_cast<std::uint32_t>(x + (y - x) * t + 0.5f) << shift;
	}
	return out;
}

bool __cdecl EspStyles::DrawBox(const std::uint8_t* frame) noexcept {
	const bool corner = Setting(BOX_TYPE) == 1, filled = Setting(FILL) != 0, outlined = Setting(OUTLINE) != 0;
	if (Setting(ENABLED) == 0 || (!corner && !filled && outlined))
		return false;
	void* r = RendererOf(frame);
	const auto [x, y, w, h] = BoxOf(frame);
	const auto* esp = *reinterpret_cast<const std::uint8_t* const*>(frame + FRAME_ESP);
	const auto color = *reinterpret_cast<const std::uint32_t*>(esp + ESP_BOX_COLOR);
	constexpr std::uint32_t SHADOW = 0x8C000000u;

	if (filled) {
		const float opacity = std::clamp(settings[FILL_OPACITY], 1.0f, 100.0f) / 100.0f;
		const auto c1 = Abgr(Setting(FILL_R), Setting(FILL_G), Setting(FILL_B), static_cast<int>(settings[FILL_A] * opacity));
		const auto c2 = Abgr(Setting(FILL2_R), Setting(FILL2_G), Setting(FILL2_B), static_cast<int>(settings[FILL2_A] * opacity));
		if (w < 3 || h < 3) {
		} else if (Setting(FILL_GRADIENT) == 0) {
			Rect(r, x + 1, y + 1, w - 2, h - 2, (color & 0xFFFFFFu) | static_cast<std::uint32_t>((color >> 24) * opacity) << 24);
		} else {
			for (int row = 1; row < h - 1; ++row) {
				Rect(r, x + 1, y + row, w - 2, 1, Lerp(c1, c2, static_cast<float>(row - 1) / (h - 3 > 0 ? h - 3 : 1)));
			}
		}
	}
	if (!corner) {
		if (outlined) {
			Outline(r, x - 1, y - 1, w + 2, h + 2, SHADOW);
		}
		Outline(r, x, y, w, h, color);
		if (outlined) {
			Outline(r, x + 1, y + 1, w - 2, h - 2, SHADOW);
		}
		return true;
	}
	const int share = std::clamp(Setting(CORNER_LENGTH), 10, 50);
	int lw = share * w / 100, lh = share * h / 100;
	if (lw < 4) {
		lw = 3;
	}
	if (lh < 4) {
		lh = 3;
	}
	const int right = x + w - 1, bottom = y + h - 1;
	auto corners = [&](int grow, std::uint32_t c) {
		Rect(r, x - grow, y - grow, lw + 2 * grow, 1 + 2 * grow, c);
		Rect(r, x - grow, y - grow, 1 + 2 * grow, lh + 2 * grow, c);
		Rect(r, right - lw + 1 - grow, y - grow, lw + 2 * grow, 1 + 2 * grow, c);
		Rect(r, right - grow, y - grow, 1 + 2 * grow, lh + 2 * grow, c);
		Rect(r, x - grow, bottom - grow, lw + 2 * grow, 1 + 2 * grow, c);
		Rect(r, x - grow, bottom - lh + 1 - grow, 1 + 2 * grow, lh + 2 * grow, c);
		Rect(r, right - lw + 1 - grow, bottom - grow, lw + 2 * grow, 1 + 2 * grow, c);
		Rect(r, right - grow, bottom - lh + 1 - grow, 1 + 2 * grow, lh + 2 * grow, c);
	};
	if (outlined) {
		corners(1, SHADOW);
	}
	corners(0, color);
	return true;
}

bool __cdecl EspStyles::DrawHealth(const std::uint8_t* frame) noexcept {
	const int style = Setting(HEALTH_STYLE), position = Setting(HEALTH_POSITION), number = Setting(HEALTH_NUMBER);
	if (Setting(ENABLED) == 0 || (style == 0 && position == 0 && number == 0))
		return false;
	void* r = RendererOf(frame);
	const auto [x, y, w, h] = BoxOf(frame);
	void* entity = *reinterpret_cast<void* const*>(frame + FRAME_ENTITY);
	const int health = reinterpret_cast<int(__fastcall*)(void*)>(HEALTH_OF_ADDRESS)(entity);
	const int hp = std::clamp(health, 0, 100);
	constexpr std::uint32_t BACKGROUND = 0xA0000000u;
	const bool gradient = style == 1;
	const auto full = Abgr(Setting(HEALTH_R), Setting(HEALTH_G), Setting(HEALTH_B), Setting(HEALTH_A));
	const auto empty = Abgr(Setting(HEALTH2_R), Setting(HEALTH2_G), Setting(HEALTH2_B), Setting(HEALTH2_A));
	const auto top = gradient ? Lerp(empty, full, hp / 100.0f) : HealthColor(hp);

	int textX = 0, textY = 0;
	if (position == 1) {
		const int by = y + h, fill = w * hp / 100;
		Rect(r, x - 1, by + 2, w + 2, 4, BACKGROUND);
		if (!gradient) {
			Rect(r, x, by + 3, fill, 2, top);
		} else {
			for (int col = 0; col < fill; ++col) {
				Rect(r, x + col, by + 3, 1, 2, Lerp(empty, top, static_cast<float>(col) / std::max(1, fill - 1)));
			}
		}
		textX = x + fill, textY = by + 5;
	} else {
		const int bx = position == 2 ? x + w + 2 : x - 6, fill = h * hp / 100;
		Outline(r, bx, y - 1, 4, h + 2, BACKGROUND);
		Rect(r, bx, y - 1, 4, h - fill, BACKGROUND);
		if (!gradient) {
			Rect(r, bx + 1, y + h - fill, 2, fill, top);
		} else {
			for (int row = 0; row < fill; ++row) {
				Rect(r, bx + 1, y + h - fill + row, 2, 1, Lerp(top, empty, static_cast<float>(row) / std::max(1, fill - 1)));
			}
		}
		textX = position == 2 ? bx + 5 : bx - 1, textY = y + h - fill + 1;
	}
	const bool show = number == 1 || (number == 0 && (health <= HEALTH_THRESHOLD || health > 100));
	if (show) {
		reinterpret_cast<void(__cdecl*)(void*, int, int, std::uint32_t, int, int, const wchar_t*, ...)>(TEXT_FORMAT_ADDRESS)(
			r, textX, textY, 0xF0FFFFFFu, 0x14, 0, _(L"%d"), health);
	}
	return true;
}

bool __cdecl EspStyles::DrawAmmo(std::uint8_t* regs) noexcept {
	const int style = Setting(AMMO_STYLE), count = Setting(AMMO_COUNT);
	if (Setting(ENABLED) == 0 || (style == 0 && count == 0))
		return false;
	const std::uint8_t* frame = regs + 0x20;
	void* r = RendererOf(frame);
	const auto [x, y, w, h] = BoxOf(frame);
	const auto* esp = *reinterpret_cast<const std::uint8_t* const*>(frame + FRAME_ESP);
	const auto color = *reinterpret_cast<const std::uint32_t*>(esp + ESP_AMMO_COLOR);
	const int capacity = *reinterpret_cast<const int*>(regs + 0x18);
	const int clip = *reinterpret_cast<const int*>(frame + FRAME_CLIP);
	const float reload = *reinterpret_cast<const float*>(frame + FRAME_RELOAD);
	const int by = *reinterpret_cast<const int*>(frame + FRAME_BOTTOM_CURSOR);
	const bool reloading = reload != 1.0f;
	const float f = std::clamp(reloading ? reload : static_cast<float>(clip) / std::max(1, capacity), 0.0f, 1.0f);
	const int fw = static_cast<int>(w * f);
	const int alpha = static_cast<int>(color >> 24);
	Rect(r, x - 1, by + 2, w + 2, 4, static_cast<std::uint32_t>(alpha * 160 / 255) << 24);
	if (style == 0) {
		Rect(r, x, by + 3, fw, 2, color);
	} else {
		auto scaled = [&](std::uint32_t c) {
			return (c & 0xFFFFFFu) | ((c >> 24) * alpha / 255) << 24;
		};
		const auto c1 = scaled(Abgr(Setting(AMMO_R), Setting(AMMO_G), Setting(AMMO_B), Setting(AMMO_A)));
		const auto c2 = scaled(Abgr(Setting(AMMO2_R), Setting(AMMO2_G), Setting(AMMO2_B), Setting(AMMO2_A)));
		for (int col = 0; col < fw; ++col) {
			Rect(r, x + col, by + 3, 1, 2, Lerp(c1, c2, static_cast<float>(col) / std::max(1, fw - 1)));
		}
	}
	if (!reloading && (count == 1 || (count == 0 && f < 0.25f))) {
		reinterpret_cast<void(__cdecl*)(void*, int, int, std::uint32_t, int, int, const wchar_t*, ...)>(TEXT_FORMAT_ADDRESS)(
			r, x + fw, by + 5, 0xC8FFFFFFu, 0x14, 0, _(L"%d"), clip);
	}
	return true;
}

__declspec(naked) void EspStyles::AmmoStub() {
	__asm {
		pushad
		push esp
		call DrawAmmo
		add esp, 4
		test al, al
		popad
		jnz skip
		movss xmm0, dword ptr [esp + 0x48]
		push 0x4340A8B4
		ret
	skip:
		push 0x4340A9F2
		ret
	}
}

bool __cdecl EspStyles::DrawName(std::uint8_t* regs) noexcept {
	if (Setting(ENABLED) == 0 || Setting(NAME_UPPERCASE) == 0)
		return false;
	std::uint8_t* frame = regs + 0x20;
	void* engine = *reinterpret_cast<void**>(ENGINE_POINTER_ADDRESS);
	if (engine == nullptr)
		return true;
	alignas(8) std::uint8_t info[0x400]{};
	using InfoFn = bool(__thiscall*)(void*, int, void*);
	if (!(*reinterpret_cast<InfoFn**>(engine))[0x20 / 4](engine, At<int>(frame, FRAME_ENTITY_INDEX), info))
		return true;
	wchar_t name[0x100]{};
	const int length = MultiByteToWideChar(CP_UTF8, 0, reinterpret_cast<const char*>(info + 0x10), -1, name, 0x100);
	if (length <= 1)
		return true;
	CharUpperBuffW(name, static_cast<DWORD>(length - 1));
	void* r = RendererOf(frame);
	const auto* esp = At<std::uint8_t*>(frame, FRAME_ESP);
	using TextFn = void(__fastcall*)(void*, int, int, int, std::uint32_t, int, const wchar_t*, int);
	(*reinterpret_cast<TextFn**>(r))[0x3C / 4](r, 0x18, At<int>(frame, FRAME_CENTER_X),
		At<int>(frame, FRAME_TOP) - At<int>(frame, FRAME_NAME_HEIGHT) / 2, *reinterpret_cast<const std::uint32_t*>(esp + ESP_NAME_COLOR), 0,
		name, length - 1);
	return true;
}

bool __cdecl EspStyles::DrawDistance(std::uint8_t* regs) noexcept {
	if (Setting(ENABLED) == 0 || Setting(DISTANCE_UNIT) == 0)
		return false;
	std::uint8_t* frame = regs + 0x20;
	const auto* origin = reinterpret_cast<const float*>(At<std::uint8_t*>(frame, FRAME_RECORD) + RECORD_ORIGIN);
	const auto* camera = reinterpret_cast<const float*>(CAMERA_ORIGIN_ADDRESS);
	const float dx = camera[0] - origin[0], dy = camera[1] - origin[1], dz = camera[2] - origin[2];
	const long metres = std::lround(std::sqrt(dx * dx + dy * dy + dz * dz) * 0.0254f);
	const int by = At<int>(regs, 0x1C);
	reinterpret_cast<void(__cdecl*)(void*, int, int, std::uint32_t, int, int, const wchar_t*, ...)>(TEXT_FORMAT_ADDRESS)(
		RendererOf(frame), At<int>(frame, FRAME_CENTER_X), by + 6, 0xC8FFFFFFu, 0x14, 0, _(L"%d M"), static_cast<int>(metres));
	const int next = by + At<int>(frame, FRAME_SMALL_FONT_HEIGHT);
	At<int>(regs, 0x1C) = next;
	At<int>(frame, FRAME_BOTTOM_CURSOR) = next;
	return true;
}

int __cdecl EspStyles::WeaponCaseWide(wchar_t* text, std::size_t size) noexcept {
	const int mode = Setting(ENABLED) != 0 ? Setting(WEAPON_CASE) : 0;
	return mode == 1 ? 0 : mode == 2 ? _wcslwr_s(text, size) : _wcsupr_s(text, size);
}

int __cdecl EspStyles::WeaponCaseNarrow(char* text, std::size_t size) noexcept {
	const int mode = Setting(ENABLED) != 0 ? Setting(WEAPON_CASE) : 0;
	return mode == 1 ? 0 : mode == 2 ? _strlwr_s(text, size) : _strupr_s(text, size);
}

bool __cdecl EspStyles::DrawArrow(std::uint8_t* regs) noexcept {
	if (Setting(ENABLED) == 0 || Setting(ARROW_STYLE) == 0)
		return false;
	std::uint8_t* frame = regs + 0x20;
	void* r = RendererOf(frame);
	const int x1 = At<int>(frame, 0x34), y1 = At<int>(frame, 0x4C), x2 = At<int>(frame, 0x38), y2 = At<int>(frame, 0x0C);
	const int x3 = At<int>(regs, 0x00), y3 = At<int>(regs, 0x04);
	const auto color = At<std::uint32_t>(frame, 0x78);
	Line(r, x1, y1, x2, y2, color);
	Line(r, x2, y2, x3, y3, color);
	Line(r, x3, y3, x1, y1, color);
	return true;
}

void __cdecl EspStyles::DrawBoneShadow(std::uint8_t* regs) noexcept {
	if (Setting(ENABLED) == 0 || Setting(SKELETON_OUTLINE) == 0)
		return;
	std::uint8_t* frame = regs + 0x20;
	const int* child = At<int*>(frame, 0x60);
	const int parent = At<int>(frame, 0x50);
	const int* parentPos = reinterpret_cast<const int*>(frame + 0xD50 + parent * 8);
	Line(At<void*>(regs, 0x00), parentPos[0] + 1, parentPos[1] + 1, child[0] + 1, child[1] + 1, 0xA0000000u);
}

__declspec(naked) void EspStyles::NameStub() {
	__asm {
		pushad
		push esp
		call DrawName
		add esp, 4
		test al, al
		popad
		jnz skip
		mov ecx, dword ptr ds:[0x4346A514]
		push 0x4340A62A
		ret
	skip:
		push 0x4340A6A6
		ret
	}
}

__declspec(naked) void EspStyles::DistanceStub() {
	__asm {
		pushad
		push esp
		call DrawDistance
		add esp, 4
		test al, al
		popad
		jnz skip
		mov ecx, [esp + 0x44]
		lea esi, [eax + 6]
		push 0x4340AA17
		ret
	skip:
		push 0x4340AAF8
		ret
	}
}

__declspec(naked) void EspStyles::ArrowStub() {
	__asm {
		pushad
		push esp
		call DrawArrow
		add esp, 4
		test al, al
		popad
		jnz skip
		push dword ptr [esp + 0x78]
		mov eax, [esp + 0x20]
		push 0x4340A16E
		ret
	skip:
		push 0x4340A18D
		ret
	}
}

__declspec(naked) void EspStyles::BoneStub() {
	__asm {
		pushad
		push esp
		call DrawBoneShadow
		add esp, 4
		popad
		push dword ptr [esi + 0x240]
		push 0x4340ADE3
		ret
	}
}

void __cdecl EspStyles::Layout(std::uint8_t* regs) noexcept {
	std::uint8_t* frame = regs + 0x20;
	const auto* esp = *reinterpret_cast<const std::uint8_t* const*>(frame + FRAME_ESP);
	if (Setting(ENABLED) == 0 || esp[ESP_HEALTH_ENABLED] == 0)
		return;
	const int position = Setting(HEALTH_POSITION);
	if (position == 1) {
		*reinterpret_cast<int*>(frame + FRAME_BOTTOM_CURSOR) += HEALTH_BAR_BOTTOM_ROOM;
	} else if (position == 2) {
		*reinterpret_cast<int*>(regs + 0x14) += HEALTH_BAR_RIGHT_ROOM;
	}
}

__declspec(naked) void EspStyles::LayoutStub() {
	__asm {
		mov edx, [esp + 0x60]
		mov eax, [esp + 0x20]
		add edx, 2
		add edx, [esp + 0x2C]
		pushad
		push esp
		call Layout
		add esp, 4
		popad
		push 0x4340A6B5
		ret
	}
}

__declspec(naked) void EspStyles::BoxStub() {
	__asm {
		pushad
		lea eax, [esp + 0x20]
		push eax
		call DrawBox
		add esp, 4
		test al, al
		popad
		jnz skip
		mov ecx, [esp + 0x94]
		push 0x4340AB7C
		ret
	skip:
		push 0x4340AC1C
		ret
	}
}

__declspec(naked) void EspStyles::HealthStub() {
	__asm {
		pushad
		lea eax, [esp + 0x20]
		push eax
		call DrawHealth
		add esp, 4
		test al, al
		popad
		jnz skip
		mov eax, [esp + 0x94]
		push 0x4340A277
		ret
	skip:
		push 0x4340A5C4
		ret
	}
}

bool EspStyles::PatchCallSite(std::uintptr_t address, const void* function) noexcept {
	auto* target = reinterpret_cast<std::uint8_t*>(address);
	if (IsBadReadPtr(target, 5) || target[0] != 0xE8)
		return false;
	const auto relative = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(function) - (address + 5));
	DWORD oldProtection{};
	if (!VirtualProtect(target, 5, PAGE_EXECUTE_READWRITE, &oldProtection))
		return false;
	std::memcpy(target + 1, &relative, sizeof(relative));
	DWORD ignored{};
	VirtualProtect(target, 5, oldProtection, &ignored);
	FlushInstructionCache(GetCurrentProcess(), target, 5);
	return true;
}

void __cdecl EspStyles::ApplyGlowStyle() noexcept {
	static void* entityList = [] {
		const auto create =
			reinterpret_cast<void*(__cdecl*)(const char*, int*)>(GetProcAddress(GetModuleHandleA(_("client.dll")), _("CreateInterface")));
		return create ? create(_("VClientEntityList003"), nullptr) : nullptr;
	}();
	static const std::uint8_t* const healthRef = PatternScan(GetModuleHandleA(_("client.dll")), _("8B 87 ? ? ? ? 8D 94 24 AC 00 00 00"));
	auto* manager = *reinterpret_cast<std::uint8_t**>(GLOW_MANAGER_POINTER);
	if (manager == nullptr || entityList == nullptr)
		return;
	auto* objects = *reinterpret_cast<std::uint8_t**>(manager);
	const int count = *reinterpret_cast<int*>(manager + 0xC);
	if (objects == nullptr || count <= 0 || count > 4096)
		return;
	void* players[65]{};
	const auto get = (*reinterpret_cast<void*(__thiscall***)(void*, int)>(entityList))[3];
	for (int i = 1; i <= 64; ++i) {
		players[i] = get(entityList, i);
	}
	for (int i = 0; i < count; ++i) {
		std::uint8_t* o = objects + i * 0x38;
		void* entity = *reinterpret_cast<void**>(o + 4);
		float* color = reinterpret_cast<float*>(o + 8);
		if (entity == nullptr || color[3] <= 0.f || !(o[0x28] == 1 || o[0x2A] == 1))
			continue;
		const auto* player = std::find(std::begin(players) + 1, std::end(players), entity);
		if (player == std::end(players))
			continue;
		const auto bit = static_cast<unsigned>(player - players) - 1;
		if (visiblePlayers[bit / 32] >> (bit % 32) & 1) {
			std::copy_n(visibleColor, 4, color);
		}
		if (glowStyle == 4) {
			for (int c = 0; c < 3; ++c) {
				color[c] *= color[3];
			}
			color[3] = 1.f;
			o[0x28] = static_cast<std::uint8_t>(bloomOccluded);
			o[0x29] = static_cast<std::uint8_t>(bloomUnoccluded);
			o[0x2A] = 1;
			*reinterpret_cast<int*>(o + 0x2C) = bloomStencil;
			*reinterpret_cast<int*>(o + 0x30) = 0;
			if (healthRef != nullptr) {
				*reinterpret_cast<int*>(static_cast<std::uint8_t*>(entity) + *reinterpret_cast<const int*>(healthRef + 2)) = 0xFF;
			}
		} else {
			o[0x28] = 1;
			o[0x29] = glowStyle != 0;
			o[0x2A] = 0;
			*reinterpret_cast<int*>(o + 0x30) = glowStyle;
		}
	}
}

__declspec(naked) void EspStyles::GlowEpilogueStub() {
	__asm {
		pushad
		pushfd
		call ApplyGlowStyle
		popfd
		popad
		pop edi
		pop esi
		pop ebp
		pop ebx
		add esp, 0x4C
		ret
	}
}

__declspec(naked) void EspStyles::HitSoundStub() {
	__asm {
		cmp hitSoundMute, 0
		jne skip
		push dword ptr [esi + 0x3C]
		call dword ptr [eax + 0x148]
	skip:
		push 0x4337F29D
		ret
	}
}

int __cdecl EspStyles::NativeHitSoundMute(void* luaState) noexcept {
	if (reinterpret_cast<int(__cdecl*)(void*, int)>(LUA_TYPE_ADDRESS)(luaState, 1) != 3)
		return 0;
	hitSoundMute = (*reinterpret_cast<const double* const*>(static_cast<std::uint8_t*>(luaState) + 0x10))[0] != 0;
	return 0;
}

bool EspStyles::Install() noexcept {
	const bool hitSound = PatchJump(HIT_SOUND_ADDRESS, HIT_SOUND_CODE, reinterpret_cast<const void*>(&HitSoundStub));
	const bool glow = PatchJump(GLOW_EPILOGUE_ADDRESS, GLOW_EPILOGUE_CODE, reinterpret_cast<const void*>(&GlowEpilogueStub));
	const bool box = PatchJump(BOX_ADDRESS, BOX_CODE, reinterpret_cast<const void*>(&BoxStub));
	const bool health = PatchJump(HEALTH_ADDRESS, HEALTH_CODE, reinterpret_cast<const void*>(&HealthStub));
	const bool layout = PatchJump(LAYOUT_ADDRESS, LAYOUT_CODE, reinterpret_cast<const void*>(&LayoutStub));
	const bool ammo = PatchJump(AMMO_ADDRESS, AMMO_CODE, reinterpret_cast<const void*>(&AmmoStub));
	const bool name = PatchJump(NAME_ADDRESS, NAME_CODE, reinterpret_cast<const void*>(&NameStub));
	const bool distance = PatchJump(DISTANCE_ADDRESS, DISTANCE_CODE, reinterpret_cast<const void*>(&DistanceStub));
	const bool arrow = PatchJump(ARROW_ADDRESS, ARROW_CODE, reinterpret_cast<const void*>(&ArrowStub));
	const bool bone = PatchJump(BONE_ADDRESS, BONE_CODE, reinterpret_cast<const void*>(&BoneStub));
	const bool wide = PatchCallSite(WEAPON_CASE_WIDE_ADDRESS, reinterpret_cast<const void*>(&WeaponCaseWide));
	const bool narrow = PatchCallSite(WEAPON_CASE_NARROW_ADDRESS, reinterpret_cast<const void*>(&WeaponCaseNarrow));
	const bool flags = PatchCallSite(FLAGS_MASK_CALL, reinterpret_cast<const void*>(&FilterFlags));
	return hitSound && glow && box && health && layout && ammo && name && distance && arrow && bone && wide && narrow && flags;
}

int __cdecl EspStyles::NativeEspFlagMask(void* luaState) noexcept {
	constexpr int LUA_TYPE_NUMBER = 3;
	if (reinterpret_cast<int(__cdecl*)(void*, int)>(LUA_TYPE_ADDRESS)(luaState, 1) != LUA_TYPE_NUMBER)
		return 0;
	const double value = **reinterpret_cast<const double* const*>(static_cast<std::uint8_t*>(luaState) + 0x10);
	if (value >= 0 && value <= 4294967295.0) {
		flagMask = static_cast<std::uint32_t>(value);
	}
	return 0;
}

int __cdecl EspStyles::NativeEspStyle(void* luaState) noexcept {
	using TypeFn = int(__cdecl*)(void*, int);
	constexpr int LUA_TYPE_NUMBER = 3;
	const auto type = reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS);
	if (type(luaState, 1) != LUA_TYPE_NUMBER || type(luaState, 2) != LUA_TYPE_NUMBER)
		return 0;
	const auto base = *reinterpret_cast<const double* const*>(static_cast<std::uint8_t*>(luaState) + 0x10);
	const double slot = base[0], value = base[1];
	if (!(slot >= 0 && slot < static_cast<double>(SLOT_COUNT)) || !std::isfinite(value))
		return 0;
	settings[static_cast<int>(slot)] = static_cast<float>(value);
	if (slot >= 1) {
		settings[ENABLED] = 1.0f;
	}
	return 0;
}

bool EspStyles::InGameFolder(const char* path) noexcept {
	char full[MAX_PATH]{}, game[MAX_PATH]{};
	const DWORD length = GetFullPathNameA(path, MAX_PATH, full, nullptr);
	const DWORD gameLength = GetModuleFileNameA(nullptr, game, MAX_PATH);
	if (!length || length >= MAX_PATH || !gameLength || gameLength >= MAX_PATH)
		return false;
	char* slash = std::strrchr(game, '\\');
	if (!slash)
		return false;
	slash[1] = 0;
	return _strnicmp(full, game, std::strlen(game)) == 0;
}

int __cdecl EspStyles::NativeListFiles(void* luaState) noexcept {
	const char* directory = StringArgument(luaState, 1);
	const char* extensions = StringArgument(luaState, 2);
	if (directory == nullptr || !InGameFolder(directory))
		return 0;
	CreateDirectoryA(directory, nullptr);
	std::string list, pattern = std::string(directory) + _("\\*");
	WIN32_FIND_DATAA data{};
	if (HANDLE find = FindFirstFileA(pattern.c_str(), &data); find != INVALID_HANDLE_VALUE) {
		do {
			if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
				continue;
			std::string name = data.cFileName, lower = name;
			for (auto& c : lower) {
				c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			}
			bool match = extensions == nullptr;
			for (const char* e = extensions; e && *e && !match;) {
				const char* end = std::strchr(e, ' ');
				const std::string ext(e, end ? end : e + std::strlen(e));
				match = !ext.empty() && lower.size() >= ext.size() && lower.compare(lower.size() - ext.size(), ext.size(), ext) == 0;
				e = end ? end + 1 : nullptr;
			}
			if (match) {
				list += (list.empty() ? _("") : _("\n")) + name;
			}
		} while (FindNextFileA(find, &data));
		FindClose(find);
	}
	reinterpret_cast<void(__cdecl*)(void*, const char*)>(0x434370E4u)(luaState, list.c_str());
	return 1;
}

int __cdecl EspStyles::NativeOpenPath(void* luaState) noexcept {
	const char* path = StringArgument(luaState, 1);
	if (!path || !InGameFolder(path))
		return 0;
	const DWORD attributes = GetFileAttributesA(path);
	if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY)) {
		ShellExecuteA(nullptr, _("open"), path, nullptr, nullptr, SW_SHOWNORMAL);
	}
	return 0;
}

int __cdecl EspStyles::NativeSteamAvatar(void* luaState) noexcept {
	constexpr int LUA_TYPE_NUMBER = 3;
	if (reinterpret_cast<int(__cdecl*)(void*, int)>(LUA_TYPE_ADDRESS)(luaState, 1) != LUA_TYPE_NUMBER)
		return 0;
	const double account = (*reinterpret_cast<const double* const*>(static_cast<std::uint8_t*>(luaState) + 0x10))[0];
	if (!(account > 0 && account < 4294967296.0))
		return 0;
	const std::uint64_t steamId = 76561197960265728ull + static_cast<std::uint64_t>(account);
	const auto fail = [luaState](const char* why) {
		reinterpret_cast<void(__cdecl*)(void*, const char*)>(0x434370E4u)(luaState, why);
		return 1;
	};
	HMODULE steam = GetModuleHandleA(_("steam_api.dll"));
	if (steam == nullptr)
		return fail(_("steam_api.dll not loaded"));
	const auto proc = [steam](const char* name) {
		return GetProcAddress(steam, name);
	};
	const auto friendsOf = reinterpret_cast<void*(__cdecl*)()>(proc(_("SteamAPI_SteamFriends_v017")));
	const auto utilsOf = reinterpret_cast<void*(__cdecl*)()>(proc(_("SteamAPI_SteamUtils_v010")));
	using AvatarFn = int(__cdecl*)(void*, std::uint64_t);
	const auto medium = reinterpret_cast<AvatarFn>(proc(_("SteamAPI_ISteamFriends_GetMediumFriendAvatar")));
	const auto small = reinterpret_cast<AvatarFn>(proc(_("SteamAPI_ISteamFriends_GetSmallFriendAvatar")));
	const auto request =
		reinterpret_cast<bool(__cdecl*)(void*, std::uint64_t, bool)>(proc(_("SteamAPI_ISteamFriends_RequestUserInformation")));
	const auto imageSize =
		reinterpret_cast<bool(__cdecl*)(void*, int, std::uint32_t*, std::uint32_t*)>(proc(_("SteamAPI_ISteamUtils_GetImageSize")));
	const auto imageRgba = reinterpret_cast<bool(__cdecl*)(void*, int, std::uint8_t*, int)>(proc(_("SteamAPI_ISteamUtils_GetImageRGBA")));
	if (!friendsOf || !utilsOf || !medium || !small || !request || !imageSize || !imageRgba)
		return fail(_("steam_api.dll lacks a flat API export"));
	void* friends = friendsOf();
	void* utils = utilsOf();
	if (friends == nullptr || utils == nullptr)
		return fail(_("SteamFriends / SteamUtils is null"));
	int image = medium(friends, steamId);
	if (image <= 0) {
		image = small(friends, steamId);
	}
	if (image <= 0) {
		request(friends, steamId, false);
		return fail(image == 0 ? _("no avatar image (0), requested") : _("avatar not loaded yet (-1), requested"));
	}
	std::uint32_t w = 0, h = 0;
	if (!imageSize(utils, image, &w, &h) || w == 0 || h == 0 || w > 256 || h > 256)
		return fail(_("GetImageSize failed"));
	std::string rgba(static_cast<std::size_t>(w) * h * 4, '\0');
	if (!imageRgba(utils, image, reinterpret_cast<std::uint8_t*>(rgba.data()), static_cast<int>(rgba.size())))
		return fail(_("GetImageRGBA failed"));
	reinterpret_cast<void(__cdecl*)(void*, const char*, std::size_t)>(0x43426891u)(luaState, rgba.data(), rgba.size());
	using PushNumberFn = void(__cdecl*)(void*, double);
	reinterpret_cast<PushNumberFn>(0x4343525Fu)(luaState, w);
	reinterpret_cast<PushNumberFn>(0x4343525Fu)(luaState, h);
	return 3;
}

int __cdecl EspStyles::NativeUiMove(void* luaState) noexcept {
	constexpr int LUA_TYPE_NUMBER = 3;
	const auto type = reinterpret_cast<int(__cdecl*)(void*, int)>(LUA_TYPE_ADDRESS);
	if (type(luaState, 1) != LUA_TYPE_NUMBER || type(luaState, 2) != LUA_TYPE_NUMBER)
		return 0;
	const auto args = *reinterpret_cast<const double* const*>(static_cast<std::uint8_t*>(luaState) + 0x10);
	const auto element = [](double ref) -> std::uint8_t* {
		const auto first = *reinterpret_cast<std::uint8_t* const*>(0x43479760u);
		const auto last = *reinterpret_cast<std::uint8_t* const*>(0x43479764u);
		if (!(ref >= 0) || first == nullptr || ref >= static_cast<double>((last - first) / 0x1C))
			return nullptr;
		return *reinterpret_cast<std::uint8_t**>(first + static_cast<std::size_t>(ref) * 0x1C);
	};
	std::uint8_t* item = element(args[0]);
	std::uint8_t* anchor = element(args[1]);
	if (item == nullptr || anchor == nullptr || item == anchor)
		return 0;
	std::uint8_t* group = *reinterpret_cast<std::uint8_t**>(item + 0x10);
	if (group == nullptr || group != *reinterpret_cast<std::uint8_t**>(anchor + 0x10))
		return 0;
	auto** begin = *reinterpret_cast<std::uint8_t***>(group + 0x80);
	auto** end = *reinterpret_cast<std::uint8_t***>(group + 0x84);
	auto** from = std::find(begin, end, item);
	auto** at = std::find(begin, end, anchor);
	if (from == end || at == end)
		return 0;
	constexpr std::uint8_t CHECKBOX_TYPE = 3, COLOR_PICKER_TYPE = 12;
	const bool toNextOption = type(luaState, 3) == LUA_TYPE_NUMBER && args[2] == 1.0;
	while (at + 1 != end && (at[1] == item || at[1][0x19] == COLOR_PICKER_TYPE || (toNextOption && at[1][0x19] != CHECKBOX_TYPE))) {
		++at;
	}
	if (from <= at) {
		std::rotate(from, from + 1, at + 1);
	} else {
		std::rotate(at + 1, from, from + 1);
	}
	return 0;
}

int EspStyles::GlowStyle() noexcept {
	return glowStyle;
}

int __cdecl EspStyles::NativeGlowVisible(void* luaState) noexcept {
	for (int i = 1; i <= 6; ++i) {
		if (reinterpret_cast<int(__cdecl*)(void*, int)>(LUA_TYPE_ADDRESS)(luaState, i) != 3) {
			return 0;
		}
	}
	const auto* args = *reinterpret_cast<const double* const*>(static_cast<std::uint8_t*>(luaState) + 0x10);
	for (int i = 0; i < 2; ++i) {
		visiblePlayers[i] = static_cast<std::uint32_t>(std::clamp(args[i], 0.0, 4294967295.0));
	}
	for (int i = 0; i < 4; ++i) {
		visibleColor[i] = static_cast<float>(std::clamp(args[2 + i], 0.0, 255.0) / 255.0);
	}
	return 0;
}

int __cdecl EspStyles::NativeGlowStyle(void* luaState) noexcept {
	if (reinterpret_cast<int(__cdecl*)(void*, int)>(LUA_TYPE_ADDRESS)(luaState, 1) != 3)
		return 0;
	const double v = (*reinterpret_cast<const double* const*>(static_cast<std::uint8_t*>(luaState) + 0x10))[0];
	glowStyle = v >= 0 && v <= 4 ? static_cast<int>(v) : 0;
	const auto args = *reinterpret_cast<const double* const*>(static_cast<std::uint8_t*>(luaState) + 0x10);
	const auto type = reinterpret_cast<int(__cdecl*)(void*, int)>(LUA_TYPE_ADDRESS);
	if (type(luaState, 4) == 3) {
		bloomOccluded = args[1] != 0, bloomUnoccluded = args[2] != 0;
		bloomStencil = static_cast<int>(args[3]);
	}
	return 0;
}
