#include "pch.h"
#include "loader.hpp"
#include "saver.hpp"
#include <bit>
#include <bcrypt.h>
#include "Binary/pattern.h"
#include "Binary/initializer.h"
#include "Binary/menu_fonts.h"
#include "VM/recompilation.h"
#include "ntstructs.h"
#include "Binary/mem_int3.h"
#include "Binary/menu.h"
#include <thread>
#include "skCrypter.h"
#include "resource.h"
#include "crash_report.hpp"
#include "game_window.hpp"
#include "text_format.hpp"

std::uint8_t* PatternScan(void* module, const char* signature) {
	if (!module || !signature || !*signature)
		return nullptr;

	static auto patternToByte = [](const char* pattern) {
		auto bytes = std::vector<int>{};
		auto start = const_cast<char*>(pattern);
		auto end = const_cast<char*>(pattern) + strlen(pattern);

		for (auto current = start; current < end; ++current) {
			if (*current == '?') {
				++current;
				if (*current == '?') {
					++current;
				}
				bytes.push_back(-1);
			} else {
				bytes.push_back(strtoul(current, &current, 16));
			}
		}
		return bytes;
	};

	auto dosHeader = static_cast<PIMAGE_DOS_HEADER>(module);
	if (dosHeader->e_magic != IMAGE_DOS_SIGNATURE || dosHeader->e_lfanew < 0 || dosHeader->e_lfanew > 0x100000)
		return nullptr;
	auto ntHeaders = reinterpret_cast<PIMAGE_NT_HEADERS>(static_cast<std::uint8_t*>(module) + dosHeader->e_lfanew);
	if (ntHeaders->Signature != IMAGE_NT_SIGNATURE)
		return nullptr;

	auto sizeOfImage = ntHeaders->OptionalHeader.SizeOfImage;
	auto patternBytes = patternToByte(signature);
	auto scanBytes = reinterpret_cast<std::uint8_t*>(module);

	auto s = patternBytes.size();
	auto d = patternBytes.data();
	if (s == 0 || s > sizeOfImage || sizeOfImage > 256 * 1024 * 1024 || ntHeaders->FileHeader.NumberOfSections > 96)
		return nullptr;
	std::uint8_t* result = nullptr;
	auto sections = IMAGE_FIRST_SECTION(ntHeaders);
	for (unsigned int sectionIndex = 0; sectionIndex < ntHeaders->FileHeader.NumberOfSections; ++sectionIndex) {
		const auto& section = sections[sectionIndex];
		if (!(section.Characteristics & IMAGE_SCN_MEM_EXECUTE))
			continue;
		const size_t start = section.VirtualAddress;
		const size_t length = section.Misc.VirtualSize;
		if (start > sizeOfImage || length > sizeOfImage - start || length < s)
			continue;
		for (size_t i = start; i <= start + length - s; ++i) {
			bool found = true;
			for (auto j = 0ul; j < s; ++j) {
				if (scanBytes[i + j] != d[j] && d[j] != -1) {
					found = false;
					break;
				}
			}
			if (found) {
				if (result)
					return nullptr;

				result = &scanBytes[i];
			}
		}
	}
	return result;
}

bool Loader::PatchOverlayCallSlots(std::uint8_t* image, size_t imageSize) {
	struct CallSlot_t {
		size_t offset;
		std::uint8_t oldSlot;
		std::uint8_t newSlot;
	};

	const CallSlot_t calls[] = { { 0x741A7, 0x24, 0x28 }, { 0x741BC, 0x28, 0x2C } };
	if (!image)
		return false;
	for (const auto& call : calls) {
		if (call.offset > imageSize || imageSize - call.offset < 3 || image[call.offset] != 0xFF || image[call.offset + 1] != 0x50 ||
			(image[call.offset + 2] != call.oldSlot && image[call.offset + 2] != call.newSlot)) {
			return false;
		}
	}
	for (const auto& call : calls) {
		image[call.offset + 2] = call.newSlot;
	}
	return true;
}

bool Loader::HandleInt3(CONTEXT* ctx, ctx_t* dumpCtx) {
	auto skeet = Skeet::GetInstance();

	auto offset = static_cast<int32_t>(dumpCtx->offset);
	auto size = static_cast<int32_t>(dumpCtx->size);

	if (offset > 0) {
		ctx->Esp -= size;
	} else if (offset < 0) {
		ctx->Esp += size;
	}

	if ((dumpCtx->current_rip == 0x43493904 || dumpCtx->current_rip == 0x43493908)) {
		if (!Skeet::IsStackRange(dumpCtx->rax) || Skeet::IsImageRange(dumpCtx->rax)) {
			ctx->Eax = dumpCtx->rax;
		}

		if (dumpCtx->current_rip == 0x43493908) {
			std::memcpy(reinterpret_cast<void*>(ctx->Esi), menuBin, sizeof(menuBin));
		}
	} else if (dumpCtx->current_rip == 0x43493900) {
		if (!Skeet::IsStackRange(dumpCtx->rax) || Skeet::IsImageRange(dumpCtx->rax)) {
			ctx->Eax = dumpCtx->rax;
		}
	}

	if (dumpCtx->current_rip == 0x43493900 || dumpCtx->current_rip == 0x434938FC) {
		ctx->Eax = reinterpret_cast<U32>(Skeet::GetInstance()->MenuFonts()) + (dumpCtx->rax - 0x940000);
	}
	if (dumpCtx->rip == 0x43482439) {
		ctx->Ebp = static_cast<U32>(reinterpret_cast<U32>(GetModuleHandleA(_("client.dll"))) + 0xDB61DC);
	}

	ctx->Eip = dumpCtx->rip;

	if (dumpCtx->rbp == 0x6CD10000) {
		ctx->Ebp = reinterpret_cast<U32>(GetModuleHandleA(_("comctl32.dll")));
	}

	if (dumpCtx->rbp == 0x285b0000) {
		ctx->Ebp = reinterpret_cast<U32>(GetModuleHandleA(_("client.dll")));
	}

	return true;
}

Value Loader::FromERegToContext(ereg reg, CONTEXT& ctx) {
	switch (reg) {
	case ereg::eax:
		return Value(&ctx.Eax, 4);
	case ereg::ebx:
		return Value(&ctx.Ebx, 4);
	case ereg::ecx:
		return Value(&ctx.Ecx, 4);
	case ereg::edx:
		return Value(&ctx.Edx, 4);
	case ereg::esi:
		return Value(&ctx.Esi, 4);
	case ereg::edi:
		return Value(&ctx.Edi, 4);
	case ereg::ebp:
		return Value(&ctx.Ebp, 4);
	case ereg::esp:
		return Value(&ctx.Esp, 4);
	}
	__debugbreak();
	return Value(&ctx.Eax, 4);
}

Value Operand::get(CONTEXT& ctx) {
	switch (type) {
	case etype::reg:
		return Loader::FromERegToContext(reg, ctx);
	case etype::imm:
		return Value(&this->imm, 4);
	case etype::mem:
		return Value(reinterpret_cast<void*>(this->imm), 4);
	}
	__debugbreak();
	return Value(&this->imm, 4);
}

void Handler::handle(CONTEXT& ctx) {
	if (ctx.Eip == 0x43495251) {
		std::memcpy(reinterpret_cast<void*>(ctx.Eax), initialization_info, sizeof(initialization_info));
	}

	switch (this->mnem) {
	case emnemonic::mov: {
		auto op1 = this->operands[0].get(ctx);
		auto op2 = this->operands[1].get(ctx);

		op1.setValue(op2.value());
		break;
	}
	case emnemonic::push: {
		auto op1 = this->operands[0].get(ctx);

		ctx.Esp -= 4;
		*reinterpret_cast<uint32_t*>(ctx.Esp) = op1.value();
		break;
	}
	case emnemonic::call: {
		auto op1 = this->operands[0].get(ctx);

		ctx.Esp -= 4;
		*reinterpret_cast<uint32_t*>(ctx.Esp) = this->addr + this->len;
		ctx.Eip = op1.value();
		return;
	}
	}
	ctx.Eip += this->len;
}

LONG __stdcall Loader::SkeetExceptionHandler(EXCEPTION_POINTERS* exceptionInfo) {
	auto exceptionCtx = exceptionInfo->ContextRecord;
	static int i = 0;
	if (exceptionCtx->Eip == 0x434938FF) {
		i++;
		if (i == 314) {
			Loader::saver = new CONTEXT;
			memcpy(Loader::saver, exceptionCtx, sizeof(CONTEXT));
			exceptionCtx->Eip = reinterpret_cast<DWORD>(Saver::LoadStub);
			return EXCEPTION_CONTINUE_EXECUTION;
		} else if (i == 315) {
			memcpy(exceptionCtx, Loader::saver, sizeof(CONTEXT));
			delete Loader::saver;
		};
	};

	if (exceptionInfo->ExceptionRecord->ExceptionCode != EXCEPTION_BREAKPOINT) {
		if (exceptionInfo->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION) {
			if (exceptionCtx->Eip >= Skeet::GetInstance()->Base() &&
				exceptionCtx->Eip < Skeet::GetInstance()->Base() + Skeet::GetInstance()->Size()) {
				std::wstring msg =
					TextFormat::Format(_(L"access violation at 0x{:x}\nPress CTRL + C and send to the topic"), exceptionCtx->Eip);
				msg += _(L"\n\n") + CrashReport::Describe(exceptionInfo);
				MessageBoxW(0, msg.c_str(), _(L"error"), MB_ICONWARNING);
			}
		}
		return EXCEPTION_CONTINUE_SEARCH;
	}

	static size_t c = 0;
	ctx_t* ctx = c < contexts.size() ? &contexts[c] : nullptr;
	if (exceptionCtx->Eip >= Skeet::GetInstance()->Base() &&
		exceptionCtx->Eip < Skeet::GetInstance()->Base() + Skeet::GetInstance()->Size()) {
		auto it = std::find_if(handlers.begin(), handlers.end(), [&](const Handler& other) {
			return exceptionCtx->Eip >= other.addr && exceptionCtx->Eip < other.addr + other.len;
		});

		if (it == handlers.end()) {
			if (!ctx || !(exceptionCtx->Eip >= ctx->current_rip - 5 && exceptionCtx->Eip < ctx->current_rip + 5)) {
				auto it = std::find_if(contexts.begin() + (std::min)(c, contexts.size()), contexts.end(), [&](const ctx_t& ctx) {
					return exceptionCtx->Eip >= ctx.current_rip - 1 && exceptionCtx->Eip < ctx.current_rip + 1;
				});

				if (it == contexts.end()) {

					auto it = std::find_if(removedHandlers.begin(), removedHandlers.end(), [&](const removed_handler_t& other) {
						return other.vip == exceptionCtx->Ebp;
					});

					if (it == removedHandlers.end())
						return EXCEPTION_CONTINUE_SEARCH;

					exceptionCtx->Edi -= 4;
					*reinterpret_cast<uint32_t*>(exceptionCtx->Edi) = it->value;
					exceptionCtx->Ebx = it->key;
					exceptionCtx->Ebp += 8;
					exceptionCtx->Esi = it->next_handler;
					exceptionCtx->Eip = it->next_handler;
					return EXCEPTION_CONTINUE_EXECUTION;
				}

				ctx = &*it;
				c = it - contexts.begin();
			}

			c++;

			if (!Loader::HandleInt3(exceptionCtx, ctx)) {
				MessageBoxA(0, _("undefined behaviour"), _("error"), 2);
				return EXCEPTION_CONTINUE_SEARCH;
			}
		} else {
			it->handle(*exceptionCtx);
		}

		return EXCEPTION_CONTINUE_EXECUTION;
	}
	return EXCEPTION_CONTINUE_SEARCH;
}

DWORD WINAPI Loader::EntryThread(LPVOID) {
	return 0;
}

vm_element_t Loader::ParseVmElement(const nlohmann::json& json) {
	static std::map<std::string, eoperation> opCorrespondence = { { _("ROL"), eoperation::ROL }, { _("DEC"), eoperation::DEC },
		{ _("NOT"), eoperation::NOT }, { _("BSWAP"), eoperation::BSWAP }, { _("ADD"), eoperation::ADD }, { _("XOR"), eoperation::XOR },
		{ _("ROR"), eoperation::ROR }, { _("INC"), eoperation::INC }, { _("NEG"), eoperation::NEG }, { _("SUB"), eoperation::SUB } };
	vm_element_t element = {};

	element.addr = json[_("address")].get<uint32_t>();
	element.encryption_key = json[_("key")].get<uint32_t>();

	for (const nlohmann::json& operation : json[_("operations")]) {
		vm_operation_t vmOp = {};

		vmOp.addr = std::stoull(operation[0].get<std::string>());

		vmOp.operation = opCorrespondence[operation[1]];

		vmOp.value = std::stoul(operation[2].get<std::string>());

		element.operations.push_back(vmOp);
	}

	element.size = json[_("size")];
	element.value = json[_("value")];
	element.vip = json[_("vip")];

	return element;
}

Skeet::Skeet(HMODULE base) : base(0x43310000), page(nullptr), stack(nullptr) {
	if (singleton)
		return;

	singleton = this;

	HRSRC hRes = FindResource(base, MAKEINTRESOURCE(IDR_BINARY1), _(L"BINARY"));

	HGLOBAL hResData = LoadResource(base, hRes);

	LPVOID pData = LockResource(hResData);
	DWORD size = SizeofResource(base, hRes);

	size = size;

	skeetBin = new char[size];

	std::memcpy(skeetBin, pData, size);

	hRes = FindResource(base, MAKEINTRESOURCE(IDR_EXPORTS1), _(L"EXPORTS"));

	hResData = LoadResource(base, hRes);

	pData = LockResource(hResData);
	size = SizeofResource(base, hRes);

	std::string strFileExports(static_cast<char*>(pData), size);

	nlohmann::json jsExports = nlohmann::json::parse(strFileExports);

	for (const auto& [addr, value] : jsExports.items()) {
		import_t importEntry;
		importEntry.old_addr = static_cast<uint32_t>(std::stoul(addr));
		for (const auto& [lib, api] : value.items()) {
			importEntry.lib = lib;
			importEntry.name = api;
		}
		exports[importEntry.old_addr] = importEntry;
	}

	hRes = FindResource(base, MAKEINTRESOURCE(IDR_BYTECODE1), _(L"BYTECODE"));

	hResData = LoadResource(base, hRes);

	pData = LockResource(hResData);
	size = SizeofResource(base, hRes);

	std::string strFileBytecode(static_cast<char*>(pData), size);

	nlohmann::json jsBytecode = nlohmann::json::parse(strFileBytecode);

	for (const auto& unit : jsBytecode) {
		if (unit[_("main")].empty())
			continue;

		std::vector<vm_element_t> infoHandlers;

		infoHandlers.push_back(Loader::ParseVmElement(unit[_("main")]));

		if (unit.contains(_("others"))) {
			for (const nlohmann::json& other : unit[_("others")]) {
				infoHandlers.push_back(Loader::ParseVmElement(other));
			}
		}

		handlers.push_back(infoHandlers);
	}

	skeetFonts = VirtualAlloc(0, sizeof(menu_fonts), MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
	std::memcpy(skeetFonts, menu_fonts, sizeof(menu_fonts));
}

bool Skeet::Map() {
	page = reinterpret_cast<void*>(base);
	size = 0x2fc000;
	MEMORY_BASIC_INFORMATION mbi{};
	if (!VirtualQuery(page, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT || mbi.RegionSize < size ||
		!(mbi.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE)))
		return false;

	memcpy(page, skeetBin, size);
	return true;
}

bool Skeet::FixImports() {
	for (auto& import : imports) {
		auto oldAddr = 0;

		switch (*reinterpret_cast<uint8_t*>(import.rip)) {
		case 0xe8:
		case 0xe9: {
			oldAddr = *reinterpret_cast<U32*>(import.rip + 1) + import.rip + 5;
			break;
		}
		default: {
			oldAddr = *reinterpret_cast<U32*>(import.rip + 1);
			break;
		}
		}

		auto& exportEntry = exports[oldAddr];

		auto importAddr = reinterpret_cast<U32>(GetProcAddress(LoadLibraryA(exportEntry.lib.c_str()), exportEntry.name.c_str()));

		if (!importAddr)
			return false;

		switch (*reinterpret_cast<uint8_t*>(import.rip)) {
		case 0xe8:
		case 0xe9: {
			*reinterpret_cast<U32*>(import.rip + 1) = importAddr - import.rip - 5;
			break;
		}
		default: {
			*reinterpret_cast<U32*>(import.rip + 1) = importAddr;
			break;
		}
		}
	}
	return true;
}

int __fastcall Loader::CrcCheck(int base, int size) {

	if (base == 0x4331E000 && size == 0x105B12)
		return 0x20547A5B ^ 0x92CA5DF1;

	return Loader::detourCrcCheck(base, size);
}

bool Skeet::Extra() {

	if (*reinterpret_cast<uint32_t*>(0x4346D4CC) == 0) {
		*reinterpret_cast<uint32_t*>(0x4346D4CC) = 0xC0BA92C9;
	}

	AddVectoredExceptionHandler(0, Loader::SkeetExceptionHandler);
	memcpy(reinterpret_cast<void*>(0x43490c82), _("\xC7\x02\x00\x00\x00\x00\xC3"), sizeof(_("\xC7\x02\x00\x00\x00\x00\xC3")) - 1);

	*reinterpret_cast<uint8_t*>(0x43466D7C) = 0xeb;
	*reinterpret_cast<uint8_t*>(0x4348B4FC) = 0xeb;

	auto hWnd = GameWindow::FindCurrentGameWindow();
	if (!hWnd)
		return false;
	*reinterpret_cast<uint32_t*>(0x433A068A) = reinterpret_cast<uint32_t>(hWnd);
	*reinterpret_cast<uint32_t*>(0x4341F644) = reinterpret_cast<uint32_t>(hWnd);
	*reinterpret_cast<uint32_t*>(0x4341F7C0) = reinterpret_cast<uint32_t>(hWnd);

	memset(reinterpret_cast<void*>(0x4350F0C7), 0x90, 5);

	*reinterpret_cast<uint32_t*>(0x43467F64) = (reinterpret_cast<U32>(GetModuleHandleA(_("shaderapidx9.dll"))) + 0xA62C0);

	*reinterpret_cast<uint32_t*>(0x4346837C) =
		static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("engine.dll"))) + 0x2BDC20);
	*reinterpret_cast<uint32_t*>(0x43467570) =
		static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("engine.dll"))) + 0x2BD020);
	*reinterpret_cast<uint32_t*>(0x43468234) =
		static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("studiorender.dll"))) + 0x57DF0);
	*reinterpret_cast<uint32_t*>(0x43468C98) =
		static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("studiorender.dll"))) + 0x44E2EC);

	*reinterpret_cast<uint32_t*>(0x434670AC) = static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("matchmaking.dll"))));
	*reinterpret_cast<uint32_t*>(0x434670E4) = static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("server.dll"))));
	*reinterpret_cast<uint32_t*>(0x4346762C) =
		static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("panoramauiclient.dll"))));
	*reinterpret_cast<uint32_t*>(0x43467AFC) = static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("vguimatsurface.dll"))));
	*reinterpret_cast<uint32_t*>(0x43467B74) =
		static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("filesystem_stdio.dll"))));
	*reinterpret_cast<uint32_t*>(0x43467DAC) = static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("inputsystem.dll"))));
	*reinterpret_cast<uint32_t*>(0x4346889C) = static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("vgui2.dll"))));
	*reinterpret_cast<uint32_t*>(0x43468A7C) = static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("vstdlib.dll"))));
	*reinterpret_cast<uint32_t*>(0x43468B74) = static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("vphysics.dll"))));
	*reinterpret_cast<uint32_t*>(0x43468D08) =
		static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("gameoverlayrenderer.dll"))));
	*reinterpret_cast<uint32_t*>(0x43468D20) = static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("engine.dll"))));
	*reinterpret_cast<uint32_t*>(0x43468D40) = static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("soundsystem.dll"))));
	*reinterpret_cast<uint32_t*>(0x43468D98) = static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("datacache.dll"))));
	*reinterpret_cast<uint32_t*>(0x43469234) = static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("panorama.dll"))));
	*reinterpret_cast<uint32_t*>(0x4346A55C) = static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))));
	*reinterpret_cast<uint32_t*>(0x4346A600) = static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("materialsystem.dll"))));
	*reinterpret_cast<uint32_t*>(0x4346A604) = static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("shaderapidx9.dll"))));
	*reinterpret_cast<uint32_t*>(0x4346A650) = static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("studiorender.dll"))));

	*reinterpret_cast<uint32_t*>(0x434693F0) =
		static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x43E9E0);
	*reinterpret_cast<uint32_t*>(0x43467F0C) =
		static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x443481);

	*reinterpret_cast<uint32_t*>(0x43468E44) =
		**reinterpret_cast<uint32_t**>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("engine.dll"))) + 0x23790);
	*reinterpret_cast<uint32_t*>(0x4346D4D0) =
		static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("engine.dll"))) + 0xB7550);

	*reinterpret_cast<uint32_t*>(0x4346D4C8) =
		static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("materialsystem.dll"))) + 0xBBF4);
	*reinterpret_cast<uint32_t*>(0x4346D4C4) =
		static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("engine.dll"))) + 0x1A3656);
	*reinterpret_cast<uint32_t*>(0x4346D4C0) =
		static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("engine.dll"))) + 0x59E9CC);

	*reinterpret_cast<uint32_t*>(0x434689A0) =
		static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x2F10D3);
	*reinterpret_cast<uint32_t*>(0x4346A454) =
		static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("engine.dll"))) + 0xD99C0);
	*reinterpret_cast<uint32_t*>(0x434674E0) =
		static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x4123AC);
	*reinterpret_cast<uint32_t*>(0x43468518) =
		static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x52EFAC);
	*reinterpret_cast<uint32_t*>(0x434688C4) =
		static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x4413A0);

	*reinterpret_cast<uint32_t*>(0x4346D668) =
		static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("engine.dll"))) + 0x00228908);
	*reinterpret_cast<uint32_t*>(0x4346D66C) =
		static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("engine.dll"))) + 0x000F03FD);
	*reinterpret_cast<uint32_t*>(0x43468B9C) =
		static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x00712740);

	*reinterpret_cast<uint32_t*>(0x4346A31C) =
		static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("localize.dll"))) + 0x00038A70);

	*reinterpret_cast<uint32_t*>(0x43468B2C) =
		static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("engine.dll"))) + 0x52C810);
	*reinterpret_cast<uint32_t*>(0x43467288) =
		static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("engine.dll"))) + 0x22F08F);
	*reinterpret_cast<uint32_t*>(0x4346728C) =
		static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x9A2CF0);
	*reinterpret_cast<uint32_t*>(0x4346D540) =
		static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x3DC9B0);
	*reinterpret_cast<uint32_t*>(0x43476A40) =
		static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("engine.dll"))) + 0x52B270);
	*reinterpret_cast<uint32_t*>(0x434671B4) =
		static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("engine.dll"))) + 0x52B248);
	*reinterpret_cast<uint32_t*>(0x434678C4) =
		static_cast<uint32_t>(reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x2C8F50);
	*reinterpret_cast<uint32_t*>(0x43467C04) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x5344CE0);
	*reinterpret_cast<uint32_t*>(0x43467040) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x70ADB0);
	*reinterpret_cast<uint32_t*>(0x43468994) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x523BC98);

	*reinterpret_cast<uint32_t*>(0x4346D67C) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("panorama.dll"))) + 0x9E220);
	*reinterpret_cast<uint32_t*>(0x4346D680) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("panorama.dll"))) + 0x9A320);
	*reinterpret_cast<uint32_t*>(0x4346D684) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("panorama.dll"))) + 0xA1B80);
	*reinterpret_cast<uint32_t*>(0x4346D688) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("panorama.dll"))) + 0xA3C80);
	*reinterpret_cast<uint32_t*>(0x4346D68C) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("panorama.dll"))) + 0xAB6F0);

	*reinterpret_cast<uint32_t*>(0x43468D0C) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0xDF14C0);
	*reinterpret_cast<uint32_t*>(0x43467A70) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0xDF14D4);
	*reinterpret_cast<uint32_t*>(0x43468D50) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x5334E08);

	*reinterpret_cast<uint32_t*>(0x4346D560) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("engine.dll"))) + 0x8E55C);
	*reinterpret_cast<uint32_t*>(0x4346D55C) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("engine.dll"))) + 0x22BE36);

	*reinterpret_cast<uint32_t*>(0x4346A374) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x2D3A40);
	*reinterpret_cast<uint32_t*>(0x4346D65C) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x346AC0);
	*reinterpret_cast<uint32_t*>(0x4346D660) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x344610);
	*reinterpret_cast<uint32_t*>(0x4346A624) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x52632C8);
	*reinterpret_cast<uint32_t*>(0x4346A364) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x1D94A0);
	*reinterpret_cast<uint32_t*>(0x434679AC) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x9A6740);
	*reinterpret_cast<uint32_t*>(0x4346A38C) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x1D2CA0);
	*reinterpret_cast<uint32_t*>(0x434683D0) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0xDACC0F);
	*reinterpret_cast<uint32_t*>(0x43468F80) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x432E20);
	*reinterpret_cast<uint32_t*>(0x434688C8) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x1EA950);
	*reinterpret_cast<uint32_t*>(0x4346A6B0) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x1D1BA0);
	*reinterpret_cast<uint32_t*>(0x43468C10) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x1AEC40);
	*reinterpret_cast<uint32_t*>(0x43467C58) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x5334DA4);
	*reinterpret_cast<uint32_t*>(0x43467E44) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x1EA790);
	*reinterpret_cast<uint32_t*>(0x4346A598) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x442740);
	*reinterpret_cast<uint32_t*>(0x43467C48) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x307260);
	*reinterpret_cast<uint32_t*>(0x43468F30) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x320BD0);
	*reinterpret_cast<uint32_t*>(0x434691DC) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x9A2C40);
	*reinterpret_cast<uint32_t*>(0x4346830C) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0xDF7FC0);
	*reinterpret_cast<uint32_t*>(0x4346A3A4) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x5334764);
	*reinterpret_cast<uint32_t*>(0x4346A4F8) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x19D140);
	*reinterpret_cast<uint32_t*>(0x434678C8) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x1D9440);
	*reinterpret_cast<uint32_t*>(0x4346832C) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x1B1AC0);
	*reinterpret_cast<uint32_t*>(0x43467CF0) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x7DE760);
	*reinterpret_cast<uint32_t*>(0x43467B54) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x526388C);
	*reinterpret_cast<uint32_t*>(0x43468C3C) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x7DEB00);

	*reinterpret_cast<uint32_t*>(0x43467000) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x32C0A59);
	*reinterpret_cast<uint32_t*>(0x434693B0) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x292CA6C);
	*reinterpret_cast<uint32_t*>(0x4346A770) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x4F741CB);
	*reinterpret_cast<uint32_t*>(0x43469198) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x1F4E28D);
	*reinterpret_cast<uint32_t*>(0x43469060) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x5332374);
	*reinterpret_cast<uint32_t*>(0x4346D628) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("panorama.dll"))) + 0x3DFE0);
	*reinterpret_cast<uint32_t*>(0x4346D62C) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("panorama.dll"))) + 0x3E020);
	*reinterpret_cast<uint32_t*>(0x4346D658) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x52448F8);
	*reinterpret_cast<uint32_t*>(0x4346A5DC) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x3E2E673);
	*reinterpret_cast<uint32_t*>(0x4346A7CC) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("engine.dll"))) + 0x20CE50);
	*reinterpret_cast<uint32_t*>(0x43468FF0) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x3231380);
	*reinterpret_cast<uint32_t*>(0x434679EC) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0xE10580);
	*reinterpret_cast<uint32_t*>(0x4346D664) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x525E110);
	*reinterpret_cast<uint32_t*>(0x43468250) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x5334848);
	*reinterpret_cast<uint32_t*>(0x4346A64C) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("engine.dll"))) + 0xD9A18);
	*reinterpret_cast<uint32_t*>(0x43468390) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x12170B3);
	*reinterpret_cast<uint32_t*>(0x43467550) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("engine.dll"))) + 0x8DAB0);
	*reinterpret_cast<uint32_t*>(0x43468C94) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x52BF6D8);
	*reinterpret_cast<uint32_t*>(0x434688A4) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x215080);
	*reinterpret_cast<uint32_t*>(0x434692F4) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x430D0E);
	*reinterpret_cast<uint32_t*>(0x4346D64C) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x4364D0);
	*reinterpret_cast<uint32_t*>(0x434688C0) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x525D440);
	*reinterpret_cast<uint32_t*>(0x43467DDC) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x43C750);
	*reinterpret_cast<uint32_t*>(0x43468308) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("engine.dll"))) + 0x2A5982);

	*reinterpret_cast<uint32_t*>(0x4346A884) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x2A78A0);
	*reinterpret_cast<uint32_t*>(0x43468E88) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x2A77E0);
	*reinterpret_cast<uint32_t*>(0x4346A7F0) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x28CC90);
	*reinterpret_cast<uint32_t*>(0x4346A724) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("engine.dll"))) + 0x1791916);
	*reinterpret_cast<uint32_t*>(0x43472B64) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("engine.dll"))) + 0x2AC6E69);
	*reinterpret_cast<uint32_t*>(0x4346EF18) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("engine.dll"))) + 0x2AC6E69);
	*reinterpret_cast<uint32_t*>(0x4346D558) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("engine.dll"))) + 0x38FDCC8);
	*reinterpret_cast<uint32_t*>(0x4346756C) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x5B1E2E);
	*reinterpret_cast<uint32_t*>(0x43468FA4) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x5334C84);
	*reinterpret_cast<uint32_t*>(0x43468320) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x1E69D0);

	*reinterpret_cast<uint32_t*>(0x43467EF4) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0xE047DC);

	*reinterpret_cast<uint32_t*>(0x434670C4) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x525EBC4);

	*reinterpret_cast<uint32_t*>(0x43468CA4) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x7DE8A0);
	*reinterpret_cast<uint32_t*>(0x43469348) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x36CAC0);
	*reinterpret_cast<uint32_t*>(0x434679C0) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x525CAA0);
	*reinterpret_cast<uint32_t*>(0x43468DC0) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x19D600);
	*reinterpret_cast<uint32_t*>(0x43469370) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("engine.dll"))) + 0x159296);
	*reinterpret_cast<uint32_t*>(0x4346A82C) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x3D1820);
	*reinterpret_cast<uint32_t*>(0x43469304) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x535E4CC);
	*reinterpret_cast<uint32_t*>(0x4346746C) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("engine.dll"))) + 0x1C5D7D3);
	*reinterpret_cast<uint32_t*>(0x43468D6C) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("engine.dll"))) + 0x8CD5F0);
	*reinterpret_cast<uint32_t*>(0x4346A7E4) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x5344B38);
	*reinterpret_cast<uint32_t*>(0x4346D644) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0x1E8100);

	*reinterpret_cast<uint32_t*>(0x4346A898) = (reinterpret_cast<uint32_t>(GetModuleHandleA(_("client.dll"))) + 0xDF98A0);
	HMODULE overlay = GetModuleHandleA(_("gameoverlayrenderer.dll"));
	auto overlayReturn = PatternScan(overlay, _("3D ? ? ? ? 73 ? 68 ? ? ? ? E8 ? ? ? ? 8B 0D ? ? ? ? 83 C4 ? ? ? 6A ? FF 50 ? 3B 5F"));
	if (!overlayReturn) {
		overlayReturn =
			PatternScan(overlay, _("3D ? ? ? ? 73 1A 68 ? ? ? ? E8 ? ? ? ? 8B 0D ? ? ? ? 83 C4 04 8B 01 6A 00 FF 50 14 3B ?? 3C"));
	}
	auto overlayReference = PatternScan(overlay, _("89 3D ? ? ? ? F3 0F 10 87"));
	if (!overlayReference) {
		overlayReference = PatternScan(overlay, _("89 1D ? ? ? ? F3 0F 10 83"));
	}
	if (!overlayReturn || !overlayReference)
		return false;

	uint32_t overlayGlobal = 0;
	memcpy(&overlayGlobal, overlayReference + 2, sizeof(overlayGlobal));
	auto overlayHeaders =
		reinterpret_cast<PIMAGE_NT_HEADERS>(reinterpret_cast<uint8_t*>(overlay) + (reinterpret_cast<PIMAGE_DOS_HEADER>(overlay))->e_lfanew);
	const uintptr_t overlayBase = reinterpret_cast<uintptr_t>(overlay);
	const size_t overlaySize = overlayHeaders->OptionalHeader.SizeOfImage;
	if (overlaySize < sizeof(overlayGlobal) || overlayGlobal < overlayBase ||
		static_cast<uintptr_t>(overlayGlobal) - overlayBase > overlaySize - sizeof(overlayGlobal))
		return false;

	if (!Loader::PatchOverlayCallSlots(reinterpret_cast<std::uint8_t*>(static_cast<uintptr_t>(base)), size))
		return false;
	*reinterpret_cast<uint32_t*>(0x43468D94) = reinterpret_cast<uint32_t>(overlayReturn);
	*reinterpret_cast<uint32_t*>(0x43468350) = overlayGlobal;

	Recompile();
	return true;
}

bool Skeet::Entry() {
	DWORD tid = 0;
	constexpr SIZE_T STACK_RESERVE = 0x100000;
	auto hThread =
		CreateThread(nullptr, STACK_RESERVE, Loader::EntryThread, nullptr, CREATE_SUSPENDED | STACK_SIZE_PARAM_IS_A_RESERVATION, &tid);

	if (!hThread)
		return false;

	CONTEXT ctx = {};
	ctx.ContextFlags = CONTEXT_FULL;
	if (!GetThreadContext(hThread, &ctx)) {
		ResumeThread(hThread);
		CloseHandle(hThread);
		return false;
	}
	const CONTEXT originalContext = ctx;
	MEMORY_BASIC_INFORMATION stackRegion{};
	if (ctx.Esp > UINT32_MAX - 0x10 ||
		!VirtualQuery(reinterpret_cast<void*>(static_cast<uintptr_t>(ctx.Esp)), &stackRegion, sizeof(stackRegion)) ||
		stackRegion.State != MEM_COMMIT ||
		!(stackRegion.Protect & (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) ||
		static_cast<uintptr_t>(ctx.Esp) + 0x10 > reinterpret_cast<uintptr_t>(stackRegion.BaseAddress) + stackRegion.RegionSize ||
		(stackRegion.Protect & (PAGE_GUARD | PAGE_NOACCESS))) {
		ResumeThread(hThread);
		CloseHandle(hThread);
		return false;
	}
	stack = stackRegion.AllocationBase;
	ctx.Eip = 0x43481e2c;
	ctx.Esi = 0x43481e2c;
	ctx.Edi = 0x43481e2c;

	typedef struct _LSA_UNICODE_STRING {
		USHORT Length;
		USHORT MaximumLength;
		PWSTR Buffer;
	} UNICODESTRING, *PUNICODESTRING;

	typedef struct _OBJECT_ATTRIBUTES {
		ULONG Length;
		HANDLE RootDirectory;
		PUNICODESTRING ObjectName;
		ULONG Attributes;
		PVOID SecurityDescriptor;
		PVOID SecurityQualityOfService;
	} OBJECTATTRIBUTES, *POBJECTATTRIBUTES;

	using MyNtCreateSection =
		NTSTATUS(NTAPI*)(OUT PHANDLE sectionHandle, IN ULONG desiredAccess, IN POBJECTATTRIBUTES objectAttributes OPTIONAL,
			IN PLARGE_INTEGER maximumSize OPTIONAL, IN ULONG pageAttributess, IN ULONG sectionAttributes, IN HANDLE fileHandle OPTIONAL);

	MyNtCreateSection fNtCreateSection =
		reinterpret_cast<MyNtCreateSection>(GetProcAddress(GetModuleHandleA(_("ntdll.dll")), _("NtCreateSection")));

	LARGE_INTEGER sectionSize{};
	sectionSize.QuadPart = 0x00100000;
	HANDLE sectionHandle = NULL;
	if (!fNtCreateSection ||
		fNtCreateSection(&sectionHandle, SECTION_MAP_READ | SECTION_MAP_WRITE | SECTION_MAP_EXECUTE, nullptr, &sectionSize,
			PAGE_EXECUTE_READWRITE, SEC_COMMIT, nullptr) < 0 ||
		!sectionHandle) {
		if (sectionHandle) {
			CloseHandle(sectionHandle);
		}
		ResumeThread(hThread);
		CloseHandle(hThread);
		stack = nullptr;
		return false;
	}
	auto sectionArgument = reinterpret_cast<uint32_t*>(static_cast<uintptr_t>(ctx.Esp + 0xC));
	const uint32_t originalArgument = *sectionArgument;
	*sectionArgument = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(sectionHandle));
	if (!SetThreadContext(hThread, &ctx)) {
		*sectionArgument = originalArgument;
		CloseHandle(sectionHandle);
		if (SetThreadContext(hThread, &originalContext)) {
			ResumeThread(hThread);
		}
		CloseHandle(hThread);
		stack = nullptr;
		return false;
	}

	if (ResumeThread(hThread) == static_cast<DWORD>(-1)) {
		*sectionArgument = originalArgument;
		CloseHandle(sectionHandle);
		if (SetThreadContext(hThread, &originalContext)) {
			ResumeThread(hThread);
		}
		CloseHandle(hThread);
		stack = nullptr;
		return false;
	}

	CloseHandle(hThread);
	return true;
}

uint32_t Loader::ReverseEmulate(eoperation action, int size, uint32_t op1, uint32_t op2) {
	switch (action) {
	case eoperation::ROL: {
		switch (size) {
		case 1:
			return std::rotr<uint8_t>(op1, op2);
		case 2:
			return std::rotr<uint16_t>(op1, op2);
		case 4:
			return std::rotr<uint32_t>(op1, op2);
		}
	}
	case eoperation::ROR: {

		switch (size) {
		case 1:
			return std::rotl<uint8_t>(op1, op2);
		case 2:
			return std::rotl<uint16_t>(op1, op2);
		case 4:
			return std::rotl<uint32_t>(op1, op2);
		}
	}
	case eoperation::BSWAP: {

		switch (size) {
		case 1:
			return std::byteswap<uint8_t>(op1);
		case 2:
			return std::byteswap<uint16_t>(op1);
		case 4:
			return std::byteswap<uint32_t>(op1);
		}
	}
	case eoperation::INC: {
		return op1 - 1;
	}
	case eoperation::DEC: {
		return op1 + 1;
	}
	case eoperation::SUB: {

		switch (size) {
		case 1:
			return static_cast<uint8_t>(op1 + op2);
		case 2:
			return static_cast<uint16_t>(op1 + op2);
		case 4:
			return static_cast<uint32_t>(op1 + op2);
		}
	}
	case eoperation::ADD: {

		switch (size) {
		case 1:
			return static_cast<uint8_t>(op1 - op2);
		case 2:
			return static_cast<uint16_t>(op1 - op2);
		case 4:
			return static_cast<uint32_t>(op1 - op2);
		}
	}
	case eoperation::NOT: {
		switch (size) {
		case 1:
			return static_cast<uint8_t>(~op1);
		case 2:
			return static_cast<uint16_t>(~op1);
		case 4:
			return static_cast<uint32_t>(~op1);
		}
	}
	case eoperation::XOR: {

		switch (size) {
		case 1:
			return static_cast<uint8_t>(op1 ^ op2);
		case 2:
			return static_cast<uint16_t>(op1 ^ op2);
		case 4:
			return static_cast<uint32_t>(op1 ^ op2);
		}
	}
	case eoperation::NEG: {

		switch (size) {
		case 1:
			return static_cast<uint8_t>(0 - op1);
		case 2:
			return static_cast<uint16_t>(0 - op1);
		case 4:
			return static_cast<uint32_t>(0 - op1);
		}
	}
	}
}

uint32_t Loader::Fnv1a(const std::wstring& data) {
	const uint32_t fnvPrime = 0x1000193;
	const uint32_t offsetBasis = 0x811C9DC5;
	uint32_t hash = offsetBasis;

	for (wchar_t c : data) {
		hash ^= c;
		hash *= fnvPrime;
	}

	return hash;
}

void Loader::SubtractMinutesFromSystemTime(int minutes, FILETIME& ft) {
	ULARGE_INTEGER li;
	li.LowPart = ft.dwLowDateTime;
	li.HighPart = ft.dwHighDateTime;

	const ULONGLONG intervalsPerMinute = 60 * 10000000ULL;

	li.QuadPart += (minutes * intervalsPerMinute);

	ft.dwLowDateTime = li.LowPart;
	ft.dwHighDateTime = li.HighPart;
}

void Skeet::Recompile() {
	std::map<uint32_t, uint32_t> patches;

	patches[0x000000004349D3E2] = reinterpret_cast<U32>(GetModuleHandleA(_("ntdll.dll")));

	GetSystemTimeAsFileTime(&Loader::ftime);
	Loader::SubtractMinutesFromSystemTime(10, Loader::ftime);
	auto arg1 = Loader::ftime.dwLowDateTime - 0x0D53E8000;
	auto arg2 = Loader::ftime.dwHighDateTime - 0x19DB1DE;
	auto timeCheck = (reinterpret_cast<int(__stdcall*)(int arg1, int arg2, int arg3, int arg4)>(0x433AE31E))(arg1, arg2, 0x989680, 0);
	patches[0x000000004353C3D1] = timeCheck;

	auto crcHash = (reinterpret_cast<int(__fastcall*)(int base, int size)>(0x4333D6A2))(0x4331E000, 0x105B12);
	patches[0x00000000434C6B29] = crcHash ^ 0x92CA5DF1;

	patches[0x00000000434EB360] = GetCurrentProcessId();

	patches[0x00000000435507ED] = timeCheck;

	PPEB peb = reinterpret_cast<PPEB>(__readfsdword(0x30));

	auto ldrEntry = peb->Ldr;

	PLDR_DATA_TABLE_ENTRY entry = reinterpret_cast<PLDR_DATA_TABLE_ENTRY>(ldrEntry->InLoadOrderModuleList->Flink);

	auto val = *reinterpret_cast<uint32_t*>(reinterpret_cast<uint32_t>(entry) + 0x88) - 0xD53E8000;
	auto val2 = *reinterpret_cast<uint32_t*>(reinterpret_cast<uint32_t>(entry) + 0x8c) - 0x19DB1DE;
	timeCheck = (reinterpret_cast<int(__stdcall*)(int arg1, int arg2, int arg3, int arg4)>(0x433AE31E))(val, val2, 0x989680, 0);

	patches[0x000000004352A5D6] = timeCheck;

	SetEnvironmentVariable(_(L"STEAMID"), _(L"7612345678901"));

	patches[0x000000004356C0A1] = Loader::Fnv1a(_(L"7612345678901"));

	patches[0x000000004352EE8F] = *reinterpret_cast<uint16_t*>(0x7FFE0260);

	int cpuInfo[4] = {};
	__cpuidex(cpuInfo, 1, 0);

	patches[0x434bc39e] = cpuInfo[2];
	patches[0x4356afc4] = cpuInfo[2];
	patches[0x000000004352C91C] = cpuInfo[2];

	patches[0x000000004351B2B5] = reinterpret_cast<U32>(GetModuleHandleA(_("ntdll.dll")));

	patches[0x434d4faa] = static_cast<U32>(GetCurrentProcessId());

	uint32_t hash = 0;
	for (uint32_t i = 0x80000002; i <= 0x80000004; i++) {
		__cpuidex(cpuInfo, i, 0);

		hash += cpuInfo[0] + cpuInfo[1] + cpuInfo[2] + cpuInfo[3];
	}

	auto it = std::find_if(removedHandlers.begin(), removedHandlers.end(), [](const removed_handler_t& other) {
		return other.vip == 0x000000004359257D;
	});

	it->value = hash;
	patches[0x43507C7F] = hash;

	patches[0x435194de] = reinterpret_cast<U32>(GetModuleHandleA(_("kernel32.dll")));

	uint32_t hashKUserSharedData = 0x811C9DC5;

	for (int i = 0; i < 0x40; i++) {
		unsigned char byte = *reinterpret_cast<unsigned char*>(0x7FFE0274 + i);

		uint32_t tmpValue = byte + i;
		tmpValue = tmpValue ^ hashKUserSharedData;
		hashKUserSharedData = tmpValue * 0x1000193;
	}

	patches[0x434eb732] = hashKUserSharedData;

	patches[0x435469B5] = reinterpret_cast<uint32_t>(GetModuleHandleA(_("kernelbase.dll")));

	for (int i = 0; i < handlers.size(); i++) {
		auto& handlersInfo = handlers[i];

		if (patches.find(handlersInfo[0].vip) != patches.end()) {
			handlersInfo[0].value = patches[handlersInfo[0].vip];
		} else {
			auto importDest = handlersInfo[0].value;

			if (exports.find(importDest) != exports.end()) {
				auto& exportEntry = exports[importDest];

				handlersInfo[0].value =
					reinterpret_cast<U32>(GetProcAddress(LoadLibraryA(exportEntry.lib.c_str()), exportEntry.name.c_str()));
			}
		}

		uint32_t encryptionKey = handlersInfo[0].encryption_key;

		for (auto& handlerInfo : handlersInfo) {

			if (!Skeet::IsImageRange(handlerInfo.vip))
				continue;

			uint32_t value = handlerInfo.value;
			uint8_t size = handlerInfo.size;

			for (auto it = handlerInfo.operations.rbegin(); it != handlerInfo.operations.rend(); it++) {
				value = Loader::ReverseEmulate(it->operation, size, value, it->value);
			}
			switch (size) {
			case 4:
				value ^= encryptionKey;
				*reinterpret_cast<uint32_t*>(handlerInfo.vip) = value;
				break;
			case 2:
				value ^= static_cast<uint16_t>(encryptionKey);
				*reinterpret_cast<uint16_t*>(handlerInfo.vip) = value;
				break;
			case 1:
				value ^= static_cast<uint8_t>(encryptionKey);
				*reinterpret_cast<uint8_t*>(handlerInfo.vip) = value;
				break;
			}
			encryptionKey ^= static_cast<uint32_t>(handlerInfo.value);
		}
	}
}

Skeet* Skeet::GetInstance(HMODULE base) {
	if (!singleton) {
		singleton = new Skeet(base);
	}

	return singleton;
}

bool Skeet::IsStackRange(U32 addr) {
	auto skeet = GetInstance();

	return addr >= 0x10D0000 && addr < 0x10D0000 + 0x100000;
}

bool Skeet::IsImageRange(U32 addr) {
	auto skeet = GetInstance();

	return addr >= skeet->Base() && addr < skeet->Base() + skeet->Size();
}

bool Skeet::IsException(U32 addr) {
	if (addr >= 0x434F8532 && addr <= 0x434F853A)
		return true;
	return false;
}
