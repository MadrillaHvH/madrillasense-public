#pragma once

#include <Windows.h>
#include <TlHelp32.h>
#include <DbgHelp.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <csignal>
#include <cstdlib>
#include <ctime>
#include <exception>
#include <mutex>
#include <string>
#include "skCrypter.h"

#pragma comment(lib, "dbghelp.lib")

namespace HangWatch {
	void Start() noexcept;

	constexpr DWORD PING_TIMEOUT_MS = 1000;
	constexpr int HUNG_AFTER_PINGS = 5;
	constexpr int STACK_WORDS = 1024;
	constexpr int MAX_FRAMES = 40;
	constexpr int MAX_CRASHES = 10;
	constexpr std::uintptr_t SKEET_BASE = 0x43310000u, SKEET_SIZE = 0x2FC000u;
	inline std::mutex logLock;
	inline std::atomic<int> crashes{ 0 };
	std::string LogPath();
	std::string Describe(std::uintptr_t address);
	bool Readable(const void* p, std::size_t size);

	__forceinline bool Executable(std::uintptr_t address) {
		MEMORY_BASIC_INFORMATION mbi{};
		if (!VirtualQuery(reinterpret_cast<void*>(address), &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT)
			return false;
		return (mbi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0;
	}

	// fill with plain reads only: the suspended thread may hold the heap or loader lock
	struct Snapshot_t {
		DWORD id;
		CONTEXT context;
		std::uintptr_t stack[STACK_WORDS];
		int words;
	};

	void Copy(Snapshot_t& out);
	void WriteThread(FILE* file, const Snapshot_t& snap);
	void Header(FILE* file, const char* what);
	void DumpAllThreads(const char* what, DWORD guiThread);
	HWND FindGameWindow();
	void LogStuckThread(DWORD threadId);
	DWORD WINAPI WatchThread(LPVOID);
	LONG CALLBACK CrashHandler(EXCEPTION_POINTERS* info);
	void LogHere(const char* what, EXCEPTION_POINTERS* info = nullptr) noexcept;
	void __cdecl OnTerminate();
	void __cdecl OnAbort(int);
	void __cdecl OnInvalidParameter(const wchar_t*, const wchar_t*, const wchar_t*, unsigned, std::uintptr_t);
	inline LPTOP_LEVEL_EXCEPTION_FILTER previousFilter = nullptr;
	LONG WINAPI OnUnhandled(EXCEPTION_POINTERS* info);

	struct ExitLogger_t {
		~ExitLogger_t() {
			LogHere(_("process exit (ExitProcess)"));
		}
	};
	inline ExitLogger_t exitLogger;

	bool Hotpatch(const char* module, const char* name, void* hook, void** original, std::string& report);

	__forceinline bool IsSelf(HANDLE process) {
		return process == GetCurrentProcess() || (process != nullptr && GetProcessId(process) == GetCurrentProcessId());
	}

	using NtTerminateFn = LONG(NTAPI*)(HANDLE, LONG);
	using TerminateFn = BOOL(WINAPI*)(HANDLE, UINT);
	using ExitUserFn = void(NTAPI*)(LONG);
	inline NtTerminateFn ntTerminateOriginal = nullptr;
	inline TerminateFn terminateOriginal = nullptr;
	inline ExitUserFn exitUserOriginal = nullptr;
	void LogEnd(const char* how, unsigned long code);
	LONG NTAPI NtTerminateHook(HANDLE process, LONG status);
	BOOL WINAPI TerminateHook(HANDLE process, UINT code);
	void LuaTopString(char* out, std::size_t size) noexcept;
	void LuaBadCallback(char* out, std::size_t size) noexcept;
	void NTAPI ExitUserHook(LONG status);
	void HookTerminate() noexcept;

}
