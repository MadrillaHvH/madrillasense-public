#include "jit_lib.hpp"

int JitLib::StackSize(void* luaState) noexcept {
	const auto state = static_cast<const std::uint8_t*>(luaState);
	const auto base = *reinterpret_cast<TValue* const*>(state + 0x10);
	const auto top = *reinterpret_cast<TValue* const*>(state + 0x14);
	return base != nullptr && top >= base ? static_cast<int>(top - base) : 0;
}

int JitLib::ReturnTrue(void* luaState) noexcept {
	auto** top = reinterpret_cast<TValue**>(static_cast<std::uint8_t*>(luaState) + 0x14);
	(*top)->value = 0;
	(*top)->type = ITYPE_TRUE;
	++*top;
	return 1;
}

bool JitLib::IsCode(std::uintptr_t address, const std::uint8_t* expected, std::size_t size) noexcept {
	MEMORY_BASIC_INFORMATION info{};
	if (VirtualQuery(reinterpret_cast<const void*>(address), &info, sizeof(info)) == 0)
		return false;
	if (info.State != MEM_COMMIT || (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0)
		return false;
	return std::memcmp(reinterpret_cast<const void*>(address), expected, size) == 0;
}

bool JitLib::SetLevel(std::uint32_t& flags, std::string_view option) noexcept {
	if (option.size() != 1 || option[0] < '0' || option[0] > '9')
		return false;
	const int level = option[0] - '0';
	if (level > 3)
		return false;
	flags = (flags & ~JIT_F_OPT_MASK) | OPT_LEVELS[level];
	return true;
}

bool JitLib::SetFlag(std::uint32_t& flags, std::string_view option) noexcept {
	bool set = true;
	if (!option.empty() && option[0] == '+') {
		option.remove_prefix(1);
	} else if (!option.empty() && option[0] == '-') {
		option.remove_prefix(1);
		set = false;
	} else if (option.size() >= 2 && option[0] == 'n' && option[1] == 'o') {
		option.remove_prefix(option.size() >= 3 && option[2] == '-' ? 3 : 2);
		set = false;
	}
	for (int i = 0; i < static_cast<int>(std::size(OPT_NAMES)); ++i) {
		if (option != OPT_NAMES[i])
			continue;
		flags = set ? (flags | OptFlag(i)) : (flags & ~OptFlag(i));
		return true;
	}
	return false;
}

bool JitLib::SetParam(std::uint8_t* globalState, std::string_view option) noexcept {
	const std::size_t equals = option.find('=');
	if (equals == std::string_view::npos)
		return false;
	const std::string_view name = option.substr(0, equals);
	for (int i = 0; i < static_cast<int>(std::size(PARAM_NAMES)); ++i) {
		if (name != PARAM_NAMES[i])
			continue;
		const std::string text(option.substr(equals + 1));
		if (text.empty())
			return false;
		char* end = nullptr;
		errno = 0;
		const long value = std::strtol(text.c_str(), &end, 10);
		if (end == nullptr || *end != '\0' || errno == ERANGE || value < INT32_MIN || value > INT32_MAX)
			return false;
		reinterpret_cast<std::int32_t*>(globalState + JIT_PARAM_OFFSET)[i] = static_cast<std::int32_t>(value);
		if (i == PARAM_HOTLOOP && IsCode(INIT_HOTCOUNT_ADDRESS, INIT_HOTCOUNT_PROLOGUE.data(), INIT_HOTCOUNT_PROLOGUE.size())) {
			reinterpret_cast<InitHotcountFn>(INIT_HOTCOUNT_ADDRESS)(globalState);
		}
		return true;
	}
	return false;
}

int __cdecl JitLib::NativeOptStart(void* luaState) noexcept {
	std::uint8_t* globalState = GlobalState(luaState);
	auto& flags = *reinterpret_cast<std::uint32_t*>(globalState + JIT_FLAGS_OFFSET);
	const int count = StackSize(luaState);
	if (count == 0) {
		flags = (flags & ~JIT_F_OPT_MASK) | OPT_LEVEL_3;
		return ReturnTrue(luaState);
	}
	for (int i = 1; i <= count; ++i) {
		const int type = GET_TYPE(luaState, i);
		if (type != LUA_TYPE_STRING && type != LUA_TYPE_NUMBER)
			return Fail(luaState, _("bad argument to 'start' (string expected)"));
		std::size_t size = 0;
		const char* text = TO_LSTRING(luaState, i, &size);
		const std::string_view option(text != nullptr ? text : _(""), text != nullptr ? size : 0);
		if (!SetLevel(flags, option) && !SetFlag(flags, option) && !SetParam(globalState, option)) {
			try {
				static thread_local std::string message;
				message = _("unknown or malformed optimization flag '") + std::string(option) + _("'");
				return Fail(luaState, message.c_str());
			} catch (...) {
				return Fail(luaState, _("unknown or malformed optimization flag"));
			}
		}
	}
	return ReturnTrue(luaState);
}

int JitLib::FunctionMode(void* luaState, bool on) noexcept {
	if (GET_TYPE(luaState, 1) != LUA_TYPE_FUNCTION)
		return 0;
	const auto* base = *reinterpret_cast<TValue* const*>(static_cast<std::uint8_t*>(luaState) + 0x10);
	const bool recursive = StackSize(luaState) >= 2 && base[1].type == ITYPE_TRUE;
	reinterpret_cast<SetModeFn>(LUAJIT_SETMODE_ADDRESS)(
		luaState, 1, (recursive ? LUAJIT_MODE_ALLFUNC : LUAJIT_MODE_FUNC) | (on ? LUAJIT_MODE_ON : 0));
	return 0;
}

int __cdecl JitLib::NativeJitOn(void* luaState) noexcept {
	return FunctionMode(luaState, true);
}

int __cdecl JitLib::NativeJitOff(void* luaState) noexcept {
	return FunctionMode(luaState, false);
}

void JitLib::InstallJitMode(void* luaState) noexcept {
	if (FIND_TABLE(luaState, LUA_REGISTRY_INDEX, _("_LOADED.jit"), 1) != nullptr)
		return;
	GET_FIELD(luaState, -1, _("on"));
	const auto* on = *reinterpret_cast<TValue* const*>(static_cast<std::uint8_t*>(luaState) + 0x14) - 1;
	const bool installed = on->type == -9 && *reinterpret_cast<const std::uint8_t*>(on->value + 0x06) == 1 &&
		*reinterpret_cast<const LuaCFunction*>(on->value + 0x14) == &NativeJitOn;
	SET_TOP(luaState, -2);
	if (installed) {
		SET_TOP(luaState, -2);
		return;
	}
	PUSH_CCLOSURE(luaState, &NativeJitOn, 0);
	SET_FIELD(luaState, -2, _("on"));
	PUSH_CCLOSURE(luaState, &NativeJitOff, 0);
	SET_FIELD(luaState, -2, _("off"));
	SET_TOP(luaState, -2);
}

void JitLib::InstallWrapper(void* luaState) noexcept {
	if (installingWrapper)
		return;
	installingWrapper = true;
	if (LOAD_BUFFER(luaState, WRAPPER_SOURCE, sizeof(WRAPPER_SOURCE) - 1, _("=skeetsdk")) == 0) {
		if (CALL_PROTECTED(luaState, 0, 0, 0) != 0) {
			SET_TOP(luaState, -2);
		}
	} else {
		SET_TOP(luaState, -2);
	}
	installingWrapper = false;
}

void JitLib::RegisterLuaApi(void* luaState) noexcept {
	InstallJitMode(luaState);
	if (FIND_TABLE(luaState, LUA_REGISTRY_INDEX, _("_LOADED._G.skeetsdk"), 4) != nullptr)
		return;
	GET_FIELD(luaState, -1, _("_jit_opt_start"));
	const bool registered = GET_TYPE(luaState, -1) == LUA_TYPE_FUNCTION;
	SET_TOP(luaState, -2);
	if (!registered) {
		PUSH_CCLOSURE(luaState, &NativeOptStart, 0);
		SET_FIELD(luaState, -2, _("_jit_opt_start"));
	}
	SET_TOP(luaState, -2);
	if (!registered) {
		InstallWrapper(luaState);
	}
}
