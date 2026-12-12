#pragma once
#include <Windows.h>
#include <map>
#include <fstream>
#include "VM/recompilation.h"
#include "Json/json.hpp"

using U32 = unsigned int;

class Skeet {
	U32 base;
	U32 size;
	void* page;
	char* skeetBin;
	void* stack;
	void* skeetFonts;
	static Skeet* singleton;
	std::map<uint32_t, import_t> exports;
	using Handler = std::vector<vm_element_t>;
	std::vector<Handler> handlers;

public:
	Skeet(HMODULE base);
	Skeet(const Skeet&) = delete;
	void operator=(const Skeet&) = delete;
	bool Map();
	bool FixImports();
	bool Extra();
	bool Entry();
	void Recompile();

	void* Stack() const {
		return stack;
	}

	U32 StackSize() const {
		return 0x100000;
	}

	U32 Base() const {
		return base;
	}

	U32 Size() const {
		return size;
	}

	void* MenuFonts() {
		return skeetFonts;
	}

	static Skeet* GetInstance(HMODULE base = nullptr);
	static bool IsStackRange(U32 addr);
	static bool IsImageRange(U32 addr);
	static bool IsException(U32 addr);
};