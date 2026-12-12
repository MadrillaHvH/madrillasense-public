#pragma once

#include <Windows.h>
#include <array>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <mutex>
#include <string>
#include <vector>

namespace Fontawesome {
	bool Install() noexcept;
	bool IsInstalled() noexcept;
	const char* LastError() noexcept;

	void RegisterLuaApi(void* luaState) noexcept;

	constexpr std::uint8_t STYLE_SOLID = 0;
	constexpr std::uint8_t STYLE_REGULAR = 1;
	constexpr std::uint8_t STYLE_BRANDS = 2;

	struct Icon_t {
		std::uint16_t primary;
		std::uint8_t primaryStyle;
		std::uint16_t regular;
		std::uint16_t brands;
	};

	struct Name_t {
		const char* name;
		std::uint16_t icon;
	};

#include "fontawesome_icons.inc"
#include "skCrypter.h"
	constexpr UINT PUA_FIRST = 0xE000;
	constexpr UINT PUA_COUNT = 0x1900;
	constexpr double ICON_SCALE = 0.9;
	inline std::array<std::uint8_t, PUA_COUNT> kindOf{};
	inline std::array<std::uint16_t, PUA_COUNT> realOf{};
	inline std::vector<WCRANGE> extraRanges;
	inline DWORD extraGlyphs = 0;
	inline std::atomic<bool> installed{ false };
	inline const char* lastError = _("not installed");
	inline char errorBuffer[160];

	__forceinline bool Fail(const char* message) noexcept {
		lastError = message;
		return false;
	}

	__forceinline bool FailAt(const char* format, const char* api, unsigned address = 0) noexcept {
		std::snprintf(errorBuffer, sizeof(errorBuffer), format, api, address);
		lastError = errorBuffer;
		return false;
	}

	bool SetKind(UINT codePoint, std::uint8_t style, UINT real) noexcept;
	bool BuildTables();

	struct Glyph_t {
		int style;
		UINT real;
	};

	Glyph_t Classify(UINT ch) noexcept;
	const wchar_t* FaceOf(int style) noexcept;

	struct CachedFont_t {
		LONG height;
		BYTE quality;
		BYTE style;
		HFONT font;
	};

	constexpr std::size_t MAX_CACHED_FONTS = 32;
	inline std::array<CachedFont_t, MAX_CACHED_FONTS> fontCache{};
	inline std::size_t fontCacheSize = 0;
	inline std::mutex fontCacheMutex;
	HFONT FontFor(HDC dc, int style) noexcept;

	class FontScope {
	public:
		FontScope(HDC dc, int style) noexcept : dc(dc) {
			if (const HFONT font = FontFor(dc, style)) {
				previous = SelectObject(dc, font);
			}
		}

		~FontScope() {
			if (previous != nullptr) {
				SelectObject(dc, previous);
			}
		}

		FontScope(const FontScope&) = delete;
		FontScope& operator=(const FontScope&) = delete;

		explicit operator bool() const noexcept {
			return previous != nullptr;
		}

	private:
		HDC dc;
		HGDIOBJ previous = nullptr;
	};

	__forceinline bool GlyphMetricsOf(HDC dc, UINT codePoint, GLYPHMETRICS& metrics) noexcept {
		const MAT2 identity{ { 0, 1 }, { 0, 0 }, { 0, 0 }, { 0, 1 } };
		return GetGlyphOutlineW(dc, codePoint, GGO_METRICS, &metrics, 0, nullptr, &identity) != GDI_ERROR;
	}

	BOOL WINAPI HookGetCharABCWidthsW(HDC dc, UINT first, UINT last, LPABC abc);
	BOOL WINAPI HookGetCharWidth32W(HDC dc, UINT first, UINT last, LPINT widths);

	DWORD WINAPI HookGetGlyphOutlineW(HDC dc, UINT ch, UINT format, LPGLYPHMETRICS metrics, DWORD size, LPVOID buffer, const MAT2* matrix);

	BOOL WINAPI HookExtTextOutW(HDC dc, int x, int y, UINT options, const RECT* rect, LPCWSTR text, UINT count, const INT* dx);

	DWORD WINAPI HookGetFontUnicodeRanges(HDC dc, LPGLYPHSET set);
	const Name_t* FindName(const char* name) noexcept;
	const char* StyleName(int style) noexcept;
	UINT ResolveIcon(std::string spec, std::string& error);
	std::string Utf8(UINT codePoint);
	HMODULE ThisModule() noexcept;
	bool AddFont(HMODULE module, const wchar_t* resource) noexcept;
	bool FaceWorks(int style, UINT sample) noexcept;
	bool PrepareFonts() noexcept;
	bool IsReadable(const void* address, std::size_t size) noexcept;

	struct Site_t {
		std::uintptr_t address;
		const char* api;
		const void* hook;
	};

	inline const Site_t SITES[] = {
		{ 0x4334E29B, _("GetFontUnicodeRanges"), reinterpret_cast<const void*>(&HookGetFontUnicodeRanges) },
		{ 0x4334E2C0, _("GetFontUnicodeRanges"), reinterpret_cast<const void*>(&HookGetFontUnicodeRanges) },
		{ 0x4332F2B9, _("GetCharABCWidthsW"), reinterpret_cast<const void*>(&HookGetCharABCWidthsW) },
		{ 0x433CA6C4, _("GetCharABCWidthsW"), reinterpret_cast<const void*>(&HookGetCharABCWidthsW) },
		{ 0x4332F331, _("GetGlyphOutlineW"), reinterpret_cast<const void*>(&HookGetGlyphOutlineW) },
		{ 0x4332F36F, _("GetGlyphOutlineW"), reinterpret_cast<const void*>(&HookGetGlyphOutlineW) },
		{ 0x433CA6EE, _("GetGlyphOutlineW"), reinterpret_cast<const void*>(&HookGetGlyphOutlineW) },
		{ 0x4332F5E9, _("GetCharWidth32W"), reinterpret_cast<const void*>(&HookGetCharWidth32W) },
		{ 0x433CA6D6, _("GetCharWidth32W"), reinterpret_cast<const void*>(&HookGetCharWidth32W) },
		{ 0x4332F70F, _("ExtTextOutW"), reinterpret_cast<const void*>(&HookExtTextOutW) },
		{ 0x433CAB7A, _("ExtTextOutW"), reinterpret_cast<const void*>(&HookExtTextOutW) },
	};

	bool ReadSite(std::uintptr_t site, bool& relative, std::uintptr_t& target) noexcept;
	bool Redirect(std::uintptr_t site, std::uintptr_t hook) noexcept;
	bool PatchCallSites() noexcept;
	constexpr std::uintptr_t LUA_PUSH_CCLOSURE_ADDRESS = 0x43432F73u;
	constexpr std::uintptr_t LUA_SET_FIELD_ADDRESS = 0x43435B37u;
	constexpr std::uintptr_t LUA_PUSH_STRING_ADDRESS = 0x434370E4u;
	constexpr std::uintptr_t LUA_SET_TOP_ADDRESS = 0x43426BDFu;
	constexpr std::uintptr_t LUA_FIND_TABLE_ADDRESS = 0x43426632u;
	constexpr std::uintptr_t LUA_TYPE_ADDRESS = 0x4343654Au;
	constexpr std::uintptr_t LUA_TO_LSTRING_ADDRESS = 0x43435597u;
	constexpr std::uintptr_t LUA_GET_FIELD_ADDRESS = 0x4342EBA2u;
	constexpr int LUA_REGISTRY_INDEX = -10000;
	constexpr int LUA_TYPE_STRING = 4;
	constexpr int LUA_TYPE_FUNCTION = 6;
	using LuaCFunction = int(__cdecl*)(void*);
	using PushCClosureFn = void(__cdecl*)(void*, LuaCFunction, int);
	using SetFieldFn = void(__cdecl*)(void*, int, const char*);
	using PushStringFn = void(__cdecl*)(void*, const char*);
	using SetTopFn = void(__cdecl*)(void*, int);
	using FindTableFn = const char*(__cdecl*)(void*, int, const char*, int);
	using TypeFn = int(__cdecl*)(void*, int);
	using ToLStringFn = const char*(__cdecl*)(void*, int, std::size_t*);
	using GetFieldFn = void(__cdecl*)(void*, int, const char*);
	inline const auto PUSH_CCLOSURE = reinterpret_cast<PushCClosureFn>(LUA_PUSH_CCLOSURE_ADDRESS);
	inline const auto SET_FIELD = reinterpret_cast<SetFieldFn>(LUA_SET_FIELD_ADDRESS);
	inline const auto PUSH_STRING = reinterpret_cast<PushStringFn>(LUA_PUSH_STRING_ADDRESS);
	inline const auto SET_TOP = reinterpret_cast<SetTopFn>(LUA_SET_TOP_ADDRESS);
	inline const auto FIND_TABLE = reinterpret_cast<FindTableFn>(LUA_FIND_TABLE_ADDRESS);
	inline const auto GET_TYPE = reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS);
	inline const auto TO_LSTRING = reinterpret_cast<ToLStringFn>(LUA_TO_LSTRING_ADDRESS);
	inline const auto GET_FIELD = reinterpret_cast<GetFieldFn>(LUA_GET_FIELD_ADDRESS);

	__forceinline int FailLua(void* luaState, const char* message) noexcept {
		PUSH_STRING(luaState, nullptr);
		PUSH_STRING(luaState, message);
		return 2;
	}

	int __cdecl NativeGetIcon(void* luaState) noexcept;

}
