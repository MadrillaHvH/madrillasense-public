#include "security_patches.hpp"

bool SecurityPatches::Write(void* at, const void* bytes, std::size_t size) noexcept {
	DWORD old = 0;
	if (!VirtualProtect(at, size, PAGE_EXECUTE_READWRITE, &old))
		return false;
	std::memcpy(at, bytes, size);
	VirtualProtect(at, size, old, &old);
	FlushInstructionCache(GetCurrentProcess(), at, size);
	return true;
}

void SecurityPatches::Log(const char* name, const char* state) {
	std::cout << _("[SECURITY] ") << name << _(": ") << state << '\n';
	char path[MAX_PATH]{};
	if (!GetTempPathA(MAX_PATH, path) || strcat_s(path, _("madrillasense_protect.log")))
		return;
	SYSTEMTIME t;
	GetLocalTime(&t);
	if (FILE* f = nullptr; !fopen_s(&f, path, _("a")) && f) {
		fprintf(f, _("%04u-%02u-%02u %02u:%02u:%02u  %s: %s\n"), t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, name, state);
		fclose(f);
	}
}

bool SecurityPatches::StudioHdr2Bounds(std::uint8_t* match) {
	std::uint8_t* hook = match + 6;
	const auto writePath = reinterpret_cast<std::uint32_t>(hook + 0x1E);
	const auto rejectPath = reinterpret_cast<std::uint32_t>(hook + 0x05);
	std::uint8_t stub[] = {
		0x85,
		0xC9,
		0x74,
		0x15,
		0x8B,
		0x43,
		0x04,
		0x2D,
		0x34,
		0x00,
		0x00,
		0x00,
		0x72,
		0x0B,
		0x3B,
		0xC8,
		0x77,
		0x07,
		0xB8,
		0,
		0,
		0,
		0,
		0xFF,
		0xE0,
		0x56,
		0xB8,
		0,
		0,
		0,
		0,
		0xFF,
		0xE0,
	};
	std::memcpy(stub + 19, &writePath, 4);
	std::memcpy(stub + 27, &rejectPath, 4);
	auto* mem = static_cast<std::uint8_t*>(VirtualAlloc(nullptr, sizeof(stub), MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
	if (!mem)
		return false;
	std::memcpy(mem, stub, sizeof(stub));
	std::uint8_t jmp[5] = { 0xE9 };
	const auto rel = static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(mem) - reinterpret_cast<std::uintptr_t>(hook + 5));
	std::memcpy(jmp + 1, &rel, 4);
	if (Write(hook, jmp, sizeof(jmp)))
		return true;
	VirtualFree(mem, 0, MEM_RELEASE);
	return false;
}

bool __fastcall SecurityPatches::DispatchUserMessageHook(void* self, void* edx, int type, int flags, int size, const void* data) {
	if (type == 63) {
		if (++blockedItemFound <= 20) {
			Log(_("item crash (CS_UM_SendPlayerItemFound)"), _("BLOCKED message from server"));
		}
		return true;
	}
	return originalDispatch(self, edx, type, flags, size, data);
}

bool SecurityPatches::HookDispatchUserMessage() {
	using CreateInterfaceFn = void*(__cdecl*)(const char*, int*);
	const HMODULE client = GetModuleHandleA(_("client.dll"));
	auto create = client ? reinterpret_cast<CreateInterfaceFn>(GetProcAddress(client, _("CreateInterface"))) : nullptr;
	void* hl = create ? create(_("VClient018"), nullptr) : nullptr;
	if (!hl)
		return false;
	auto** slot = *static_cast<void***>(hl) + 38;
	if (*slot == reinterpret_cast<void*>(&DispatchUserMessageHook))
		return true;
	originalDispatch = reinterpret_cast<DispatchFn>(*slot);
	void* hook = reinterpret_cast<void*>(&DispatchUserMessageHook);
	return Write(slot, &hook, sizeof(hook));
}

void SecurityPatches::StripServerExecute() {
	using CreateInterfaceFn = void*(__cdecl*)(const char*, int*);
	const HMODULE vstdlib = GetModuleHandleA(_("vstdlib.dll"));
	auto create = vstdlib ? reinterpret_cast<CreateInterfaceFn>(GetProcAddress(vstdlib, _("CreateInterface"))) : nullptr;
	void* cvar = create ? create(_("VEngineCvar007"), nullptr) : nullptr;
	if (!cvar)
		return Log(_("server command lockdown"), _("vstdlib/VEngineCvar007 not found"));
	using FindFn = void*(__thiscall*)(void*, const char*);
	using IsCommandFn = bool(__thiscall*)(void*);
	const auto find = reinterpret_cast<FindFn>((*static_cast<void***>(cvar))[14]);
	constexpr std::uint32_t SERVER_CAN_EXECUTE = 0x10000000;
	static const char* const names[] = {
		_("exec"),
		_("execifexists"),
		_("bind"),
		_("unbind"),
		_("unbindall"),
		_("alias"),
		_("cmd"),
		_("con_logfile"),
		_("writecfg"),
		_("host_writeconfig"),
		_("record"),
		_("playdemo"),
		_("timedemo"),
		_("map"),
		_("connect"),
		_("retry"),
		_("redirect"),
		_("plugin_load"),
		_("plugin_unload"),
		_("rcon"),
		_("rcon_password"),
		_("rcon_address"),
		_("password"),
		_("cl_downloadfilter"),
		_("cl_allowdownload"),
		_("cl_allowupload"),
		_("quit"),
		_("exit"),
	};
	int stripped = 0;
	for (const char* name : names) {
		auto* base = static_cast<std::uint8_t*>(find(cvar, name));
		if (!base)
			continue;
		const bool isCommand = reinterpret_cast<IsCommandFn>((*reinterpret_cast<void***>(base))[1])(base);
		auto* flags = reinterpret_cast<std::uint32_t*>(base + 0x14);
		auto* live = isCommand ? flags : reinterpret_cast<std::uint32_t*>(*reinterpret_cast<std::uint8_t**>(base + 0x1C) + 0x14);
		if (!(*live & SERVER_CAN_EXECUTE) && !(*flags & SERVER_CAN_EXECUTE))
			continue;
		*live &= ~SERVER_CAN_EXECUTE;
		*flags &= ~SERVER_CAN_EXECUTE;
		Log(name, _("server could run it; stripped FCVAR_SERVER_CAN_EXECUTE"));
		++stripped;
	}
	Log(_("server command lockdown"), stripped ? _("applied") : _("applied (none of the listed commands were server-runnable)"));
}

void SecurityPatches::ApplyLate() noexcept {
	static bool done = false;
	if (done)
		return;
	done = true;
	Log(_("item crash (CS_UM_SendPlayerItemFound) filter"),
		HookDispatchUserMessage() ? _("applied") : _("client.dll/VClient018 not found"));
}

void SecurityPatches::Apply() noexcept {
	StripServerExecute();

	const HMODULE engine = GetModuleHandleA(_("engine.dll"));
	const HMODULE datacache = GetModuleHandleA(_("datacache.dll"));

	Patch(_("mdl studiohdr2index bounds check"), datacache, _("8B 8F 90 01 00 00 85 C9 75 1A 56 68 ? ? ? ? FF 15"),
		_("8B 8F 90 01 00 00 E9 ? ? ? ? 68 ? ? ? ? FF 15"), StudioHdr2Bounds);

	Patch(_("plugin_load disabled"), engine, _("55 8B EC 81 EC 08 01 00 00 8D 85 F8 FE FF FF 53 8B 5D 08 8B D3 56 8B F1 8B C8 57 2B D1"),
		_("31 C0 C2 04 00 90 90 90 90 8D 85 F8 FE FF FF 53 8B 5D 08 8B D3 56 8B F1 8B C8 57 2B D1"), [](std::uint8_t* p) {
			const std::uint8_t b[] = { 0x31, 0xC0, 0xC2, 0x04, 0x00, 0x90, 0x90, 0x90, 0x90 };
			return Write(p, b, sizeof(b));
		});

	Patch(_("server redirect blocked"), engine, _("89 44 24 18 85 C0 0F 84 ? ? ? ? 8D 8F"), _("89 44 24 18 85 C0 E9 ? ? ? ? 90 8D 8F"),
		[](std::uint8_t* p) {
			std::uint8_t* je = p + 6;
			std::int32_t rel;
			std::memcpy(&rel, je + 2, 4);
			++rel;
			std::uint8_t b[6] = { 0xE9, 0, 0, 0, 0, 0x90 };
			std::memcpy(b + 1, &rel, 4);
			return Write(je, b, sizeof(b));
		});

	{
		const char* const name = _("server command maxclients check");
		if (!engine) {
			Log(name, _("module not loaded"));
		} else if (auto* vuln = PatternScan(engine, _("0F 94 C0 84 C0 75 ? 85 D2"))) {
			const std::uint8_t b[] = { 0xB0, 0x00, 0x90 };
			Log(name, Write(vuln, b, sizeof(b)) ? _("applied (patched vulnerable singleplayer bypass)") : _("write failed"));
		} else if (PatternScan(engine, _("0F 94 C0 84 C0 74 ? 83 F9 02 7D ? 85 D2"))) {
			Log(name, _("applied (build already gates the bypass behind a local-server check; no byte patch needed)"));
		} else {
			Log(name, _("not found"));
		}
	}

	HMODULE celt = nullptr;
	if (engine) {
		char path[MAX_PATH]{};
		if (GetModuleFileNameA(engine, path, MAX_PATH)) {
			std::string p = path;
			p = p.substr(0, p.find_last_of(_("\\/")) + 1) + _("vaudio_celt.dll");
			celt = LoadLibraryExA(p.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
		}
	}
	Patch(_("celt voice quality check"), celt, _("83 F8 04 0F 8D ? ? ? ? 89 46 10 8D 04 40"), _("83 F8 04 0F 83 ? ? ? ? 89 46 10 8D 04 40"),
		[](std::uint8_t* p) {
			const std::uint8_t b = 0x83;
			return Write(p + 4, &b, 1);
		});
}
