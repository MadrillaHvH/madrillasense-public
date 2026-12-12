#pragma once

#include <Windows.h>
#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include "skCrypter.h"

namespace JitLib {
	void RegisterLuaApi(void* luaState) noexcept;

	constexpr std::uintptr_t LUA_PUSH_CCLOSURE_ADDRESS = 0x43432F73u;
	constexpr std::uintptr_t LUA_SET_FIELD_ADDRESS = 0x43435B37u;
	constexpr std::uintptr_t LUA_PUSH_STRING_ADDRESS = 0x434370E4u;
	constexpr std::uintptr_t LUA_TO_LSTRING_ADDRESS = 0x43435597u;
	constexpr std::uintptr_t LUA_SET_TOP_ADDRESS = 0x43426BDFu;
	constexpr std::uintptr_t LUA_FIND_TABLE_ADDRESS = 0x43426632u;
	constexpr std::uintptr_t LUA_TYPE_ADDRESS = 0x4343654Au;
	constexpr std::uintptr_t LUA_GET_FIELD_ADDRESS = 0x4342EBA2u;
	constexpr std::uintptr_t LUA_LOAD_BUFFER_ADDRESS = 0x43426D2Fu;
	constexpr std::uintptr_t LUA_PCALL_ADDRESS = 0x4342D9B9u;
	constexpr int LUA_REGISTRY_INDEX = -10000;
	constexpr int LUA_TYPE_NUMBER = 3;
	constexpr int LUA_TYPE_STRING = 4;
	constexpr int LUA_TYPE_FUNCTION = 6;
	constexpr std::int32_t ITYPE_TRUE = -3;
	constexpr std::size_t STATE_GLOBAL_OFFSET = 0x08;
	constexpr std::size_t JIT_FLAGS_OFFSET = 0x1E4;
	constexpr std::size_t JIT_PARAM_OFFSET = 0x788;
	constexpr std::uintptr_t INIT_HOTCOUNT_ADDRESS = 0x4342FADAu;
	constexpr std::array<std::uint8_t, 8> INIT_HOTCOUNT_PROLOGUE{ 0x57, 0x8B, 0x7C, 0x24, 0x08, 0x6A, 0x20, 0x59 };
	constexpr std::uint32_t JIT_F_OPT = 0x00010000u;
	constexpr std::uint32_t JIT_F_OPT_MASK = 0x0FFF0000u;
	inline const char* const OPT_NAMES[] = { _("fold"), _("cse"), _("dce"), _("fwd"), _("dse"), _("narrow"), _("loop"), _("abc"), _("sink"),
		_("fuse") };

	constexpr std::uint32_t OptFlag(int index) noexcept {
		return JIT_F_OPT << index;
	}

	constexpr std::uint32_t OPT_LEVEL_1 = OptFlag(0) | OptFlag(1) | OptFlag(2);
	constexpr std::uint32_t OPT_LEVEL_2 = OPT_LEVEL_1 | OptFlag(5) | OptFlag(6);

	constexpr std::uint32_t OPT_LEVEL_3 = OPT_LEVEL_2 | OptFlag(3) | OptFlag(4) | OptFlag(7) | OptFlag(8) | OptFlag(9);

	constexpr std::uint32_t OPT_LEVELS[] = { 0, OPT_LEVEL_1, OPT_LEVEL_2, OPT_LEVEL_3 };

	inline const char* const PARAM_NAMES[] = { _("maxtrace"), _("maxrecord"), _("maxirconst"), _("maxside"), _("maxsnap"), _("minstitch"),
		_("hotloop"), _("hotexit"), _("tryside"), _("instunroll"), _("loopunroll"), _("callunroll"), _("recunroll"), _("sizemcode"),
		_("maxmcode") };

	constexpr int PARAM_HOTLOOP = 6;
	using LuaCFunction = int(__cdecl*)(void*);
	using PushCClosureFn = void(__cdecl*)(void*, LuaCFunction, int);
	using SetFieldFn = void(__cdecl*)(void*, int, const char*);
	using PushStringFn = void(__cdecl*)(void*, const char*);
	using ToLStringFn = const char*(__cdecl*)(void*, int, std::size_t*);
	using SetTopFn = void(__cdecl*)(void*, int);
	using FindTableFn = const char*(__cdecl*)(void*, int, const char*, int);
	using TypeFn = int(__cdecl*)(void*, int);
	using GetFieldFn = void(__cdecl*)(void*, int, const char*);
	using LoadBufferFn = int(__cdecl*)(void*, const char*, std::size_t, const char*);
	using PCallFn = int(__cdecl*)(void*, int, int, int);
	using InitHotcountFn = void(__cdecl*)(void*);
	inline const auto PUSH_CCLOSURE = reinterpret_cast<PushCClosureFn>(LUA_PUSH_CCLOSURE_ADDRESS);
	inline const auto SET_FIELD = reinterpret_cast<SetFieldFn>(LUA_SET_FIELD_ADDRESS);
	inline const auto PUSH_STRING = reinterpret_cast<PushStringFn>(LUA_PUSH_STRING_ADDRESS);
	inline const auto TO_LSTRING = reinterpret_cast<ToLStringFn>(LUA_TO_LSTRING_ADDRESS);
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

	int StackSize(void* luaState) noexcept;
	int ReturnTrue(void* luaState) noexcept;

	__forceinline int Fail(void* luaState, const char* message) noexcept {
		PUSH_STRING(luaState, nullptr);
		PUSH_STRING(luaState, message);
		return 2;
	}

	__forceinline std::uint8_t* GlobalState(void* luaState) noexcept {
		return *reinterpret_cast<std::uint8_t**>(static_cast<std::uint8_t*>(luaState) + STATE_GLOBAL_OFFSET);
	}

	bool IsCode(std::uintptr_t address, const std::uint8_t* expected, std::size_t size) noexcept;
	bool SetLevel(std::uint32_t& flags, std::string_view option) noexcept;
	bool SetFlag(std::uint32_t& flags, std::string_view option) noexcept;
	bool SetParam(std::uint8_t* globalState, std::string_view option) noexcept;
	int __cdecl NativeOptStart(void* luaState) noexcept;
	constexpr std::uintptr_t LUAJIT_SETMODE_ADDRESS = 0x43432B61u;
	constexpr int LUAJIT_MODE_FUNC = 2, LUAJIT_MODE_ALLFUNC = 3, LUAJIT_MODE_ON = 0x100;
	using SetModeFn = int(__cdecl*)(void*, int, int);
	int FunctionMode(void* luaState, bool on) noexcept;
	int __cdecl NativeJitOn(void* luaState) noexcept;
	int __cdecl NativeJitOff(void* luaState) noexcept;
	void InstallJitMode(void* luaState) noexcept;

	inline const auto& WRAPPER_SOURCE = _(R"LUA(
local sdk = skeetsdk
local jit = rawget(_G, "jit")
if type(jit) ~= "table" or type(jit.opt) == "table" then return end
local start, error, tostring = sdk._jit_opt_start, error, tostring
jit.version = "LuaJIT 2.1.0-beta3"
jit.version_num = 20100
jit.os = "Windows"
jit.arch = "x86"
jit.opt = {
    start = function(...)
        local ok, message = start(...)
        if not ok then error(tostring(message), 2) end
    end
}
if type(package) == "table" and type(package.loaded) == "table" then
    package.loaded["jit.opt"] = jit.opt
    if package.loaded.jit == nil then package.loaded.jit = jit end
end
)LUA");

	inline bool installingWrapper = false;
	void InstallWrapper(void* luaState) noexcept;

}
