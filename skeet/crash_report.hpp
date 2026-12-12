#pragma once

#include <Windows.h>
#include <string>
#include <intrin.h>
#include <cstddef>
#include <cstdint>
#include <format>
#include "skCrypter.h"

struct _EXCEPTION_POINTERS;
extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace CrashReport {
	std::wstring Describe(const _EXCEPTION_POINTERS* exception) noexcept;

	constexpr std::uintptr_t CHEAT_IMAGE_BASE = 0x43310000u;
	constexpr std::size_t STACK_SCAN_DWORDS = 0x800;
	constexpr int MAX_STACK_ENTRIES = 24;
	inline thread_local bool describing = false;
	bool Readable(std::uintptr_t address, std::size_t size) noexcept;
	bool Executable(std::uintptr_t address) noexcept;
	std::wstring FileName(HMODULE module) noexcept;
	std::wstring Where(std::uintptr_t address) noexcept;
	std::wstring Region(std::uintptr_t address) noexcept;
	std::wstring Bytes(std::uintptr_t address, std::size_t size) noexcept;

}
