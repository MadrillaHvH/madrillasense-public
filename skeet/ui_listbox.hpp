#pragma once

#include <Windows.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include "skCrypter.h"

namespace UiListbox {
	void RegisterLuaApi(void* luaState) noexcept;

	constexpr std::uintptr_t LUA_PUSH_CCLOSURE_ADDRESS = 0x43432F73u;
	constexpr std::uintptr_t LUA_SET_FIELD_ADDRESS = 0x43435B37u;
	constexpr std::uintptr_t LUA_PUSH_STRING_ADDRESS = 0x434370E4u;
	constexpr std::uintptr_t LUA_SET_TOP_ADDRESS = 0x43426BDFu;
	constexpr std::uintptr_t LUA_FIND_TABLE_ADDRESS = 0x43426632u;
	constexpr std::uintptr_t LUA_TYPE_ADDRESS = 0x4343654Au;
	constexpr std::uintptr_t LUA_GET_FIELD_ADDRESS = 0x4342EBA2u;
	constexpr std::uintptr_t LUA_LOAD_BUFFER_ADDRESS = 0x43426D2Fu;
	constexpr std::uintptr_t LUA_PCALL_ADDRESS = 0x4342D9B9u;
	constexpr int LUA_REGISTRY_INDEX = -10000;
	constexpr int LUA_TYPE_BOOLEAN = 1;
	constexpr int LUA_TYPE_NUMBER = 3;
	constexpr int LUA_TYPE_FUNCTION = 6;
	constexpr std::int32_t ITYPE_TRUE = -3;
	constexpr std::uintptr_t CONTROL_RECORDS_ADDRESS = 0x43479760u;
	constexpr std::size_t CONTROL_RECORD_SIZE = 0x1C;
	constexpr std::uintptr_t LISTBOX_VTABLE_ADDRESS = 0x434708F0u;
	constexpr std::size_t LISTBOX_VTABLE_SLOTS = 17;
	constexpr std::size_t LISTBOX_OBJECT_SIZE = 0xC0;
	constexpr std::size_t VTABLE_APPLY_SCALE = 10;
	constexpr std::size_t VTABLE_LAYOUT = 8;
	constexpr std::size_t CONTROL_PARENT = 0x10;
	constexpr std::size_t CONTROL_TYPE = 0x19;
	constexpr std::size_t CONTROL_SIZE = 0x28;
	constexpr std::size_t CONTROL_DEFAULT_SIZE = 0x30;
	constexpr std::uint8_t TYPE_LISTBOX = 6;
	constexpr std::size_t LISTBOX_ROW_HEIGHT = 0x60;
	constexpr std::size_t LISTBOX_SCROLLBAR = 0x68;
	constexpr std::size_t LISTBOX_SEARCH = 0x7C;
	constexpr std::size_t LISTBOX_ROWS = 0x80;
	constexpr std::size_t LISTBOX_SCROLL = 0x84;
	constexpr std::size_t LISTBOX_ITEMS = 0x90;
	constexpr std::size_t LISTBOX_ITEM_SIZE = 20;
	constexpr int LISTBOX_ROW_PIXELS = 18;
	constexpr std::size_t MAX_FITTED_ROWS = 0x10000;

	struct TValue {
		std::uint32_t value;
		std::int32_t type;
	};

	using LuaCFunction = int(__cdecl*)(void*);
	using PushCClosureFn = void(__cdecl*)(void*, LuaCFunction, int);
	using SetFieldFn = void(__cdecl*)(void*, int, const char*);
	using PushStringFn = void(__cdecl*)(void*, const char*);
	using SetTopFn = void(__cdecl*)(void*, int);
	using FindTableFn = const char*(__cdecl*)(void*, int, const char*, int);
	using TypeFn = int(__cdecl*)(void*, int);
	using GetFieldFn = void(__cdecl*)(void*, int, const char*);
	using LoadBufferFn = int(__cdecl*)(void*, const char*, std::size_t, const char*);
	using PCallFn = int(__cdecl*)(void*, int, int, int);
	using VirtualFn = void(__thiscall*)(void*);
	inline const auto PUSH_CCLOSURE = reinterpret_cast<PushCClosureFn>(LUA_PUSH_CCLOSURE_ADDRESS);
	inline const auto SET_FIELD = reinterpret_cast<SetFieldFn>(LUA_SET_FIELD_ADDRESS);
	inline const auto PUSH_STRING = reinterpret_cast<PushStringFn>(LUA_PUSH_STRING_ADDRESS);
	inline const auto SET_TOP = reinterpret_cast<SetTopFn>(LUA_SET_TOP_ADDRESS);
	inline const auto FIND_TABLE = reinterpret_cast<FindTableFn>(LUA_FIND_TABLE_ADDRESS);
	inline const auto GET_TYPE = reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS);
	inline const auto GET_FIELD = reinterpret_cast<GetFieldFn>(LUA_GET_FIELD_ADDRESS);
	inline const auto LOAD_BUFFER = reinterpret_cast<LoadBufferFn>(LUA_LOAD_BUFFER_ADDRESS);
	inline const auto CALL_PROTECTED = reinterpret_cast<PCallFn>(LUA_PCALL_ADDRESS);
#ifdef SKEETSDK_UI_LISTBOX_TEST
#define SKEETSDK_GAME_DATA
#else
#define SKEETSDK_GAME_DATA const
#endif
	inline SKEETSDK_GAME_DATA std::uintptr_t CONTROL_RECORDS = CONTROL_RECORDS_ADDRESS;
	inline SKEETSDK_GAME_DATA std::uintptr_t LISTBOX_VTABLE = LISTBOX_VTABLE_ADDRESS;

	template <typename T>
	T& At(void* base, std::size_t offset) noexcept {
		return *reinterpret_cast<T*>(static_cast<std::uint8_t*>(base) + offset);
	}

	bool IsReadable(const void* address, std::size_t size) noexcept;
	void CallVirtual(void* object, std::size_t slot) noexcept;
	inline std::array<void*, LISTBOX_VTABLE_SLOTS + 1> fittedVtableStorage{};
	inline bool fittedVtableReady = false;
	inline VirtualFn applyScaleListbox = nullptr;

	__forceinline void* const* FittedVtable() noexcept {
		return fittedVtableStorage.data() + 1;
	}

	__forceinline void* const* VtableOf(void* control) noexcept {
		return *static_cast<void* const* const*>(control);
	}

	std::size_t ItemCount(void* listbox) noexcept;
	void FitRows(void* listbox) noexcept;
	void __fastcall ApplyScaleFitted(void* listbox, void*) noexcept;
	bool PrepareFittedVtable() noexcept;
	void* ControlAt(unsigned reference) noexcept;
	enum class STATUS : int {
		DONE,
		NOT_LISTBOX,
		NO_VTABLE
	};
	STATUS Fit(void* control) noexcept;
	const TValue* Argument(void* luaState, int index) noexcept;
	bool ReadReference(void* luaState, int index, unsigned& value) noexcept;
	int ReturnTrue(void* luaState) noexcept;

	__forceinline int Fail(void* luaState, const char* message) noexcept {
		PUSH_STRING(luaState, nullptr);
		PUSH_STRING(luaState, message);
		return 2;
	}

	int __cdecl NativeFitListbox(void* luaState) noexcept;

	inline const auto& UI_WRAPPER_SOURCE = _(R"LUA(
local sdk = skeetsdk
if sdk._listbox_wrapped then return end
if type(ui) ~= "table" or type(ui.new_listbox) ~= "function" then return end
local new_listbox, update = ui.new_listbox, ui.update
local fit = sdk._fit_listbox
local fitted = {}
ui.new_listbox = function(...)
    local item = new_listbox(...)
    local count = select("#", ...)
    if count >= 4 and select(count, ...) == true then
        local ok, message = fit(item)
        if not ok then error(message, 2) end
        fitted[item] = true
    end
    return item
end
if type(update) == "function" then
    local function refit(item, ...)
        fit(item)
        return ...
    end
    ui.update = function(item, ...)
        if fitted[item] then return refit(item, update(item, ...)) end
        return update(item, ...)
    end
end
sdk._listbox_wrapped = true
)LUA");

	inline bool installingWrapper = false;
	void InstallUiWrapper(void* luaState) noexcept;

}
