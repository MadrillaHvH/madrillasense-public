#include "crash_report.hpp"
#include "text_format.hpp"

bool CrashReport::Readable(std::uintptr_t address, std::size_t size) noexcept {
	while (size != 0) {
		MEMORY_BASIC_INFORMATION info{};
		if (VirtualQuery(reinterpret_cast<const void*>(address), &info, sizeof(info)) == 0)
			return false;
		if (info.State != MEM_COMMIT || (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0)
			return false;
		const auto end = reinterpret_cast<std::uintptr_t>(info.BaseAddress) + info.RegionSize;
		if (end - address >= size)
			return true;
		size -= end - address;
		address = end;
	}
	return true;
}

bool CrashReport::Executable(std::uintptr_t address) noexcept {
	MEMORY_BASIC_INFORMATION info{};
	if (VirtualQuery(reinterpret_cast<const void*>(address), &info, sizeof(info)) == 0)
		return false;
	return info.State == MEM_COMMIT && (info.Protect & (PAGE_GUARD | PAGE_NOACCESS)) == 0 &&
		(info.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0;
}

std::wstring CrashReport::FileName(HMODULE module) noexcept {
	wchar_t path[MAX_PATH]{};
	if (GetModuleFileNameW(module, path, MAX_PATH) == 0)
		return _(L"?");
	const wchar_t* name = path;
	for (const wchar_t* p = path; *p != 0; ++p) {
		if (*p == L'\\' || *p == L'/') {
			name = p + 1;
		}
	}
	return name;
}

std::wstring CrashReport::Where(std::uintptr_t address) noexcept {
	MEMORY_BASIC_INFORMATION info{};
	if (VirtualQuery(reinterpret_cast<const void*>(address), &info, sizeof(info)) == 0)
		return _(L"?");
	if (info.State != MEM_COMMIT)
		return _(L"not mapped");
	const auto base = reinterpret_cast<std::uintptr_t>(info.AllocationBase);
	if (info.Type == MEM_IMAGE)
		return TextFormat::Format(_(L"{}+0x{:x}"), FileName(static_cast<HMODULE>(info.AllocationBase)), address - base);
	if (base == CHEAT_IMAGE_BASE)
		return TextFormat::Format(_(L"cheat+0x{:x}"), address - base);
	return TextFormat::Format(_(L"alloc(0x{:x})+0x{:x}"), base, address - base);
}

std::wstring CrashReport::Region(std::uintptr_t address) noexcept {
	MEMORY_BASIC_INFORMATION info{};
	if (VirtualQuery(reinterpret_cast<const void*>(address), &info, sizeof(info)) == 0)
		return _(L"?");
	const wchar_t* type = info.Type == MEM_IMAGE ? _(L"image")
		: info.Type == MEM_MAPPED                ? _(L"mapped")
		: info.Type == MEM_PRIVATE               ? _(L"private")
												 : _(L"-");
	return TextFormat::Format(_(L"alloc 0x{:x}, region 0x{:x} size 0x{:x}, state 0x{:x}, protect 0x{:x} (alloc 0x{:x}), {}"),
		reinterpret_cast<std::uintptr_t>(info.AllocationBase), reinterpret_cast<std::uintptr_t>(info.BaseAddress), info.RegionSize,
		info.State, info.Protect, info.AllocationProtect, type);
}

std::wstring CrashReport::Bytes(std::uintptr_t address, std::size_t size) noexcept {
	if (!Readable(address, size))
		return _(L"(unreadable)");
	std::wstring text;
	for (std::size_t i = 0; i < size; ++i) {
		text += TextFormat::Format(_(L"{:02X} "), reinterpret_cast<const std::uint8_t*>(address)[i]);
	}
	return text;
}

std::wstring CrashReport::Describe(const _EXCEPTION_POINTERS* exception) noexcept {
	if (describing || exception == nullptr)
		return {};
	describing = true;
	std::wstring text;
	try {
		const EXCEPTION_RECORD& record = *exception->ExceptionRecord;
		const CONTEXT& context = *exception->ContextRecord;
		const std::uintptr_t eip = context.Eip;

		if (record.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record.NumberParameters >= 2) {
			const auto kind = record.ExceptionInformation[0];
			text += TextFormat::Format(_(L"{} 0x{:x}\n"),
				kind == 0       ? _(L"read of")
					: kind == 1 ? _(L"write to")
								: _(L"execute at"),
				record.ExceptionInformation[1]);
		}
		text += TextFormat::Format(_(L"eip {}\n  {}\n"), Where(eip), Region(eip));
		text += TextFormat::Format(_(L"  -16: {}\n  eip: {}\n"), Bytes(eip - 16, 16), Bytes(eip, 16));
		text += TextFormat::Format(_(L"eax {:08x} ebx {:08x} ecx {:08x} edx {:08x}\nesi {:08x} edi {:08x} ebp {:08x} esp {:08x}\n"),
			context.Eax, context.Ebx, context.Ecx, context.Edx, context.Esi, context.Edi, context.Ebp, context.Esp);
		text += TextFormat::Format(_(L"skeet.dll 0x{:x}, engine.dll 0x{:x}, thread {}\n"), reinterpret_cast<std::uintptr_t>(&__ImageBase),
			reinterpret_cast<std::uintptr_t>(GetModuleHandleW(_(L"engine.dll"))), GetCurrentThreadId());

		const auto stackTop = static_cast<std::uintptr_t>(__readfsdword(4));
		std::uintptr_t slot = context.Esp & ~std::uintptr_t{ 3 };
		int found = 0;
		text += _(L"stack:\n");
		for (std::size_t i = 0; i < STACK_SCAN_DWORDS && slot + 4 <= stackTop && found < MAX_STACK_ENTRIES; ++i, slot += 4) {
			if (!Readable(slot, 4))
				break;
			const auto value = *reinterpret_cast<const std::uint32_t*>(slot);
			if (value < 0x10000 || !Executable(value))
				continue;
			text += TextFormat::Format(_(L"  esp+{:x}: {}\n"), slot - context.Esp, Where(value));
			++found;
		}
	} catch (...) {
	}
	describing = false;
	return text;
}
