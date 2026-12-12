#pragma once
#include <Windows.h>
#include <cstring>
#include "skCrypter.h"

namespace GameWindow {
	inline HWND FindCurrentGameWindow() noexcept {
		struct Search_t {
			DWORD pid;
			HWND window;
		};
		Search_t search{ GetCurrentProcessId(), nullptr };

		EnumWindows(
			[](HWND window, LPARAM context) -> BOOL {
				auto* search = reinterpret_cast<Search_t*>(context);
				DWORD pid = 0;
				GetWindowThreadProcessId(window, &pid);
				if (pid != search->pid)
					return TRUE;
				char className[32]{};
				GetClassNameA(window, className, sizeof(className));
				if (std::strcmp(className, _("Valve001")) != 0)
					return TRUE;
				search->window = window;
				return FALSE;
			},
			reinterpret_cast<LPARAM>(&search));
		return search.window;
	}
}
