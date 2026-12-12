#include "cheat_revealer.hpp"

std::string_view CheatRevealer::ReadString(void* luaState, int index) noexcept {
	if (GET_TYPE(luaState, index) != LUA_TYPE_STRING)
		return {};
	std::size_t size = 0;
	const char* text = TO_LSTRING(luaState, index, &size);
	return text != nullptr ? std::string_view(text, size) : std::string_view{};
}

bool CheatRevealer::AppendName(std::wstring& out, std::string_view name) {
	if (name.empty() || name.size() > 16)
		return false;
	for (const char c : name) {
		if (c >= 'a' && c <= 'z') {
			out += static_cast<wchar_t>(c - 'a' + 'A');
		} else if (c >= '0' && c <= '9') {
			out += static_cast<wchar_t>(c);
		} else {
			return false;
		}
	}
	return true;
}

int __cdecl CheatRevealer::NativeIcon(void* luaState) noexcept {
	try {
		std::wstring resource = _(L"RV_");
		if (!AppendName(resource, ReadString(luaState, 1)))
			return 0;
		resource += L'_';
		if (!AppendName(resource, ReadString(luaState, 2)))
			return 0;
		const auto module = reinterpret_cast<HMODULE>(&__ImageBase);
		const HRSRC found = FindResourceW(module, resource.c_str(), MAKEINTRESOURCEW(10));
		const HGLOBAL loaded = found != nullptr ? LoadResource(module, found) : nullptr;
		const void* bytes = loaded != nullptr ? LockResource(loaded) : nullptr;
		if (bytes == nullptr)
			return 0;
		PUSH_LSTRING(luaState, static_cast<const char*>(bytes), SizeofResource(module, found));
		return 1;
	} catch (...) {
		return 0;
	}
}

void CheatRevealer::InstallRevealer(void* luaState) noexcept {
	if (installingWrapper)
		return;
	if (FIND_TABLE(luaState, LUA_REGISTRY_INDEX, _("_LOADED._G.skeetsdk"), 4) != nullptr)
		return;
	GET_FIELD(luaState, -1, _("_revealer_installed"));
	const bool done = GET_TYPE(luaState, -1) == LUA_TYPE_BOOLEAN;
	SET_TOP(luaState, -3);
	if (done)
		return;
	installingWrapper = true;
	if (LOAD_BUFFER(luaState, CLIENT_WRAPPER_SOURCE, sizeof(CLIENT_WRAPPER_SOURCE) - 1, _("=cheat_revealer")) == 0) {
		if (CALL_PROTECTED(luaState, 0, 0, 0) != 0) {
			SET_TOP(luaState, -2);
		}
	} else {
		SET_TOP(luaState, -2);
	}
	installingWrapper = false;
}

void CheatRevealer::RegisterLuaApi(void* luaState) noexcept {
	if (FIND_TABLE(luaState, LUA_REGISTRY_INDEX, _("_LOADED._G.skeetsdk"), 4) != nullptr)
		return;
	GET_FIELD(luaState, -1, _("_revealer_icon"));
	const bool registered = GET_TYPE(luaState, -1) == LUA_TYPE_FUNCTION;
	SET_TOP(luaState, -2);
	if (!registered) {
		PUSH_CCLOSURE(luaState, &NativeIcon, 0);
		SET_FIELD(luaState, -2, _("_revealer_icon"));
	}
	SET_TOP(luaState, -2);
	InstallRevealer(luaState);
}
