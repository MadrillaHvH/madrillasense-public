#pragma once

#include <Windows.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <optional>
#include <vector>
#include "skCrypter.h"

namespace UiTexture {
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
	constexpr std::int32_t ITYPE_NIL = -1;
	constexpr std::int32_t ITYPE_TRUE = -3;
	constexpr std::uintptr_t CONTROL_RECORDS_ADDRESS = 0x43479760u;
	constexpr std::size_t CONTROL_RECORD_SIZE = 0x1C;
	constexpr std::uintptr_t LABEL_VTABLE_ADDRESS = 0x43470008u;
	constexpr std::size_t LABEL_VTABLE_SLOTS = 13;
	constexpr std::size_t LABEL_OBJECT_SIZE = 0x60;
	constexpr std::size_t VTABLE_DESTROY = 0;
	constexpr std::size_t VTABLE_RENDER = 4;
	constexpr std::size_t VTABLE_APPLY_SCALE = 10;
	constexpr std::size_t VTABLE_LAYOUT = 8;
	constexpr std::size_t RENDERER_TEXTURE_SLOT = 23;
	constexpr int TEXTURE_MODE_FILL = 1;
	constexpr std::size_t CONTROL_PARENT = 0x10;
	constexpr std::size_t CONTROL_EDITABLE = 0x14;
	constexpr std::size_t CONTROL_TYPE = 0x19;
	constexpr std::size_t CONTROL_POS = 0x20;
	constexpr std::size_t CONTROL_SIZE = 0x28;
	constexpr std::size_t LABEL_DEFAULT_SIZE = 0x30;
	constexpr std::uint8_t TYPE_LABEL = 8;
	constexpr int MAX_TEXTURE_PIXELS = 4096;
	constexpr std::uint32_t COLOR_ENABLED = 0xFFFFFFFFu;
	constexpr std::uint32_t COLOR_DISABLED = 0x46FFFFFFu;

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
	using DestroyFn = void*(__thiscall*)(void*, int);
	using VirtualFn = void(__thiscall*)(void*);
	using DrawTextureFn = void(__vectorcall*)(void*, int, int, int, std::uint32_t, int, int, int, int, int, float);
	inline const auto PUSH_CCLOSURE = reinterpret_cast<PushCClosureFn>(LUA_PUSH_CCLOSURE_ADDRESS);
	inline const auto SET_FIELD = reinterpret_cast<SetFieldFn>(LUA_SET_FIELD_ADDRESS);
	inline const auto PUSH_STRING = reinterpret_cast<PushStringFn>(LUA_PUSH_STRING_ADDRESS);
	inline const auto SET_TOP = reinterpret_cast<SetTopFn>(LUA_SET_TOP_ADDRESS);
	inline const auto FIND_TABLE = reinterpret_cast<FindTableFn>(LUA_FIND_TABLE_ADDRESS);
	inline const auto GET_TYPE = reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS);
	inline const auto GET_FIELD = reinterpret_cast<GetFieldFn>(LUA_GET_FIELD_ADDRESS);
	inline const auto LOAD_BUFFER = reinterpret_cast<LoadBufferFn>(LUA_LOAD_BUFFER_ADDRESS);
	inline const auto CALL_PROTECTED = reinterpret_cast<PCallFn>(LUA_PCALL_ADDRESS);
#ifdef SKEETSDK_UI_TEXTURE_TEST
#define SKEETSDK_GAME_DATA
#else
#define SKEETSDK_GAME_DATA const
#endif
	inline SKEETSDK_GAME_DATA std::uintptr_t CONTROL_RECORDS = CONTROL_RECORDS_ADDRESS;
	inline SKEETSDK_GAME_DATA std::uintptr_t LABEL_VTABLE = LABEL_VTABLE_ADDRESS;

	template <typename T>
	T& At(void* base, std::size_t offset) noexcept {
		return *reinterpret_cast<T*>(static_cast<std::uint8_t*>(base) + offset);
	}

	bool IsReadable(const void* address, std::size_t size) noexcept;
	void CallVirtual(void* object, std::size_t slot) noexcept;

	struct TextureControl_t {
		void* control;
		int texture;
	};

	inline SRWLOCK registryLock = SRWLOCK_INIT;
	inline std::vector<TextureControl_t> textureControls;
	inline std::array<void*, LABEL_VTABLE_SLOTS + 1> textureVtableStorage{};
	inline bool textureVtableReady = false;
	inline DestroyFn destroyLabel = nullptr;

	__forceinline void* const* TextureVtable() noexcept {
		return textureVtableStorage.data() + 1;
	}

	__forceinline void* const* VtableOf(void* control) noexcept {
		return *static_cast<void* const* const*>(control);
	}

	std::vector<TextureControl_t>::iterator FindTexture(void* control) noexcept;
	void __fastcall RenderTexture(void* control, void*, void* renderer, const int* origin) noexcept;
	void* __fastcall DestroyTexture(void* control, void*, int flags) noexcept;
	bool PrepareTextureVtable() noexcept;
	void* ControlAt(unsigned reference) noexcept;
	void Resize(void* control, int width, int height) noexcept;
	enum class STATUS : int {
		DONE,
		NOT_LABEL,
		NOT_TEXTURE,
		NO_VTABLE,
		NO_MEMORY
	};
	STATUS MakeTexture(void* control, int texture, int width, int height) noexcept;
	STATUS SetTexture(void* control, int texture, std::optional<std::array<int, 2>> size) noexcept;
	const TValue* Argument(void* luaState, int index) noexcept;

	__forceinline bool IsAbsent(void* luaState, int index) noexcept {
		const TValue* argument = Argument(luaState, index);
		return argument == nullptr || argument->type == ITYPE_NIL;
	}

	bool ReadWhole(void* luaState, int index, int minimum, int maximum, int& value) noexcept;
	int ReturnTrue(void* luaState) noexcept;

	__forceinline int Fail(void* luaState, const char* message) noexcept {
		PUSH_STRING(luaState, nullptr);
		PUSH_STRING(luaState, message);
		return 2;
	}

	int Report(void* luaState, STATUS status) noexcept;
	constexpr int MAX_REFERENCE = std::numeric_limits<int>::max();
	constexpr int MAX_TEXTURE_ID = std::numeric_limits<int>::max();
	int __cdecl NativeMakeTexture(void* luaState) noexcept;
	int __cdecl NativeSetTexture(void* luaState) noexcept;

	inline const auto& UI_WRAPPER_SOURCE = _(R"LUA(
local sdk = skeetsdk
if sdk._texture_wrapped then return end
if type(ui) ~= "table" or type(ui.new_label) ~= "function" or type(ui.set) ~= "function" then return end
local new_label, set, set_visible = ui.new_label, ui.set, ui.set_visible
local make, set_texture = sdk._make_texture, sdk.set_texture
local textures = {}
sdk.new_texture = function(tab, container, id, width, height)
    local ok, message = make(nil, id, width, height)
    if not ok then return nil, message end
    local made, item = pcall(new_label, tab, container, "\n")
    if not made then return nil, item end
    ok, message = make(item, id, width, height)
    if not ok then
        pcall(set_visible, item, false)
        return nil, message
    end
    textures[item] = true
    return item
end
ui.new_texture = function(tab, container, id, width, height)
    local item, message = sdk.new_texture(tab, container, id, width, height)
    if item == nil then error(message, 2) end
    return item
end
ui.set = function(item, ...)
    if textures[item] then
        local ok, message = set_texture(item, ...)
        if not ok then error(message, 2) end
        return
    end
    return set(item, ...)
end
sdk._texture_wrapped = true
)LUA");

	inline bool installingWrapper = false;
	void InstallUiWrapper(void* luaState) noexcept;

}
