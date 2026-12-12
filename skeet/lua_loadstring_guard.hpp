#pragma once

#include <Windows.h>
#include <cstdint>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <limits>
#include <mutex>
#include <string>

#include "skCrypter.h"

#if __has_include("build_info.h")
#include "build_info.h"
#endif
#ifndef SKEET_DEBUG_COMMIT
#define SKEET_DEBUG_COMMIT "unknown"
#define SKEET_DEBUG_DIRTY 0
#define SKEET_DEBUG_TAG ""
#endif

namespace LuaGuard {
	inline constexpr std::uintptr_t DEFAULT_LOAD_ADDRESS = 0x43433944u;

	bool Install(std::uintptr_t target = DEFAULT_LOAD_ADDRESS) noexcept;
	void Remove() noexcept;
	bool IsInstalled() noexcept;

	void KeepStateAlive() noexcept;

	constexpr int LUA_TYPE_NONE = -1;
	constexpr int LUA_TYPE_NUMBER = 3;
	constexpr int LUA_TYPE_STRING = 4;
	constexpr int LUA_TYPE_NIL = 0;
	constexpr int LUA_TYPE_TABLE = 5;
	constexpr int LUA_TYPE_FUNCTION = 6;
	constexpr int LUA_TYPE_THREAD = 8;
	constexpr int LUA_REGISTRY_INDEX = -10000;
	constexpr std::uintptr_t LUA_CREATE_TABLE_ADDRESS = 0x43428607u;
	constexpr std::uintptr_t LUA_LOAD_ADDRESS = 0x43433944u;
	constexpr std::uintptr_t LUA_PUSH_CCLOSURE_ADDRESS = 0x43432F73u;
	constexpr std::uintptr_t LUA_SET_FIELD_ADDRESS = 0x43435B37u;
	constexpr std::uintptr_t LUA_PUSH_STRING_ADDRESS = 0x434370E4u;
	constexpr std::uintptr_t LUA_SET_TOP_ADDRESS = 0x43426BDFu;
	constexpr std::uintptr_t LUA_FIND_TABLE_ADDRESS = 0x43426632u;
	constexpr std::uintptr_t LUA_GET_STACK_ADDRESS = 0x4342D7E7u;
	constexpr std::uintptr_t LUA_GET_INFO_ADDRESS = 0x434322D1u;
	constexpr std::uintptr_t LUA_TYPE_ADDRESS = 0x4343654Au;
	constexpr std::uintptr_t LUA_PUSH_VALUE_ADDRESS = 0x4342CEA7u;
	constexpr std::uintptr_t LUA_REMOVE_ADDRESS = 0x434321D5u;
	constexpr std::uintptr_t LUA_PUSH_NUMBER_ADDRESS = 0x4343525Fu;
	constexpr std::uintptr_t LUA_TO_LSTRING_ADDRESS = 0x43435597u;
	constexpr std::uintptr_t LUA_PUSH_LSTRING_ADDRESS = 0x43426891u;
	constexpr std::uintptr_t LUA_GET_FIELD_ADDRESS = 0x4342EBA2u;
	constexpr std::uintptr_t LUA_CALL_ADDRESS = 0x43431F3Au;
	constexpr std::uintptr_t LJ_DISPATCH_UPDATE_ADDRESS = 0x43432534u;
	constexpr std::uintptr_t LJ_DEBUG_FRAMEPC_ADDRESS = 0x4343B0D9u;
	constexpr std::uintptr_t LJ_DEBUG_VARNAME_ADDRESS = 0x4343B1CDu;
	constexpr std::uintptr_t LJ_DEBUG_UVNAME_ADDRESS = 0x4342B1B5u;
	constexpr std::uintptr_t LJ_GC_BARRIERF_ADDRESS = 0x43431E72u;
	constexpr std::uintptr_t LJ_TRACE_FLUSHALL_ADDRESS = 0x4342A819u;
	constexpr std::uintptr_t LUAL_LOADBUFFER_ADDRESS = 0x43426D2Fu;
	constexpr std::uintptr_t LUA_SLOT_ADDRESS = 0x433CBCBBu;
	constexpr std::uintptr_t LUA_GET_OR_CREATE_STATE_ADDRESS = 0x433C05F9u;
	inline const auto& DEFAULT_INFO_OPTIONS = _("flnSu");
	inline const auto& VALID_INFO_OPTIONS = _("SlnufL");
	constexpr std::size_t MAX_INFO_OPTIONS = 16;
	constexpr int TRACEBACK_HEAD_LEVELS = 12;
	constexpr int TRACEBACK_TAIL_LEVELS = 10;
	constexpr std::size_t FUNCTION_FFID_OFFSET = 0x06;
	constexpr std::size_t FUNCTION_CFUNCTION_OFFSET = 0x14;
	constexpr std::uint8_t FUNCTION_FFID_C = 1;
	constexpr std::uint8_t FUNCTION_FFID_LUA = 0;
	constexpr std::size_t STATE_STACK_OFFSET = 0x1C;
	constexpr std::size_t FUNCTION_PC_OFFSET = 0x10;
	constexpr std::size_t PROTO_SIZE = 0x40;
	constexpr std::size_t PROTO_NUMPARAMS_OFFSET = 0x06;
	constexpr std::size_t PROTO_FLAGS_OFFSET = 0x25;
	constexpr std::uint8_t PROTO_VARARG = 0x02;
	constexpr std::uint32_t FRAME_TYPE_MASK = 7;
	constexpr std::uint32_t FRAME_TYPE_VARARG = 3;
	constexpr std::uint32_t NO_BYTECODE_POSITION = 0xFFFFFFFFu;
	constexpr std::size_t FUNCTION_NUPVALUES_OFFSET = 0x07;
	constexpr std::size_t FUNCTION_LUA_UPVALUES_OFFSET = 0x14;
	constexpr std::size_t FUNCTION_C_UPVALUES_OFFSET = 0x18;
	constexpr std::size_t UPVALUE_VALUE_OFFSET = 0x10;
	constexpr std::size_t GC_MARKED_OFFSET = 0x04;
	constexpr std::uint8_t GC_WHITE_BITS = 0x03;
	constexpr std::uint8_t GC_BLACK_BIT = 0x04;
	constexpr std::int32_t ITYPE_NIL = -1;
	constexpr std::int32_t ITYPE_FALSE = -2;
	constexpr std::int32_t ITYPE_TRUE = -3;
	constexpr std::int32_t ITYPE_LIGHT_USERDATA = -4;
	constexpr std::int32_t ITYPE_THREAD = -7;
	constexpr std::int32_t ITYPE_FUNCTION = -9;
	constexpr std::int32_t ITYPE_TABLE = -12;
	constexpr std::int32_t ITYPE_USERDATA = -13;
	constexpr std::uint32_t ITYPE_NUMBER_MAX = 0xFFFFFFF2u;
	constexpr std::uint32_t BASEMT_NUMBER_INDEX = 13;
	constexpr std::size_t FUNCTION_ENV_OFFSET = 0x08;
	constexpr std::size_t USERDATA_ENV_OFFSET = 0x08;
	constexpr std::size_t USERDATA_METATABLE_OFFSET = 0x10;
	constexpr std::size_t TABLE_METATABLE_OFFSET = 0x10;
	constexpr std::size_t THREAD_ENV_OFFSET = 0x24;
	constexpr std::size_t GLOBAL_GCROOT_OFFSET = 0xE8;
	constexpr std::size_t GCROOT_BASEMT = 22;
	constexpr std::size_t STATE_GLOBAL_OFFSET = 0x08;
	constexpr std::size_t GLOBAL_HOOKMASK_OFFSET = 0x71;
	constexpr std::size_t GLOBAL_HOOKCOUNT_OFFSET = 0xC0;
	constexpr std::size_t GLOBAL_HOOKCSTART_OFFSET = 0xC4;
	constexpr std::size_t GLOBAL_HOOKF_OFFSET = 0xC8;
	constexpr std::size_t GLOBAL_TRACE_STATE_OFFSET = 0x228;
	constexpr std::uint32_t TRACE_STATE_ACTIVE = 0x10;
	constexpr std::uint8_t HOOK_EVENT_MASK = 0x0F;
	constexpr int HOOK_MASK_CALL = 1 << 0;
	constexpr int HOOK_MASK_RETURN = 1 << 1;
	constexpr int HOOK_MASK_LINE = 1 << 2;
	constexpr int HOOK_MASK_COUNT = 1 << 3;
	inline const auto& HOOK_REGISTRY_KEY = _("skeetsdk.debug.hook");

	constexpr std::array<std::uint8_t, 9> LOAD_PROLOGUE = { 0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8, 0x83, 0xEC, 0x78 };

	constexpr std::size_t LOAD_PATCH_SIZE = 6;

	constexpr std::array<std::uint8_t, 4> GET_STACK_PROLOGUE = { 0x55, 0x8B, 0xEC, 0x51 };

	constexpr std::array<std::uint8_t, 6> GET_INFO_PROLOGUE = { 0x6A, 0x00, 0xFF, 0x74, 0x24, 0x10 };

	struct TValue {
		std::uint32_t value;
		std::int32_t type;
	};

	struct LuaDebug_t {
		int event;
		const char* name;
		const char* nameWhat;
		const char* what;
		const char* source;
		int currentLine;
		int upvalueCount;
		int lineDefined;
		int lastLineDefined;
		char shortSource[60];
		int frameIndex;
		int parameterCount;
		int isVararg;
	};

	static_assert(sizeof(TValue) == 8);
	static_assert(offsetof(LuaDebug_t, frameIndex) == 0x60);
	static_assert(sizeof(LuaDebug_t) == 0x6C);
	using LuaCFunction = int(__cdecl*)(void* luaState);

	using LoadFn = int(__cdecl*)(void* luaState, void* reader, void* data, const char* chunkName, const char* mode);

	using CreateTableFn = void(__cdecl*)(void* luaState, int arraySize, int recordSize);
	using PushCClosureFn = void(__cdecl*)(void* luaState, LuaCFunction function, int upvalues);
	using SetFieldFn = void(__cdecl*)(void* luaState, int index, const char* key);
	using PushStringFn = void(__cdecl*)(void* luaState, const char* value);
	using SetTopFn = void(__cdecl*)(void* luaState, int index);
	using FindTableFn = const char*(__cdecl*)(void* luaState, int index, const char* name, int sizeHint);
	using GetStackFn = int(__cdecl*)(void* luaState, int level, LuaDebug_t* debug);
	using GetInfoFn = int(__cdecl*)(void* luaState, const char* options, LuaDebug_t* debug);
	using TypeFn = int(__cdecl*)(void* luaState, int index);
	using PushValueFn = void(__cdecl*)(void* luaState, int index);
	using RemoveFn = void(__cdecl*)(void* luaState, int index);
	using PushNumberFn = void(__cdecl*)(void* luaState, double value);
	using ToLStringFn = const char*(__cdecl*)(void* luaState, int index, std::size_t* length);
	using PushLStringFn = void(__cdecl*)(void* luaState, const char* value, std::size_t length);
	using GetFieldFn = void(__cdecl*)(void* luaState, int index, const char* key);
	using CallFn = void(__cdecl*)(void* luaState, int argumentCount, int resultCount);
	using DispatchUpdateFn = void(__cdecl*)(void* globalState);
	using LuaHook = void(__cdecl*)(void* luaState, LuaDebug_t* debug);
	using FramePcFn = std::uint32_t(__cdecl*)(void* luaState, const void* function, const TValue* nextFrame);
	using VarNameFn = const char*(__cdecl*)(const void* proto, std::uint32_t pc, std::uint32_t slot);
	using UpvalueNameFn = const char*(__cdecl*)(const void* proto, std::uint32_t index);
	using BarrierFn = void(__cdecl*)(void* globalState, void* owner, void* value);
	using FlushAllFn = int(__cdecl*)(void* luaState);
	using LoadBufferFn = int(__cdecl*)(void* luaState, const char* buffer, std::size_t size, const char* name);
	using LuaSlotFn = void**(__cdecl*)();
	using GetOrCreateStateFn = void*(__cdecl*)();

	struct InlineHook_t {
		std::uintptr_t target{};
		std::array<std::uint8_t, 8> originalBytes{};
		std::size_t patchSize{};
		std::uint8_t* trampoline{};
	};

	struct HookState_t {
		std::mutex mutex;
		InlineHook_t loadHook{};
		LoadFn originalLoad{};
		bool installed{};
	};

	inline HookState_t hookState;
	inline const auto CREATE_TABLE = reinterpret_cast<CreateTableFn>(LUA_CREATE_TABLE_ADDRESS);
	inline const auto PUSH_CCLOSURE = reinterpret_cast<PushCClosureFn>(LUA_PUSH_CCLOSURE_ADDRESS);
	inline const auto SET_FIELD = reinterpret_cast<SetFieldFn>(LUA_SET_FIELD_ADDRESS);
	inline const auto PUSH_STRING = reinterpret_cast<PushStringFn>(LUA_PUSH_STRING_ADDRESS);
	inline const auto SET_TOP = reinterpret_cast<SetTopFn>(LUA_SET_TOP_ADDRESS);
	inline const auto FIND_TABLE = reinterpret_cast<FindTableFn>(LUA_FIND_TABLE_ADDRESS);
	inline const auto GET_STACK = reinterpret_cast<GetStackFn>(LUA_GET_STACK_ADDRESS);
	inline const auto GET_INFO = reinterpret_cast<GetInfoFn>(LUA_GET_INFO_ADDRESS);
	inline const auto GET_TYPE = reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS);
	inline const auto PUSH_VALUE = reinterpret_cast<PushValueFn>(LUA_PUSH_VALUE_ADDRESS);
	inline const auto REMOVE_INDEX = reinterpret_cast<RemoveFn>(LUA_REMOVE_ADDRESS);
	inline const auto PUSH_NUMBER = reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS);
	inline const auto TO_LSTRING = reinterpret_cast<ToLStringFn>(LUA_TO_LSTRING_ADDRESS);
	inline const auto PUSH_LSTRING = reinterpret_cast<PushLStringFn>(LUA_PUSH_LSTRING_ADDRESS);
	inline const auto GET_FIELD = reinterpret_cast<GetFieldFn>(LUA_GET_FIELD_ADDRESS);
	inline const auto CALL = reinterpret_cast<CallFn>(LUA_CALL_ADDRESS);
	inline const auto DISPATCH_UPDATE = reinterpret_cast<DispatchUpdateFn>(LJ_DISPATCH_UPDATE_ADDRESS);
	inline const auto FRAME_PC = reinterpret_cast<FramePcFn>(LJ_DEBUG_FRAMEPC_ADDRESS);
	inline const auto VAR_NAME = reinterpret_cast<VarNameFn>(LJ_DEBUG_VARNAME_ADDRESS);
	inline const auto UPVALUE_NAME = reinterpret_cast<UpvalueNameFn>(LJ_DEBUG_UVNAME_ADDRESS);
	inline const auto GC_BARRIER = reinterpret_cast<BarrierFn>(LJ_GC_BARRIERF_ADDRESS);
	inline const auto TRACE_FLUSH_ALL = reinterpret_cast<FlushAllFn>(LJ_TRACE_FLUSHALL_ADDRESS);
	inline const auto LOAD_BUFFER = reinterpret_cast<LoadBufferFn>(LUAL_LOADBUFFER_ADDRESS);
	bool IsReadable(const void* address, std::size_t size) noexcept;

	__forceinline bool IsExpectedCode(const void* address, const std::uint8_t* expected, std::size_t size) noexcept {
		return IsReadable(address, size) && std::equal(expected, expected + size, static_cast<const std::uint8_t*>(address));
	}

	const TValue* Argument(void* luaState, int index) noexcept;

	__forceinline const TValue* StackTop(void* luaState) noexcept {
		const auto state = static_cast<const std::uint8_t*>(luaState);
		return *reinterpret_cast<TValue* const*>(state + 0x14) - 1;
	}

	bool ReadInteger(void* luaState, int index, int& value) noexcept;
	bool ReadLevel(void* luaState, int index, int& level) noexcept;

	__forceinline void SetStringField(void* luaState, const char* key, const char* value) noexcept {
		PUSH_STRING(luaState, value);
		SET_FIELD(luaState, -2, key);
	}

	__forceinline void SetNumberField(void* luaState, const char* key, int value) noexcept {
		PUSH_NUMBER(luaState, static_cast<double>(value));
		SET_FIELD(luaState, -2, key);
	}

	__forceinline void MoveIntoField(void* luaState, const char* key) noexcept {
		PUSH_VALUE(luaState, -2);
		REMOVE_INDEX(luaState, -3);
		SET_FIELD(luaState, -2, key);
	}

	__forceinline bool HasOption(const char* options, char option) noexcept {
		return std::strchr(options, option) != nullptr;
	}

	int __cdecl NativeGetInfo(void* luaState) noexcept;
	int StackEnd(void* thread, int level) noexcept;
	void* ThreadArgument(void* luaState, int& argument) noexcept;
	void AppendFrame(std::string& traceback, void* thread, LuaDebug_t& debug);
	int __cdecl NativeTraceback(void* luaState) noexcept;

	__forceinline std::uint8_t* GlobalState(void* luaState) noexcept {
		return *reinterpret_cast<std::uint8_t**>(static_cast<std::uint8_t*>(luaState) + STATE_GLOBAL_OFFSET);
	}

	template <typename T>
	T& GlobalField(std::uint8_t* globalState, std::size_t offset) noexcept {
		return *reinterpret_cast<T*>(globalState + offset);
	}

	void SetHook(void* luaState, LuaHook hook, int mask, int count) noexcept;
	// lua errors unwind through this frame: no objects with destructors, not noexcept
	void __cdecl DispatchHook(void* luaState, LuaDebug_t* debug);
	int __cdecl NativeSetHook(void* luaState) noexcept;
	int __cdecl NativeGetHook(void* luaState) noexcept;

	__forceinline TValue* PointerValue(const TValue& value) noexcept {
		return reinterpret_cast<TValue*>(static_cast<std::uintptr_t>(value.value));
	}

	__forceinline const std::uint8_t* FunctionProto(const std::uint8_t* function) noexcept {
		return *reinterpret_cast<const std::uint8_t* const*>(function + FUNCTION_PC_OFFSET) - PROTO_SIZE;
	}

	const char* LocalSlot(void* thread, const LuaDebug_t& debug, int n, TValue*& slot) noexcept;
	int __cdecl NativeGetLocal(void* luaState) noexcept;
	int __cdecl NativeSetLocal(void* luaState) noexcept;

	__forceinline bool IsGcValue(const TValue& value) noexcept {
		return static_cast<std::uint32_t>(value.type) + 4u > 0xFFFFFFF6u;
	}

	void ObjectBarrier(void* luaState, std::uint8_t* owner, std::uint8_t* object) noexcept;

	__forceinline void PushRaw(void* luaState, std::uint32_t value, std::int32_t type) noexcept {
		PUSH_STRING(luaState, nullptr);
		*const_cast<TValue*>(StackTop(luaState)) = TValue{ value, type };
	}

	void PushTableOrNil(void* luaState, const std::uint8_t* table) noexcept;

	__forceinline std::uint8_t*& ObjectField(const TValue& value, std::size_t offset) noexcept {
		return *reinterpret_cast<std::uint8_t**>(reinterpret_cast<std::uint8_t*>(PointerValue(value)) + offset);
	}

	std::uint8_t*& BaseMetatable(void* luaState, std::int32_t type) noexcept;
	std::uint8_t** EnvironmentSlot(const TValue& value) noexcept;
	int __cdecl NativeGetMetatable(void* luaState) noexcept;
	int __cdecl NativeSetMetatable(void* luaState) noexcept;
	int __cdecl NativeGetFenv(void* luaState) noexcept;
	int __cdecl NativeSetFenv(void* luaState) noexcept;
	int __cdecl NativeGetRegistry(void* luaState) noexcept;
	const char* UpvalueSlot(std::uint8_t* function, int n, TValue*& slot, std::uint8_t*& owner) noexcept;

	__forceinline std::uint8_t* FunctionArgument(void* luaState, int index) noexcept {
		if (GET_TYPE(luaState, index) != LUA_TYPE_FUNCTION)
			return nullptr;
		return reinterpret_cast<std::uint8_t*>(PointerValue(*Argument(luaState, index)));
	}

	int __cdecl NativeGetUpvalue(void* luaState) noexcept;
	int __cdecl NativeSetUpvalue(void* luaState) noexcept;
	std::uint8_t** LuaUpvalueRef(void* luaState, int functionIndex, int nIndex) noexcept;
	int __cdecl NativeUpvalueId(void* luaState) noexcept;
	int __cdecl NativeUpvalueJoin(void* luaState) noexcept;
	void RegisterBuildInfo(void* luaState) noexcept;

	class DebugConsole {
	public:
		DebugConsole() noexcept {
			allocated = AllocConsole() != FALSE;
			if (HWND window = GetConsoleWindow()) {
				DeleteMenu(GetSystemMenu(window, FALSE), SC_CLOSE, MF_BYCOMMAND);
				SetForegroundWindow(window);
			}
			SetConsoleCtrlHandler(&IgnoreControl, TRUE);
			input = CreateFileA(
				_("CONIN$"), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
			output = CreateFileA(
				_("CONOUT$"), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
		}

		~DebugConsole() {
			if (input != INVALID_HANDLE_VALUE) {
				CloseHandle(input);
			}
			if (output != INVALID_HANDLE_VALUE) {
				CloseHandle(output);
			}
			SetConsoleCtrlHandler(&IgnoreControl, FALSE);
			if (allocated) {
				FreeConsole();
			}
		}

		DebugConsole(const DebugConsole&) = delete;
		DebugConsole& operator=(const DebugConsole&) = delete;

		bool IsOpen() const noexcept {
			return input != INVALID_HANDLE_VALUE && output != INVALID_HANDLE_VALUE;
		}

		void Write(const char* text) const noexcept {
			DWORD written = 0;
			WriteConsoleA(output, text, static_cast<DWORD>(std::strlen(text)), &written, nullptr);
		}

		bool ReadLine(char* buffer, std::size_t size) const noexcept {
			DWORD read = 0;
			if (!ReadConsoleA(input, buffer, static_cast<DWORD>(size - 1), &read, nullptr) || read == 0)
				return false;
			buffer[read] = '\0';
			buffer[std::strcspn(buffer, _("\r\n"))] = '\0';
			return true;
		}

	private:
		static BOOL WINAPI IgnoreControl(DWORD) noexcept {
			return TRUE;
		}

		bool allocated{};
		HANDLE input{ INVALID_HANDLE_VALUE };
		HANDLE output{ INVALID_HANDLE_VALUE };
	};

	std::uint8_t* LevelEnvironment(void* luaState, int level) noexcept;

	void RunDebugCommand(void* luaState, const DebugConsole& console, const char* line, std::uint8_t* environment) noexcept;

	int __cdecl NativeDebug(void* luaState) noexcept;
	void RegisterDebug(void* luaState) noexcept;
	void RegisterAll(void* luaState) noexcept;

	int __cdecl GuardedLoad(void* luaState, void* reader, void* data, const char* chunkName, const char* mode) noexcept;

	void WriteJump(std::uint8_t* source, const void* destination) noexcept;

}
