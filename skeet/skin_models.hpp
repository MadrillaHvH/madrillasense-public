#pragma once

#include <Windows.h>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include "skCrypter.h"

namespace SkinModels {
	bool Install() noexcept;

	int __cdecl NativeRows(void* luaState) noexcept;
	int __cdecl NativeChoice(void* luaState) noexcept;

	constexpr std::uintptr_t FILL_ADDRESS = 0x434084F0u;
	constexpr std::uint8_t FILL_PROLOGUE[9] = { 0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8, 0x83, 0xEC, 0x2C };
	constexpr std::uintptr_t REBUILD_VISIBLE_ADDRESS = 0x433F27E3u;
	constexpr std::uintptr_t ADD_CALL_ADDRESS = 0x433C081Cu;
	constexpr std::uint32_t MODEL_ID_BASE = 0x10000u;
	constexpr std::uintptr_t LUA_TYPE_ADDRESS = 0x4343654Au;
	constexpr std::uintptr_t LUA_TO_LSTRING_ADDRESS = 0x43435597u;
	constexpr std::uintptr_t LUA_PUSH_NUMBER_ADDRESS = 0x4343525Fu;
	using TypeFn = int(__cdecl*)(void*, int);
	using ToLStringFn = const char*(__cdecl*)(void*, int, std::size_t*);
	using PushNumberFn = void(__cdecl*)(void*, double);
	constexpr int LUA_TYPE_NUMBER = 3, LUA_TYPE_STRING = 4;

	struct WVec_t {
		wchar_t* begin;
		wchar_t* end;
		wchar_t* cap;
	};

	struct Item_t {
		std::uint32_t id;
		WVec_t name;
		std::uint32_t pad;
	};

	static_assert(sizeof(Item_t) == 0x14);

	struct ItemVec_t {
		Item_t* begin;
		Item_t* end;
		Item_t* cap;
	};

	struct Call_t {
		void* ecx;
		void(__fastcall* fn)(void*, void*);
	};

	using AllocFn = void*(__thiscall*)(std::size_t);
	using FreeFn = void(__thiscall*)(void*);
	// the listbox frees its items itself, so they must come from skeet's heap
	inline const auto SKEET_ALLOC = reinterpret_cast<AllocFn>(0x43387448u);
	inline const auto SKEET_FREE = reinterpret_cast<FreeFn>(0x433837D0u);
	inline std::uint8_t* trampoline = nullptr;
	inline void* lastTab = nullptr;
	inline void* hookedLb = nullptr;
	inline std::uint32_t lastPaint = 0;
	inline std::map<int, std::vector<std::wstring>> rows;
	inline std::map<int, int> chosen;

	__forceinline std::uint8_t* Base(void* p) noexcept {
		return static_cast<std::uint8_t*>(p);
	}

	__forceinline int TabDef(void* tab) noexcept {
		return *reinterpret_cast<std::uint16_t*>(Base(tab) + 0xE0);
	}

	__forceinline void* TabListbox(void* tab) noexcept {
		return *reinterpret_cast<void**>(Base(tab) + 0x12C);
	}

	__forceinline std::uint32_t* LbValue(void* lb) noexcept {
		return *reinterpret_cast<std::uint32_t**>(Base(lb) + 0x5C);
	}

	__forceinline ItemVec_t& LbItems(void* lb) noexcept {
		return *reinterpret_cast<ItemVec_t*>(Base(lb) + 0x90);
	}

	void LbSync(void* lb) noexcept;
	WVec_t MakeName(const std::wstring& text) noexcept;
	std::wstring RowName(int def, int n) noexcept;
	void Relabel(void* lb, int def) noexcept;
	void __fastcall OnClick(void*, void* lb) noexcept;
	void __fastcall FillHook(void* tab) noexcept;
	bool ReadInt(void* l, int index, int& out) noexcept;

	__forceinline void Refill() noexcept {
		if (lastTab) {
			FillHook(lastTab);
		}
	}

}
