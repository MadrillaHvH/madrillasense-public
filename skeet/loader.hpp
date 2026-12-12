#pragma once

#include <Windows.h>
#include <cstdint>
#include <string>
#include "VM/recompilation.h"
#include "Json/json.hpp"

class Value;
enum class ereg;
struct ctx_t;

namespace Loader {
	using HkRecoverFn = int(__fastcall*)(int base, int size);
	inline FILETIME ftime = {};
	inline PCONTEXT saver = nullptr;
	inline HkRecoverFn detourCrcCheck = nullptr;

	bool PatchOverlayCallSlots(std::uint8_t* image, size_t imageSize);
	bool HandleInt3(CONTEXT* ctx, ctx_t* dumpCtx);
	Value FromERegToContext(ereg reg, CONTEXT& ctx);
	LONG __stdcall SkeetExceptionHandler(EXCEPTION_POINTERS* exceptionInfo);
	DWORD WINAPI EntryThread(LPVOID);
	vm_element_t ParseVmElement(const nlohmann::json& json);
	int __fastcall CrcCheck(int base, int size);
	uint32_t ReverseEmulate(eoperation action, int size, uint32_t op1, uint32_t op2);
	uint32_t Fnv1a(const std::wstring& data);
	void SubtractMinutesFromSystemTime(int minutes, FILETIME& ft);

	void Trace(const char* step, int ok = -1);
	DWORD WINAPI Thread(LPVOID param);
}
