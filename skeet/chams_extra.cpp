#include "chams_extra.hpp"

void* ChamsExtra::Interface(const char* module, const char* name) noexcept {
	const auto create =
		reinterpret_cast<void*(__cdecl*)(const char*, int*)>(GetProcAddress(GetModuleHandleA(module), _("CreateInterface")));
	return create ? create(name, nullptr) : nullptr;
}

void* ChamsExtra::MaterialFor(int pass, int index) noexcept {
	if (materials[pass][index] != nullptr || materialsTried[pass][index])
		return materials[pass][index];
	materialsTried[pass][index] = true;
	static void* materialSystem = Interface(_("materialsystem.dll"), _("VMaterialSystem080"));
	static void* engine = Interface(_("engine.dll"), _("VEngineClient014"));
	if (materialSystem == nullptr || engine == nullptr)
		return nullptr;
	const char* gameDirectory = Virtual<const char*(__thiscall*)(void*)>(engine, 36)(engine);
	const std::string folder = std::string(gameDirectory) + _("\\materials\\madrillasense");
	CreateDirectoryA((std::string(gameDirectory) + _("\\materials")).c_str(), nullptr);
	CreateDirectoryA(folder.c_str(), nullptr);
	const std::string vmt = GAME_MATERIALS[index] == nullptr
		? VMTS[index]
		: std::string(_("\"patch\" { \"include\" \"materials/")) + GAME_MATERIALS[index] +
			_(".vmt\" "
			  "\"insert\" { \"$allowdiffusemodulation\" \"1\" } }");
	char hash[16];
	std::snprintf(hash, sizeof(hash), _("%08x"), static_cast<unsigned>(std::hash<std::string>{}(vmt)));
	const std::string fileName = _("chams_") + std::to_string(index) + _("_") + std::to_string(pass) + _("_") + hash;
	const std::string name = _("madrillasense/") + fileName;
	if (FILE* file = nullptr; fopen_s(&file, (folder + _("\\") + fileName + _(".vmt")).c_str(), _("wb")) == 0 && file) {
		std::fwrite(vmt.data(), 1, vmt.size(), file);
		std::fclose(file);
	}
	void* material = Virtual<void*(__thiscall*)(void*, const char*, const char*, bool, const char*)>(materialSystem, 84)(
		materialSystem, name.c_str(), _("Model textures"), true, nullptr);
	if (material != nullptr && Virtual<bool(__thiscall*)(void*)>(material, 42)(material)) {
		material = nullptr;
	}
	if (material != nullptr && (index == SCANLINE || index == FISHNET)) {
		const auto setFlag = Virtual<void(__thiscall*)(void*, int, bool)>(material, 29);
		setFlag(material, 0x80, true);
		setFlag(material, 0x2000, true);
	}
	materials[pass][index] = material;
	return material;
}

void ChamsExtra::Hsv(float h, float s, float out[3]) noexcept {
	h -= std::floor(h);
	const int i = static_cast<int>(h * 6) % 6;
	const float f = h * 6 - std::floor(h * 6), p = 1 - s, q = 1 - s * f, t = 1 - s * (1 - f);
	const float table[6][3] = { { 1, t, p }, { q, 1, p }, { p, 1, t }, { p, q, 1 }, { t, p, 1 }, { 1, p, q } };
	std::memcpy(out, table[i], sizeof(table[i]));
}

void* ChamsExtra::Prepare(const Choice_t& choice, int pass) noexcept {
	void* material = MaterialFor(pass, choice.material);
	if (material == nullptr)
		return nullptr;
	const float* s = choice.tint;
	const float t = static_cast<float>(GetTickCount64() % 3600000) / 1000.0f;
	switch (choice.material) {
	case SHADED:
		SetFloat(material, _("$phongexponent"), std::max(255.0f - s[3] * 255.0f, 1.0f));
		SetVector(material, _("$phongtint"), s[0], s[1], s[2]);
		break;
	case METALLIC:
		SetVector(material, _("$envmaptint"), s[0], s[1], s[2]);
		SetFloat(material, _("$envmapfresnel"), 1.0f - s[3]);
		break;
	case GLOW:
	case BUBBLE:
		SetVector(material, _("$envmaptint"), s[0], s[1], s[2]);
		break;
	case PULSE_GLOW: {
		const float k = std::sin(t * 3.5f) * 0.45f + 0.55f;
		SetVector(material, _("$envmaptint"), s[0] * k, s[1] * k, s[2] * k);
		break;
	}
	case GHOST:
		SetVector(material, _("$envmaptint"), s[0], s[1], s[2]);
		SetVector(material, _("$phongtint"), s[0], s[1], s[2]);
		break;
	case PEARLESCENT: {
		float h[3];
		Hsv(t * 0.22f, 0.75f, h);
		SetVector(material, _("$envmaptint"), (s[0] + h[0]) * 0.5f, (s[1] + h[1]) * 0.5f, (s[2] + h[2]) * 0.5f);
		SetVector(material, _("$phongtint"), h[0], h[1], h[2]);
		break;
	}
	case RAINBOW_GLOW: {
		float h[3];
		Hsv(t * 0.35f, 1.0f, h);
		SetVector(material, _("$envmaptint"), h[0], h[1], h[2]);
		break;
	}
	default:
		break;
	}
	if (GAME_MATERIALS[choice.material] != nullptr) {
		static auto* studioRender = static_cast<std::uint8_t*>(Interface(_("studiorender.dll"), _("VStudioRender026")));
		if (studioRender != nullptr) {
			const auto* row = reinterpret_cast<const float*>(studioRender + 0x240);
			SetVector(material, _("$color2"), row[0], row[1], row[2]);
		}
		SetVector(material, _("$envmaptint"), s[0], s[1], s[2]);
		SetVector(material, _("$phongtint"), s[0], s[1], s[2]);
	}
	return material;
}

int ChamsExtra::PassOf(std::uintptr_t returnAddress, int slot) noexcept {
	switch (returnAddress) {
	case 0x434069F2u:
	case 0x433E6998u:
		return slot == PLAYER_SLOT ? PLAYER : slot == TEAMMATE_SLOT ? TEAMMATE : slot == LOCAL_SLOT ? LOCAL_PLAYER : -1;
	case 0x434067A1u:
		return slot == PLAYER_SLOT ? PLAYER_HIDDEN : slot == TEAMMATE_SLOT ? TEAMMATE_HIDDEN : -1;
	case 0x433E6E38u:
		return LOCAL_FAKE;
	case 0x43328083u:
		return ON_SHOT;
	case 0x433E6C13u:
		return HANDS;
	case 0x433E6744u:
	case 0x433E6C85u:
	case 0x433E6CCCu:
		return VIEWMODEL;
	case 0x433E66EFu:
		return WEAPONS;
	default:
		return -1;
	}
}

void* ChamsExtra::Resolve(void* chams, void* slot, int pass) noexcept {
	auto* node = slot ? *reinterpret_cast<std::uint8_t**>(static_cast<std::uint8_t*>(slot) + 0x30) : nullptr;
	int* type = node ? reinterpret_cast<int*>(node + 0x10) : nullptr;
	const int chosen = type ? *type : 0;
	const bool extra = chosen >= SKEET_TYPES && chosen < SKEET_TYPES + EXTRA_COUNT;
	if (extra) {
		*type = SKEET_STAND_IN;
	}
	void* original = originalUpdateMaterial(chams, slot);
	if (extra) {
		*type = chosen;
	}

	if (pass >= 0 && choices[pass].material >= 0) {
		void* material = Prepare(choices[pass], pass);
		return material != nullptr ? material : original;
	}
	if (!extra || pass < 0)
		return original;
	Choice_t choice;
	choice.material = EXTRA_MATERIALS[chosen - SKEET_TYPES];
	if (auto* colour = *reinterpret_cast<std::uint8_t**>(static_cast<std::uint8_t*>(slot) + 0x34)) {
		for (int i = 0; i < 4; ++i) {
			choice.tint[i] = colour[0x10 + i] / 255.0f;
		}
	}
	void* material = Prepare(choice, pass);
	return material != nullptr ? material : original;
}

void* __fastcall ChamsExtra::UpdateMaterial(void* chams, void*, void* slot) noexcept {
	return Resolve(chams, slot,
		PassOf(reinterpret_cast<std::uintptr_t>(_ReturnAddress()),
			static_cast<int>(static_cast<std::uint8_t*>(slot) - static_cast<std::uint8_t*>(chams))));
}

void* __cdecl ChamsExtra::HistoryMaterial(void* original) noexcept {
	if (choices[HISTORY].material < 0)
		return original;
	void* material = Prepare(choices[HISTORY], HISTORY);
	return material != nullptr ? material : original;
}

void __cdecl ChamsExtra::History(std::uint8_t* regs) noexcept {
	auto* chams = *reinterpret_cast<std::uint8_t**>(regs + 4);
	*reinterpret_cast<void**>(regs + 0x18) = HistoryMaterial(*reinterpret_cast<void**>(chams + 0x678));
}

__declspec(naked) void ChamsExtra::HistoryStub() {
	__asm {
		pushad
		push esp
		call History
		add esp, 4
		popad
		push 0x434066DF
		ret
	}
}

bool ChamsExtra::Write(std::uintptr_t address, const void* code, std::size_t size) noexcept {
	DWORD oldProtection{};
	if (!VirtualProtect(reinterpret_cast<void*>(address), size, PAGE_EXECUTE_READWRITE, &oldProtection))
		return false;
	std::memcpy(reinterpret_cast<void*>(address), code, size);
	DWORD ignored{};
	VirtualProtect(reinterpret_cast<void*>(address), size, oldProtection, &ignored);
	FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(address), size);
	return true;
}

void ChamsExtra::Jump(std::uint8_t* at, const void* to) noexcept {
	at[0] = 0xE9;
	const auto relative = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(to) - (reinterpret_cast<std::uintptr_t>(at) + 5));
	std::memcpy(at + 1, &relative, sizeof(relative));
}

bool ChamsExtra::Install() noexcept {
	if (!Matches(UPDATE_MATERIAL_ADDRESS, UPDATE_MATERIAL_CODE) || !Matches(HISTORY_ADDRESS, HISTORY_CODE))
		return false;
	auto* trampoline = static_cast<std::uint8_t*>(VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
	if (trampoline == nullptr)
		return false;
	std::memcpy(trampoline, UPDATE_MATERIAL_CODE.data(), UPDATE_MATERIAL_CODE.size());
	Jump(trampoline + UPDATE_MATERIAL_CODE.size(), reinterpret_cast<const void*>(UPDATE_MATERIAL_ADDRESS + UPDATE_MATERIAL_CODE.size()));
	originalUpdateMaterial = reinterpret_cast<UpdateMaterialFn>(trampoline);

	std::array<std::uint8_t, 12> entry{};
	entry.fill(0x90);
	entry[0] = 0xE9;
	const auto relative = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&UpdateMaterial) - (UPDATE_MATERIAL_ADDRESS + 5));
	std::memcpy(entry.data() + 1, &relative, sizeof(relative));
	if (!Write(UPDATE_MATERIAL_ADDRESS, entry.data(), entry.size()))
		return false;

	std::array<std::uint8_t, 6> historyJump{};
	historyJump.fill(0x90);
	historyJump[0] = 0xE9;
	const auto historyRelative = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&HistoryStub) - (HISTORY_ADDRESS + 5));
	std::memcpy(historyJump.data() + 1, &historyRelative, sizeof(historyRelative));
	return Write(HISTORY_ADDRESS, historyJump.data(), historyJump.size());
}

void* ChamsExtra::PreviewMaterial(bool hidden) noexcept {
	if (originalUpdateMaterial == nullptr)
		return nullptr;
	auto* chams = *reinterpret_cast<std::uint8_t**>(0x43475A1Cu);
	if (chams == nullptr)
		return nullptr;
	return Resolve(chams, chams + PLAYER_SLOT, hidden ? PLAYER_HIDDEN : PLAYER);
}

int __cdecl ChamsExtra::NativeChamsMaterial(void* luaState) noexcept {
	using TypeFn = int(__cdecl*)(void*, int);
	constexpr int LUA_TYPE_NUMBER = 3;
	const auto type = reinterpret_cast<TypeFn>(0x4343654Au);
	for (int i = 1; i <= 6; ++i) {
		if (type(luaState, i) != LUA_TYPE_NUMBER) {
			return 0;
		}
	}
	const auto base = *reinterpret_cast<const double* const*>(static_cast<std::uint8_t*>(luaState) + 0x10);
	const int pass = static_cast<int>(base[0]), material = static_cast<int>(base[1]);
	if (pass < 0 || pass >= PASS_COUNT)
		return 0;
	choices[pass].material = material >= 1 && material <= MATERIAL_COUNT ? material - 1 : -1;
	for (int i = 0; i < 4; ++i) {
		choices[pass].tint[i] = static_cast<float>(std::clamp(base[2 + i], 0.0, 255.0) / 255.0);
	}
	return 0;
}

int __cdecl ChamsExtra::NativeChamsExtend(void* luaState) noexcept {
	constexpr int LUA_TYPE_NUMBER = 3;
	if (reinterpret_cast<int(__cdecl*)(void*, int)>(0x4343654Au)(luaState, 1) != LUA_TYPE_NUMBER)
		return 0;
	const double ref = (*reinterpret_cast<const double* const*>(static_cast<std::uint8_t*>(luaState) + 0x10))[0];
	const auto first = *reinterpret_cast<std::uint8_t* const*>(0x43479760u);
	const auto last = *reinterpret_cast<std::uint8_t* const*>(0x43479764u);
	if (!(ref >= 0) || first == nullptr || ref >= static_cast<double>((last - first) / 0x1C))
		return 0;
	auto* element = *reinterpret_cast<std::uint8_t**>(first + static_cast<std::size_t>(ref) * 0x1C);
	auto* group = element ? *reinterpret_cast<std::uint8_t**>(element + 0x10) : nullptr;
	auto* chams = *reinterpret_cast<std::uint8_t**>(0x43475A1Cu);
	if (group == nullptr || chams == nullptr)
		return 0;
	auto** begin = *reinterpret_cast<std::uint8_t***>(group + 0x80);
	auto** end = *reinterpret_cast<std::uint8_t***>(group + 0x84);

	constexpr std::size_t ITEM_SIZE = 20;
	static std::uint8_t storage[SLOT_COUNT][(SKEET_TYPES + EXTRA_COUNT) * ITEM_SIZE];
	for (int k = 0; k < SLOT_COUNT; ++k) {
		auto* node = *reinterpret_cast<std::uint8_t**>(chams + FIRST_SLOT + k * SLOT_STRIDE + 0x30);
		if (node == nullptr)
			continue;
		for (auto** it = begin; it != end; ++it) {
			std::uint8_t* combo = *it;
			constexpr std::uint8_t COMBOBOX_TYPE = 4;
			if (combo == nullptr || combo[0x19] != COMBOBOX_TYPE || *reinterpret_cast<std::uint8_t**>(combo + 0x5C) != node + 0x10)
				continue;
			auto& items = *reinterpret_cast<std::uint8_t**>(combo + 0x7C);
			auto& itemsEnd = *reinterpret_cast<std::uint8_t**>(combo + 0x80);
			auto& itemsCap = *reinterpret_cast<std::uint8_t**>(combo + 0x84);
			if (items == nullptr || static_cast<std::size_t>(itemsEnd - items) != SKEET_TYPES * ITEM_SIZE)
				break;
			std::uint8_t* out = storage[k];
			std::memcpy(out, items, SKEET_TYPES * ITEM_SIZE);
			for (int i = 0; i < EXTRA_COUNT; ++i) {
				std::uint8_t* item = out + (SKEET_TYPES + i) * ITEM_SIZE;
				const wchar_t* name = EXTRA_NAMES[i];
				const wchar_t* nameEnd = name + std::wcslen(name);
				const std::uint32_t fields[5] = { reinterpret_cast<std::uint32_t>(name), reinterpret_cast<std::uint32_t>(nameEnd),
					reinterpret_cast<std::uint32_t>(nameEnd + 1), 0, static_cast<std::uint32_t>(SKEET_TYPES + i) };
				std::memcpy(item, fields, sizeof(fields));
			}
			items = out;
			itemsEnd = itemsCap = out + (SKEET_TYPES + EXTRA_COUNT) * ITEM_SIZE;
			(*reinterpret_cast<void(__thiscall***)(void*)>(combo))[7](combo);
			break;
		}
	}
	return 0;
}
