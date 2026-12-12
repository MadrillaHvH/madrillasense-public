#pragma once

#include <Windows.h>
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "skCrypter.h"

namespace ConfigScripts {
	bool Install() noexcept;
	void Remove() noexcept;
	bool IsInstalled() noexcept;

	void RefreshScriptListOnChange() noexcept;

	constexpr std::uintptr_t SAVE_HANDLER_ADDRESS = 0x433B5919u;
	constexpr std::uintptr_t LOAD_HANDLER_ADDRESS = 0x43383015u;
	constexpr std::uintptr_t SERIALIZER_ADDRESS = 0x433D0EB1u;
	constexpr std::uintptr_t LOAD_CONFIG_ADDRESS = 0x433ED806u;
	constexpr std::uintptr_t LOAD_LUA_ADDRESS = 0x43419B27u;
	constexpr std::uintptr_t UNLOAD_LUA_ADDRESS = 0x433DF341u;
	constexpr std::uintptr_t IS_LUA_LOADED_ADDRESS = 0x43347065u;
	constexpr std::uintptr_t UPDATE_LUA_INFO_ADDRESS = 0x433F1A21u;
	constexpr std::uintptr_t LUA_SLOT_ADDRESS = 0x433CBCBBu;
	constexpr std::uintptr_t RESIZE_VECTOR_ADDRESS = 0x433E1218u;
	constexpr std::uintptr_t FIND_UNIT_ADDRESS = 0x43367569u;
	constexpr std::uintptr_t LUA_RECORDS_ADDRESS = 0x43479760u;
	constexpr std::uintptr_t VALUE_OFFSET_TABLE_ADDRESS = 0x43472DCCu;
	constexpr std::size_t LUA_RECORD_SIZE = 28;
	constexpr std::uintptr_t NAME_TO_UTF8_ADDRESS = 0x433FAB07u;
	constexpr std::array<std::uint8_t, 6> FRAME_PROLOGUE{ 0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8 };
	constexpr std::array<std::uint8_t, 7> SERIALIZER_PROLOGUE{ 0x53, 0x55, 0x57, 0x8B, 0xDA, 0x8B, 0xE9 };

	constexpr std::uint32_t Fnv1a(const char* text) noexcept {
		std::uint32_t hash = 0x811C9DC5u;
		for (; *text != '\0'; ++text) {
			hash = (hash ^ static_cast<std::uint8_t>(*text)) * 0x01000193u;
		}
		return hash;
	}

	constexpr std::uint32_t CONFIG_SIGNATURE = 0xDEC00D60u;
	constexpr std::size_t CONFIG_HEADER_SIZE = 12;
	constexpr std::size_t UNIT_HEADER_SIZE = 8;
	constexpr std::uint16_t UNIT_TYPE_ARRAY = 6;
	inline const std::uint32_t SCRIPTS_UNIT_HASH = Fnv1a(_("skeetsdk.config.scripts"));
	constexpr std::uint8_t SCRIPTS_FORMAT = 1;
	constexpr std::size_t MAX_UNIT_PAYLOAD = 0xFFFF;
	constexpr std::size_t TAB_SCRIPTS_BEGIN = 0x98;
	constexpr std::size_t TAB_SCRIPTS_END = 0x9C;
	constexpr std::size_t TAB_LISTBOX = 0xC0;
	constexpr std::size_t SCRIPT_ENTRY_SIZE = 0x20;
	constexpr std::size_t SCRIPT_ON_STARTUP = 0x08;
	constexpr std::size_t SCRIPT_NAME = 0x0C;
	constexpr std::size_t LISTBOX_ITEMS = 0x90;
	constexpr std::size_t LISTBOX_ITEM_SIZE = 0x14;
	constexpr std::uint32_t LISTBOX_ACTIVE_FLAG = 0x80000000u;
	constexpr bool KEEP_STARTUP_SCRIPTS = true;
	constexpr bool REAPPLY_AFTER_SCRIPT_CHANGES = false;
	constexpr bool DIAGNOSTICS = false;

	struct Vector_t {
		std::uint8_t* first;
		std::uint8_t* last;
		std::uint8_t* end;
	};

	using ButtonFn = unsigned(__thiscall*)(void*, int);
	using SerializeFn = int(__fastcall*)(void*, void*);
	using LoadConfigFn = void(__fastcall*)(void*, void*, std::size_t);
	using LoadLuaFn = bool(__thiscall*)(const wchar_t*);
	using IsLuaLoadedFn = bool(__thiscall*)(const void*);
	using UpdateLuaInfoFn = void(__thiscall*)(void*);
	using LuaSlotFn = void**(__cdecl*)();
	using ResizeVectorFn = void(__thiscall*)(Vector_t*, std::size_t);
	using FindUnitFn = const void*(__fastcall*)(const void*, std::uint32_t, const void*);
	using NameToUtf8Fn = int(__thiscall*)(const void*, char*, int);

	struct InlineHook_t {
		std::uintptr_t target{};
		std::array<std::uint8_t, 16> originalBytes{};
		std::size_t patchSize{};
		std::uint8_t* trampoline{};
	};

	struct HookState_t {
		std::mutex mutex;
		bool installed{};
		InlineHook_t saveHook{};
		InlineHook_t loadHook{};
		InlineHook_t serializeHook{};
		InlineHook_t loadConfigHook{};
		ButtonFn originalSave{};
		ButtonFn originalLoad{};
		SerializeFn originalSerialize{};
		LoadConfigFn originalLoadConfig{};
		LoadLuaFn loadLua{};
		LoadLuaFn unloadLua{};
		IsLuaLoadedFn isLuaLoaded{};
		UpdateLuaInfoFn updateLuaInfo{};
		LuaSlotFn luaSlot{};
		ResizeVectorFn resizeVector{};
	};

	inline HookState_t hookState;

	struct Session_t {
		void* savingTab{};
		void* loadingTab{};
	};

	inline Session_t session;

	struct ScopedSlot_t {
		void*& slot;
		void* previous;

		ScopedSlot_t(void*& target, void* value) noexcept : slot(target), previous(target) {
			slot = value;
		}

		~ScopedSlot_t() {
			slot = previous;
		}

		ScopedSlot_t(const ScopedSlot_t&) = delete;
		ScopedSlot_t& operator=(const ScopedSlot_t&) = delete;
	};

	template <typename T>
	T& At(void* base, std::size_t offset) noexcept {
		return *reinterpret_cast<T*>(static_cast<std::uint8_t*>(base) + offset);
	}

	bool IsReadable(const void* address, std::size_t size) noexcept;

	__forceinline bool HasBytes(std::uintptr_t address, const std::uint8_t* expected, std::size_t size) noexcept {
		const auto* bytes = reinterpret_cast<const std::uint8_t*>(address);
		return IsReadable(bytes, size) && std::memcmp(bytes, expected, size) == 0;
	}

	struct ScriptTable_t {
		std::uint8_t* begin{};
		std::size_t count{};

		std::uint8_t* Entry(std::size_t index) const noexcept {
			return begin + index * SCRIPT_ENTRY_SIZE;
		}
	};

	ScriptTable_t Scripts(void* tab) noexcept;
	std::wstring NameOf(std::uint8_t* entry);

	__forceinline bool IsLoaded(std::uint8_t* entry) noexcept {
		return hookState.isLuaLoaded(entry + SCRIPT_NAME);
	}

	std::uint32_t* FindListItem(void* tab, std::size_t scriptIndex) noexcept;
	void LoadScript(void* tab, std::size_t index, std::uint8_t* entry) noexcept;
	void UnloadScript(void* tab, std::size_t index, std::uint8_t* entry) noexcept;

	__forceinline bool Contains(const std::vector<std::wstring>& names, const std::wstring& name) {
		for (const std::wstring& candidate : names) {
			if (_wcsicmp(candidate.c_str(), name.c_str()) == 0) {
				return true;
			}
		}
		return false;
	}

	bool ApplyScripts(void* tab, const std::vector<std::wstring>& wanted);
	bool BuildPayload(void* tab, std::vector<std::uint8_t>& payload);
	std::optional<std::vector<std::wstring>> DecodePayload(const std::uint8_t* data, std::size_t size);
	std::optional<std::vector<std::wstring>> FindScriptsUnit(const std::uint8_t* blob, std::size_t size);
	void AppendScriptsUnit(Vector_t* blob, void* tab);

	struct ControlInfo_t {
		std::uint32_t hash{};
		unsigned type{};
		unsigned size{};
		std::uint32_t value{};
		std::uint32_t saved{};
		bool comparable{};
		bool hasUnit{};
		wchar_t name[56]{};
	};

	void ControlName(const std::uint8_t* record, wchar_t (&out)[56]) noexcept;
	std::vector<ControlInfo_t> CollectControls(const std::uint8_t* blob, std::size_t size, bool withNames);
	void ReportScriptValues(const char* when, const std::uint8_t* blob, std::size_t size, bool withNames) noexcept;

	struct DelayedCheck_t {
		std::vector<std::uint8_t> blob;
		unsigned delayMs;
		const char* label;
	};

	DWORD WINAPI DelayedCheckThread(LPVOID parameter) noexcept;
	void ScheduleDelayedCheck(const std::uint8_t* blob, std::size_t size, unsigned delayMs, const char* label) noexcept;
	unsigned __fastcall SaveHandlerHook(void* tab, void*, int argument) noexcept;
	int __fastcall SerializeHook(void* defaults, void* output) noexcept;
	void __fastcall LoadConfigHook(void* menu, void* data, std::size_t size) noexcept;
	unsigned __fastcall LoadHandlerHook(void* tab, void*, int argument) noexcept;
	void WriteJump(std::uint8_t* source, const void* destination) noexcept;

	template <typename Fn, std::size_t N>
	bool InstallHook(InlineHook_t& hook, std::uintptr_t address, const std::array<std::uint8_t, N>& prologue, const void* replacement,
		Fn& original) noexcept {
		static_assert(N >= 5 && N <= 16);
		if (!HasBytes(address, prologue.data(), N))
			return false;
		auto* target = reinterpret_cast<std::uint8_t*>(address);
		auto* trampoline = static_cast<std::uint8_t*>(VirtualAlloc(nullptr, N + 5, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
		if (trampoline == nullptr)
			return false;
		std::memcpy(hook.originalBytes.data(), target, N);
		std::memcpy(trampoline, target, N);
		WriteJump(trampoline + N, target + N);
		DWORD oldProtection{};
		if (!VirtualProtect(target, N, PAGE_EXECUTE_READWRITE, &oldProtection)) {
			VirtualFree(trampoline, 0, MEM_RELEASE);
			return false;
		}
		original = reinterpret_cast<Fn>(trampoline);
		WriteJump(target, replacement);
		if (N > 5) {
			std::memset(target + 5, 0x90, N - 5);
		}
		DWORD ignored{};
		VirtualProtect(target, N, oldProtection, &ignored);
		FlushInstructionCache(GetCurrentProcess(), target, N);
		hook.target = address;
		hook.patchSize = N;
		hook.trampoline = trampoline;
		return true;
	}

	void RemoveHook(InlineHook_t& hook) noexcept;
	void RemoveAll() noexcept;
	bool HelpersAreValid() noexcept;

}
