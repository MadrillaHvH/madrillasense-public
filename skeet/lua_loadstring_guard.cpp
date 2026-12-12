#include "pch.h"
#include "lua_loadstring_guard.hpp"
#include "ui_tabs.hpp"
#include "ui_texture.hpp"
#include "ui_listbox.hpp"
#include "fontawesome.hpp"
#include "voice_message.hpp"
#include "entity_icon.hpp"
#include "cheat_revealer.hpp"
#include "persist.hpp"
#include "jit_lib.hpp"
#include "esp_dpi.hpp"

bool LuaGuard::IsReadable(const void* address, std::size_t size) noexcept {
	if (address == nullptr || size == 0)
		return false;
	MEMORY_BASIC_INFORMATION memory{};
	if (VirtualQuery(address, &memory, sizeof(memory)) != sizeof(memory))
		return false;
	if (memory.State != MEM_COMMIT || (memory.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
		return false;
	const auto begin = reinterpret_cast<std::uintptr_t>(address);
	const auto regionBegin = reinterpret_cast<std::uintptr_t>(memory.BaseAddress);
	const auto regionEnd = regionBegin + memory.RegionSize;
	return begin >= regionBegin && begin <= regionEnd && size <= regionEnd - begin;
}

const LuaGuard::TValue* LuaGuard::Argument(void* luaState, int index) noexcept {
	if (index < 1 || !IsReadable(luaState, 0x18))
		return nullptr;
	const auto state = static_cast<const std::uint8_t*>(luaState);
	const auto stackBase = *reinterpret_cast<TValue* const*>(state + 0x10);
	const auto stackTop = *reinterpret_cast<TValue* const*>(state + 0x14);
	if (stackBase == nullptr || stackTop - stackBase < index)
		return nullptr;
	const TValue* argument = stackBase + (index - 1);
	return IsReadable(argument, sizeof(TValue)) ? argument : nullptr;
}

bool LuaGuard::ReadInteger(void* luaState, int index, int& value) noexcept {
	const TValue* argument = Argument(luaState, index);
	if (argument == nullptr)
		return false;
	double number = 0.0;
	std::memcpy(&number, argument, sizeof(number));
	if (!std::isfinite(number) || number < static_cast<double>(std::numeric_limits<int>::min()) ||
		number > static_cast<double>(std::numeric_limits<int>::max()))
		return false;
	value = static_cast<int>(number);
	return true;
}

bool LuaGuard::ReadLevel(void* luaState, int index, int& level) noexcept {
	const TValue* argument = Argument(luaState, index);
	if (argument == nullptr)
		return false;
	double number = 0.0;
	std::memcpy(&number, argument, sizeof(number));
	if (!std::isfinite(number) || number < 0.0 || number > static_cast<double>(std::numeric_limits<int>::max()))
		return false;
	level = static_cast<int>(number);
	return true;
}

int __cdecl LuaGuard::NativeGetInfo(void* luaState) noexcept {
	const char* options = DEFAULT_INFO_OPTIONS;
	if (GET_TYPE(luaState, 2) == LUA_TYPE_STRING) {
		options = TO_LSTRING(luaState, 2, nullptr);
	}

	const std::size_t optionCount = std::strlen(options);
	if (optionCount > MAX_INFO_OPTIONS || std::strspn(options, VALID_INFO_OPTIONS) != optionCount) {
		PUSH_STRING(luaState, nullptr);
		return 1;
	}

	LuaDebug_t debug{};
	const int argumentType = GET_TYPE(luaState, 1);
	if (argumentType == LUA_TYPE_FUNCTION) {
		char functionOptions[MAX_INFO_OPTIONS + 2] = { '>' };
		std::memcpy(functionOptions + 1, options, optionCount + 1);
		PUSH_VALUE(luaState, 1);
		if (GET_INFO(luaState, functionOptions, &debug) == 0) {
			PUSH_STRING(luaState, nullptr);
			return 1;
		}
	} else {
		int level = 0;
		if (argumentType != LUA_TYPE_NUMBER || !ReadLevel(luaState, 1, level) || GET_STACK(luaState, level, &debug) == 0 ||
			GET_INFO(luaState, options, &debug) == 0) {
			PUSH_STRING(luaState, nullptr);
			return 1;
		}
	}

	CREATE_TABLE(luaState, 0, 2);
	if (HasOption(options, 'S')) {
		SetStringField(luaState, _("source"), debug.source);
		SetStringField(luaState, _("short_src"), debug.shortSource);
		SetNumberField(luaState, _("linedefined"), debug.lineDefined);
		SetNumberField(luaState, _("lastlinedefined"), debug.lastLineDefined);
		SetStringField(luaState, _("what"), debug.what);
	}
	if (HasOption(options, 'l')) {
		SetNumberField(luaState, _("currentline"), debug.currentLine);
	}
	if (HasOption(options, 'u')) {
		SetNumberField(luaState, _("nups"), debug.upvalueCount);
	}
	if (HasOption(options, 'n')) {
		SetStringField(luaState, _("name"), debug.name);
		SetStringField(luaState, _("namewhat"), debug.nameWhat);
	}
	if (HasOption(options, 'L')) {
		MoveIntoField(luaState, _("activelines"));
	}
	if (HasOption(options, 'f')) {
		MoveIntoField(luaState, _("func"));
	}
	return 1;
}

int LuaGuard::StackEnd(void* thread, int level) noexcept {
	LuaDebug_t debug{};
	if (GET_STACK(thread, level, &debug) == 0)
		return level;
	int present = level;
	int step = 1;
	int missing = level + 1;
	while (GET_STACK(thread, missing, &debug) != 0) {
		present = missing;
		step *= 2;
		missing = present + step;
	}
	while (missing - present > 1) {
		const int middle = present + (missing - present) / 2;
		if (GET_STACK(thread, middle, &debug) != 0) {
			present = middle;
		} else {
			missing = middle;
		}
	}
	return missing;
}

void* LuaGuard::ThreadArgument(void* luaState, int& argument) noexcept {
	argument = 0;
	if (GET_TYPE(luaState, 1) != LUA_TYPE_THREAD)
		return luaState;
	const TValue* value = Argument(luaState, 1);
	if (value == nullptr)
		return nullptr;
	argument = 1;
	return reinterpret_cast<void*>(static_cast<std::uintptr_t>(value->value));
}

void LuaGuard::AppendFrame(std::string& traceback, void* thread, LuaDebug_t& debug) {
	if (GET_INFO(thread, _("Snlf"), &debug) == 0) {
		traceback += _("\n\t?");
		return;
	}
	const auto* function = reinterpret_cast<const std::uint8_t*>(static_cast<std::uintptr_t>(StackTop(thread)->value));
	SET_TOP(thread, -2);

	const bool named = debug.nameWhat != nullptr && *debug.nameWhat != '\0';
	const std::uint8_t ffid = function[FUNCTION_FFID_OFFSET];
	traceback += _("\n\t");
	if (ffid > FUNCTION_FFID_C && !named) {
		traceback += _("[builtin#");
		traceback += std::to_string(ffid);
		traceback += _("]:");
	} else {
		traceback += debug.shortSource;
		traceback += ':';
	}
	if (debug.currentLine > 0) {
		traceback += std::to_string(debug.currentLine);
		traceback += ':';
	}

	if (named) {
		traceback += _(" in function '");
		traceback += debug.name != nullptr ? debug.name : _("?");
		traceback += '\'';
	} else if (*debug.what == 'm') {
		traceback += _(" in main chunk");
	} else if (*debug.what == 'C') {
		std::uint32_t address = 0;
		std::memcpy(&address, function + FUNCTION_CFUNCTION_OFFSET, sizeof(address));
		char text[16]{};
		std::snprintf(text, sizeof(text), _("0x%08x"), address);
		traceback += _(" at ");
		traceback += text;
	} else {
		traceback += _(" in function <");
		traceback += debug.shortSource;
		traceback += ':';
		traceback += std::to_string(debug.lineDefined);
		traceback += '>';
	}
}

int __cdecl LuaGuard::NativeTraceback(void* luaState) noexcept {
	int argument = 0;
	void* thread = ThreadArgument(luaState, argument);
	if (thread == nullptr) {
		PUSH_STRING(luaState, nullptr);
		return 1;
	}

	std::size_t messageLength = 0;
	const char* message = nullptr;
	const int messageType = GET_TYPE(luaState, argument + 1);
	if (messageType == LUA_TYPE_STRING || messageType == LUA_TYPE_NUMBER) {
		message = TO_LSTRING(luaState, argument + 1, &messageLength);
	} else if (messageType != LUA_TYPE_NONE) {
		PUSH_VALUE(luaState, argument + 1);
		return 1;
	}

	int level = thread == luaState ? 1 : 0;
	if (GET_TYPE(luaState, argument + 2) == LUA_TYPE_NUMBER) {
		ReadLevel(luaState, argument + 2, level);
	}

	try {
		std::string traceback;
		if (message != nullptr) {
			traceback.append(message, messageLength);
			traceback += '\n';
		}
		traceback += _("stack traceback:");

		const int end = StackEnd(thread, level);
		const bool elide = end - level > TRACEBACK_HEAD_LEVELS + TRACEBACK_TAIL_LEVELS;
		for (int current = level; current < end; ++current) {
			if (elide && current == level + TRACEBACK_HEAD_LEVELS) {
				traceback += _("\n\t...");
				current = end - TRACEBACK_TAIL_LEVELS - 1;
				continue;
			}
			LuaDebug_t debug{};
			if (GET_STACK(thread, current, &debug) == 0)
				break;
			AppendFrame(traceback, thread, debug);
		}
		PUSH_LSTRING(luaState, traceback.data(), traceback.size());
	} catch (...) {
		PUSH_STRING(luaState, nullptr);
	}
	return 1;
}

void LuaGuard::SetHook(void* luaState, LuaHook hook, int mask, int count) noexcept {
	std::uint8_t* globalState = GlobalState(luaState);
	mask &= HOOK_EVENT_MASK;
	if (hook == nullptr || mask == 0) {
		mask = 0;
		hook = nullptr;
	}
	GlobalField<LuaHook>(globalState, GLOBAL_HOOKF_OFFSET) = hook;
	GlobalField<std::int32_t>(globalState, GLOBAL_HOOKCOUNT_OFFSET) = count;
	GlobalField<std::int32_t>(globalState, GLOBAL_HOOKCSTART_OFFSET) = count;
	auto& hookMask = GlobalField<std::uint8_t>(globalState, GLOBAL_HOOKMASK_OFFSET);
	hookMask = static_cast<std::uint8_t>((hookMask & ~HOOK_EVENT_MASK) | mask);
	GlobalField<std::uint32_t>(globalState, GLOBAL_TRACE_STATE_OFFSET) &= ~TRACE_STATE_ACTIVE;
	DISPATCH_UPDATE(globalState);
}

void __cdecl LuaGuard::DispatchHook(void* luaState, LuaDebug_t* debug) {
	static const char* const EVENT_NAMES[] = { _("call"), _("return"), _("line"), _("count"), _("tail return") };
	GET_FIELD(luaState, LUA_REGISTRY_INDEX, HOOK_REGISTRY_KEY);
	if (GET_TYPE(luaState, -1) != LUA_TYPE_FUNCTION) {
		SET_TOP(luaState, -2);
		return;
	}
	const bool knownEvent = debug->event >= 0 && debug->event < static_cast<int>(std::size(EVENT_NAMES));
	PUSH_STRING(luaState, knownEvent ? EVENT_NAMES[debug->event] : _("?"));
	if (debug->currentLine >= 0) {
		PUSH_NUMBER(luaState, static_cast<double>(debug->currentLine));
	} else {
		PUSH_STRING(luaState, nullptr);
	}
	CALL(luaState, 2, 0);
}

int __cdecl LuaGuard::NativeSetHook(void* luaState) noexcept {
	const int argument = GET_TYPE(luaState, 1) == LUA_TYPE_THREAD ? 1 : 0;
	LuaHook hook = nullptr;
	int mask = 0;
	int count = 0;
	if (GET_TYPE(luaState, argument + 1) == LUA_TYPE_FUNCTION) {
		hook = &DispatchHook;
		if (GET_TYPE(luaState, argument + 2) == LUA_TYPE_STRING) {
			const char* maskText = TO_LSTRING(luaState, argument + 2, nullptr);
			if (HasOption(maskText, 'c')) {
				mask |= HOOK_MASK_CALL;
			}
			if (HasOption(maskText, 'r')) {
				mask |= HOOK_MASK_RETURN;
			}
			if (HasOption(maskText, 'l')) {
				mask |= HOOK_MASK_LINE;
			}
		}
		if (GET_TYPE(luaState, argument + 3) == LUA_TYPE_NUMBER) {
			ReadLevel(luaState, argument + 3, count);
		}
		if (count > 0) {
			mask |= HOOK_MASK_COUNT;
		}
		PUSH_VALUE(luaState, argument + 1);
	} else {
		PUSH_STRING(luaState, nullptr);
	}
	SET_FIELD(luaState, LUA_REGISTRY_INDEX, HOOK_REGISTRY_KEY);
	SetHook(luaState, hook, mask, count);
	return 0;
}

int __cdecl LuaGuard::NativeGetHook(void* luaState) noexcept {
	std::uint8_t* globalState = GlobalState(luaState);
	const LuaHook hook = GlobalField<LuaHook>(globalState, GLOBAL_HOOKF_OFFSET);
	if (hook != nullptr && hook != &DispatchHook) {
		PUSH_STRING(luaState, _("external hook"));
	} else {
		GET_FIELD(luaState, LUA_REGISTRY_INDEX, HOOK_REGISTRY_KEY);
	}

	const int mask = GlobalField<std::uint8_t>(globalState, GLOBAL_HOOKMASK_OFFSET) & HOOK_EVENT_MASK;
	char maskText[4]{};
	std::size_t length = 0;
	if (mask & HOOK_MASK_CALL) {
		maskText[length++] = 'c';
	}
	if (mask & HOOK_MASK_RETURN) {
		maskText[length++] = 'r';
	}
	if (mask & HOOK_MASK_LINE) {
		maskText[length++] = 'l';
	}
	PUSH_STRING(luaState, maskText);
	PUSH_NUMBER(luaState, static_cast<double>(GlobalField<std::int32_t>(globalState, GLOBAL_HOOKCSTART_OFFSET)));
	return 3;
}

const char* LuaGuard::LocalSlot(void* thread, const LuaDebug_t& debug, int n, TValue*& slot) noexcept {
	const auto state = static_cast<std::uint8_t*>(thread);
	const auto frameIndex = static_cast<std::uint32_t>(debug.frameIndex);
	TValue* frame = *reinterpret_cast<TValue**>(state + STATE_STACK_OFFSET) + (frameIndex & 0xFFFF);
	TValue* nextFrame = (frameIndex >> 16) != 0 ? frame + (frameIndex >> 16) : nullptr;
	const auto* function = reinterpret_cast<const std::uint8_t*>(PointerValue(*frame));
	const std::uint32_t pc = FRAME_PC(thread, function, nextFrame);
	if (nextFrame == nullptr) {
		nextFrame = *reinterpret_cast<TValue**>(state + 0x14);
	}

	if (n < 0) {
		if (pc == NO_BYTECODE_POSITION)
			return nullptr;
		const std::uint8_t* proto = FunctionProto(function);
		if ((proto[PROTO_FLAGS_OFFSET] & PROTO_VARARG) == 0)
			return nullptr;
		const std::ptrdiff_t index = proto[PROTO_NUMPARAMS_OFFSET] - static_cast<std::ptrdiff_t>(n);
		if ((static_cast<std::uint32_t>(frame->type) & FRAME_TYPE_MASK) == FRAME_TYPE_VARARG) {
			nextFrame = frame;
			frame = reinterpret_cast<TValue*>(
				reinterpret_cast<std::uint8_t*>(frame) - (static_cast<std::uint32_t>(frame->type) & ~FRAME_TYPE_MASK));
		}
		if (index >= nextFrame - frame)
			return nullptr;
		slot = frame + index;
		return _("(*vararg)");
	}

	const char* name = nullptr;
	if (pc != NO_BYTECODE_POSITION) {
		name = VAR_NAME(FunctionProto(function), pc, static_cast<std::uint32_t>(n) - 1);
	}
	if (name == nullptr && n > 0 && n < nextFrame - frame) {
		name = _("(*temporary)");
	}
	if (name != nullptr) {
		slot = frame + n;
	}
	return name;
}

int __cdecl LuaGuard::NativeGetLocal(void* luaState) noexcept {
	int argument = 0;
	void* thread = ThreadArgument(luaState, argument);
	int n = 0;
	if (thread == nullptr || GET_TYPE(luaState, argument + 2) != LUA_TYPE_NUMBER || !ReadInteger(luaState, argument + 2, n)) {
		PUSH_STRING(luaState, nullptr);
		return 1;
	}

	if (GET_TYPE(luaState, argument + 1) == LUA_TYPE_FUNCTION) {
		const auto* function = reinterpret_cast<const std::uint8_t*>(PointerValue(*Argument(luaState, argument + 1)));
		const char* name = nullptr;
		if (function[FUNCTION_FFID_OFFSET] == FUNCTION_FFID_LUA) {
			name = VAR_NAME(FunctionProto(function), 0, static_cast<std::uint32_t>(n) - 1);
		}
		PUSH_STRING(luaState, name);
		return 1;
	}

	int level = 0;
	LuaDebug_t debug{};
	if (GET_TYPE(luaState, argument + 1) != LUA_TYPE_NUMBER || !ReadLevel(luaState, argument + 1, level) ||
		GET_STACK(thread, level, &debug) == 0) {
		PUSH_STRING(luaState, nullptr);
		return 1;
	}

	PUSH_STRING(luaState, nullptr);
	TValue* slot = nullptr;
	const char* name = LocalSlot(thread, debug, n, slot);
	if (name == nullptr)
		return 1;
	*const_cast<TValue*>(StackTop(luaState)) = *slot;
	PUSH_STRING(luaState, name);
	PUSH_VALUE(luaState, -2);
	return 2;
}

int __cdecl LuaGuard::NativeSetLocal(void* luaState) noexcept {
	int argument = 0;
	void* thread = ThreadArgument(luaState, argument);
	int level = 0;
	int n = 0;
	LuaDebug_t debug{};
	const TValue* value = Argument(luaState, argument + 3);
	if (thread == nullptr || value == nullptr || GET_TYPE(luaState, argument + 1) != LUA_TYPE_NUMBER ||
		!ReadLevel(luaState, argument + 1, level) || GET_TYPE(luaState, argument + 2) != LUA_TYPE_NUMBER ||
		!ReadInteger(luaState, argument + 2, n) || GET_STACK(thread, level, &debug) == 0) {
		PUSH_STRING(luaState, nullptr);
		return 1;
	}

	TValue* slot = nullptr;
	const char* name = LocalSlot(thread, debug, n, slot);
	if (name != nullptr) {
		*slot = *value;
	}
	PUSH_STRING(luaState, name);
	return 1;
}

void LuaGuard::ObjectBarrier(void* luaState, std::uint8_t* owner, std::uint8_t* object) noexcept {
	if (object != nullptr && (object[GC_MARKED_OFFSET] & GC_WHITE_BITS) != 0 && (owner[GC_MARKED_OFFSET] & GC_BLACK_BIT) != 0) {
		GC_BARRIER(GlobalState(luaState), owner, object);
	}
}

void LuaGuard::PushTableOrNil(void* luaState, const std::uint8_t* table) noexcept {
	if (table == nullptr) {
		PUSH_STRING(luaState, nullptr);
	} else {
		PushRaw(luaState, static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(table)), ITYPE_TABLE);
	}
}

std::uint8_t*& LuaGuard::BaseMetatable(void* luaState, std::int32_t type) noexcept {
	const auto itype = static_cast<std::uint32_t>(type);
	const std::size_t index = itype < ITYPE_NUMBER_MAX ? BASEMT_NUMBER_INDEX : ~itype;
	return GlobalField<std::uint8_t*>(GlobalState(luaState), GLOBAL_GCROOT_OFFSET + (GCROOT_BASEMT + index) * sizeof(std::uint32_t));
}

std::uint8_t** LuaGuard::EnvironmentSlot(const TValue& value) noexcept {
	switch (value.type) {
	case ITYPE_FUNCTION:
		return &ObjectField(value, FUNCTION_ENV_OFFSET);
	case ITYPE_USERDATA:
		return &ObjectField(value, USERDATA_ENV_OFFSET);
	case ITYPE_THREAD:
		return &ObjectField(value, THREAD_ENV_OFFSET);
	default:
		return nullptr;
	}
}

int __cdecl LuaGuard::NativeGetMetatable(void* luaState) noexcept {
	const TValue* value = Argument(luaState, 1);
	if (value == nullptr) {
		PUSH_STRING(luaState, nullptr);
		return 1;
	}
	const std::uint8_t* metatable = nullptr;
	if (value->type == ITYPE_TABLE) {
		metatable = ObjectField(*value, TABLE_METATABLE_OFFSET);
	} else if (value->type == ITYPE_USERDATA) {
		metatable = ObjectField(*value, USERDATA_METATABLE_OFFSET);
	} else {
		metatable = BaseMetatable(luaState, value->type);
	}
	PushTableOrNil(luaState, metatable);
	return 1;
}

int __cdecl LuaGuard::NativeSetMetatable(void* luaState) noexcept {
	const int metatableType = GET_TYPE(luaState, 2);
	if (Argument(luaState, 1) == nullptr ||
		(metatableType != LUA_TYPE_TABLE && metatableType != LUA_TYPE_NIL && metatableType != LUA_TYPE_NONE)) {
		PUSH_STRING(luaState, nullptr);
		return 1;
	}
	const TValue* metatableValue = metatableType == LUA_TYPE_TABLE ? Argument(luaState, 2) : nullptr;
	auto* metatable = metatableValue != nullptr ? reinterpret_cast<std::uint8_t*>(PointerValue(*metatableValue)) : nullptr;

	const TValue& value = *Argument(luaState, 1);
	if (value.type == ITYPE_TABLE || value.type == ITYPE_USERDATA) {
		ObjectField(value, value.type == ITYPE_TABLE ? TABLE_METATABLE_OFFSET : USERDATA_METATABLE_OFFSET) = metatable;
		ObjectBarrier(luaState, reinterpret_cast<std::uint8_t*>(PointerValue(value)), metatable);
	} else {
		if (TRACE_FLUSH_ALL(luaState) != 0) {
			PUSH_STRING(luaState, nullptr);
			return 1;
		}
		const std::int32_t type = Argument(luaState, 1)->type;
		if (type == ITYPE_FALSE || type == ITYPE_TRUE) {
			BaseMetatable(luaState, ITYPE_FALSE) = metatable;
			BaseMetatable(luaState, ITYPE_TRUE) = metatable;
		} else {
			BaseMetatable(luaState, type) = metatable;
		}
	}
	PUSH_VALUE(luaState, 1);
	return 1;
}

int __cdecl LuaGuard::NativeGetFenv(void* luaState) noexcept {
	const TValue* value = Argument(luaState, 1);
	std::uint8_t** slot = value != nullptr ? EnvironmentSlot(*value) : nullptr;
	PushTableOrNil(luaState, slot != nullptr ? *slot : nullptr);
	return 1;
}

int __cdecl LuaGuard::NativeSetFenv(void* luaState) noexcept {
	const TValue* value = Argument(luaState, 1);
	std::uint8_t** slot = value != nullptr ? EnvironmentSlot(*value) : nullptr;
	if (slot == nullptr || GET_TYPE(luaState, 2) != LUA_TYPE_TABLE) {
		PUSH_STRING(luaState, nullptr);
		return 1;
	}
	auto* environment = reinterpret_cast<std::uint8_t*>(PointerValue(*Argument(luaState, 2)));
	*slot = environment;
	ObjectBarrier(luaState, reinterpret_cast<std::uint8_t*>(PointerValue(*value)), environment);
	PUSH_VALUE(luaState, 1);
	return 1;
}

int __cdecl LuaGuard::NativeGetRegistry(void* luaState) noexcept {
	PUSH_VALUE(luaState, LUA_REGISTRY_INDEX);
	return 1;
}

const char* LuaGuard::UpvalueSlot(std::uint8_t* function, int n, TValue*& slot, std::uint8_t*& owner) noexcept {
	if (n < 1 || n > function[FUNCTION_NUPVALUES_OFFSET])
		return nullptr;
	const auto index = static_cast<std::uint32_t>(n - 1);
	if (function[FUNCTION_FFID_OFFSET] == FUNCTION_FFID_LUA) {
		owner = reinterpret_cast<std::uint8_t**>(function + FUNCTION_LUA_UPVALUES_OFFSET)[index];
		slot = *reinterpret_cast<TValue**>(owner + UPVALUE_VALUE_OFFSET);
		return UPVALUE_NAME(FunctionProto(function), index);
	}
	owner = function;
	slot = reinterpret_cast<TValue*>(function + FUNCTION_C_UPVALUES_OFFSET) + index;
	return _("");
}

int __cdecl LuaGuard::NativeGetUpvalue(void* luaState) noexcept {
	std::uint8_t* function = FunctionArgument(luaState, 1);
	int n = 0;
	TValue* slot = nullptr;
	std::uint8_t* owner = nullptr;
	if (function == nullptr || GET_TYPE(luaState, 2) != LUA_TYPE_NUMBER || !ReadInteger(luaState, 2, n))
		return 0;
	const char* name = UpvalueSlot(function, n, slot, owner);
	if (name == nullptr)
		return 0;
	PUSH_STRING(luaState, name);
	PUSH_STRING(luaState, nullptr);
	UpvalueSlot(function, n, slot, owner);
	*const_cast<TValue*>(StackTop(luaState)) = *slot;
	return 2;
}

int __cdecl LuaGuard::NativeSetUpvalue(void* luaState) noexcept {
	std::uint8_t* function = FunctionArgument(luaState, 1);
	const TValue* value = Argument(luaState, 3);
	int n = 0;
	TValue* slot = nullptr;
	std::uint8_t* owner = nullptr;
	if (function == nullptr || value == nullptr || GET_TYPE(luaState, 2) != LUA_TYPE_NUMBER || !ReadInteger(luaState, 2, n))
		return 0;
	const char* name = UpvalueSlot(function, n, slot, owner);
	if (name == nullptr)
		return 0;
	*slot = *value;
	if (IsGcValue(*value)) {
		ObjectBarrier(luaState, owner, reinterpret_cast<std::uint8_t*>(PointerValue(*value)));
	}
	PUSH_STRING(luaState, name);
	return 1;
}

std::uint8_t** LuaGuard::LuaUpvalueRef(void* luaState, int functionIndex, int nIndex) noexcept {
	std::uint8_t* function = FunctionArgument(luaState, functionIndex);
	int n = 0;
	if (function == nullptr || function[FUNCTION_FFID_OFFSET] != FUNCTION_FFID_LUA || GET_TYPE(luaState, nIndex) != LUA_TYPE_NUMBER ||
		!ReadInteger(luaState, nIndex, n) || n < 1 || n > function[FUNCTION_NUPVALUES_OFFSET])
		return nullptr;
	return reinterpret_cast<std::uint8_t**>(function + FUNCTION_LUA_UPVALUES_OFFSET) + (n - 1);
}

int __cdecl LuaGuard::NativeUpvalueId(void* luaState) noexcept {
	std::uint8_t* function = FunctionArgument(luaState, 1);
	int n = 0;
	TValue* slot = nullptr;
	std::uint8_t* owner = nullptr;
	if (function == nullptr || GET_TYPE(luaState, 2) != LUA_TYPE_NUMBER || !ReadInteger(luaState, 2, n) ||
		UpvalueSlot(function, n, slot, owner) == nullptr) {
		PUSH_STRING(luaState, nullptr);
		return 1;
	}
	const void* id = function[FUNCTION_FFID_OFFSET] == FUNCTION_FFID_LUA ? static_cast<const void*>(owner) : static_cast<const void*>(slot);
	PushRaw(luaState, static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(id)), ITYPE_LIGHT_USERDATA);
	return 1;
}

int __cdecl LuaGuard::NativeUpvalueJoin(void* luaState) noexcept {
	std::uint8_t** target = LuaUpvalueRef(luaState, 1, 2);
	std::uint8_t** source = LuaUpvalueRef(luaState, 3, 4);
	if (target == nullptr || source == nullptr)
		return 0;
	*target = *source;
	ObjectBarrier(luaState, FunctionArgument(luaState, 1), *source);
	return 0;
}

void LuaGuard::RegisterBuildInfo(void* luaState) noexcept {
	if (FIND_TABLE(luaState, LUA_REGISTRY_INDEX, _("_LOADED._G.skeetsdk.build"), 4) != nullptr)
		return;
	SetStringField(luaState, _("commit"), _(SKEET_DEBUG_COMMIT));
	PushRaw(luaState, 0, SKEET_DEBUG_DIRTY ? ITYPE_TRUE : ITYPE_FALSE);
	SET_FIELD(luaState, -2, _("dirty"));
	PUSH_STRING(luaState, _(SKEET_DEBUG_TAG)[0] != '\0' ? _(SKEET_DEBUG_TAG) : nullptr);
	SET_FIELD(luaState, -2, _("tag"));
	SetStringField(luaState, _("id"), SKEET_DEBUG_DIRTY ? _(SKEET_DEBUG_COMMIT "-dirty") : _(SKEET_DEBUG_COMMIT));
	SET_TOP(luaState, -2);
}

std::uint8_t* LuaGuard::LevelEnvironment(void* luaState, int level) noexcept {
	LuaDebug_t debug{};
	if (GET_STACK(luaState, level, &debug) == 0 || GET_INFO(luaState, _("f"), &debug) == 0)
		return nullptr;
	const TValue* function = StackTop(luaState);
	std::uint8_t** slot = EnvironmentSlot(*function);
	std::uint8_t* environment = slot != nullptr ? *slot : nullptr;
	SET_TOP(luaState, -2);
	return environment;
}

void LuaGuard::RunDebugCommand(void* luaState, const DebugConsole& console, const char* line, std::uint8_t* environment) noexcept {
	if (LOAD_BUFFER(luaState, line, std::strlen(line), _("=(debug command)")) == 0) {
		if (environment != nullptr) {
			auto* chunk = reinterpret_cast<std::uint8_t*>(PointerValue(*StackTop(luaState)));
			*reinterpret_cast<std::uint8_t**>(chunk + FUNCTION_ENV_OFFSET) = environment;
			ObjectBarrier(luaState, chunk, environment);
		}
		if (FIND_TABLE(luaState, LUA_REGISTRY_INDEX, _("_LOADED._G"), 1) != nullptr) {
			SET_TOP(luaState, -2);
			console.Write(_("(debug.debug: _G not found)\n"));
			return;
		}
		GET_FIELD(luaState, -1, _("pcall"));
		REMOVE_INDEX(luaState, -2);
		PUSH_VALUE(luaState, -2);
		CALL(luaState, 1, 2);
		if (StackTop(luaState)[-1].type != ITYPE_FALSE)
			return;
	}
	const char* message = TO_LSTRING(luaState, -1, nullptr);
	console.Write(message != nullptr ? message : _("(error object is not a string)"));
	console.Write(_("\n"));
}

int __cdecl LuaGuard::NativeDebug(void* luaState) noexcept {
	DebugConsole console;
	if (!console.IsOpen())
		return 0;
	std::uint8_t* environment = LevelEnvironment(luaState, 1);
	for (;;) {
		char line[1024]{};
		console.Write(_("lua_debug> "));
		if (!console.ReadLine(line, sizeof(line)) || std::strcmp(line, _("cont")) == 0)
			return 0;
		RunDebugCommand(luaState, console, line, environment);
		SET_TOP(luaState, 0);
	}
}

void LuaGuard::RegisterDebug(void* luaState) noexcept {
	if (FIND_TABLE(luaState, LUA_REGISTRY_INDEX, _("_LOADED._G.debug"), 2) != nullptr)
		return;
	PUSH_CCLOSURE(luaState, &NativeGetInfo, 0);
	SET_FIELD(luaState, -2, _("getinfo"));
	PUSH_CCLOSURE(luaState, &NativeTraceback, 0);
	SET_FIELD(luaState, -2, _("traceback"));
	PUSH_CCLOSURE(luaState, &NativeSetHook, 0);
	SET_FIELD(luaState, -2, _("sethook"));
	PUSH_CCLOSURE(luaState, &NativeGetHook, 0);
	SET_FIELD(luaState, -2, _("gethook"));
	PUSH_CCLOSURE(luaState, &NativeGetLocal, 0);
	SET_FIELD(luaState, -2, _("getlocal"));
	PUSH_CCLOSURE(luaState, &NativeSetLocal, 0);
	SET_FIELD(luaState, -2, _("setlocal"));
	PUSH_CCLOSURE(luaState, &NativeGetUpvalue, 0);
	SET_FIELD(luaState, -2, _("getupvalue"));
	PUSH_CCLOSURE(luaState, &NativeSetUpvalue, 0);
	SET_FIELD(luaState, -2, _("setupvalue"));
	PUSH_CCLOSURE(luaState, &NativeUpvalueId, 0);
	SET_FIELD(luaState, -2, _("upvalueid"));
	PUSH_CCLOSURE(luaState, &NativeUpvalueJoin, 0);
	SET_FIELD(luaState, -2, _("upvaluejoin"));
	PUSH_CCLOSURE(luaState, &NativeGetMetatable, 0);
	SET_FIELD(luaState, -2, _("getmetatable"));
	PUSH_CCLOSURE(luaState, &NativeSetMetatable, 0);
	SET_FIELD(luaState, -2, _("setmetatable"));
	PUSH_CCLOSURE(luaState, &NativeGetFenv, 0);
	SET_FIELD(luaState, -2, _("getfenv"));
	PUSH_CCLOSURE(luaState, &NativeSetFenv, 0);
	SET_FIELD(luaState, -2, _("setfenv"));
	PUSH_CCLOSURE(luaState, &NativeGetRegistry, 0);
	SET_FIELD(luaState, -2, _("getregistry"));
	PUSH_CCLOSURE(luaState, &NativeDebug, 0);
	SET_FIELD(luaState, -2, _("debug"));
	if (FIND_TABLE(luaState, LUA_REGISTRY_INDEX, _("_LOADED"), 16) == nullptr) {
		PUSH_VALUE(luaState, -2);
		SET_FIELD(luaState, -2, _("debug"));
		SET_TOP(luaState, -2);
	}
	SET_TOP(luaState, -2);
}

void LuaGuard::RegisterAll(void* luaState) noexcept {
	RegisterDebug(luaState);
	RegisterBuildInfo(luaState);
	UiTabs::RegisterLuaApi(luaState);
	UiTexture::RegisterLuaApi(luaState);
	UiListbox::RegisterLuaApi(luaState);
	Fontawesome::RegisterLuaApi(luaState);
	Persist::RegisterLuaApi(luaState);
	JitLib::RegisterLuaApi(luaState);
	EspDpi::RegisterLuaApi(luaState);
	VoiceMessage::RegisterLuaApi(luaState);
	EntityIcon::RegisterLuaApi(luaState);
	CheatRevealer::RegisterLuaApi(luaState);
}

int __cdecl LuaGuard::GuardedLoad(void* luaState, void* reader, void* data, const char* chunkName, const char* mode) noexcept {
	RegisterAll(luaState);
	const LoadFn original = hookState.originalLoad;
	return original != nullptr ? original(luaState, reader, data, chunkName, mode) : 1;
}

void LuaGuard::WriteJump(std::uint8_t* source, const void* destination) noexcept {
	const auto sourceAfterJump = reinterpret_cast<std::uintptr_t>(source + 5);
	const auto target = reinterpret_cast<std::uintptr_t>(destination);
	source[0] = 0xE9;
	*reinterpret_cast<std::uint32_t*>(source + 1) = static_cast<std::uint32_t>(target - sourceAfterJump);
}

bool LuaGuard::Install(std::uintptr_t target) noexcept {
	std::scoped_lock lock(hookState.mutex);
	if (hookState.installed)
		return hookState.loadHook.target == target;

	auto installOne = [](InlineHook_t& hook, std::uintptr_t address, const void* replacement) noexcept {
		const std::size_t patchSize = address == LUA_LOAD_ADDRESS ? LOAD_PATCH_SIZE : 0;
		auto* targetBytes = reinterpret_cast<std::uint8_t*>(address);
		if (patchSize == 0 || !IsExpectedCode(targetBytes, LOAD_PROLOGUE.data(), LOAD_PROLOGUE.size()))
			return false;
		auto* trampoline =
			static_cast<std::uint8_t*>(VirtualAlloc(nullptr, patchSize + 5, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
		if (trampoline == nullptr)
			return false;
		std::memcpy(hook.originalBytes.data(), targetBytes, patchSize);
		std::memcpy(trampoline, targetBytes, patchSize);
		WriteJump(trampoline + patchSize, targetBytes + patchSize);
		DWORD oldProtection{};
		if (!VirtualProtect(targetBytes, patchSize, PAGE_EXECUTE_READWRITE, &oldProtection)) {
			VirtualFree(trampoline, 0, MEM_RELEASE);
			return false;
		}
		WriteJump(targetBytes, replacement);
		if (patchSize > 5) {
			std::memset(targetBytes + 5, 0x90, patchSize - 5);
		}
		DWORD ignored{};
		VirtualProtect(targetBytes, patchSize, oldProtection, &ignored);
		FlushInstructionCache(GetCurrentProcess(), targetBytes, patchSize);
		hook.target = address;
		hook.patchSize = patchSize;
		hook.trampoline = trampoline;
		return true;
	};

	if (!installOne(hookState.loadHook, target, reinterpret_cast<const void*>(&GuardedLoad)))
		return false;
	hookState.originalLoad = reinterpret_cast<LoadFn>(hookState.loadHook.trampoline);
	hookState.installed = true;
	return true;
}

void LuaGuard::Remove() noexcept {
	std::scoped_lock lock(hookState.mutex);
	if (!hookState.installed)
		return;
	auto removeOne = [](InlineHook_t& hook) noexcept {
		if (hook.target == 0)
			return;
		auto* target = reinterpret_cast<std::uint8_t*>(hook.target);
		DWORD oldProtection{};
		if (VirtualProtect(target, hook.patchSize, PAGE_EXECUTE_READWRITE, &oldProtection)) {
			std::memcpy(target, hook.originalBytes.data(), hook.patchSize);
			DWORD ignored{};
			VirtualProtect(target, hook.patchSize, oldProtection, &ignored);
			FlushInstructionCache(GetCurrentProcess(), target, hook.patchSize);
		}
		if (hook.trampoline != nullptr) {
			VirtualFree(hook.trampoline, 0, MEM_RELEASE);
		}
		hook = {};
	};
	removeOne(hookState.loadHook);
	hookState.originalLoad = nullptr;
	hookState.installed = false;
}

bool LuaGuard::IsInstalled() noexcept {
	std::scoped_lock lock(hookState.mutex);
	return hookState.installed;
}

void LuaGuard::KeepStateAlive() noexcept {
	static constexpr std::array<std::uint8_t, 7> SLOT_PROLOGUE{ 0xA1, 0x00, 0x5B, 0x47, 0x43, 0x85, 0xC0 };
	static constexpr std::array<std::uint8_t, 6> CREATE_PROLOGUE{ 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x2C };
	static const bool codeMatches =
		IsExpectedCode(reinterpret_cast<const void*>(LUA_SLOT_ADDRESS), SLOT_PROLOGUE.data(), SLOT_PROLOGUE.size()) &&
		IsExpectedCode(reinterpret_cast<const void*>(LUA_GET_OR_CREATE_STATE_ADDRESS), CREATE_PROLOGUE.data(), CREATE_PROLOGUE.size());
	if (!codeMatches || !IsInstalled())
		return;

	void** slot = reinterpret_cast<LuaSlotFn>(LUA_SLOT_ADDRESS)();
	if (slot != nullptr && *slot != nullptr)
		return;
	void* luaState = reinterpret_cast<GetOrCreateStateFn>(LUA_GET_OR_CREATE_STATE_ADDRESS)();
	if (luaState != nullptr) {
		RegisterAll(luaState);
	}
}
