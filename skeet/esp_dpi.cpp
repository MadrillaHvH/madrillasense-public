#include "esp_dpi.hpp"

bool EspDpi::IsReadable(const void* address, std::size_t size) noexcept {
	MEMORY_BASIC_INFORMATION info{};
	if (VirtualQuery(address, &info, sizeof(info)) == 0)
		return false;
	if (info.State != MEM_COMMIT || (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0)
		return false;
	const auto end = reinterpret_cast<std::uintptr_t>(info.BaseAddress) + info.RegionSize;
	return reinterpret_cast<std::uintptr_t>(address) + size <= end;
}

std::uint32_t EspDpi::RecordedBytes() noexcept {
	auto* renderer = *reinterpret_cast<std::uint8_t* const*>(RENDERER_POINTER_ADDRESS);
	if (renderer == nullptr)
		return 0;
	auto* recording = *reinterpret_cast<std::uint8_t* const*>(renderer + 0x64);
	if (recording == nullptr)
		return 0;
	const auto begin = *reinterpret_cast<const std::uintptr_t*>(recording + 4);
	const auto end = *reinterpret_cast<const std::uintptr_t*>(recording + 8);
	return end >= begin ? static_cast<std::uint32_t>(end - begin) : 0;
}

void EspDpi::ReleaseFonts(FontSet& fonts) noexcept {
	for (FontSlot_t& slot : fonts) {
		if (slot.texture != nullptr) {
			slot.texture->Release();
		}
		if (slot.font != nullptr) {
			Method<FontReleaseFn>(slot.font, 0)(slot.font);
		}
		slot = {};
	}
}

bool EspDpi::BuildEspFonts(std::uint8_t* backend, float scale) noexcept {
	FontSet fonts{};
	bool ok = true;
	for (int i = 0; i < FONT_COUNT && ok; ++i) {
		std::uint8_t* descriptor = backend + i * FONT_DESCRIPTOR_SIZE;
		void* face = *reinterpret_cast<void**>(descriptor);
		const int base = *reinterpret_cast<const int*>(descriptor + FONT_DESCRIPTOR_BASE_SIZE);
		const int parameter = *reinterpret_cast<const int*>(descriptor + FONT_DESCRIPTOR_PARAMETER);
		const int size = static_cast<int>(static_cast<float>(base) * scale + 0.5f);
		fonts[i].font = reinterpret_cast<CreateFontFn>(CREATE_FONT_ADDRESS)(face, size, parameter);
		fonts[i].extra = reinterpret_cast<const FontSlot_t*>(backend + SCALED_FONTS_OFFSET)[i].extra;
		ok = fonts[i].font != nullptr;
	}
	if (!ok) {
		ReleaseFonts(fonts);
		return false;
	}
	ReleaseFonts(espFonts);
	espFonts = fonts;
	espFontsScale = scale;
	return true;
}

void EspDpi::SwapFonts(std::uint8_t* backend) noexcept {
	auto* slots = reinterpret_cast<FontSlot_t*>(backend + SCALED_FONTS_OFFSET);
	for (int i = 0; i < FONT_COUNT; ++i) {
		std::swap(slots[i], espFonts[i]);
	}
}

void EspDpi::RefreshDirtyFonts(std::uint8_t* backend) noexcept {
	auto* slots = reinterpret_cast<FontSlot_t*>(backend + SCALED_FONTS_OFFSET);
	for (int i = 0; i < FONT_COUNT; ++i) {
		if (slots[i].font != nullptr && Method<FontDirtyFn>(slots[i].font, 0x10)(slots[i].font)) {
			reinterpret_cast<RefreshFontFn>(REFRESH_FONT_ADDRESS)(backend, &slots[i]);
		}
	}
}

void __fastcall EspDpi::TextHandler(void* object, const void* data) noexcept {
	if (replayFontsSwapped) {
		auto* bytes = static_cast<const std::uint8_t*>(data);
		const TextSpan_t span{ reinterpret_cast<const wchar_t*>(bytes + 0x16), *reinterpret_cast<const std::uint16_t*>(bytes + 0x14) };
		reinterpret_cast<CacheGlyphsFn>(CACHE_GLYPHS_ADDRESS)(object, &span, *reinterpret_cast<const std::uint32_t*>(bytes + 0xC));
		RefreshDirtyFonts(*reinterpret_cast<std::uint8_t**>(static_cast<std::uint8_t*>(object) + 4));
	}
	reinterpret_cast<CommandHandlerFn>(TEXT_COMMAND_ORIGINAL)(object, data);
}

void* __cdecl EspDpi::SelectFontSet(std::uint8_t* backend, std::uint32_t flags) noexcept {
	if ((flags & UNSCALED_FONT_FLAG) != 0)
		return nullptr;
	if (recordingEspThread.load(std::memory_order_relaxed) != GetCurrentThreadId())
		return nullptr;
	if (recordingEspScale == 1.0f)
		return backend + UNSCALED_FONTS_OFFSET;
	if (textWrapperReady && espFontsScale == recordingEspScale)
		return espFonts.data();
	return nullptr;
}

__declspec(naked) void EspDpi::FontSetStub() {
	__asm {
		push ecx
		push edx
		push dword ptr [esp + 0x0C]
		push ecx
		call SelectFontSet
		add esp, 8
		pop edx
		pop ecx
		test eax, eax
		jz pick
		ret 4
	pick:
		test dword ptr [esp + 4], 0x100
		push 0x434172F4
		ret
	}
}

__declspec(naked) void EspDpi::FontSlotStub() {
	__asm {
		push ecx
		push 0
		push ecx
		call SelectFontSet
		add esp, 8
		pop ecx
		test eax, eax
		jz pick
		imul edx, dword ptr [esp + 4], 0x0C
		add eax, edx
		ret 4
	pick:
		movss xmm0, dword ptr [ecx + 0x104]
		push 0x4336C378
		ret
	}
}

bool __cdecl EspDpi::SelectedFontScale(float* scale) noexcept {
	if (recordingEspThread.load(std::memory_order_relaxed) != GetCurrentThreadId())
		return false;
	if (recordingEspScale != 1.0f && !(textWrapperReady && espFontsScale == recordingEspScale))
		return false;
	*scale = recordingEspScale;
	return true;
}

__declspec(naked) void EspDpi::FontScaleStub() {
	__asm {
		push ecx
		push edx
		sub esp, 4
		push esp
		call SelectedFontScale
		add esp, 4
		movss xmm0, dword ptr [esp]
		add esp, 4
		pop edx
		pop ecx
		test al, al
		jnz done
		mov eax, dword ptr [ecx + 4]
		movss xmm0, dword ptr [eax + 0x104]
	done:
		ret
	}
}

void __fastcall EspDpi::BracketHandler(void* object, const void* data) noexcept {
	const auto* command = static_cast<const BracketCommand_t*>(data);
	if (command->magic[0] != BRACKET_MAGIC[0] || command->magic[1] != BRACKET_MAGIC[1]) {
		reinterpret_cast<CommandHandlerFn>(BRACKET_COMMAND_ORIGINAL)(object, data);
		return;
	}
	auto* backend = *reinterpret_cast<std::uint8_t**>(static_cast<std::uint8_t*>(object) + 4);
	if (backend == nullptr)
		return;
	auto& builtScale = *reinterpret_cast<float*>(backend + FONT_BUILT_SCALE_OFFSET);
	if (command->scale > 0.0f && !replayScaled) {
		replayLock = reinterpret_cast<SRWLOCK*>(backend + FONT_LOCK_OFFSET);
		if (!TryAcquireSRWLockExclusive(replayLock)) {
			replayLock = nullptr;
			return;
		}
		stats.replayPrevious.store(builtScale, std::memory_order_relaxed);
		replaySavedBuiltScale = builtScale;
		replayFontsSwapped = false;
		if (command->scale == 1.0f) {
			builtScale = 1.0f;
		} else if (fontsUsable && textWrapperReady && !espFontsFailed) {
			if (espFontsScale != command->scale && !BuildEspFonts(backend, command->scale)) {
				espFontsFailed = true;
			}
			if (espFontsScale == command->scale) {
				SwapFonts(backend);
				replayFontsSwapped = true;
				builtScale = command->scale;
				RefreshDirtyFonts(backend);
			}
		}
		replayScaled = true;
		stats.replayedBegins.fetch_add(1, std::memory_order_relaxed);
		stats.replayScale.store(builtScale, std::memory_order_relaxed);
	} else if (command->scale <= 0.0f && replayScaled) {
		builtScale = replaySavedBuiltScale;
		if (replayFontsSwapped) {
			SwapFonts(backend);
		}
		ReleaseSRWLockExclusive(replayLock);
		replayFontsSwapped = false;
		replayLock = nullptr;
		replayScaled = false;
		stats.replayedEnds.fetch_add(1, std::memory_order_relaxed);
	}
}

bool EspDpi::RecordBracket(float scale) noexcept {
	if (!bracketReady)
		return false;
	void* renderer = *reinterpret_cast<void* const*>(RENDERER_POINTER_ADDRESS);
	if (renderer == nullptr)
		return false;
	auto* command = static_cast<BracketCommand_t*>(
		reinterpret_cast<RecordCommandFn>(RECORD_COMMAND_ADDRESS)(renderer, BRACKET_COMMAND_TYPE, sizeof(BracketCommand_t)));
	if (command == nullptr)
		return false;
	command->magic[0] = BRACKET_MAGIC[0];
	command->magic[1] = BRACKET_MAGIC[1];
	command->scale = scale;
	return true;
}

void __cdecl EspDpi::BeginEsp(std::int32_t* frameScale) noexcept {
	swapped = false;
	bracketOpen = false;
	const float scale = espScale.load(std::memory_order_relaxed);
	if (!(scale > 0.0f))
		return;
	swappedFrameScale = frameScale;
	auto& global = *reinterpret_cast<float*>(DPI_SCALE_ADDRESS);
	savedScale = global;
	global = scale;
	swapped = true;
	bracketOpen = RecordBracket(scale);
	if (bracketOpen) {
		recordingEspScale = scale;
		recordingEspThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
	}
	loopStartBytes = RecordedBytes();
	stats.loops.fetch_add(1, std::memory_order_relaxed);
}

void __cdecl EspDpi::EndEsp(std::int32_t* frameScale) noexcept {
	if (swapped) {
		const std::uint32_t now = RecordedBytes();
		stats.insideBytes.store(now >= loopStartBytes ? now - loopStartBytes : 0, std::memory_order_relaxed);
		stats.frameBytes.store(now, std::memory_order_relaxed);
	}
	recordingEspThread.store(0, std::memory_order_relaxed);
	if (bracketOpen) {
		RecordBracket(0.0f);
	}
	bracketOpen = false;
	if (!swapped)
		return;
	swapped = false;
	static_cast<void>(frameScale);
	*reinterpret_cast<float*>(DPI_SCALE_ADDRESS) = savedScale;
}

__declspec(naked) void EspDpi::LoopBeginStub() {
	__asm {
		pushad
		pushfd
		lea eax, [esp + 0x34]
		push eax
		call BeginEsp
		add esp, 4
		popfd
		popad
		mov esi, dword ptr ds:[0x43475A9C]
		ret
	}
}

__declspec(naked) void EspDpi::AfterLoopStub() {
	__asm {
		pushad
		pushfd
		lea eax, [esp + 0x30]
		push eax
		call EndEsp
		add esp, 4
		popfd
		popad
		movss xmm0, dword ptr ds:[0x43470514]
		ret
	}
}

int __cdecl EspDpi::NativeSetEspDpi(void* luaState) noexcept {
	const auto state = static_cast<const std::uint8_t*>(luaState);
	const auto base = *reinterpret_cast<TValue* const*>(state + 0x10);
	const auto top = *reinterpret_cast<TValue* const*>(state + 0x14);
	if (base == nullptr || top - base < 1 || GET_TYPE(luaState, 1) != LUA_TYPE_NUMBER)
		return 0;
	double scale = 0.0;
	std::memcpy(&scale, base, sizeof(scale));
	if (!std::isfinite(scale) || scale < 0.0 || scale > 4.0)
		return 0;
	espScale.store(static_cast<float>(scale), std::memory_order_relaxed);
	return 0;
}

int __cdecl EspDpi::NativeStats(void* luaState) noexcept {
	using PushNumberFn = void(__cdecl*)(void*, double);
	const auto pushNumber = reinterpret_cast<PushNumberFn>(0x4343525Fu);
	pushNumber(luaState, installed ? 1 : 0);
	pushNumber(luaState, bracketReady ? 1 : 0);
	pushNumber(luaState, stats.loops.load());
	pushNumber(luaState, stats.insideBytes.load());
	pushNumber(luaState, stats.frameBytes.load());
	pushNumber(luaState, stats.replayedBegins.load());
	pushNumber(luaState, stats.replayedEnds.load());
	pushNumber(luaState, stats.replayScale.load());
	pushNumber(luaState, stats.replayPrevious.load());
	pushNumber(luaState, fontsUsable && textWrapperReady ? 1 : 0);
	pushNumber(luaState, espFontsScale);
	pushNumber(luaState, espFontsFailed ? 1 : 0);
	return 12;
}

void EspDpi::InstallWrapper(void* luaState) noexcept {
	if (installingWrapper)
		return;
	if (FIND_TABLE(luaState, LUA_REGISTRY_INDEX, _("_LOADED._G.skeetsdk"), 4) != nullptr)
		return;
	GET_FIELD(luaState, -1, _("_esp_dpi_installed"));
	const bool done = GET_TYPE(luaState, -1) != 0;
	SET_TOP(luaState, -3);
	if (done)
		return;
	installingWrapper = true;
	if (LOAD_BUFFER(luaState, WRAPPER_SOURCE, sizeof(WRAPPER_SOURCE) - 1, _("=skeetsdk")) == 0) {
		if (CALL_PROTECTED(luaState, 0, 0, 0) != 0) {
			SET_TOP(luaState, -2);
		}
	} else {
		SET_TOP(luaState, -2);
	}
	installingWrapper = false;
}

bool EspDpi::Install() noexcept {
	std::scoped_lock lock(installMutex);
	if (installed)
		return true;
	if (!PatchCall(LOOP_BEGIN_ADDRESS, LOOP_BEGIN_CODE, reinterpret_cast<const void*>(&LoopBeginStub)))
		return false;
	if (!PatchCall(AFTER_LOOP_ADDRESS, AFTER_LOOP_CODE, reinterpret_cast<const void*>(&AfterLoopStub))) {
		Restore(LOOP_BEGIN_ADDRESS, LOOP_BEGIN_CODE);
		return false;
	}
	installed = true;

	fontsUsable = IsReadable(reinterpret_cast<const void*>(CREATE_FONT_ADDRESS), CREATE_FONT_PROLOGUE.size()) &&
		std::memcmp(reinterpret_cast<const void*>(CREATE_FONT_ADDRESS), CREATE_FONT_PROLOGUE.data(), CREATE_FONT_PROLOGUE.size()) == 0 &&
		IsReadable(reinterpret_cast<const void*>(REFRESH_FONT_ADDRESS), REFRESH_FONT_PROLOGUE.size()) &&
		std::memcmp(reinterpret_cast<const void*>(REFRESH_FONT_ADDRESS), REFRESH_FONT_PROLOGUE.data(), REFRESH_FONT_PROLOGUE.size()) == 0 &&
		IsReadable(reinterpret_cast<const void*>(CACHE_GLYPHS_ADDRESS), CACHE_GLYPHS_PROLOGUE.size()) &&
		std::memcmp(reinterpret_cast<const void*>(CACHE_GLYPHS_ADDRESS), CACHE_GLYPHS_PROLOGUE.data(), CACHE_GLYPHS_PROLOGUE.size()) == 0;

	auto* handlers = reinterpret_cast<std::uintptr_t*>(COMMAND_HANDLERS_ADDRESS);
	constexpr std::size_t HANDLERS_SIZE = (TEXT_COMMAND_TYPE + 1) * sizeof(std::uintptr_t);
	if (IsReadable(handlers, HANDLERS_SIZE) && handlers[BRACKET_COMMAND_TYPE] == BRACKET_COMMAND_ORIGINAL &&
		IsReadable(reinterpret_cast<const void*>(RECORD_COMMAND_ADDRESS), RECORD_COMMAND_PROLOGUE.size()) &&
		std::memcmp(
			reinterpret_cast<const void*>(RECORD_COMMAND_ADDRESS), RECORD_COMMAND_PROLOGUE.data(), RECORD_COMMAND_PROLOGUE.size()) == 0) {
		DWORD oldProtection{};
		if (VirtualProtect(handlers, HANDLERS_SIZE, PAGE_READWRITE, &oldProtection)) {
			handlers[BRACKET_COMMAND_TYPE] = reinterpret_cast<std::uintptr_t>(&BracketHandler);
			bracketReady = true;
			if (fontsUsable && handlers[TEXT_COMMAND_TYPE] == TEXT_COMMAND_ORIGINAL) {
				handlers[TEXT_COMMAND_TYPE] = reinterpret_cast<std::uintptr_t>(&TextHandler);
				textWrapperReady = true;
			}
			DWORD ignored{};
			VirtualProtect(handlers, HANDLERS_SIZE, oldProtection, &ignored);
			if (textWrapperReady) {
				PatchCall(FONT_SET_ADDRESS, FONT_SET_CODE, reinterpret_cast<const void*>(&FontSetStub), 0xE9);
				PatchCall(FONT_SLOT_ADDRESS, FONT_SLOT_CODE, reinterpret_cast<const void*>(&FontSlotStub), 0xE9);
				auto* method = reinterpret_cast<std::uintptr_t*>(FONT_SCALE_METHOD_ADDRESS);
				if (IsReadable(method, sizeof(*method)) && *method == FONT_SCALE_ORIGINAL &&
					VirtualProtect(method, sizeof(*method), PAGE_READWRITE, &oldProtection)) {
					*method = reinterpret_cast<std::uintptr_t>(&FontScaleStub);
					VirtualProtect(method, sizeof(*method), oldProtection, &ignored);
				}
			}
		}
	}
	return true;
}

bool EspDpi::IsInstalled() noexcept {
	std::scoped_lock lock(installMutex);
	return installed;
}

void EspDpi::RegisterLuaApi(void* luaState) noexcept {
	if (FIND_TABLE(luaState, LUA_REGISTRY_INDEX, _("_LOADED._G.skeetsdk"), 4) != nullptr)
		return;
	GET_FIELD(luaState, -1, _("_set_esp_dpi"));
	const bool registered = GET_TYPE(luaState, -1) == LUA_TYPE_FUNCTION;
	SET_TOP(luaState, -2);
	if (!registered) {
		PUSH_CCLOSURE(luaState, &NativeSetEspDpi, 0);
		SET_FIELD(luaState, -2, _("_set_esp_dpi"));
		PUSH_CCLOSURE(luaState, &NativeStats, 0);
		SET_FIELD(luaState, -2, _("_esp_dpi_stats"));
	}
	SET_TOP(luaState, -2);
	InstallWrapper(luaState);
}
