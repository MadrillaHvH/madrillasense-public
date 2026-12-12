#include "fontawesome.hpp"

bool Fontawesome::SetKind(UINT codePoint, std::uint8_t style, UINT real) noexcept {
	const UINT index = codePoint - PUA_FIRST;
	if (index >= PUA_COUNT || kindOf[index] != 0)
		return false;
	kindOf[index] = static_cast<std::uint8_t>(style + 1);
	realOf[index] = real != codePoint ? static_cast<std::uint16_t>(real) : std::uint16_t{ 0 };
	return true;
}

bool Fontawesome::BuildTables() {
	kindOf.fill(0);
	realOf.fill(0);
	for (const Icon_t& icon : ICONS) {
		if (!SetKind(icon.primary, icon.primaryStyle, icon.primary))
			return false;
		if (icon.regular != 0 && !SetKind(icon.regular, STYLE_REGULAR, icon.primary))
			return false;
		if (icon.brands != 0 && !SetKind(icon.brands, STYLE_BRANDS, icon.primary)) {
			return false;
		}
	}
	extraRanges.clear();
	extraGlyphs = 0;
	for (UINT i = 0; i < PUA_COUNT;) {
		if (kindOf[i] == 0) {
			++i;
			continue;
		}
		UINT run = i;
		while (run < PUA_COUNT && kindOf[run] != 0) {
			++run;
		}
		WCRANGE range{};
		range.wcLow = static_cast<WCHAR>(PUA_FIRST + i);
		range.cGlyphs = static_cast<USHORT>(run - i);
		extraRanges.push_back(range);
		extraGlyphs += run - i;
		i = run;
	}
	return !extraRanges.empty();
}

Fontawesome::Glyph_t Fontawesome::Classify(UINT ch) noexcept {
	if (!installed.load(std::memory_order_acquire))
		return { -1, ch };
	const UINT index = ch - PUA_FIRST;
	if (index >= PUA_COUNT || kindOf[index] == 0)
		return { -1, ch };
	return { kindOf[index] - 1, realOf[index] != 0 ? realOf[index] : ch };
}

const wchar_t* Fontawesome::FaceOf(int style) noexcept {
	switch (style) {
	case STYLE_SOLID:
		return FACE_SOLID;
	case STYLE_REGULAR:
		return FACE_REGULAR;
	default:
		return FACE_BRANDS;
	}
}

HFONT Fontawesome::FontFor(HDC dc, int style) noexcept {
	const HGDIOBJ current = GetCurrentObject(dc, OBJ_FONT);
	LOGFONTW base{};
	if (current == nullptr || GetObjectW(current, sizeof(base), &base) != static_cast<int>(sizeof(base)))
		return nullptr;
	const LONG height = base.lfHeight != 0 ? base.lfHeight : -12;
	LONG target = static_cast<LONG>(std::lround(static_cast<double>(height) * ICON_SCALE));
	if (target == 0) {
		target = height < 0 ? -1 : 1;
	}

	std::lock_guard lock(fontCacheMutex);
	for (std::size_t i = 0; i < fontCacheSize; ++i) {
		const CachedFont_t& cached = fontCache[i];
		if (cached.height == target && cached.quality == base.lfQuality && cached.style == style) {
			return cached.font;
		}
	}
	if (fontCacheSize == fontCache.size())
		return nullptr;

	LOGFONTW wanted{};
	wanted.lfHeight = target;
	wanted.lfWeight = FW_NORMAL;
	wanted.lfCharSet = DEFAULT_CHARSET;
	wanted.lfOutPrecision = OUT_DEFAULT_PRECIS;
	wanted.lfClipPrecision = CLIP_DEFAULT_PRECIS;
	wanted.lfQuality = base.lfQuality;
	wanted.lfPitchAndFamily = DEFAULT_PITCH | FF_DONTCARE;
	const wchar_t* face = FaceOf(style);
	std::size_t length = 0;
	while (face[length] != L'\0' && length + 1 < LF_FACESIZE) {
		wanted.lfFaceName[length] = face[length];
		++length;
	}
	const HFONT font = CreateFontIndirectW(&wanted);
	if (font == nullptr)
		return nullptr;
	fontCache[fontCacheSize++] = { target, base.lfQuality, static_cast<BYTE>(style), font };
	return font;
}

BOOL WINAPI Fontawesome::HookGetCharABCWidthsW(HDC dc, UINT first, UINT last, LPABC abc) {
	if (first == last) {
		const Glyph_t glyph = Classify(first);
		if (glyph.style >= 0) {
			const FontScope scope(dc, glyph.style);
			if (scope) {
				if (GetCharABCWidthsW(dc, glyph.real, glyph.real, abc))
					return TRUE;
				GLYPHMETRICS metrics{};
				if (!GlyphMetricsOf(dc, glyph.real, metrics))
					return FALSE;
				abc->abcA = metrics.gmptGlyphOrigin.x;
				abc->abcB = metrics.gmBlackBoxX;
				abc->abcC = metrics.gmCellIncX - abc->abcA - static_cast<int>(abc->abcB);
				return TRUE;
			}
		}
	}
	return GetCharABCWidthsW(dc, first, last, abc);
}

BOOL WINAPI Fontawesome::HookGetCharWidth32W(HDC dc, UINT first, UINT last, LPINT widths) {
	if (first == last) {
		const Glyph_t glyph = Classify(first);
		if (glyph.style >= 0) {
			const FontScope scope(dc, glyph.style);
			if (scope) {
				if (GetCharWidth32W(dc, glyph.real, glyph.real, widths))
					return TRUE;
				GLYPHMETRICS metrics{};
				if (!GlyphMetricsOf(dc, glyph.real, metrics))
					return FALSE;
				*widths = metrics.gmCellIncX;
				return TRUE;
			}
		}
	}
	return GetCharWidth32W(dc, first, last, widths);
}

DWORD WINAPI Fontawesome::HookGetGlyphOutlineW(
	HDC dc, UINT ch, UINT format, LPGLYPHMETRICS metrics, DWORD size, LPVOID buffer, const MAT2* matrix) {
	if ((format & GGO_GLYPH_INDEX) == 0) {
		const Glyph_t glyph = Classify(ch);
		if (glyph.style >= 0) {
			const FontScope scope(dc, glyph.style);
			if (scope)
				return GetGlyphOutlineW(dc, glyph.real, format, metrics, size, buffer, matrix);
		}
	}
	return GetGlyphOutlineW(dc, ch, format, metrics, size, buffer, matrix);
}

BOOL WINAPI Fontawesome::HookExtTextOutW(HDC dc, int x, int y, UINT options, const RECT* rect, LPCWSTR text, UINT count, const INT* dx) {
	if (text != nullptr && count == 1) {
		const Glyph_t glyph = Classify(text[0]);
		if (glyph.style >= 0) {
			TEXTMETRICW base{};
			const bool haveBase = GetTextMetricsW(dc, &base) != FALSE;
			const FontScope scope(dc, glyph.style);
			if (scope) {
				TEXTMETRICW icon{};
				if (haveBase && (GetTextAlign(dc) & TA_BASELINE) == 0 && GetTextMetricsW(dc, &icon)) {
					y += base.tmAscent - icon.tmAscent;
				}
				const wchar_t real = static_cast<wchar_t>(glyph.real);
				return ExtTextOutW(dc, x, y, options, rect, &real, 1, dx);
			}
		}
	}
	return ExtTextOutW(dc, x, y, options, rect, text, count, dx);
}

DWORD WINAPI Fontawesome::HookGetFontUnicodeRanges(HDC dc, LPGLYPHSET set) {
	const DWORD original = GetFontUnicodeRanges(dc, set);
	if (original == 0 || !installed.load(std::memory_order_acquire))
		return original;
	const DWORD extra = static_cast<DWORD>(extraRanges.size() * sizeof(WCRANGE));
	if (set == nullptr)
		return original + extra;
	WCRANGE* out = set->ranges + set->cRanges;
	std::memcpy(out, extraRanges.data(), extra);
	set->cRanges += static_cast<DWORD>(extraRanges.size());
	set->cGlyphsSupported += extraGlyphs;
	set->cbThis += extra;
	return original + extra;
}

const Fontawesome::Name_t* Fontawesome::FindName(const char* name) noexcept {
	std::size_t low = 0;
	std::size_t high = std::size(NAMES);
	while (low < high) {
		const std::size_t mid = low + (high - low) / 2;
		const int order = std::strcmp(NAMES[mid].name, name);
		if (order == 0)
			return &NAMES[mid];
		if (order < 0) {
			low = mid + 1;
		} else {
			high = mid;
		}
	}
	return nullptr;
}

const char* Fontawesome::StyleName(int style) noexcept {
	return style == STYLE_SOLID ? _("solid") : style == STYLE_REGULAR ? _("regular") : _("brands");
}

UINT Fontawesome::ResolveIcon(std::string spec, std::string& error) {
	for (char& c : spec) {
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	}
	int wanted = -1;
	const std::size_t slash = spec.find('/');
	if (slash != std::string::npos) {
		const std::string style = spec.substr(0, slash);
		spec.erase(0, slash + 1);
		if (style == _("solid") || style == _("fas")) {
			wanted = STYLE_SOLID;
		} else if (style == _("regular") || style == _("far")) {
			wanted = STYLE_REGULAR;
		} else if (style == _("brands") || style == _("fab")) {
			wanted = STYLE_BRANDS;
		} else {
			error = _("unknown style '") + style + _("' (use solid, regular or brands)");
			return 0;
		}
	}
	if (spec.compare(0, 3, _("fa-")) == 0) {
		spec.erase(0, 3);
	}
	const Name_t* found = FindName(spec.c_str());
	if (found == nullptr) {
		error = _("unknown icon '") + spec + _("'");
		return 0;
	}
	const Icon_t& icon = ICONS[found->icon];
	if (wanted < 0 || wanted == icon.primaryStyle)
		return icon.primary;
	const UINT alias = wanted == STYLE_REGULAR ? icon.regular : wanted == STYLE_BRANDS ? icon.brands : 0;
	if (alias != 0)
		return alias;
	error = _("icon '") + spec + _("' has no ") + StyleName(wanted) + _(" style (it has ") + StyleName(icon.primaryStyle);
	if (icon.regular != 0) {
		error += _(", regular");
	}
	if (icon.brands != 0) {
		error += _(", brands");
	}
	error += _(")");
	return 0;
}

std::string Fontawesome::Utf8(UINT codePoint) {
	std::string out;
	out += static_cast<char>(0xE0 | (codePoint >> 12));
	out += static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F));
	out += static_cast<char>(0x80 | (codePoint & 0x3F));
	return out;
}

HMODULE Fontawesome::ThisModule() noexcept {
	HMODULE module = nullptr;
	GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
		reinterpret_cast<LPCWSTR>(&ThisModule), &module);
	return module;
}

bool Fontawesome::AddFont(HMODULE module, const wchar_t* resource) noexcept {
	const HRSRC found = FindResourceW(module, resource, MAKEINTRESOURCEW(10));
	if (found == nullptr)
		return false;
	const HGLOBAL loaded = LoadResource(module, found);
	const DWORD size = SizeofResource(module, found);
	const void* data = loaded != nullptr ? LockResource(loaded) : nullptr;
	if (data == nullptr || size == 0)
		return false;
	DWORD fonts = 0;
	return AddFontMemResourceEx(const_cast<void*>(data), size, nullptr, &fonts) != nullptr && fonts > 0;
}

bool Fontawesome::FaceWorks(int style, UINT sample) noexcept {
	const HDC dc = CreateCompatibleDC(nullptr);
	if (dc == nullptr)
		return false;
	LOGFONTW wanted{};
	wanted.lfHeight = -16;
	wanted.lfWeight = FW_NORMAL;
	wanted.lfCharSet = DEFAULT_CHARSET;
	const wchar_t* face = FaceOf(style);
	for (std::size_t i = 0; face[i] != L'\0' && i + 1 < LF_FACESIZE; ++i) {
		wanted.lfFaceName[i] = face[i];
	}
	const HFONT font = CreateFontIndirectW(&wanted);
	bool works = false;
	if (font != nullptr) {
		const HGDIOBJ previous = SelectObject(dc, font);
		wchar_t actual[LF_FACESIZE]{};
		GetTextFaceW(dc, LF_FACESIZE, actual);
		WORD index = 0xFFFF;
		const wchar_t character = static_cast<wchar_t>(sample);
		works =
			_wcsicmp(actual, face) == 0 && GetGlyphIndicesW(dc, &character, 1, &index, GGI_MARK_NONEXISTING_GLYPHS) == 1 && index != 0xFFFF;
		SelectObject(dc, previous);
		DeleteObject(font);
	}
	DeleteDC(dc);
	return works;
}

bool Fontawesome::PrepareFonts() noexcept {
	try {
		if (!BuildTables())
			return Fail(_("the icon table is not consistent"));
		const HMODULE module = ThisModule();
		if (module == nullptr)
			return Fail(_("cannot find this module"));
		if (!AddFont(module, _(L"FA_SOLID")))
			return Fail(_("cannot load the Font Awesome solid font"));
		if (!AddFont(module, _(L"FA_REGULAR")))
			return Fail(_("cannot load the Font Awesome regular font"));
		if (!AddFont(module, _(L"FA_BRANDS")))
			return Fail(_("cannot load the Font Awesome brands font"));
		std::string ignored;
		const UINT car = ResolveIcon(_("solid/car"), ignored);
		const UINT heart = ResolveIcon(_("solid/heart"), ignored);
		const UINT discord = ResolveIcon(_("brands/discord"), ignored);
		if (car == 0 || heart == 0 || discord == 0)
			return Fail(_("the icon table has no car, heart or discord"));
		if (!FaceWorks(STYLE_SOLID, car))
			return Fail(_("Windows did not accept the Font Awesome solid font"));
		if (!FaceWorks(STYLE_REGULAR, heart))
			return Fail(_("Windows did not accept the Font Awesome regular font"));
		if (!FaceWorks(STYLE_BRANDS, discord))
			return Fail(_("Windows did not accept the Font Awesome brands font"));
		return true;
	} catch (...) {
		return Fail(_("out of memory"));
	}
}

bool Fontawesome::IsReadable(const void* address, std::size_t size) noexcept {
	MEMORY_BASIC_INFORMATION memory{};
	if (VirtualQuery(address, &memory, sizeof(memory)) != sizeof(memory))
		return false;
	if (memory.State != MEM_COMMIT || (memory.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
		return false;
	const auto begin = reinterpret_cast<std::uintptr_t>(address);
	const auto end = reinterpret_cast<std::uintptr_t>(memory.BaseAddress) + memory.RegionSize;
	return begin + size <= end;
}

bool Fontawesome::ReadSite(std::uintptr_t site, bool& relative, std::uintptr_t& target) noexcept {
	const auto* code = reinterpret_cast<const std::uint8_t*>(site);
	if (!IsReadable(code, 5))
		return false;
	std::int32_t value = 0;
	std::memcpy(&value, code + 1, sizeof(value));
	if (code[0] == 0xE8 || code[0] == 0xE9) {
		relative = true;
		target = site + 5 + static_cast<std::uintptr_t>(value);
		return true;
	}
	if ((code[0] >= 0xB8 && code[0] <= 0xBF) || code[0] == 0x68) {
		relative = false;
		target = static_cast<std::uintptr_t>(static_cast<std::uint32_t>(value));
		return true;
	}
	return false;
}

bool Fontawesome::Redirect(std::uintptr_t site, std::uintptr_t hook) noexcept {
	bool relative = false;
	std::uintptr_t target = 0;
	if (!ReadSite(site, relative, target))
		return false;
	auto* code = reinterpret_cast<std::uint8_t*>(site);
	DWORD oldProtection{};
	if (!VirtualProtect(code, 5, PAGE_EXECUTE_READWRITE, &oldProtection))
		return false;
	const auto operand = relative ? static_cast<std::uint32_t>(hook - site - 5) : static_cast<std::uint32_t>(hook);
	std::memcpy(code + 1, &operand, sizeof(operand));
	DWORD ignored{};
	VirtualProtect(code, 5, oldProtection, &ignored);
	FlushInstructionCache(GetCurrentProcess(), code, 5);
	return true;
}

bool Fontawesome::PatchCallSites() noexcept {
	const HMODULE gdi = GetModuleHandleW(_(L"gdi32.dll"));
	if (gdi == nullptr)
		return Fail(_("gdi32.dll is not loaded"));
	for (const Site_t& site : SITES) {
		const auto expected = reinterpret_cast<std::uintptr_t>(GetProcAddress(gdi, site.api));
		if (expected == 0)
			return FailAt(_("gdi32 has no %s"), site.api);
		bool relative = false;
		std::uintptr_t target = 0;
		if (!ReadSite(site.address, relative, target) || target != expected) {
			return FailAt(_("the reference to %s at 0x%08X is not where it should be"), site.api, static_cast<unsigned>(site.address));
		}
	}
	for (const Site_t& site : SITES) {
		if (!Redirect(site.address, reinterpret_cast<std::uintptr_t>(site.hook))) {
			return FailAt(_("cannot patch the reference to %s at 0x%08X"), site.api, static_cast<unsigned>(site.address));
		}
	}
	return true;
}

int __cdecl Fontawesome::NativeGetIcon(void* luaState) noexcept {
	try {
		if (GET_TYPE(luaState, 1) != LUA_TYPE_STRING)
			return FailLua(luaState, _("bad argument #1 to 'get_icon' (icon name expected)"));
		std::size_t length = 0;
		const char* text = TO_LSTRING(luaState, 1, &length);
		if (text == nullptr || length == 0 || length > 64)
			return FailLua(luaState, _("bad argument #1 to 'get_icon' (icon name expected)"));
		if (!installed.load(std::memory_order_acquire)) {
			const std::string message = std::string(_("Font Awesome is not available: ")) + lastError;
			return FailLua(luaState, message.c_str());
		}
		std::string error;
		const UINT codePoint = ResolveIcon(std::string(text, length), error);
		if (codePoint == 0)
			return FailLua(luaState, error.c_str());
		PUSH_STRING(luaState, Utf8(codePoint).c_str());
		return 1;
	} catch (...) {
		return FailLua(luaState, _("out of memory"));
	}
}

bool Fontawesome::Install() noexcept {
	if (installed.load(std::memory_order_acquire))
		return true;
	if (!PrepareFonts())
		return false;
	if (!PatchCallSites())
		return false;
	installed.store(true, std::memory_order_release);
	lastError = _("");
	return true;
}

bool Fontawesome::IsInstalled() noexcept {
	return installed.load(std::memory_order_acquire);
}

const char* Fontawesome::LastError() noexcept {
	return lastError;
}

void Fontawesome::RegisterLuaApi(void* luaState) noexcept {
	if (FIND_TABLE(luaState, LUA_REGISTRY_INDEX, _("_LOADED._G.skeetsdk"), 4) != nullptr)
		return;
	GET_FIELD(luaState, -1, _("get_icon"));
	const bool registered = GET_TYPE(luaState, -1) == LUA_TYPE_FUNCTION;
	SET_TOP(luaState, -2);
	if (!registered) {
		PUSH_CCLOSURE(luaState, &NativeGetIcon, 0);
		SET_FIELD(luaState, -2, _("get_icon"));
	}
	SET_TOP(luaState, -2);
}
