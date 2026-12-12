#pragma once

#include <Windows.h>
#include <Unknwn.h>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <utility>
#include "skCrypter.h"

namespace EspDpi {
	bool Install() noexcept;
	bool IsInstalled() noexcept;

	void RegisterLuaApi(void* luaState) noexcept;

	constexpr std::uintptr_t DPI_SCALE_ADDRESS = 0x4346D490u;
	constexpr std::uintptr_t RENDERER_POINTER_ADDRESS = 0x4347690Cu;
	constexpr std::uintptr_t RECORD_COMMAND_ADDRESS = 0x433AB0FAu;
	constexpr std::uintptr_t COMMAND_HANDLERS_ADDRESS = 0x4346D690u;
	constexpr int BRACKET_COMMAND_TYPE = 0;
	constexpr std::uintptr_t BRACKET_COMMAND_ORIGINAL = 0x433F0C5Du;
	constexpr std::uint32_t BRACKET_MAGIC[2]{ 0x5D7A1C93u, 0xE5D1A0C7u };

	struct BracketCommand_t {
		std::uint32_t magic[2];
		float scale;
	};

	using RecordCommandFn = void*(__fastcall*)(void*, int, std::size_t);
	using CommandHandlerFn = void(__fastcall*)(void*, const void*);
	constexpr std::array<std::uint8_t, 8> RECORD_COMMAND_PROLOGUE{ 0x53, 0x8B, 0x59, 0x64, 0x55, 0x56, 0x57, 0x8B };
	constexpr std::uintptr_t LOOP_BEGIN_ADDRESS = 0x433AD5FCu;
	constexpr std::uintptr_t AFTER_LOOP_ADDRESS = 0x433AD626u;
	constexpr std::array<std::uint8_t, 6> LOOP_BEGIN_CODE{ 0x8B, 0x35, 0x9C, 0x5A, 0x47, 0x43 };
	constexpr std::array<std::uint8_t, 8> AFTER_LOOP_CODE{ 0xF3, 0x0F, 0x10, 0x05, 0x14, 0x05, 0x47, 0x43 };
	constexpr std::uintptr_t LUA_PUSH_CCLOSURE_ADDRESS = 0x43432F73u;
	constexpr std::uintptr_t LUA_SET_FIELD_ADDRESS = 0x43435B37u;
	constexpr std::uintptr_t LUA_SET_TOP_ADDRESS = 0x43426BDFu;
	constexpr std::uintptr_t LUA_FIND_TABLE_ADDRESS = 0x43426632u;
	constexpr std::uintptr_t LUA_TYPE_ADDRESS = 0x4343654Au;
	constexpr std::uintptr_t LUA_GET_FIELD_ADDRESS = 0x4342EBA2u;
	constexpr std::uintptr_t LUA_LOAD_BUFFER_ADDRESS = 0x43426D2Fu;
	constexpr std::uintptr_t LUA_PCALL_ADDRESS = 0x4342D9B9u;
	constexpr int LUA_REGISTRY_INDEX = -10000;
	constexpr int LUA_TYPE_NUMBER = 3;
	constexpr int LUA_TYPE_FUNCTION = 6;
	using LuaCFunction = int(__cdecl*)(void*);
	using PushCClosureFn = void(__cdecl*)(void*, LuaCFunction, int);
	using SetFieldFn = void(__cdecl*)(void*, int, const char*);
	using SetTopFn = void(__cdecl*)(void*, int);
	using FindTableFn = const char*(__cdecl*)(void*, int, const char*, int);
	using TypeFn = int(__cdecl*)(void*, int);
	using GetFieldFn = void(__cdecl*)(void*, int, const char*);
	using LoadBufferFn = int(__cdecl*)(void*, const char*, std::size_t, const char*);
	using PCallFn = int(__cdecl*)(void*, int, int, int);
	inline const auto PUSH_CCLOSURE = reinterpret_cast<PushCClosureFn>(LUA_PUSH_CCLOSURE_ADDRESS);
	inline const auto SET_FIELD = reinterpret_cast<SetFieldFn>(LUA_SET_FIELD_ADDRESS);
	inline const auto SET_TOP = reinterpret_cast<SetTopFn>(LUA_SET_TOP_ADDRESS);
	inline const auto FIND_TABLE = reinterpret_cast<FindTableFn>(LUA_FIND_TABLE_ADDRESS);
	inline const auto GET_TYPE = reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS);
	inline const auto GET_FIELD = reinterpret_cast<GetFieldFn>(LUA_GET_FIELD_ADDRESS);
	inline const auto LOAD_BUFFER = reinterpret_cast<LoadBufferFn>(LUA_LOAD_BUFFER_ADDRESS);
	inline const auto CALL_PROTECTED = reinterpret_cast<PCallFn>(LUA_PCALL_ADDRESS);

	struct TValue {
		std::uint32_t value;
		std::int32_t type;
	};

	inline std::mutex installMutex;
	inline bool installed = false;
	inline std::atomic<float> espScale{ 1.0f };
	inline bool swapped = false;
	inline std::int32_t* swappedFrameScale = nullptr;
	inline float savedScale = 0.0f;
	bool IsReadable(const void* address, std::size_t size) noexcept;
	inline bool bracketReady = false;

	struct Stats_t {
		std::atomic<std::uint32_t> loops{ 0 };
		std::atomic<std::uint32_t> insideBytes{ 0 };
		std::atomic<std::uint32_t> frameBytes{ 0 };
		std::atomic<std::uint32_t> replayedBegins{ 0 };
		std::atomic<std::uint32_t> replayedEnds{ 0 };
		std::atomic<float> replayScale{ 0.0f };
		std::atomic<float> replayPrevious{ 0.0f };
	};

	inline Stats_t stats;
	inline std::uint32_t loopStartBytes = 0;
	std::uint32_t RecordedBytes() noexcept;
	constexpr int FONT_COUNT = 7;
	constexpr std::size_t FONT_DESCRIPTOR_SIZE = 0x18;
	constexpr std::size_t FONT_DESCRIPTOR_BASE_SIZE = 0x10;
	constexpr std::size_t FONT_DESCRIPTOR_PARAMETER = 0x14;
	constexpr std::size_t FONT_BUILT_SCALE_OFFSET = 0x104;
	constexpr std::size_t SCALED_FONTS_OFFSET = 0x15C;
	constexpr std::size_t FONT_LOCK_OFFSET = 0xA8;
	constexpr std::uintptr_t CREATE_FONT_ADDRESS = 0x4334E194u;
	constexpr std::uintptr_t REFRESH_FONT_ADDRESS = 0x4334A887u;
	constexpr std::array<std::uint8_t, 3> CREATE_FONT_PROLOGUE{ 0x55, 0x8B, 0xEC };
	constexpr std::array<std::uint8_t, 8> REFRESH_FONT_PROLOGUE{ 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x14, 0x33, 0xC0 };

	struct FontSlot_t {
		void* font;
		IUnknown* texture;
		std::uint32_t extra;
	};

	static_assert(sizeof(FontSlot_t) == 12);
	using FontSet = std::array<FontSlot_t, FONT_COUNT>;
	using CreateFontFn = void*(__fastcall*)(void*, int, int);
	using RefreshFontFn = void(__fastcall*)(void*, FontSlot_t*);
	using FontReleaseFn = void(__thiscall*)(void*);
	using FontDirtyFn = bool(__thiscall*)(void*);
	inline bool fontsUsable = false;
	inline bool textWrapperReady = false;
	inline FontSet espFonts{};
	inline float espFontsScale = 0.0f;
	inline bool espFontsFailed = false;

	template <typename Fn>
	Fn Method(void* object, std::size_t offset) noexcept {
		return *reinterpret_cast<Fn*>(*static_cast<std::uint8_t**>(object) + offset);
	}

	void ReleaseFonts(FontSet& fonts) noexcept;
	bool BuildEspFonts(std::uint8_t* backend, float scale) noexcept;
	void SwapFonts(std::uint8_t* backend) noexcept;
	void RefreshDirtyFonts(std::uint8_t* backend) noexcept;
	constexpr int TEXT_COMMAND_TYPE = 10;
	constexpr std::uintptr_t TEXT_COMMAND_ORIGINAL = 0x433CC8FCu;
	constexpr std::uintptr_t CACHE_GLYPHS_ADDRESS = 0x43342F16u;
	constexpr std::array<std::uint8_t, 6> CACHE_GLYPHS_PROLOGUE{ 0x8B, 0x49, 0x04, 0x85, 0xC9, 0x74 };

	struct TextSpan_t {
		const wchar_t* text;
		std::uint32_t length;
	};

	using CacheGlyphsFn = void(__thiscall*)(void*, const TextSpan_t*, std::uint32_t);
	inline bool replayFontsSwapped = false;
	void __fastcall TextHandler(void* object, const void* data) noexcept;
	constexpr std::uintptr_t FONT_SET_ADDRESS = 0x434172ECu;
	constexpr std::uintptr_t FONT_SET_RESUME_ADDRESS = 0x434172F4u;
	constexpr std::array<std::uint8_t, 8> FONT_SET_CODE{ 0xF7, 0x44, 0x24, 0x04, 0x00, 0x01, 0x00, 0x00 };
	constexpr std::size_t UNSCALED_FONTS_OFFSET = 0x108;
	constexpr std::uint32_t UNSCALED_FONT_FLAG = 0x100;
	inline std::atomic<DWORD> recordingEspThread{ 0 };
	inline float recordingEspScale = 0.0f;
	void* __cdecl SelectFontSet(std::uint8_t* backend, std::uint32_t flags) noexcept;
	void FontSetStub();
	constexpr std::uintptr_t FONT_SLOT_ADDRESS = 0x4336C370u;
	constexpr std::array<std::uint8_t, 8> FONT_SLOT_CODE{ 0xF3, 0x0F, 0x10, 0x81, 0x04, 0x01, 0x00, 0x00 };
	constexpr std::uintptr_t FONT_SCALE_METHOD_ADDRESS = 0x4346F4F0u;
	constexpr std::uintptr_t FONT_SCALE_ORIGINAL = 0x4335BCB2u;
	void FontSlotStub();
	bool __cdecl SelectedFontScale(float* scale) noexcept;
	void FontScaleStub();
	inline bool replayScaled = false;
	inline SRWLOCK* replayLock = nullptr;
	inline float replaySavedBuiltScale = 0.0f;
	void __fastcall BracketHandler(void* object, const void* data) noexcept;
	bool RecordBracket(float scale) noexcept;
	inline bool bracketOpen = false;
	void __cdecl BeginEsp(std::int32_t* frameScale) noexcept;
	void __cdecl EndEsp(std::int32_t* frameScale) noexcept;
	void LoopBeginStub();
	void AfterLoopStub();

	template <std::size_t N>
	bool PatchCall(
		std::uintptr_t address, const std::array<std::uint8_t, N>& expected, const void* stub, std::uint8_t opcode = 0xE8) noexcept {
		static_assert(N >= 5);
		auto* target = reinterpret_cast<std::uint8_t*>(address);
		if (!IsReadable(target, N) || std::memcmp(target, expected.data(), N) != 0)
			return false;
		std::array<std::uint8_t, N> code{};
		code.fill(0x90);
		code[0] = opcode;
		const auto relative = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(stub) - (address + 5));
		std::memcpy(code.data() + 1, &relative, sizeof(relative));
		DWORD oldProtection{};
		if (!VirtualProtect(target, N, PAGE_EXECUTE_READWRITE, &oldProtection))
			return false;
		std::memcpy(target, code.data(), N);
		DWORD ignored{};
		VirtualProtect(target, N, oldProtection, &ignored);
		FlushInstructionCache(GetCurrentProcess(), target, N);
		return true;
	}

	template <std::size_t N>
	void Restore(std::uintptr_t address, const std::array<std::uint8_t, N>& original) noexcept {
		auto* target = reinterpret_cast<std::uint8_t*>(address);
		DWORD oldProtection{};
		if (!VirtualProtect(target, N, PAGE_EXECUTE_READWRITE, &oldProtection))
			return;
		std::memcpy(target, original.data(), N);
		DWORD ignored{};
		VirtualProtect(target, N, oldProtection, &ignored);
		FlushInstructionCache(GetCurrentProcess(), target, N);
	}

	int __cdecl NativeSetEspDpi(void* luaState) noexcept;
	int __cdecl NativeStats(void* luaState) noexcept;

	inline const auto& WRAPPER_SOURCE = _(R"LUA(
local sdk = skeetsdk
if sdk._esp_dpi_installed ~= nil then return end
if type(ui) ~= "table" or type(ui.new_combobox) ~= "function" then return end
sdk._esp_dpi_installed = true
local set = sdk._set_esp_dpi
local scales = { ["100%"] = 1, ["125%"] = 1.25, ["150%"] = 1.5, ["175%"] = 1.75, ["200%"] = 2, ["Same as menu"] = 0 }
local control = ui.new_combobox("MISC", "Settings", "ESP DPI scale", "100%", "125%", "150%", "175%", "200%", "Same as menu")
-- Every script load or unload makes the control again: bring the choice back from before.
local memory = type(sdk.persist) == "table" and sdk.persist("esp_dpi") or nil
if memory ~= nil and scales[memory.choice] ~= nil then ui.set(control, memory.choice) end
local function apply()
    local choice = ui.get(control)
    set(scales[choice] or 1)
    if memory ~= nil then memory.choice = choice end
end
ui.set_callback(control, apply)
apply()
)LUA");

	inline bool installingWrapper = false;
	void InstallWrapper(void* luaState) noexcept;

}
