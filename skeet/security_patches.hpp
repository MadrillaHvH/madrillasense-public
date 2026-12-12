#pragma once

#include <Windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <string>
#include "pattern_scan.hpp"
#include "skCrypter.h"

namespace SecurityPatches {
	void Apply() noexcept;
	// only after skeet's init thread: call from the first overlay frame
	void ApplyLate() noexcept;

	bool Write(void* at, const void* bytes, std::size_t size) noexcept;
	void Log(const char* name, const char* state);

	template <class F>
	void Patch(const char* name, HMODULE module, const char* sig, const char* patchedSig, F&& patch) {
		if (!module)
			return Log(name, _("module not loaded"));
		if (auto* hit = PatternScan(module, sig))
			return Log(name, patch(hit) ? _("applied") : _("write failed"));
		Log(name, patchedSig && PatternScan(module, patchedSig) ? _("already applied") : _("not found"));
	}

	bool StudioHdr2Bounds(std::uint8_t* match);
	using DispatchFn = bool(__fastcall*)(void*, void*, int, int, int, const void*);
	inline DispatchFn originalDispatch = nullptr;
	inline int blockedItemFound = 0;
	bool __fastcall DispatchUserMessageHook(void* self, void* edx, int type, int flags, int size, const void* data);
	bool HookDispatchUserMessage();
	void StripServerExecute();

}
