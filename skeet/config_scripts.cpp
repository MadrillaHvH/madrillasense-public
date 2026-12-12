#include "config_scripts.hpp"

bool ConfigScripts::IsReadable(const void* address, std::size_t size) noexcept {
	MEMORY_BASIC_INFORMATION info{};
	if (VirtualQuery(address, &info, sizeof(info)) == 0)
		return false;
	if (info.State != MEM_COMMIT || (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0)
		return false;
	const auto end = reinterpret_cast<std::uintptr_t>(info.BaseAddress) + info.RegionSize;
	return reinterpret_cast<std::uintptr_t>(address) + size <= end;
}

ConfigScripts::ScriptTable_t ConfigScripts::Scripts(void* tab) noexcept {
	auto* first = At<std::uint8_t*>(tab, TAB_SCRIPTS_BEGIN);
	auto* last = At<std::uint8_t*>(tab, TAB_SCRIPTS_END);
	if (first == nullptr || last < first)
		return {};
	return { first, static_cast<std::size_t>(last - first) / SCRIPT_ENTRY_SIZE };
}

std::wstring ConfigScripts::NameOf(std::uint8_t* entry) {
	const auto* first = At<const wchar_t*>(entry, SCRIPT_NAME);
	const auto* last = At<const wchar_t*>(entry, SCRIPT_NAME + sizeof(void*));
	if (first == nullptr || last <= first)
		return {};
	std::size_t length = static_cast<std::size_t>(last - first);
	while (length > 0 && first[length - 1] == L'\0') {
		--length;
	}
	return std::wstring(first, length);
}

std::uint32_t* ConfigScripts::FindListItem(void* tab, std::size_t scriptIndex) noexcept {
	auto* listbox = At<std::uint8_t*>(tab, TAB_LISTBOX);
	if (listbox == nullptr)
		return nullptr;
	auto* first = At<std::uint8_t*>(listbox, LISTBOX_ITEMS);
	auto* last = At<std::uint8_t*>(listbox, LISTBOX_ITEMS + sizeof(void*));
	if (first == nullptr || last < first)
		return nullptr;
	for (auto* item = first; item + LISTBOX_ITEM_SIZE <= last; item += LISTBOX_ITEM_SIZE) {
		auto* index = reinterpret_cast<std::uint32_t*>(item);
		if ((*index & ~LISTBOX_ACTIVE_FLAG) == scriptIndex) {
			return index;
		}
	}
	return nullptr;
}

void ConfigScripts::LoadScript(void* tab, std::size_t index, std::uint8_t* entry) noexcept {
	const auto* name = At<const wchar_t*>(entry, SCRIPT_NAME);
	if (name == nullptr || *name == L'\0' || !hookState.loadLua(name))
		return;
	void** slot = hookState.luaSlot();
	if (slot == nullptr || *slot == nullptr || !IsLoaded(entry))
		return;
	if (std::uint32_t* item = FindListItem(tab, index)) {
		*item |= LISTBOX_ACTIVE_FLAG;
	}
}

void ConfigScripts::UnloadScript(void* tab, std::size_t index, std::uint8_t* entry) noexcept {
	const auto* name = At<const wchar_t*>(entry, SCRIPT_NAME);
	if (name == nullptr || *name == L'\0')
		return;
	hookState.unloadLua(name);
	if (std::uint32_t* item = FindListItem(tab, index)) {
		*item &= ~LISTBOX_ACTIVE_FLAG;
	}
}

bool ConfigScripts::ApplyScripts(void* tab, const std::vector<std::wstring>& wanted) {
	bool changed = false;
	for (std::size_t index = 0;; ++index) {
		const ScriptTable_t table = Scripts(tab);
		if (index >= table.count)
			break;
		std::uint8_t* entry = table.Entry(index);
		if (!IsLoaded(entry))
			continue;
		if (KEEP_STARTUP_SCRIPTS && At<int>(entry, SCRIPT_ON_STARTUP) != 0)
			continue;
		if (Contains(wanted, NameOf(entry)))
			continue;
		UnloadScript(tab, index, entry);
		changed = true;
	}

	for (const std::wstring& name : wanted) {
		const ScriptTable_t table = Scripts(tab);
		for (std::size_t index = 0; index < table.count; ++index) {
			std::uint8_t* entry = table.Entry(index);
			if (_wcsicmp(NameOf(entry).c_str(), name.c_str()) != 0)
				continue;
			if (!IsLoaded(entry)) {
				LoadScript(tab, index, entry);
				changed = true;
			}
			break;
		}
	}

	hookState.updateLuaInfo(tab);
	return changed;
}

bool ConfigScripts::BuildPayload(void* tab, std::vector<std::uint8_t>& payload) {
	payload.assign({ SCRIPTS_FORMAT, 0, 0 });
	std::size_t count = 0;
	const ScriptTable_t table = Scripts(tab);
	for (std::size_t index = 0; index < table.count; ++index) {
		std::uint8_t* entry = table.Entry(index);
		const std::wstring name = NameOf(entry);
		if (name.empty() || !IsLoaded(entry))
			continue;
		const int length = WideCharToMultiByte(CP_UTF8, 0, name.data(), static_cast<int>(name.size()), nullptr, 0, nullptr, nullptr);
		if (length <= 0 || length > 0xFFFF)
			return false;
		const std::size_t at = payload.size();
		payload.resize(at + 2 + static_cast<std::size_t>(length));
		if (payload.size() > MAX_UNIT_PAYLOAD)
			return false;
		payload[at] = static_cast<std::uint8_t>(length & 0xFF);
		payload[at + 1] = static_cast<std::uint8_t>(length >> 8);
		WideCharToMultiByte(CP_UTF8, 0, name.data(), static_cast<int>(name.size()), reinterpret_cast<char*>(payload.data() + at + 2),
			length, nullptr, nullptr);
		++count;
	}
	payload[1] = static_cast<std::uint8_t>(count & 0xFF);
	payload[2] = static_cast<std::uint8_t>(count >> 8);
	return true;
}

std::optional<std::vector<std::wstring>> ConfigScripts::DecodePayload(const std::uint8_t* data, std::size_t size) {
	if (size < 3 || data[0] != SCRIPTS_FORMAT)
		return std::nullopt;
	const std::size_t count = static_cast<std::size_t>(data[1]) | (static_cast<std::size_t>(data[2]) << 8);
	std::size_t offset = 3;
	std::vector<std::wstring> names;
	names.reserve(count);
	for (std::size_t i = 0; i < count; ++i) {
		if (size - offset < 2)
			return std::nullopt;
		const std::size_t length = static_cast<std::size_t>(data[offset]) | (static_cast<std::size_t>(data[offset + 1]) << 8);
		offset += 2;
		if (size - offset < length)
			return std::nullopt;
		const int wide =
			MultiByteToWideChar(CP_UTF8, 0, reinterpret_cast<const char*>(data + offset), static_cast<int>(length), nullptr, 0);
		std::wstring name(static_cast<std::size_t>(wide > 0 ? wide : 0), L'\0');
		if (wide > 0) {
			MultiByteToWideChar(CP_UTF8, 0, reinterpret_cast<const char*>(data + offset), static_cast<int>(length), name.data(), wide);
		}
		names.push_back(std::move(name));
		offset += length;
	}
	if (offset != size)
		return std::nullopt;
	return names;
}

std::optional<std::vector<std::wstring>> ConfigScripts::FindScriptsUnit(const std::uint8_t* blob, std::size_t size) {
	if (blob == nullptr || size < CONFIG_HEADER_SIZE)
		return std::nullopt;
	std::uint32_t signature{};
	std::memcpy(&signature, blob, sizeof(signature));
	if (signature != CONFIG_SIGNATURE)
		return std::nullopt;
	const std::uint8_t* cursor = blob + CONFIG_HEADER_SIZE;
	const std::uint8_t* const end = blob + size;
	while (static_cast<std::size_t>(end - cursor) >= UNIT_HEADER_SIZE) {
		std::uint16_t unitSize{};
		std::uint16_t unitType{};
		std::uint32_t unitHash{};
		std::memcpy(&unitSize, cursor, sizeof(unitSize));
		std::memcpy(&unitType, cursor + 2, sizeof(unitType));
		std::memcpy(&unitHash, cursor + 4, sizeof(unitHash));
		const std::uint8_t* data = cursor + UNIT_HEADER_SIZE;
		if (static_cast<std::size_t>(end - data) < unitSize)
			break;
		if (unitHash == SCRIPTS_UNIT_HASH && unitType == UNIT_TYPE_ARRAY)
			return DecodePayload(data, unitSize);
		cursor = data + unitSize;
	}
	return std::nullopt;
}

void ConfigScripts::AppendScriptsUnit(Vector_t* blob, void* tab) {
	if (blob == nullptr || blob->first == nullptr || blob->last < blob->first)
		return;
	const std::size_t oldSize = static_cast<std::size_t>(blob->last - blob->first);
	std::uint32_t signature{};
	if (oldSize < CONFIG_HEADER_SIZE)
		return;
	std::memcpy(&signature, blob->first, sizeof(signature));
	if (signature != CONFIG_SIGNATURE)
		return;

	std::vector<std::uint8_t> payload;
	if (!BuildPayload(tab, payload))
		return;

	hookState.resizeVector(blob, oldSize + UNIT_HEADER_SIZE + payload.size());
	std::uint8_t* out = blob->first + oldSize;
	const std::uint16_t unitSize = static_cast<std::uint16_t>(payload.size());
	std::memcpy(out, &unitSize, sizeof(unitSize));
	std::memcpy(out + 2, &UNIT_TYPE_ARRAY, sizeof(UNIT_TYPE_ARRAY));
	std::memcpy(out + 4, &SCRIPTS_UNIT_HASH, sizeof(SCRIPTS_UNIT_HASH));
	std::memcpy(out + UNIT_HEADER_SIZE, payload.data(), payload.size());
}

void ConfigScripts::ControlName(const std::uint8_t* record, wchar_t (&out)[56]) noexcept {
	out[0] = L'\0';
	const std::uint8_t* widget = *reinterpret_cast<const std::uint8_t* const*>(record);
	if (widget == nullptr || !IsReadable(widget, 0x40))
		return;
	wchar_t buffer[64]{};
	reinterpret_cast<NameToUtf8Fn>(NAME_TO_UTF8_ADDRESS)(widget + 0x38, reinterpret_cast<char*>(buffer), 64);
	buffer[63] = L'\0';
	std::wcsncpy(out, buffer, 55);
	out[55] = L'\0';
}

std::vector<ConfigScripts::ControlInfo_t> ConfigScripts::CollectControls(const std::uint8_t* blob, std::size_t size, bool withNames) {
	std::vector<ControlInfo_t> controls;
	const auto findUnit = reinterpret_cast<FindUnitFn>(FIND_UNIT_ADDRESS);
	const auto* slots = reinterpret_cast<const std::uint8_t* const*>(LUA_RECORDS_ADDRESS);
	if (!IsReadable(slots, 2 * sizeof(void*)))
		return controls;
	const std::uint8_t* begin = slots[0];
	const std::uint8_t* end = slots[1];
	if (begin == nullptr || end < begin)
		return controls;
	const std::size_t count = static_cast<std::size_t>(end - begin) / LUA_RECORD_SIZE;
	for (std::size_t i = 0; i < count; ++i) {
		const std::uint8_t* record = begin + i * LUA_RECORD_SIZE;
		if (!IsReadable(record, LUA_RECORD_SIZE) || record[24] != 0)
			continue;
		const std::uint8_t* node = *reinterpret_cast<const std::uint8_t* const*>(record + 4);
		if (node == nullptr || !IsReadable(node, 0x30))
			continue;

		ControlInfo_t control;
		std::uint16_t nodeSize{};
		std::memcpy(&control.hash, node + 8, sizeof(control.hash));
		std::memcpy(&nodeSize, node + 12, sizeof(nodeSize));
		control.size = nodeSize;
		control.type = node[14];
		const unsigned offset =
			control.type < 13 ? *reinterpret_cast<const std::uint8_t*>(VALUE_OFFSET_TABLE_ADDRESS + control.type) : 0xFFu;
		if (offset != 0xFFu) {
			std::memcpy(&control.value, node + offset, sizeof(control.value));
		}
		control.comparable = offset != 0xFFu && control.type != 12;

		const std::uint8_t* unit = static_cast<const std::uint8_t*>(findUnit(blob, static_cast<std::uint32_t>(size), node));
		if (unit != nullptr) {
			control.hasUnit = true;
			std::uint16_t unitSize{};
			std::memcpy(&unitSize, unit, sizeof(unitSize));
			std::memcpy(&control.saved, unit + UNIT_HEADER_SIZE, std::min<std::size_t>(unitSize, sizeof(control.saved)));
		}
		if (withNames) {
			ControlName(record, control.name);
		}
		controls.push_back(control);
	}
	return controls;
}

void ConfigScripts::ReportScriptValues(const char* when, const std::uint8_t* blob, std::size_t size, bool withNames) noexcept {
	if (!DIAGNOSTICS)
		return;
	try {
		const std::vector<ControlInfo_t> controls = CollectControls(blob, size, withNames);
		unsigned withUnit = 0, noUnit = 0, differ = 0;
		const auto differs = [](const ControlInfo_t& c) {
			const unsigned bytes = std::min(c.size, 4u);
			const std::uint32_t mask = bytes >= 4 ? 0xFFFFFFFFu : ((1u << (8 * bytes)) - 1u);
			return c.comparable && c.hasUnit && (c.value & mask) != (c.saved & mask);
		};
		for (const ControlInfo_t& c : controls) {
			if (c.hasUnit) {
				++withUnit;
			} else {
				++noUnit;
			}
			if (differs(c)) {
				++differ;
			}
		}
		std::vector<char> seen(controls.size(), 0);
		unsigned duplicateGroups = 0;
		for (std::size_t i = 0; i < controls.size(); ++i) {
			if (seen[i])
				continue;
			for (std::size_t j = i + 1; j < controls.size(); ++j) {
				if (controls[j].hash == controls[i].hash && controls[j].type == controls[i].type) {
					seen[i] = seen[j] = 1;
				}
			}
			if (seen[i]) {
				++duplicateGroups;
			}
		}
		std::printf(_("[config scripts] %s: %u controls, %u with saved value, %u without, %u differ from saved, %u names shared\n"), when,
			static_cast<unsigned>(controls.size()), withUnit, noUnit, differ, duplicateGroups);

		unsigned shown = 0;
		for (const ControlInfo_t& c : controls) {
			if (shown >= 60)
				break;
			if (differs(c)) {
				std::printf(_("  DIFFERS \"%ls\" hash=%08X type=%u size=%u value=%08X saved=%08X\n"), c.name, static_cast<unsigned>(c.hash),
					c.type, c.size, static_cast<unsigned>(c.value), static_cast<unsigned>(c.saved));
				++shown;
			}
		}
		shown = 0;
		for (const ControlInfo_t& c : controls) {
			if (shown >= 60)
				break;
			if (!c.hasUnit) {
				std::printf(_("  NOT SAVED \"%ls\" hash=%08X type=%u size=%u value=%08X\n"), c.name, static_cast<unsigned>(c.hash), c.type,
					c.size, static_cast<unsigned>(c.value));
				++shown;
			}
		}
		std::vector<char> printed(controls.size(), 0);
		shown = 0;
		for (std::size_t i = 0; i < controls.size() && shown < 40; ++i) {
			if (printed[i])
				continue;
			unsigned members = 1;
			for (std::size_t j = i + 1; j < controls.size(); ++j) {
				if (controls[j].hash == controls[i].hash && controls[j].type == controls[i].type) {
					++members;
				}
			}
			if (members < 2)
				continue;
			std::printf(_("  SHARED hash=%08X type=%u x%u:"), static_cast<unsigned>(controls[i].hash), controls[i].type, members);
			for (std::size_t j = i; j < controls.size(); ++j) {
				if (controls[j].hash != controls[i].hash || controls[j].type != controls[i].type)
					continue;
				printed[j] = 1;
				std::printf(_(" \"%ls\"(%08X)"), controls[j].name, static_cast<unsigned>(controls[j].value));
			}
			std::printf(_("\n"));
			++shown;
		}
	} catch (...) {
	}
}

DWORD WINAPI ConfigScripts::DelayedCheckThread(LPVOID parameter) noexcept {
	std::unique_ptr<DelayedCheck_t> check(static_cast<DelayedCheck_t*>(parameter));
	Sleep(check->delayMs);
	ReportScriptValues(check->label, check->blob.data(), check->blob.size(), false);
	return 0;
}

void ConfigScripts::ScheduleDelayedCheck(const std::uint8_t* blob, std::size_t size, unsigned delayMs, const char* label) noexcept {
	if (!DIAGNOSTICS)
		return;
	try {
		auto check = std::make_unique<DelayedCheck_t>(DelayedCheck_t{ std::vector<std::uint8_t>(blob, blob + size), delayMs, label });
		if (HANDLE thread = CreateThread(nullptr, 0, DelayedCheckThread, check.get(), 0, nullptr)) {
			check.release();
			CloseHandle(thread);
		}
	} catch (...) {
	}
}

unsigned __fastcall ConfigScripts::SaveHandlerHook(void* tab, void*, int argument) noexcept {
	ScopedSlot_t scope(session.savingTab, tab);
	return hookState.originalSave(tab, argument);
}

int __fastcall ConfigScripts::SerializeHook(void* defaults, void* output) noexcept {
	const int result = hookState.originalSerialize(defaults, output);
	if (session.savingTab != nullptr) {
		try {
			AppendScriptsUnit(static_cast<Vector_t*>(output), session.savingTab);
		} catch (...) {
		}
	}
	return result;
}

void __fastcall ConfigScripts::LoadConfigHook(void* menu, void* data, std::size_t size) noexcept {
	if (void* tab = session.loadingTab) {
		ScopedSlot_t scope(session.loadingTab, nullptr);
		bool scriptsChanged = false;
		const auto* bytes = static_cast<const std::uint8_t*>(data);
		try {
			auto wanted = FindScriptsUnit(bytes, size);
			if (DIAGNOSTICS) {
				std::printf(_("[config scripts] Load: blob %u bytes, "), static_cast<unsigned>(size));
				if (wanted) {
					std::printf(_("script list:"));
					for (const std::wstring& name : *wanted) {
						std::printf(_(" [%ls]"), name.c_str());
					}
					std::printf(_("\n"));
				} else {
					std::printf(_("no script list (scripts left alone)\n"));
				}
				ReportScriptValues(_("before loading scripts"), bytes, size, true);
			}
			if (wanted) {
				scriptsChanged = ApplyScripts(tab, *wanted);
			}
		} catch (...) {
		}
		if (DIAGNOSTICS) {
			std::printf(_("[config scripts] scripts changed: %s\n"), scriptsChanged ? _("yes") : _("no"));
		}
		ReportScriptValues(_("scripts loaded, before applying the config"), bytes, size, true);
		hookState.originalLoadConfig(menu, data, size);
		ReportScriptValues(_("after applying the config (pass 1)"), bytes, size, true);
		if (scriptsChanged && REAPPLY_AFTER_SCRIPT_CHANGES) {
			hookState.originalLoadConfig(menu, data, size);
			ReportScriptValues(_("after applying the config (pass 2)"), bytes, size, true);
		}
		ScheduleDelayedCheck(bytes, size, 1500, _("1.5 s after Load"));
		ScheduleDelayedCheck(bytes, size, 6000, _("6 s after Load"));
		return;
	}
	hookState.originalLoadConfig(menu, data, size);
}

unsigned __fastcall ConfigScripts::LoadHandlerHook(void* tab, void*, int argument) noexcept {
	ScopedSlot_t scope(session.loadingTab, tab);
	return hookState.originalLoad(tab, argument);
}

void ConfigScripts::WriteJump(std::uint8_t* source, const void* destination) noexcept {
	const auto sourceAfterJump = reinterpret_cast<std::uintptr_t>(source + 5);
	const auto target = reinterpret_cast<std::uintptr_t>(destination);
	source[0] = 0xE9;
	*reinterpret_cast<std::uint32_t*>(source + 1) = static_cast<std::uint32_t>(target - sourceAfterJump);
}

void ConfigScripts::RemoveHook(InlineHook_t& hook) noexcept {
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
}

void ConfigScripts::RemoveAll() noexcept {
	RemoveHook(hookState.saveHook);
	RemoveHook(hookState.loadHook);
	RemoveHook(hookState.serializeHook);
	RemoveHook(hookState.loadConfigHook);
	hookState.originalSave = nullptr;
	hookState.originalLoad = nullptr;
	hookState.originalSerialize = nullptr;
	hookState.originalLoadConfig = nullptr;
	hookState.installed = false;
}

bool ConfigScripts::HelpersAreValid() noexcept {
	struct Helper_t {
		std::uintptr_t address;
		std::array<std::uint8_t, 6> bytes;
	};

	static constexpr Helper_t HELPERS[] = {
		{ LOAD_LUA_ADDRESS, { 0x83, 0xEC, 0x4C, 0x53, 0x55, 0x33 } },
		{ UNLOAD_LUA_ADDRESS, { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x14 } },
		{ IS_LUA_LOADED_ADDRESS, { 0x51, 0x8B, 0xD1, 0x56, 0x8B, 0x0A } },
		{ UPDATE_LUA_INFO_ADDRESS, { 0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8 } },
		{ LUA_SLOT_ADDRESS, { 0xA1, 0x00, 0x5B, 0x47, 0x43, 0x85 } },
		{ RESIZE_VECTOR_ADDRESS, { 0x8B, 0x41, 0x04, 0x8B, 0x11, 0x2B } },
		{ FIND_UNIT_ADDRESS, { 0x56, 0x57, 0x85, 0xC9, 0x74, 0x4F } },
		{ NAME_TO_UTF8_ADDRESS, { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x0C } },
	};
	for (const Helper_t& helper : HELPERS) {
		if (!HasBytes(helper.address, helper.bytes.data(), helper.bytes.size())) {
			return false;
		}
	}
	return true;
}

bool ConfigScripts::Install() noexcept {
	std::scoped_lock lock(hookState.mutex);
	if (hookState.installed)
		return true;
	if (!HelpersAreValid())
		return false;

	hookState.loadLua = reinterpret_cast<LoadLuaFn>(LOAD_LUA_ADDRESS);
	hookState.unloadLua = reinterpret_cast<LoadLuaFn>(UNLOAD_LUA_ADDRESS);
	hookState.isLuaLoaded = reinterpret_cast<IsLuaLoadedFn>(IS_LUA_LOADED_ADDRESS);
	hookState.updateLuaInfo = reinterpret_cast<UpdateLuaInfoFn>(UPDATE_LUA_INFO_ADDRESS);
	hookState.luaSlot = reinterpret_cast<LuaSlotFn>(LUA_SLOT_ADDRESS);
	hookState.resizeVector = reinterpret_cast<ResizeVectorFn>(RESIZE_VECTOR_ADDRESS);

	if (!InstallHook(hookState.saveHook, SAVE_HANDLER_ADDRESS, FRAME_PROLOGUE, reinterpret_cast<const void*>(&SaveHandlerHook),
			hookState.originalSave) ||
		!InstallHook(hookState.serializeHook, SERIALIZER_ADDRESS, SERIALIZER_PROLOGUE, reinterpret_cast<const void*>(&SerializeHook),
			hookState.originalSerialize) ||
		!InstallHook(hookState.loadConfigHook, LOAD_CONFIG_ADDRESS, FRAME_PROLOGUE, reinterpret_cast<const void*>(&LoadConfigHook),
			hookState.originalLoadConfig) ||
		!InstallHook(hookState.loadHook, LOAD_HANDLER_ADDRESS, FRAME_PROLOGUE, reinterpret_cast<const void*>(&LoadHandlerHook),
			hookState.originalLoad)) {
		RemoveAll();
		return false;
	}

	hookState.installed = true;
	return true;
}

void ConfigScripts::Remove() noexcept {
	std::scoped_lock lock(hookState.mutex);
	if (hookState.installed) {
		RemoveAll();
	}
}

bool ConfigScripts::IsInstalled() noexcept {
	std::scoped_lock lock(hookState.mutex);
	return hookState.installed;
}

void ConfigScripts::RefreshScriptListOnChange() noexcept {
	constexpr std::uintptr_t CONFIG_TAB_VTABLE_ADDRESS = 0x4346F6DCu;
	constexpr std::size_t CONFIG_TAB_ON_SELECT_SLOT = 13;
	constexpr std::uintptr_t CONFIG_TAB_ON_SELECT_ADDRESS = 0x4332007Fu;
	constexpr std::uintptr_t MENU_POINTER_ADDRESS = 0x43476924u;
	constexpr std::size_t MENU_TABS_BEGIN = 0x54;
	constexpr std::size_t MENU_TABS_END = 0x58;
	using OnSelectFn = void(__thiscall*)(void*);

	static HANDLE notification = [] {
		wchar_t executable[MAX_PATH]{};
		const DWORD length = GetModuleFileNameW(nullptr, executable, MAX_PATH);
		if (length == 0 || length >= MAX_PATH)
			return INVALID_HANDLE_VALUE;
		std::wstring folder(executable, length);
		folder.resize(folder.find_last_of(L'\\'));
		return FindFirstChangeNotificationW(folder.c_str(), FALSE, FILE_NOTIFY_CHANGE_FILE_NAME);
	}();
	if (notification == INVALID_HANDLE_VALUE || WaitForSingleObject(notification, 0) != WAIT_OBJECT_0)
		return;
	FindNextChangeNotification(notification);

	const auto* menuSlot = reinterpret_cast<std::uint8_t* const*>(MENU_POINTER_ADDRESS);
	const auto* vtable = reinterpret_cast<const std::uintptr_t*>(CONFIG_TAB_VTABLE_ADDRESS);
	if (!IsReadable(menuSlot, sizeof(void*)) || *menuSlot == nullptr ||
		!IsReadable(vtable + CONFIG_TAB_ON_SELECT_SLOT, sizeof(std::uintptr_t)) ||
		vtable[CONFIG_TAB_ON_SELECT_SLOT] != CONFIG_TAB_ON_SELECT_ADDRESS)
		return;
	std::uint8_t* menu = *menuSlot;
	if (!IsReadable(menu + MENU_TABS_BEGIN, 2 * sizeof(void*)))
		return;
	void** const first = At<void**>(menu, MENU_TABS_BEGIN);
	void** const last = At<void**>(menu, MENU_TABS_END);
	if (first == nullptr || last < first || !IsReadable(first, (last - first) * sizeof(void*)))
		return;
	for (void** tab = first; tab != last; ++tab) {
		if (*tab == nullptr || !IsReadable(*tab, sizeof(void*)) || *static_cast<const std::uintptr_t*>(*tab) != CONFIG_TAB_VTABLE_ADDRESS)
			continue;
		reinterpret_cast<OnSelectFn>(CONFIG_TAB_ON_SELECT_ADDRESS)(*tab);
		return;
	}
}
