#include "steam.hpp"
#include "launcher.hpp"

void Injector::Say(const std::wstring& text) {
	std::scoped_lock lock(messageMutex);
	message = text;
}

std::wstring Injector::Message() {
	std::scoped_lock lock(messageMutex);
	return message;
}

bool Injector::IsSteamInstall(DWORD pid) {
	HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
	if (!proc)
		return false;
	wchar_t path[MAX_PATH]{};
	DWORD size = MAX_PATH;
	const bool ok = QueryFullProcessImageNameW(proc, 0, path, &size) != FALSE;
	CloseHandle(proc);
	if (!ok)
		return false;
	_wcslwr_s(path);
	return wcsstr(path, _(L"\\steamapps\\common\\counter-strike global offensive\\csgo.exe")) != nullptr;
}

DWORD Injector::FindProcess(const wchar_t* name) {
	DWORD pid = 0;
	HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	PROCESSENTRY32W process{ sizeof(process) };
	if (Process32FirstW(snapshot, &process)) {
		do {
			if (_wcsicmp(process.szExeFile, name) == 0 && Injector::IsSteamInstall(process.th32ProcessID)) {
				pid = process.th32ProcessID;
				break;
			}
		} while (Process32NextW(snapshot, &process));
	}
	CloseHandle(snapshot);
	return pid;
}

bool Injector::HasModule(DWORD pid, const wchar_t* name) {
	HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
	if (snapshot == INVALID_HANDLE_VALUE)
		return false;
	MODULEENTRY32W module{ sizeof(module) };
	bool found = false;
	if (Module32FirstW(snapshot, &module)) {
		do {
			if (_wcsicmp(module.szModule, name) == 0) {
				found = true;
				break;
			}
		} while (Module32NextW(snapshot, &module));
	}
	CloseHandle(snapshot);
	return found;
}

std::wstring Injector::DllBesideLauncher() {
	wchar_t self[MAX_PATH]{};
	GetModuleFileNameW(nullptr, self, MAX_PATH);
	const std::wstring path = self;
	return path.substr(0, path.find_last_of(_(L"\\/")) + 1) + _(L"skeet.dll");
}

std::wstring Injector::ExtractDll() {
	wchar_t temp[MAX_PATH]{};
	GetTempPathW(MAX_PATH, temp);
	const std::wstring path = std::wstring(temp) + _(L"skeet.dll");
	const std::wstring beside = DllBesideLauncher();
	if (GetFileAttributesW(beside.c_str()) != INVALID_FILE_ATTRIBUTES && CopyFileW(beside.c_str(), path.c_str(), FALSE))
		return path;

	HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(1), MAKEINTRESOURCEW(10));
	HGLOBAL data = res ? LoadResource(nullptr, res) : nullptr;
	if (!data)
		return {};

	HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE)
		return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES ? path : std::wstring{};

	DWORD written = 0;
	const DWORD size = SizeofResource(nullptr, res);
	const bool ok = WriteFile(file, LockResource(data), size, &written, nullptr) && written == size;
	CloseHandle(file);
	return ok ? path : std::wstring{};
}

bool Injector::Inject(HANDLE proc, DWORD pid, const std::wstring& dll) {
	if (!VirtualAllocEx(proc, reinterpret_cast<void*>(CHEAT_BASE), CHEAT_SIZE, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE)) {
		Say(_(L"Close CS:GO, then launch it from here"));
		return false;
	}

	while (!HasModule(pid, _(L"engine.dll"))) {
		if (WaitForSingleObject(proc, 0) == WAIT_OBJECT_0) {
			Say(_(L"CS:GO closed while loading"));
			return false;
		}
		Sleep(100);
	}

	const SIZE_T bytes = (dll.size() + 1) * sizeof(wchar_t);
	auto arg = VirtualAllocEx(proc, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
	if (!arg || !WriteProcessMemory(proc, arg, dll.c_str(), bytes, nullptr)) {
		Say(_(L"Could not write to CS:GO"));
		return false;
	}

	auto loadLibrary = reinterpret_cast<LPTHREAD_START_ROUTINE>(GetProcAddress(GetModuleHandleA(_("kernel32.dll")), _("LoadLibraryW")));
	HANDLE thread = CreateRemoteThread(proc, nullptr, 0, loadLibrary, arg, 0, nullptr);
	if (!thread) {
		Say(_(L"Could not inject into CS:GO"));
		return false;
	}
	WaitForSingleObject(thread, INFINITE);

	DWORD module = 0;
	GetExitCodeThread(thread, &module);
	CloseHandle(thread);
	if (module == 0) {
		Say(_(L"CS:GO could not load skeet.dll"));
	}
	return module != 0;
}

void Injector::StartGame() {
	ShellExecuteW(nullptr, _(L"open"), _(L"steam://run/730//-insecure/"), nullptr, nullptr, SW_SHOWNORMAL);
}

DWORD WINAPI Injector::Run(LPVOID) {
	for (;;) {
		status = STATUS::IDLE;
		DWORD pid = 0;
		while (!(pid = FindProcess(_(L"csgo.exe")))) {
			Sleep(100);
		}

		Say({});
		HANDLE proc = OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid);
		if (!proc) {
			status = STATUS::FAILED;
			Say(_(L"Run the launcher as administrator"));
			Sleep(5000);
			continue;
		}

		if (HasModule(pid, _(L"skeet.dll"))) {
			status = STATUS::INJECTED;
		} else {
			status = STATUS::INJECTING;
			const std::wstring dll = ExtractDll();
			if (dll.empty()) {
				Say(_(L"Could not unpack skeet.dll"));
			}
			status = !dll.empty() && Inject(proc, pid, dll) ? STATUS::INJECTED : STATUS::FAILED;
		}

		WaitForSingleObject(proc, INFINITE);
		CloseHandle(proc);
	}
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
	if (HWND existing = FindWindowW(Launcher::WINDOW_CLASS, nullptr)) {
		ShowWindow(existing, SW_RESTORE);
		SetForegroundWindow(existing);
		return 0;
	}
	return Launcher::Run();
}
