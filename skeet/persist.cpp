#include "persist.hpp"

bool Persist::ReadString(void* luaState, int index, std::string_view& value) noexcept {
	if (GET_TYPE(luaState, index) != LUA_TYPE_STRING)
		return false;
	std::size_t size = 0;
	const char* text = TO_LSTRING(luaState, index, &size);
	if (text == nullptr)
		return false;
	value = std::string_view(text, size);
	return true;
}

int Persist::ReturnTrue(void* luaState) noexcept {
	auto** top = reinterpret_cast<TValue**>(static_cast<std::uint8_t*>(luaState) + 0x14);
	(*top)->value = 0;
	(*top)->type = ITYPE_TRUE;
	++*top;
	return 1;
}

int __cdecl Persist::NativeGet(void* luaState) noexcept {
	std::string_view name, key;
	if (!ReadName(luaState, 1, name) || !ReadName(luaState, 2, key))
		return 0;
	std::scoped_lock lock(storeMutex);
	const auto space = store.find(name);
	if (space == store.end())
		return 0;
	const auto entry = space->second.find(key);
	if (entry == space->second.end())
		return 0;
	PUSH_LSTRING(luaState, entry->second.data(), entry->second.size());
	return 1;
}

int __cdecl Persist::NativeSet(void* luaState) noexcept {
	std::string_view name, key, value;
	if (!ReadName(luaState, 1, name))
		return Fail(luaState, _("bad namespace (non-empty string of at most 256 bytes expected)"));
	if (!ReadName(luaState, 2, key))
		return Fail(luaState, _("bad key (non-empty string of at most 256 bytes expected)"));
	const int type = GET_TYPE(luaState, 3);
	const bool remove = type == LUA_TYPE_NIL || type == LUA_TYPE_NONE;
	if (!remove && !ReadString(luaState, 3, value))
		return Fail(luaState, _("bad value"));
	try {
		std::scoped_lock lock(storeMutex);
		auto space = store.find(name);
		if (remove) {
			if (space == store.end())
				return ReturnTrue(luaState);
			const auto entry = space->second.find(key);
			if (entry != space->second.end()) {
				totalBytes -= EntryBytes(entry->first, entry->second);
				space->second.erase(entry);
				if (space->second.empty()) {
					store.erase(space);
				}
			}
			return ReturnTrue(luaState);
		}
		std::size_t oldBytes = 0;
		if (space != store.end()) {
			const auto entry = space->second.find(key);
			if (entry != space->second.end()) {
				oldBytes = EntryBytes(entry->first, entry->second);
			}
		}
		const std::size_t newBytes = EntryBytes(key, value);
		if (totalBytes - oldBytes + newBytes > MAX_TOTAL_BYTES)
			return Fail(luaState, _("skeetsdk.persist is full (64 MB)"));
		if (space == store.end()) {
			space = store.emplace(std::string(name), std::map<std::string, std::string, std::less<>>{}).first;
		}
		space->second.insert_or_assign(std::string(key), std::string(value));
		totalBytes = totalBytes - oldBytes + newBytes;
		return ReturnTrue(luaState);
	} catch (...) {
		return Fail(luaState, _("out of memory"));
	}
}

int __cdecl Persist::NativeKeys(void* luaState) noexcept {
	std::string_view name;
	if (!ReadName(luaState, 1, name))
		return Fail(luaState, _("bad namespace (non-empty string of at most 256 bytes expected)"));
	try {
		std::string joined;
		{
			std::scoped_lock lock(storeMutex);
			const auto space = store.find(name);
			if (space != store.end()) {
				for (const auto& [key, value] : space->second) {
					if (!joined.empty()) {
						joined += '\0';
					}
					joined += key;
				}
			}
		}
		PUSH_LSTRING(luaState, joined.data(), joined.size());
		return 1;
	} catch (...) {
		return Fail(luaState, _("out of memory"));
	}
}

int __cdecl Persist::NativeClear(void* luaState) noexcept {
	std::string_view name;
	if (!ReadName(luaState, 1, name))
		return Fail(luaState, _("bad namespace (non-empty string of at most 256 bytes expected)"));
	std::scoped_lock lock(storeMutex);
	const auto space = store.find(name);
	if (space != store.end()) {
		for (const auto& [key, value] : space->second) {
			totalBytes -= EntryBytes(key, value);
		}
		store.erase(space);
	}
	return ReturnTrue(luaState);
}

void Persist::InstallWrapper(void* luaState) noexcept {
	if (installingWrapper)
		return;
	if (FIND_TABLE(luaState, LUA_REGISTRY_INDEX, _("_LOADED._G.skeetsdk"), 4) != nullptr)
		return;
	GET_FIELD(luaState, -1, _("persist"));
	const bool done = GET_TYPE(luaState, -1) == LUA_TYPE_TABLE;
	SET_TOP(luaState, -3);
	if (done)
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

void Persist::RegisterLuaApi(void* luaState) noexcept {
	if (FIND_TABLE(luaState, LUA_REGISTRY_INDEX, _("_LOADED._G.skeetsdk"), 4) != nullptr)
		return;
	GET_FIELD(luaState, -1, _("_persist_get"));
	const bool registered = GET_TYPE(luaState, -1) == LUA_TYPE_FUNCTION;
	SET_TOP(luaState, -2);
	if (!registered) {
		PUSH_CCLOSURE(luaState, &NativeGet, 0);
		SET_FIELD(luaState, -2, _("_persist_get"));
		PUSH_CCLOSURE(luaState, &NativeSet, 0);
		SET_FIELD(luaState, -2, _("_persist_set"));
		PUSH_CCLOSURE(luaState, &NativeKeys, 0);
		SET_FIELD(luaState, -2, _("_persist_keys"));
		PUSH_CCLOSURE(luaState, &NativeClear, 0);
		SET_FIELD(luaState, -2, _("_persist_clear"));
	}
	SET_TOP(luaState, -2);
	InstallWrapper(luaState);
}
