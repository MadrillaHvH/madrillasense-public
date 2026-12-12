#pragma once

#include <Windows.h>
#include <TlHelp32.h>
#include <atomic>
#include <mutex>
#include <shellapi.h>
#include <string>
#include "text.hpp"

namespace Injector {
	enum class STATUS : int {
		IDLE,
		INJECTING,
		INJECTED,
		FAILED,
	};

	inline std::atomic<STATUS> status{ STATUS::IDLE };
	inline std::mutex messageMutex;
	inline std::wstring message;

	void Say(const std::wstring& text);
	std::wstring Message();
	bool IsSteamInstall(DWORD pid);
	DWORD FindProcess(const wchar_t* name);
	bool HasModule(DWORD pid, const wchar_t* name);
	std::wstring DllBesideLauncher();
	std::wstring ExtractDll();
	bool Inject(HANDLE proc, DWORD pid, const std::wstring& dll);
	void StartGame();
	DWORD WINAPI Run(LPVOID);
}
