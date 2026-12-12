#pragma once

#include <Windows.h>
#include <algorithm>
#include <cstdio>
#include <ctime>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <mutex>
#include <optional>
#include <string>
#include <vector>
#include "skCrypter.h"

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace UiTabs {
	void RegisterLuaApi(void* luaState) noexcept;

	bool ReserveTabSlots(void* menu) noexcept;

	bool AddSkinsPreview(void* menu) noexcept;
	void* PreviewContainer() noexcept;

	void HideOverflowIcons() noexcept;

	bool Install() noexcept;
	void Remove() noexcept;
	bool IsInstalled() noexcept;

	constexpr std::uintptr_t LUA_PUSH_CCLOSURE_ADDRESS = 0x43432F73u;
	constexpr std::uintptr_t LUA_SET_FIELD_ADDRESS = 0x43435B37u;
	constexpr std::uintptr_t LUA_PUSH_STRING_ADDRESS = 0x434370E4u;
	constexpr std::uintptr_t LUA_SET_TOP_ADDRESS = 0x43426BDFu;
	constexpr std::uintptr_t LUA_FIND_TABLE_ADDRESS = 0x43426632u;
	constexpr std::uintptr_t LUA_PUSH_VALUE_ADDRESS = 0x4342CEA7u;
	constexpr std::uintptr_t LUA_TYPE_ADDRESS = 0x4343654Au;
	constexpr std::uintptr_t LUA_TO_LSTRING_ADDRESS = 0x43435597u;
	constexpr std::uintptr_t LUA_GET_FIELD_ADDRESS = 0x4342EBA2u;
	constexpr std::uintptr_t LUA_LOAD_BUFFER_ADDRESS = 0x43426D2Fu;
	constexpr std::uintptr_t LUA_PCALL_ADDRESS = 0x4342D9B9u;
	constexpr int LUA_REGISTRY_INDEX = -10000;
	constexpr int LUA_TYPE_BOOLEAN = 1;
	constexpr int LUA_TYPE_NUMBER = 3;
	constexpr int LUA_TYPE_STRING = 4;
	constexpr int LUA_TYPE_FUNCTION = 6;
	constexpr std::int32_t ITYPE_FALSE = -2;
	constexpr std::int32_t ITYPE_TRUE = -3;
	constexpr std::uintptr_t MENU_POINTER_ADDRESS = 0x43476924u;
	constexpr std::uintptr_t ALLOC_ADDRESS = 0x43387448u;
	constexpr std::uintptr_t TAB_CONSTRUCTOR_ADDRESS = 0x4348E41Du;
	constexpr std::uintptr_t INSERT_TAB_ADDRESS = 0x43342275u;
	constexpr std::uintptr_t CHILD_CONSTRUCTOR_ADDRESS = 0x4348210Cu;
	constexpr std::uintptr_t INSERT_CHILD_ADDRESS = 0x4347DE9Bu;
	constexpr std::uintptr_t SET_VISIBLE_ADDRESS = 0x433E000Bu;
	constexpr std::uintptr_t NAME_TO_WIDE_ADDRESS = 0x433FAB07u;
	constexpr std::uintptr_t TAB_SWITCH_ADDRESS = 0x433B75D3u;
	constexpr std::uintptr_t LUA_TEARDOWN_ADDRESS = 0x4331FDC3u;
	constexpr std::size_t MENU_CURRENT_TAB = 0x64;
	constexpr std::size_t TAB_INDEX_OFFSET = 0x0C;
	constexpr unsigned LUA_TAB_INDEX = 8;
	constexpr std::size_t VISIBLE_FLAG_OFFSET = 0x15;
	constexpr int HIDDEN_ICON_Y = -100000;
	constexpr std::array<std::uint8_t, 7> LUA_TEARDOWN_PROLOGUE{ 0x83, 0xEC, 0x2C, 0x53, 0x55, 0x56, 0x57 };
	constexpr std::array<std::uint8_t, 6> TAB_SWITCH_PROLOGUE{ 0x56, 0x8B, 0xF1, 0x57, 0x8B, 0x7C };
	constexpr std::size_t TAB_OBJECT_SIZE = 0x98;
	constexpr std::size_t CHILD_OBJECT_SIZE = 0xC8;
	constexpr std::size_t VTABLE_APPLY_SCALE = 10;
	constexpr std::size_t VTABLE_RESET_LAYOUT = 14;
	constexpr std::size_t MENU_TABS_BEGIN = 0x54;
	constexpr std::size_t MENU_TABS_END = 0x58;
	constexpr std::size_t OBJECT_NAME = 0x38;
	constexpr std::size_t TAB_POS = 0x20;
	constexpr std::size_t TAB_SIZE = 0x28;
	constexpr std::size_t TAB_CHILDS_BEGIN = 0x70;
	constexpr std::size_t TAB_CHILDS_END = 0x74;
	constexpr std::size_t TAB_ICON_TEXTURE_ID = 0x80;
	constexpr std::size_t TAB_ICON_SOURCE = 0x84;
	constexpr int TAB_ICON_PIXELS = 48;
	constexpr std::size_t NAME_BUFFER_SIZE = 128;
	constexpr std::size_t MAX_NAME_BYTES = 63;
	constexpr int TAB_BLOCKS = 24;

	constexpr std::uint32_t Layout(int x, int width, int y, int height) noexcept {
		return static_cast<std::uint32_t>(x) | (static_cast<std::uint32_t>(width) << 8) | (static_cast<std::uint32_t>(y) << 16) |
			(static_cast<std::uint32_t>(height) << 24);
	}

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
	using PushValueFn = void(__cdecl*)(void*, int);
	using TypeFn = int(__cdecl*)(void*, int);
	using ToLStringFn = const char*(__cdecl*)(void*, int, std::size_t*);
	using GetFieldFn = void(__cdecl*)(void*, int, const char*);
	using LoadBufferFn = int(__cdecl*)(void*, const char*, std::size_t, const char*);
	using PCallFn = int(__cdecl*)(void*, int, int, int);
	using AllocFn = void*(__fastcall*)(std::size_t);
	using TabConFn = void*(__thiscall*)(void*, void*, const wchar_t*, int*);
	using InsertTabFn = void*(__thiscall*)(void*, void*);
	using ChildConFn = void*(__thiscall*)(void*, void*, const wchar_t*, std::uint32_t, std::uint32_t, std::uint32_t);
	using InsertChildFn = void*(__thiscall*)(void*, void*);
	using SetVisibleFn = void(__thiscall*)(void*, char);
	using NameToWideFn = int(__thiscall*)(const void*, char*, int);
	using VirtualFn = void(__thiscall*)(void*);
	using TabSwitchFn = void(__thiscall*)(void*, unsigned);
	using TeardownFn = int(__cdecl*)();

	struct InlineHook_t {
		std::uintptr_t target{};
		std::array<std::uint8_t, 16> originalBytes{};
		std::size_t patchSize{};
		std::uint8_t* trampoline{};
	};

	struct HookState_t {
		std::mutex mutex;
		bool installed{};
		InlineHook_t teardownHook{};
		TeardownFn originalTeardown{};
	};

	inline HookState_t hookState;
	inline std::vector<void*> scriptTabs;

	struct HiddenTab_t {
		void* tab;
		unsigned rank;
		std::uint8_t flag;
	};

	struct HiddenContainer_t {
		void* container;
		std::uint8_t flag;
	};

	inline std::vector<HiddenTab_t> hiddenTabs;
	inline std::vector<HiddenContainer_t> hiddenContainers;
	inline const auto PUSH_CCLOSURE = reinterpret_cast<PushCClosureFn>(LUA_PUSH_CCLOSURE_ADDRESS);
	inline const auto SET_FIELD = reinterpret_cast<SetFieldFn>(LUA_SET_FIELD_ADDRESS);
	inline const auto PUSH_STRING = reinterpret_cast<PushStringFn>(LUA_PUSH_STRING_ADDRESS);
	inline const auto SET_TOP = reinterpret_cast<SetTopFn>(LUA_SET_TOP_ADDRESS);
	inline const auto FIND_TABLE = reinterpret_cast<FindTableFn>(LUA_FIND_TABLE_ADDRESS);
	inline const auto PUSH_VALUE = reinterpret_cast<PushValueFn>(LUA_PUSH_VALUE_ADDRESS);
	inline const auto GET_TYPE = reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS);
	inline const auto TO_LSTRING = reinterpret_cast<ToLStringFn>(LUA_TO_LSTRING_ADDRESS);
	inline const auto GET_FIELD = reinterpret_cast<GetFieldFn>(LUA_GET_FIELD_ADDRESS);
	inline const auto LOAD_BUFFER = reinterpret_cast<LoadBufferFn>(LUA_LOAD_BUFFER_ADDRESS);
	inline const auto CALL_PROTECTED = reinterpret_cast<PCallFn>(LUA_PCALL_ADDRESS);
	inline const auto ALLOC = reinterpret_cast<AllocFn>(ALLOC_ADDRESS);
	inline const auto TAB_CONSTRUCTOR = reinterpret_cast<TabConFn>(TAB_CONSTRUCTOR_ADDRESS);
	inline const auto INSERT_TAB = reinterpret_cast<InsertTabFn>(INSERT_TAB_ADDRESS);
	inline const auto CHILD_CONSTRUCTOR = reinterpret_cast<ChildConFn>(CHILD_CONSTRUCTOR_ADDRESS);
	inline const auto INSERT_CHILD = reinterpret_cast<InsertChildFn>(INSERT_CHILD_ADDRESS);
#ifdef SKEETSDK_UI_TABS_TEST
#define SKEETSDK_GAME_FN
#else
#define SKEETSDK_GAME_FN const
#endif
	inline SKEETSDK_GAME_FN auto SET_VISIBLE = reinterpret_cast<SetVisibleFn>(SET_VISIBLE_ADDRESS);
	inline const auto NAME_TO_WIDE = reinterpret_cast<NameToWideFn>(NAME_TO_WIDE_ADDRESS);
	inline SKEETSDK_GAME_FN auto TAB_SWITCH = reinterpret_cast<TabSwitchFn>(TAB_SWITCH_ADDRESS);

	template <typename T>
	T& At(void* base, std::size_t offset) noexcept {
		return *reinterpret_cast<T*>(static_cast<std::uint8_t*>(base) + offset);
	}

	bool IsReadable(const void* address, std::size_t size) noexcept;
	const TValue* Argument(void* luaState, int index) noexcept;
	bool ReadString(void* luaState, int index, std::string& out);
	bool ReadBlocks(void* luaState, int index, int& value) noexcept;
	bool ReadTextureId(void* luaState, int index, std::optional<int>& value) noexcept;
	bool ReadTabPlace(void* luaState, int index, std::optional<unsigned>& value) noexcept;
	void PushBoolean(void* luaState, bool value) noexcept;

	__forceinline int ReturnBoolean(void* luaState, bool value) noexcept {
		PushBoolean(luaState, value);
		return 1;
	}

	__forceinline int Fail(void* luaState, const char* message) noexcept {
		PUSH_STRING(luaState, nullptr);
		PUSH_STRING(luaState, message);
		return 2;
	}

	inline void* knownMenu = nullptr;

	__forceinline void* Menu() noexcept {
		if (knownMenu != nullptr)
			return knownMenu;
		const auto* slot = reinterpret_cast<void* const*>(MENU_POINTER_ADDRESS);
		return IsReadable(slot, sizeof(void*)) ? *slot : nullptr;
	}

	bool Utf8ToWide(const std::string& text, std::wstring& out);
	bool ValidName(const std::string& name) noexcept;
	bool HasName(void* object, const std::wstring& name) noexcept;

	template <typename Predicate>
	void* FindIn(void* owner, std::size_t beginOffset, std::size_t endOffset, Predicate matches) noexcept {
		auto* first = At<std::uint8_t*>(owner, beginOffset);
		auto* last = At<std::uint8_t*>(owner, endOffset);
		if (first == nullptr || last < first)
			return nullptr;
		for (auto* slot = first; slot + sizeof(void*) <= last; slot += sizeof(void*)) {
			void* object = *reinterpret_cast<void**>(slot);
			if (object != nullptr && matches(object)) {
				return object;
			}
		}
		return nullptr;
	}

	void* FindTab(void* menu, const std::wstring& name) noexcept;
	void* FindContainer(void* tab, const std::wstring& name) noexcept;
	void ResetLayout(void* tab) noexcept;
	void ApplyScale(void* tab) noexcept;

	__forceinline std::size_t SpareSlots(void* owner, std::size_t firstOffset) noexcept {
		const auto* last = At<std::uint8_t*>(owner, firstOffset + sizeof(void*));
		const auto* end = At<std::uint8_t*>(owner, firstOffset + 2 * sizeof(void*));
		return last != nullptr && end >= last ? static_cast<std::size_t>(end - last) / sizeof(void*) : 0;
	}

	bool ReservePointers(void* owner, std::size_t firstOffset, std::size_t capacity) noexcept;
	void* AddContainer(void* tab, const std::wstring& name, std::uint32_t layout) noexcept;
	constexpr std::size_t TAB_SLOTS_RESERVED = 16;
	constexpr std::size_t CONTAINER_SLOTS_RESERVED = 8;

	template <typename Visit>
	void ForEachTab(void* menu, Visit visit) noexcept {
		const auto* first = At<std::uint8_t*>(menu, MENU_TABS_BEGIN);
		const auto* last = At<std::uint8_t*>(menu, MENU_TABS_END);
		if (first == nullptr || last < first)
			return;
		for (const auto* slot = first; slot + sizeof(void*) <= last; slot += sizeof(void*)) {
			if (void* tab = *reinterpret_cast<void* const*>(slot)) {
				visit(tab);
			}
		}
	}

	__forceinline int& IconY(void* tab) noexcept {
		return At<int>(tab, TAB_POS + 4);
	}

	__forceinline int TabStep(void* tab) noexcept {
		return std::max(At<int>(tab, TAB_SIZE + 4), 1);
	}

	std::vector<HiddenTab_t>::iterator FindHiddenTab(void* tab) noexcept;

	__forceinline bool IsHiddenTab(void* tab) noexcept {
		return FindHiddenTab(tab) != hiddenTabs.end();
	}

	template <typename Visit>
	void ForEachBarTab(void* menu, Visit visit) noexcept {
		ForEachTab(menu, [&](void* tab) {
			if (!IsHiddenTab(tab)) {
				visit(tab);
			}
		});
	}

	int MakeRoomInTabBar(void* menu, std::optional<unsigned> place, int step) noexcept;
	bool TakeTabOutOfBar(void* menu, void* tab, std::uint8_t flag) noexcept;
	std::optional<std::uint8_t> PutTabBackInBar(void* menu, void* tab) noexcept;

	__forceinline void* LiveMenu() noexcept {
		const auto* slot = reinterpret_cast<void* const*>(MENU_POINTER_ADDRESS);
		if (!IsReadable(slot, sizeof(void*)) || *slot == nullptr)
			return nullptr;
		return knownMenu != nullptr ? knownMenu : *slot;
	}

	void RemoveTab(void* menu, void* tab) noexcept;
	void* TabAt(void* menu, std::size_t index) noexcept;
	std::size_t TabIndex(void* menu, void* tab) noexcept;
	bool HideTab(void* menu, void* tab) noexcept;

	__forceinline bool ShowTab(void* menu, void* tab) noexcept {
		const auto flag = PutTabBackInBar(menu, tab);
		if (flag) {
			SET_VISIBLE(tab, static_cast<char>(*flag));
		}
		return true;
	}

	bool SetContainerVisible(void* container, bool visible) noexcept;
	void RestoreHidden(void* menu, const std::vector<void*>& scriptTabsToRemove) noexcept;
	void RemoveScriptTabs() noexcept;
	int __cdecl LuaTeardownHook() noexcept;

	__forceinline bool HasBytes(std::uintptr_t address, const std::uint8_t* expected, std::size_t size) noexcept {
		const auto* bytes = reinterpret_cast<const std::uint8_t*>(address);
		return IsReadable(bytes, size) && std::memcmp(bytes, expected, size) == 0;
	}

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
	enum class STATUS : int {
		CREATED,
		EXISTS,
		NO_MENU,
		NO_SLOT,
		NO_MEMORY
	};

	struct TabOptions_t {
		std::optional<int> icon;
		bool defaultColumns = true;
		std::optional<unsigned> place;
	};

	STATUS CreateTab(const std::string& name, const std::wstring& wideName, const TabOptions_t& options);
	int __cdecl NativeNewTab(void* luaState) noexcept;
	int __cdecl NativeColorPickerOpen(void* luaState) noexcept;
	int __cdecl NativeNewContainer(void* luaState) noexcept;
	bool ReadBoolean(void* luaState, int index, bool& value) noexcept;
	int __cdecl NativeCurrentTab(void* luaState) noexcept;
	int __cdecl NativeSetTabVisible(void* luaState) noexcept;
	int __cdecl NativeSetContainerVisible(void* luaState) noexcept;

	inline const auto& UI_WRAPPER_SOURCE = _(R"LUA(
local sdk = skeetsdk
if sdk._ui_wrapped then return end
if type(ui) ~= "table" or type(ui.set_visible) ~= "function" then return end
local original = ui.set_visible
local set_tab, set_container = sdk.set_tab_visible, sdk.set_container_visible
ui.set_visible = function(item, a, b)
    if type(item) == "string" then
        local ok, message
        if type(a) == "string" then
            ok, message = set_container(item, a, b)
        else
            ok, message = set_tab(item, a)
        end
        if not ok then error(message, 2) end
        return
    end
    return original(item, a)
end
sdk._ui_wrapped = true
)LUA");

	inline bool installingWrapper = false;
	void InstallUiWrapper(void* luaState) noexcept;
	constexpr std::size_t MENU_SKINS_TAB = 0xC4;
	constexpr std::size_t CHILD_LAYOUT = 0x70;
	inline void* previewContainer = nullptr;

}
