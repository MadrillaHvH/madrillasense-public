#include "hang_watch.hpp"

std::string HangWatch::LogPath() {
	char exe[MAX_PATH]{};
	GetModuleFileNameA(nullptr, exe, MAX_PATH);
	std::string path(exe);
	path.erase(path.find_last_of(_("\\/")) + 1);
	return path + _("madrilla_hang.log");
}

std::string HangWatch::Describe(std::uintptr_t address) {
	char out[MAX_PATH + 32];
	if (address >= SKEET_BASE && address < SKEET_BASE + SKEET_SIZE) {
		std::snprintf(
			out, sizeof(out), _("skeet.bin+0x%X (0x%08X)"), static_cast<unsigned>(address - SKEET_BASE), static_cast<unsigned>(address));
		return out;
	}
	HMODULE module = nullptr;
	if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			reinterpret_cast<LPCSTR>(address), &module) ||
		module == nullptr)
		return {};
	char name[MAX_PATH]{};
	GetModuleFileNameA(module, name, MAX_PATH);
	const char* baseName = std::strrchr(name, '\\');
	std::snprintf(out, sizeof(out), _("%s+0x%X"), baseName ? baseName + 1 : name,
		static_cast<unsigned>(address - reinterpret_cast<std::uintptr_t>(module)));
	return out;
}

bool HangWatch::Readable(const void* p, std::size_t size) {
	MEMORY_BASIC_INFORMATION mbi{};
	if (!VirtualQuery(p, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT)
		return false;
	if (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD))
		return false;
	return static_cast<const std::uint8_t*>(p) + size <= static_cast<const std::uint8_t*>(mbi.BaseAddress) + mbi.RegionSize;
}

void HangWatch::Copy(Snapshot_t& out) {
	out.words = 0;
	const auto* stack = reinterpret_cast<const std::uintptr_t*>(out.context.Esp);
	while (out.words < STACK_WORDS && Readable(stack + out.words, sizeof(std::uintptr_t))) {
		out.stack[out.words] = stack[out.words];
		++out.words;
	}
}

void HangWatch::WriteThread(FILE* file, const Snapshot_t& snap) {
	std::fprintf(file, _("  thread %lu  eip %s (0x%08lX)\n"), snap.id, Describe(snap.context.Eip).c_str(), snap.context.Eip);
	int frames = 0;
	for (int i = 0; i < snap.words && frames < MAX_FRAMES; ++i) {
		const std::uintptr_t value = snap.stack[i];
		if (value < 0x10000 || !Executable(value))
			continue;
		const std::string where = Describe(value);
		if (where.empty())
			continue;
		std::fprintf(file, _("    [esp+0x%03X] %s\n"), i * 4, where.c_str());
		++frames;
	}
}

void HangWatch::Header(FILE* file, const char* what) {
	const std::time_t now = std::time(nullptr);
	char stamp[32];
	std::strftime(stamp, sizeof(stamp), _("%Y-%m-%d %H:%M:%S"), std::localtime(&now));
	std::fprintf(file, _("\n==== %s  %s ====\n"), stamp, what);
}

void HangWatch::DumpAllThreads(const char* what, DWORD guiThread) {
	std::lock_guard guard(logLock);
	FILE* file = std::fopen(LogPath().c_str(), _("a"));
	if (!file)
		return;
	Header(file, what);
	std::fprintf(file, _("  window thread: %lu\n"), guiThread);
	HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
	THREADENTRY32 entry{ sizeof(entry) };
	const DWORD self = GetCurrentThreadId(), pid = GetCurrentProcessId();
	static Snapshot_t snap;
	for (int pass = 0; pass < 2; ++pass) {
		if (!Thread32First(snapshot, &entry))
			break;
		do {
			if (entry.th32OwnerProcessID != pid || entry.th32ThreadID == self)
				continue;
			if ((pass == 0) != (entry.th32ThreadID == guiThread))
				continue;
			HANDLE thread = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, entry.th32ThreadID);
			if (!thread)
				continue;
			bool copied = false;
			if (SuspendThread(thread) != static_cast<DWORD>(-1)) {
				snap.id = entry.th32ThreadID;
				snap.context = {};
				snap.context.ContextFlags = CONTEXT_FULL;
				if (GetThreadContext(thread, &snap.context)) {
					Copy(snap);
					copied = true;
				}
				ResumeThread(thread);
			}
			CloseHandle(thread);
			if (copied) {
				WriteThread(file, snap);
			}
		} while (Thread32Next(snapshot, &entry));
	}
	CloseHandle(snapshot);
	std::fclose(file);
}

HWND HangWatch::FindGameWindow() {
	struct Search_t {
		DWORD pid;
		HWND found;
	} search{ GetCurrentProcessId(), nullptr };

	EnumWindows(
		[](HWND hwnd, LPARAM param) -> BOOL {
			auto* s = reinterpret_cast<Search_t*>(param);
			DWORD pid = 0;
			GetWindowThreadProcessId(hwnd, &pid);
			char cls[32]{};
			GetClassNameA(hwnd, cls, sizeof(cls));
			if (pid == s->pid && std::strcmp(cls, _("Valve001")) == 0) {
				s->found = hwnd;
				return FALSE;
			}
			return TRUE;
		},
		reinterpret_cast<LPARAM>(&search));
	return search.found;
}

void HangWatch::LogStuckThread(DWORD threadId) {
	HANDLE thread = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, threadId);
	if (!thread)
		return;
	CONTEXT context{};
	context.ContextFlags = CONTEXT_FULL;
	std::uintptr_t nodes[64]{};
	std::uint32_t symbols[64]{};
	int count = 0, loopAt = -1;
	if (SuspendThread(thread) != static_cast<DWORD>(-1)) {
		if (GetThreadContext(thread, &context)) {
			for (std::uintptr_t node = context.Ecx; count < 64 && node && Readable(reinterpret_cast<void*>(node), 0x24); ++count) {
				for (int i = 0; i < count && loopAt < 0; ++i) {
					if (nodes[i] == node) {
						loopAt = i;
					}
				}
				if (loopAt >= 0)
					break;
				nodes[count] = node;
				symbols[count] = *reinterpret_cast<std::uint32_t*>(node) & 0xFFFFFFu;
				node = *reinterpret_cast<std::uintptr_t*>(node + 0x1C);
			}
		}
		ResumeThread(thread);
	}
	CloseHandle(thread);

	using SystemFn = void*(__cdecl*)();
	auto systemFn = reinterpret_cast<SystemFn>(GetProcAddress(GetModuleHandleA(_("vstdlib.dll")), _("KeyValuesSystem")));
	void* system = systemFn ? systemFn() : nullptr;
	std::lock_guard guard(logLock);
	const std::string log = LogPath();
	if (FILE* file = std::fopen(log.c_str(), _("a"))) {
		Header(file, _("still not responding: window thread state"));
		std::fprintf(file, _("  eip %s  ecx 0x%08lX  esi 0x%08lX  edi 0x%08lX  ebx 0x%08lX\n"), Describe(context.Eip).c_str(), context.Ecx,
			context.Esi, context.Edi, context.Ebx);
		std::fprintf(file, _("  ecx as a KeyValues m_pPeer chain (%d nodes%s):\n"), count, loopAt >= 0 ? _(", CIRCULAR") : _(""));
		for (int i = 0; i < count; ++i) {
			const char* name = nullptr;
			if (system) {
				name = reinterpret_cast<const char*(__thiscall*)(void*, int)>((*reinterpret_cast<void***>(system))[5])(
					system, static_cast<int>(symbols[i]));
			}
			std::fprintf(file, _("    %s0x%08X  %s\n"), i == loopAt ? _("-> ") : _("   "), static_cast<unsigned>(nodes[i]),
				name && Readable(name, 1) ? name : _("?"));
		}
		std::fclose(file);
	}
}

DWORD WINAPI HangWatch::WatchThread(LPVOID) {
	int missed = 0;
	bool logged = false;
	for (;;) {
		HWND window = FindGameWindow();
		if (!window) {
			Sleep(1000);
			continue;
		}
		DWORD_PTR result = 0;
		if (SendMessageTimeoutA(window, WM_NULL, 0, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, PING_TIMEOUT_MS, &result)) {
			missed = 0;
			logged = false;
			Sleep(1000);
			continue;
		}
		if (++missed >= HUNG_AFTER_PINGS && !logged) {
			char what[64];
			std::snprintf(what, sizeof(what), _("not responding for %d s"), missed);
			DumpAllThreads(what, GetWindowThreadProcessId(window, nullptr));
			logged = true;
		}
		if (missed == 15) {
			LogStuckThread(GetWindowThreadProcessId(window, nullptr));
		}
	}
}

LONG CALLBACK HangWatch::CrashHandler(EXCEPTION_POINTERS* info) {
	const DWORD code = info->ExceptionRecord->ExceptionCode;
	const bool fatal = code == EXCEPTION_ACCESS_VIOLATION || code == EXCEPTION_STACK_OVERFLOW || code == 0xC0000374u ||
		code == EXCEPTION_ILLEGAL_INSTRUCTION || code == EXCEPTION_INT_DIVIDE_BY_ZERO || code == EXCEPTION_PRIV_INSTRUCTION;
	if (!fatal || crashes.fetch_add(1) >= MAX_CRASHES)
		return EXCEPTION_CONTINUE_SEARCH;
	std::lock_guard guard(logLock);
	if (FILE* file = std::fopen(LogPath().c_str(), _("a"))) {
		const auto* record = info->ExceptionRecord;
		char what[96];
		if (code != EXCEPTION_ACCESS_VIOLATION) {
			std::snprintf(what, sizeof(what), _("exception 0x%08X"), static_cast<unsigned>(code));
		} else {
			std::snprintf(what, sizeof(what), _("access violation (%s 0x%08X)"),
				record->NumberParameters > 0 && record->ExceptionInformation[0] == 1 ? _("writing") : _("reading"),
				record->NumberParameters > 1 ? static_cast<unsigned>(record->ExceptionInformation[1]) : 0u);
		}
		Header(file, what);
		static Snapshot_t snap;
		snap.id = GetCurrentThreadId();
		snap.context = *info->ContextRecord;
		Copy(snap);
		WriteThread(file, snap);
		std::fclose(file);
	}
	return EXCEPTION_CONTINUE_SEARCH;
}

void HangWatch::LogHere(const char* what, EXCEPTION_POINTERS* info) noexcept {
	static std::atomic<bool> once{ false };
	if (once.exchange(true))
		return;
	std::lock_guard guard(logLock);
	const std::string log = LogPath();
	if (FILE* file = std::fopen(log.c_str(), _("a"))) {
		Header(file, what);
		static Snapshot_t snap;
		snap.id = GetCurrentThreadId();
		if (info) {
			snap.context = *info->ContextRecord;
		} else {
			snap.context = {};
			snap.context.ContextFlags = CONTEXT_FULL;
			RtlCaptureContext(&snap.context);
		}
		Copy(snap);
		WriteThread(file, snap);
		std::fclose(file);
	}
	const std::string dump = log.substr(0, log.find_last_of(_("\\/")) + 1) + _("madrilla_crash.dmp");
	HANDLE file = CreateFileA(dump.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE)
		return;
	MINIDUMP_EXCEPTION_INFORMATION exception{ GetCurrentThreadId(), info, FALSE };
	MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file,
		static_cast<MINIDUMP_TYPE>(MiniDumpWithIndirectlyReferencedMemory | MiniDumpWithThreadInfo | MiniDumpWithUnloadedModules),
		info ? &exception : nullptr, nullptr, nullptr);
	CloseHandle(file);
}

void __cdecl HangWatch::OnTerminate() {
	LogHere(_("std::terminate (exception through noexcept or uncaught)"));
	std::abort();
}

void __cdecl HangWatch::OnAbort(int) {
	LogHere(_("abort()"));
}

void __cdecl HangWatch::OnInvalidParameter(const wchar_t*, const wchar_t*, const wchar_t*, unsigned, std::uintptr_t) {
	LogHere(_("CRT invalid parameter"));
}

LONG WINAPI HangWatch::OnUnhandled(EXCEPTION_POINTERS* info) {
	char what[64];
	std::snprintf(what, sizeof(what), _("unhandled exception 0x%08X"), static_cast<unsigned>(info->ExceptionRecord->ExceptionCode));
	LogHere(what, info);
	return previousFilter ? previousFilter(info) : EXCEPTION_CONTINUE_SEARCH;
}

bool HangWatch::Hotpatch(const char* module, const char* name, void* hook, void** original, std::string& report) {
	auto* target = reinterpret_cast<std::uint8_t*>(GetProcAddress(GetModuleHandleA(module), name));
	char line[128];
	if (target == nullptr) {
		std::snprintf(line, sizeof(line), _("  %s!%s: not found\n"), module, name);
		report += line;
		return false;
	}
	static constexpr std::uint8_t PROLOGUE[] = { 0x8B, 0xFF, 0x55, 0x8B, 0xEC };
	if (target[0] != 0xB8 && std::memcmp(target, PROLOGUE, 5) != 0) {
		std::snprintf(line, sizeof(line), _("  %s!%s: skipped, starts %02X %02X %02X %02X %02X\n"), module, name, target[0], target[1],
			target[2], target[3], target[4]);
		report += line;
		return false;
	}
	auto* trampoline = static_cast<std::uint8_t*>(VirtualAlloc(nullptr, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
	DWORD old{};
	if (trampoline == nullptr || !VirtualProtect(target, 5, PAGE_EXECUTE_READWRITE, &old))
		return false;
	std::memcpy(trampoline, target, 5);
	trampoline[5] = 0xE9;
	*reinterpret_cast<std::int32_t*>(trampoline + 6) = static_cast<std::int32_t>((target + 5) - (trampoline + 10));
	*original = trampoline;
	target[0] = 0xE9;
	*reinterpret_cast<std::int32_t*>(target + 1) = static_cast<std::int32_t>(static_cast<std::uint8_t*>(hook) - (target + 5));
	VirtualProtect(target, 5, old, &old);
	FlushInstructionCache(GetCurrentProcess(), target, 5);
	std::snprintf(line, sizeof(line), _("  %s!%s: hooked\n"), module, name);
	report += line;
	return true;
}

void HangWatch::LogEnd(const char* how, unsigned long code) {
	char what[96];
	std::snprintf(what, sizeof(what), _("%s (code 0x%08lX)"), how, code);
	LogHere(what);
}

LONG NTAPI HangWatch::NtTerminateHook(HANDLE process, LONG status) {
	if (IsSelf(process)) {
		LogEnd(_("ZwTerminateProcess"), static_cast<unsigned long>(status));
	}
	return ntTerminateOriginal(process, status);
}

BOOL WINAPI HangWatch::TerminateHook(HANDLE process, UINT code) {
	if (IsSelf(process)) {
		LogEnd(_("TerminateProcess"), code);
	}
	return terminateOriginal(process, code);
}

void HangWatch::LuaTopString(char* out, std::size_t size) noexcept {
	out[0] = '\0';
	__try {
		void** slot = reinterpret_cast<void**(__cdecl*)()>(0x433CBCBBu)();
		if (slot == nullptr || *slot == nullptr)
			return;
		const char* text = reinterpret_cast<const char*(__cdecl*)(void*, int, std::size_t*)>(0x43435597u)(*slot, -1, nullptr);
		if (text != nullptr) {
			std::strncpy(out, text, size - 1);
			out[size - 1] = '\0';
		}
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		out[0] = '\0';
	}
}

void HangWatch::LuaBadCallback(char* out, std::size_t size) noexcept {
	out[0] = '\0';
	__try {
		void** slot = reinterpret_cast<void**(__cdecl*)()>(0x433CBCBBu)();
		if (slot == nullptr || *slot == nullptr)
			return;
		const auto g = *reinterpret_cast<std::uint8_t**>(static_cast<std::uint8_t*>(*slot) + 0x08);
		const auto base = *reinterpret_cast<std::uint8_t**>(g + 0xE0);
		if (base == nullptr)
			return;
		const auto fn = *reinterpret_cast<std::uint8_t**>(base - 8);
		if (fn == nullptr || fn[6] != 0) {
			std::snprintf(out, size, _("ffi callback entered from JIT-compiled code (function unknown)"));
			return;
		}
		const auto proto = *reinterpret_cast<std::uint8_t**>(fn + 0x10) - 0x40;
		const auto name = *reinterpret_cast<std::uint8_t**>(proto + 0x28);
		const int line = *reinterpret_cast<int*>(proto + 0x2C);
		std::snprintf(out, size,
			_("ffi callback entered from JIT-compiled code in %.300s:%d"
			  " (that function, or one it calls into C from, needs jit.off)"),
			name ? reinterpret_cast<const char*>(name + 0x10) : _("?"), line);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		if (!out[0]) {
			std::snprintf(out, size, _("ffi callback entered from JIT-compiled code"));
		}
	}
}

void NTAPI HangWatch::ExitUserHook(LONG status) {
	char badCallback[512];
	LuaBadCallback(badCallback, sizeof(badCallback));
	if (badCallback[0] != '\0') {
		std::lock_guard guard(logLock);
		if (FILE* file = std::fopen(LogPath().c_str(), _("a"))) {
			Header(file, _("exit: LuaJIT bad callback"));
			std::fprintf(file, _("  %s\n"), badCallback);
			std::fclose(file);
		}
	}
	char luaError[512];
	LuaTopString(luaError, sizeof(luaError));
	if (badCallback[0] == '\0' && luaError[0] != '\0') {
		std::lock_guard guard(logLock);
		if (FILE* file = std::fopen(LogPath().c_str(), _("a"))) {
			Header(file, _("exit: top of the cheat's Lua stack (a LuaJIT panic's error message)"));
			std::fprintf(file, _("  %s\n"), luaError);
			std::fclose(file);
		}
	}
	LogEnd(_("RtlExitUserProcess (ExitProcess)"), static_cast<unsigned long>(status));
	exitUserOriginal(status);
}

void HangWatch::HookTerminate() noexcept {
	std::string report;
	Hotpatch(_("ntdll.dll"), _("ZwTerminateProcess"), reinterpret_cast<void*>(&NtTerminateHook),
		reinterpret_cast<void**>(&ntTerminateOriginal), report);
	Hotpatch(_("kernelbase.dll"), _("TerminateProcess"), reinterpret_cast<void*>(&TerminateHook),
		reinterpret_cast<void**>(&terminateOriginal), report);
	Hotpatch(_("ntdll.dll"), _("RtlExitUserProcess"), reinterpret_cast<void*>(&ExitUserHook), reinterpret_cast<void**>(&exitUserOriginal),
		report);
	std::lock_guard guard(logLock);
	if (FILE* file = std::fopen(LogPath().c_str(), _("a"))) {
		Header(file, _("started: exit hooks"));
		std::fputs(report.c_str(), file);
		std::fclose(file);
	}
}

void HangWatch::Start() noexcept {
	static bool started = false;
	if (started)
		return;
	started = true;
	AddVectoredExceptionHandler(0, &CrashHandler);
	std::set_terminate(&OnTerminate);
	std::signal(SIGABRT, &OnAbort);
	_set_invalid_parameter_handler(&OnInvalidParameter);
	previousFilter = SetUnhandledExceptionFilter(&OnUnhandled);
	HookTerminate();
	if (HANDLE thread = CreateThread(nullptr, 0, &WatchThread, nullptr, 0, nullptr)) {
		CloseHandle(thread);
	}
}
