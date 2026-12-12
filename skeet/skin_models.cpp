#include "skin_models.hpp"

void SkinModels::LbSync(void* lb) noexcept {
	(*reinterpret_cast<void(__thiscall***)(void*)>(lb))[5](lb);
}

SkinModels::WVec_t SkinModels::MakeName(const std::wstring& text) noexcept {
	const std::size_t n = text.size() + 1;
	auto* p = static_cast<wchar_t*>(SKEET_ALLOC(n * sizeof(wchar_t)));
	if (!p)
		return {};
	std::memcpy(p, text.c_str(), n * sizeof(wchar_t));
	return { p, p + n, p + n };
}

std::wstring SkinModels::RowName(int def, int n) noexcept {
	const auto it = chosen.find(def);
	const bool on = it != chosen.end() && it->second == n;
	return (on ? _(L"\x25CF Model: ") : _(L"\x25CB Model: ")) + rows[def][n - 1];
}

void SkinModels::Relabel(void* lb, int def) noexcept {
	ItemVec_t& items = LbItems(lb);
	for (Item_t* it = items.begin; it != items.end; ++it) {
		if (it->id > MODEL_ID_BASE) {
			const int n = static_cast<int>(it->id - MODEL_ID_BASE);
			if (!rows.count(def) || n > static_cast<int>(rows[def].size()))
				continue;
			WVec_t name = MakeName(RowName(def, n));
			if (!name.begin)
				continue;
			if (it->name.begin) {
				SKEET_FREE(it->name.begin);
			}
			it->name = name;
		}
	}
}

void __fastcall SkinModels::OnClick(void*, void* lb) noexcept {
	std::uint32_t* value = LbValue(lb);
	if (!value || !lastTab)
		return;
	if (*value < MODEL_ID_BASE) {
		lastPaint = *value;
		return;
	}
	const int def = TabDef(lastTab);
	const int n = static_cast<int>(*value - MODEL_ID_BASE);
	chosen[def] = chosen[def] == n ? 0 : n;
	*value = lastPaint;
	Relabel(lb, def);
	LbSync(lb);
}

void __fastcall SkinModels::FillHook(void* tab) noexcept {
	reinterpret_cast<void(__fastcall*)(void*)>(trampoline)(tab);
	lastTab = tab;
	void* lb = TabListbox(tab);
	if (!lb)
		return;
	if (const std::uint32_t* value = LbValue(lb); value && *value < MODEL_ID_BASE) {
		lastPaint = *value;
	}
	if (lb != hookedLb) {
		const Call_t call{ nullptr, &OnClick };
		reinterpret_cast<void(__thiscall*)(void*, const Call_t*)>(ADD_CALL_ADDRESS)(Base(lb) + 0x40, &call);
		hookedLb = lb;
	}
	const int def = TabDef(tab);
	const auto it = rows.find(def);
	if (it == rows.end() || it->second.empty())
		return;
	ItemVec_t& items = LbItems(lb);
	const std::size_t old = items.end - items.begin, count = old + it->second.size();
	auto* grown = static_cast<Item_t*>(SKEET_ALLOC(count * sizeof(Item_t)));
	if (!grown)
		return;
	if (old) {
		std::memcpy(grown, items.begin, old * sizeof(Item_t));
	}
	for (std::size_t n = 1; n <= it->second.size(); ++n) {
		grown[old + n - 1] = { MODEL_ID_BASE + static_cast<std::uint32_t>(n), MakeName(RowName(def, static_cast<int>(n))), 0 };
	}
	if (items.begin) {
		SKEET_FREE(items.begin);
	}
	items = { grown, grown + count, grown + count };
	reinterpret_cast<void(__thiscall*)(void*)>(REBUILD_VISIBLE_ADDRESS)(lb);
	LbSync(lb);
}

bool SkinModels::ReadInt(void* l, int index, int& out) noexcept {
	if (reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS)(l, index) != LUA_TYPE_NUMBER)
		return false;
	const auto base = *reinterpret_cast<const double* const*>(Base(l) + 0x10);
	out = static_cast<int>(base[index - 1]);
	return true;
}

bool SkinModels::Install() noexcept {
	auto* fn = reinterpret_cast<std::uint8_t*>(FILL_ADDRESS);
	if (std::memcmp(fn, FILL_PROLOGUE, sizeof(FILL_PROLOGUE)) != 0)
		return false;
	trampoline = static_cast<std::uint8_t*>(VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
	if (!trampoline)
		return false;
	std::memcpy(trampoline, FILL_PROLOGUE, sizeof(FILL_PROLOGUE));
	trampoline[9] = 0xE9;
	const auto back = static_cast<std::int32_t>(FILL_ADDRESS + sizeof(FILL_PROLOGUE) - (reinterpret_cast<std::uintptr_t>(trampoline) + 14));
	std::memcpy(trampoline + 10, &back, 4);
	DWORD protection = 0;
	if (!VirtualProtect(fn, 5, PAGE_EXECUTE_READWRITE, &protection))
		return false;
	fn[0] = 0xE9;
	const auto rel = static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(&FillHook) - (FILL_ADDRESS + 5));
	std::memcpy(fn + 1, &rel, 4);
	VirtualProtect(fn, 5, protection, &protection);
	return true;
}

int __cdecl SkinModels::NativeRows(void* l) noexcept {
	int def = 0;
	if (!ReadInt(l, 1, def))
		return 0;
	std::vector<std::wstring> list;
	if (reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS)(l, 2) == LUA_TYPE_STRING) {
		if (const char* text = reinterpret_cast<ToLStringFn>(LUA_TO_LSTRING_ADDRESS)(l, 2, nullptr)) {
			for (const char* p = text; *p;) {
				const char* e = std::strchr(p, '\n');
				const std::string line(p, e ? e : p + std::strlen(p));
				if (!line.empty()) {
					std::wstring w(MultiByteToWideChar(CP_UTF8, 0, line.c_str(), -1, nullptr, 0), L'\0');
					MultiByteToWideChar(CP_UTF8, 0, line.c_str(), -1, w.data(), static_cast<int>(w.size()));
					if (!w.empty()) {
						w.pop_back();
					}
					list.push_back(w);
				}
				p = e ? e + 1 : p + std::strlen(p);
			}
		}
	}
	if (list.empty()) {
		rows.erase(def);
	} else {
		rows[def] = std::move(list);
	}
	if (lastTab && TabDef(lastTab) == def) {
		Refill();
	}
	return 0;
}

int __cdecl SkinModels::NativeChoice(void* l) noexcept {
	int def = 0, n = 0;
	if (!ReadInt(l, 1, def))
		return 0;
	if (ReadInt(l, 2, n)) {
		chosen[def] = n;
		if (lastTab && TabDef(lastTab) == def && hookedLb) {
			Relabel(hookedLb, def);
		}
	}
	const auto it = chosen.find(def);
	reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS)(l, it == chosen.end() ? 0 : it->second);
	return 1;
}
