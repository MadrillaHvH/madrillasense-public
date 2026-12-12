#include "inventory.hpp"
#include "rage_engine.hpp"

void* Inventory::Interface(const char* module, const char* name) noexcept {
	using CreateInterfaceFn = void*(__cdecl*)(const char*, int*);
	const HMODULE handle = GetModuleHandleA(module);
	auto create = handle ? reinterpret_cast<CreateInterfaceFn>(GetProcAddress(handle, _("CreateInterface"))) : nullptr;
	return create ? create(name, nullptr) : nullptr;
}

const char* Inventory::KnifeModel(int def) noexcept {
	switch (def) {
	case 500:
		return _("models/weapons/v_knife_bayonet.mdl");
	case 503:
		return _("models/weapons/v_knife_css.mdl");
	case 505:
		return _("models/weapons/v_knife_flip.mdl");
	case 506:
		return _("models/weapons/v_knife_gut.mdl");
	case 507:
		return _("models/weapons/v_knife_karam.mdl");
	case 508:
		return _("models/weapons/v_knife_m9_bay.mdl");
	case 509:
		return _("models/weapons/v_knife_tactical.mdl");
	case 512:
		return _("models/weapons/v_knife_falchion_advanced.mdl");
	case 514:
		return _("models/weapons/v_knife_survival_bowie.mdl");
	case 515:
		return _("models/weapons/v_knife_butterfly.mdl");
	case 516:
		return _("models/weapons/v_knife_push.mdl");
	case 517:
		return _("models/weapons/v_knife_cord.mdl");
	case 518:
		return _("models/weapons/v_knife_canis.mdl");
	case 519:
		return _("models/weapons/v_knife_ursus.mdl");
	case 520:
		return _("models/weapons/v_knife_gypsy_jackknife.mdl");
	case 521:
		return _("models/weapons/v_knife_outdoor.mdl");
	case 522:
		return _("models/weapons/v_knife_stiletto.mdl");
	case 523:
		return _("models/weapons/v_knife_widowmaker.mdl");
	case 525:
		return _("models/weapons/v_knife_skeleton.mdl");
	case 526:
		return _("models/weapons/v_knife_kukri.mdl");
	default:
		return nullptr;
	}
}

const char* Inventory::GloveModel(int def) noexcept {
	switch (def) {
	case 4725:
		return _("models/weapons/w_models/arms/w_glove_bloodhound_brokenfang.mdl");
	case 5027:
		return _("models/weapons/w_models/arms/w_glove_bloodhound.mdl");
	case 5030:
		return _("models/weapons/w_models/arms/w_glove_sporty.mdl");
	case 5031:
		return _("models/weapons/w_models/arms/w_glove_slick.mdl");
	case 5032:
		return _("models/weapons/w_models/arms/w_glove_handwrap_leathery.mdl");
	case 5033:
		return _("models/weapons/w_models/arms/w_glove_motorcycle.mdl");
	case 5034:
		return _("models/weapons/w_models/arms/w_glove_specialist.mdl");
	case 5035:
		return _("models/weapons/w_models/arms/w_glove_bloodhound_hydra.mdl");
	default:
		return nullptr;
	}
}

const Inventory::Item_t* Inventory::Equipped(int team, int slot) noexcept {
	const auto found = equipped.find({ team, slot });
	if (found == equipped.end())
		return nullptr;
	const auto item = items.find(found->second);
	return item != items.end() && !item->second.fromCfg ? &item->second : nullptr;
}

void Inventory::PointAt(void* entity, const Item_t& item, std::uint32_t account) noexcept {
	const std::uint64_t id = IdOf(&item);
	At<std::uint32_t>(entity, off.idLow) = static_cast<std::uint32_t>(id);
	At<std::uint32_t>(entity, off.idHigh) = static_cast<std::uint32_t>(id >> 32);
	At<std::uint32_t>(entity, off.account) = account;
}

void Inventory::ApplyGloves(void* local, int team, std::uint32_t account) noexcept {
	auto* wearables = &At<std::uint32_t>(local, off.myWearables);
	const Item_t* item = Equipped(team, SLOT_GLOVES);
	void* current = wearables[0] != 0xFFFFFFFFu ? Rage::Engine::EntityFromHandle(wearables[0]) : nullptr;
	if (!item || !GloveModel(item->def)) {
		if (gloveWearable && current == gloveWearable) {
			void* networkable = static_cast<std::uint8_t*>(gloveWearable) + 8;
			Virtual<void(__thiscall*)(void*)>(networkable, NETWORKABLE_RELEASE)(networkable);
			wearables[0] = 0xFFFFFFFFu;
		}
		gloveWearable = nullptr;
		return;
	}
	const std::uint64_t id = IdOf(item);
	if (current && At<std::uint32_t>(current, off.idLow) == static_cast<std::uint32_t>(id) &&
		At<std::uint32_t>(current, off.idHigh) == static_cast<std::uint32_t>(id >> 32))
		return;
	if (!current) {
		const int entry = Virtual<int(__thiscall*)(void*)>(entityList, ENTLIST_HIGHEST_INDEX)(entityList) + 1;
		const int serial = std::rand() % 0x1000;
		createWearable(entry, serial);
		current = Rage::Engine::Entity(entry);
		if (!current)
			return;
		wearables[0] = static_cast<std::uint32_t>(entry) | (static_cast<std::uint32_t>(serial) << 16);
		gloveWearable = current;
	}
	At<std::uint16_t>(current, off.def) = static_cast<std::uint16_t>(item->def);
	PointAt(current, *item, account);
	At<bool>(current, off.initialized) = true;
	Virtual<void(__thiscall*)(void*, int)>(current, ENTITY_SET_MODEL_INDEX)(current, ModelIndex(GloveModel(item->def)));
	equipWearable(current, local);
	At<int>(local, off.body) = 1;
	initializeAttributes(current);
}

int Inventory::PrecachedModel(const char* path) noexcept {
	int index = ModelIndex(path);
	if (index == -1 && stringTables) {
		if (void* table =
				Virtual<void*(__thiscall*)(void*, const char*)>(stringTables, STRINGTABLES_FIND)(stringTables, _("modelprecache"))) {
			Virtual<int(__thiscall*)(void*, bool, const char*, int, const void*)>(table, STRINGTABLE_ADD)(table, false, path, -1, nullptr);
			index = ModelIndex(path);
		}
	}
	return index;
}

void Inventory::ApplyAgent(void* local, int team) noexcept {
	const Item_t* agent = Equipped(team, SLOT_AGENT);
	if (!agent || agent->model.empty())
		return;
	const int index = PrecachedModel(agent->model.c_str());
	if (index > 0) {
		Virtual<void(__thiscall*)(void*, int)>(local, ENTITY_SET_MODEL_INDEX)(local, index);
	}
}

void Inventory::ApplyResource(void* local) noexcept {
	const Item_t* music = Equipped(0, SLOT_MUSIC);
	const Item_t* flair = Equipped(0, SLOT_FLAIR);
	if (!music && !flair)
		return;
	void* resource = nullptr;
	const int highest = Virtual<int(__thiscall*)(void*)>(entityList, ENTLIST_HIGHEST_INDEX)(entityList);
	for (int i = 1; i <= highest && !resource; ++i) {
		if (void* entity = Rage::Engine::Entity(i)) {
			void* networkable = static_cast<std::uint8_t*>(entity) + 8;

			struct ClientClass {
				void* create;
				void* create_event;
				const char* name;
			};

			const auto* cls = Virtual<ClientClass*(__thiscall*)(void*)>(networkable, NETWORKABLE_CLIENT_CLASS)(networkable);
			if (cls && cls->name && std::strcmp(cls->name, _("CCSPlayerResource")) == 0) {
				resource = entity;
			}
		}
	}
	if (!resource)
		return;
	void* networkable = static_cast<std::uint8_t*>(local) + 8;
	const int index = Virtual<int(__thiscall*)(void*)>(networkable, NETWORKABLE_ENTINDEX)(networkable);
	if (index <= 0 || index > 64)
		return;
	if (music) {
		At<int>(resource, off.musicId + index * 4) = music->paint;
	}
	if (flair) {
		At<int>(resource, off.coinRank + index * 4) = flair->def;
	}
}

void Inventory::Apply() noexcept {
	void* local = Rage::Engine::LocalPlayer();
	void* inventory = LocalInventory();
	if (!local || !inventory || At<std::uint8_t>(local, off.lifeState) != 0)
		return;
	const auto account = static_cast<std::uint32_t>(Owner(inventory));
	const int team = At<int>(local, off.team);

	const auto* weapons = &At<std::uint32_t>(local, off.myWeapons);
	for (int i = 0; i < 64 && weapons[i] != 0xFFFFFFFFu; ++i) {
		void* weapon = Rage::Engine::EntityFromHandle(weapons[i]);
		if (!weapon || At<std::uint32_t>(weapon, off.ownerLow) != account)
			continue;
		const int def = At<std::uint16_t>(weapon, off.def);
		if (IsKnife(def)) {
			const Item_t* knife = Equipped(team, SLOT_KNIFE);
			const char* model = knife ? KnifeModel(knife->def) : nullptr;
			if (!model)
				continue;
			At<std::uint16_t>(weapon, off.def) = static_cast<std::uint16_t>(knife->def);
			PointAt(weapon, *knife, account);
			Virtual<void(__thiscall*)(void*, int)>(weapon, ENTITY_SET_MODEL_INDEX)(weapon, ModelIndex(model));
			continue;
		}
		for (const auto& [key, id] : equipped) {
			const auto item = items.find(id);
			if (key.first == team && item != items.end() && !item->second.fromCfg && item->second.def == def) {
				PointAt(weapon, item->second, account);
				break;
			}
		}
	}

	if (void* viewModel = Rage::Engine::EntityFromHandle(At<std::uint32_t>(local, off.viewModel))) {
		if (void* held = Rage::Engine::EntityFromHandle(At<std::uint32_t>(viewModel, off.vmWeapon))) {
			if (const char* model = KnifeModel(At<std::uint16_t>(held, off.def));
				model && At<std::uint32_t>(held, off.ownerLow) == account) {
				At<int>(viewModel, off.modelIndex) = ModelIndex(model);
				if (void* world = Rage::Engine::EntityFromHandle(At<std::uint32_t>(held, off.worldModel))) {
					std::string path(model);
					path.replace(path.find(_("/v_")), 3, _("/w_"));
					At<int>(world, off.modelIndex) = ModelIndex(path.c_str());
				}
			}
		}
	}

	ApplyGloves(local, team, account);
}

int Inventory::AgentDef(const std::string& model) noexcept {
	static std::string text;
	static std::map<std::string, int> cache;
	if (const auto found = cache.find(model); found != cache.end())
		return found->second;
	if (text.empty()) {
		char path[MAX_PATH]{};
		GetModuleFileNameA(nullptr, path, MAX_PATH);
		std::string file(path);
		file = file.substr(0, file.find_last_of(_("\\/")) + 1) + _("csgo\\scripts\\items\\items_game.txt");
		if (FILE* f = std::fopen(file.c_str(), _("rb"))) {
			std::fseek(f, 0, SEEK_END);
			text.resize(static_cast<std::size_t>(std::ftell(f)));
			std::fseek(f, 0, SEEK_SET);
			text.resize(std::fread(text.data(), 1, text.size(), f));
			std::fclose(f);
		}
		if (text.empty()) {
			text = _(" ");
		}
	}
	int def = 0;
	const std::string field = _("\"model_player\"\t\t\"") + model + '"';
	if (const std::size_t at = text.find(field); at != std::string::npos) {
		if (const std::size_t header = text.rfind(_("\n\t\t\""), at); header != std::string::npos) {
			def = std::atoi(text.c_str() + header + 4);
		}
	}
	return cache[model] = def;
}

std::uint8_t* Inventory::FindCfg(std::uint32_t hash) noexcept {
	auto* const head = reinterpret_cast<std::uint8_t*>(CFG_LIST_HEAD);
	auto* node = *reinterpret_cast<std::uint8_t**>(head);
	for (int i = 0; node && node != head && i < 100000; ++i, node = *reinterpret_cast<std::uint8_t**>(node)) {
		if (*reinterpret_cast<std::uint32_t*>(node + 8) == hash) {
			return node;
		}
	}
	return nullptr;
}

void Inventory::SyncFromCfgUnsafe() {
	if (static_cast<std::int32_t>(GetTickCount() - nextSync) < 0)
		return;
	nextSync = GetTickCount() + 500;
	if (!originalEquip || !LocalInventory())
		return;
	const auto find = FindCfg;
	const std::uint8_t* blob = find(CFG_WEAPON_SKINS);
	if (!blob)
		return;
	blob += 0x10;
	const auto i32 = [](const std::uint8_t* p) {
		return *reinterpret_cast<const std::int32_t*>(p);
	};
	const auto f32 = [](std::uintptr_t p) {
		return *reinterpret_cast<const float*>(p);
	};
	const auto value = [&](std::uint32_t hash) {
		const std::uint8_t* node = find(hash);
		return node ? i32(node + 0x10) : 0;
	};

	std::map<std::string, Item_t> wanted;
	std::string equipKey[2][3];
	const auto want = [&](Item_t item) {
		std::string key = std::to_string(item.def) + ':' + std::to_string(item.paint) + ':' + std::to_string(item.seed) + ':' +
			std::to_string(item.wear) + ':' + std::to_string(item.stattrak);
		item.fromCfg = true;
		item.rarity = IsKnife(item.def) || GloveModel(item.def) || !item.model.empty() ? 6 : 4;
		wanted.emplace(key, std::move(item));
		return key;
	};
	const auto skinned = [&](int def, const std::uint8_t* entry) {
		Item_t item;
		item.def = def;
		if (entry[0]) {
			item.paint = i32(entry + 0x0C);
			item.seed = i32(entry + 0x08);
			item.wear = std::fmax(f32(CFG_WEAR_K1) - static_cast<float>(i32(entry + 4)) * f32(CFG_WEAR_K2), f32(CFG_WEAR_K3));
			item.stattrak = entry[1] ? 0 : -1;
		}
		return item;
	};
	for (int def = 1; def < 65; ++def) {
		if (const std::uint8_t* entry = blob + def * 16; entry[0] && def != 42 && def != 59 && i32(entry + 0x0C) > 0) {
			want(skinned(def, entry));
		}
	}
	for (int team = 0; team < 2; ++team) {
		const int knife = value(CFG_KNIFE_MODEL[team]);
		if ((value(CFG_KNIFE[team]) & 0xFF) && knife >= 0 && knife < static_cast<int>(std::size(CFG_KNIFE_DEFS))) {
			equipKey[team][0] = want(skinned(CFG_KNIFE_DEFS[knife], blob + CFG_KNIFE_ENTRY[team] * 16));
		}
		const int glove = value(CFG_GLOVE_MODEL[team]), gloveSkin = value(CFG_GLOVE_SKIN[team]);
		if ((value(CFG_GLOVE[team]) & 0xFF) && GloveModel(glove) && gloveSkin > 0) {
			Item_t item;
			item.def = glove;
			item.paint = gloveSkin;
			item.wear = 0.0001f;
			equipKey[team][1] = want(std::move(item));
		}
		const auto* list = reinterpret_cast<const char* const*>(CFG_AGENT_LISTS[team]);
		const int agent = value(CFG_AGENT_INDEX[team]);
		if ((value(CFG_AGENT[team]) & 0xFF) && list[0] && agent >= 0 && agent < (list[1] - list[0]) / 16) {
			Item_t item;
			item.model = *reinterpret_cast<const char* const*>(list[0] + agent * 16);
			item.def = AgentDef(item.model);
			if (item.def > 0) {
				equipKey[team][2] = want(std::move(item));
			}
		}
	}

	static std::string lastRead;
	std::string read;
	for (const auto& [key, item] : wanted) {
		read += key + ';';
	}
	for (const auto& team : equipKey) {
		for (const auto& key : team) {
			read += '|' + key;
		}
	}
	if (read != lastRead) {
		lastRead = std::move(read);
		nextSync = GetTickCount() + 250;
		return;
	}

	for (auto it = cfgItems.begin(); it != cfgItems.end();) {
		if (!wanted.count(it->first)) {
			RemoveItem(it->second);
			it = cfgItems.erase(it);
		} else {
			++it;
		}
	}
	for (auto& [key, item] : wanted) {
		if (!cfgItems.count(key)) {
			const char* error = nullptr;
			if (const std::uint64_t id = AddItem(std::move(item), error)) {
				cfgItems[key] = id;
			}
		}
	}
	for (int team = 0; team < 2; ++team) {
		for (int kind = 0; kind < 3; ++kind) {
			const auto found = cfgItems.find(equipKey[team][kind]);
			const std::uint64_t id = found != cfgItems.end() ? found->second : 0;
			if (id == cfgEquipped[team][kind])
				continue;
			cfgEquipped[team][kind] = id;
			constexpr int SLOTS[] = { SLOT_KNIFE, SLOT_GLOVES, SLOT_AGENT };
			if (id) {
				Virtual<EquipFn>(manager, MANAGER_EQUIP)(manager, nullptr, team + 2, SLOTS[kind], id, false);
			}
		}
	}
}

void Inventory::SyncFromCfg() noexcept {
	__try {
		SyncFromCfgCaught();
	} __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
		nextSync = GetTickCount() + 1000;
	}
}

void Inventory::AllowFfiCalls() {
	static std::uintptr_t first = 0, last = 0;
	if (!first) {
		HMODULE selfModule = nullptr;
		GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			reinterpret_cast<LPCSTR>(&AllowFfiCalls), &selfModule);
		if (!selfModule)
			return;
		const auto base = reinterpret_cast<std::uintptr_t>(selfModule);
		const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
		first = base >> 17;
		last = (base + nt->OptionalHeader.SizeOfImage - 1) >> 17;
	}
	auto* bits = *reinterpret_cast<std::uint32_t**>(0x4346D63Cu);
	if (!bits)
		return;
	for (std::uintptr_t i = first; i <= last; ++i) {
		bits[i >> 5] |= 1u << (i & 31);
	}
}

void __fastcall Inventory::FrameStageHook(void* self, void* edx, int stage) {
	AllowFfiCalls();
	if (stage == STAGE_POSTDATAUPDATE_START || stage == STAGE_RENDER_START) {
		SyncFromCfg();
	}
	if (!items.empty() && Rage::Engine::Init()) {
		if (stage == STAGE_POSTDATAUPDATE_START) {
			Apply();
		}
		if (stage == STAGE_POSTDATAUPDATE_END || stage == STAGE_RENDER_START) {
			if (void* local = Rage::Engine::LocalPlayer()) {
				if (At<std::uint8_t>(local, off.lifeState) == 0) {
					ApplyAgent(local, At<int>(local, off.team));
				}
				if (stage == STAGE_RENDER_START) {
					ApplyResource(local);
				}
			}
		}
	}
	if (wantFullUpdate && clientState && *clientState) {
		wantFullUpdate = false;
		At<int>(*clientState, CLIENTSTATE_DELTA_TICK) = -1;
	}
	originalFrameStage(self, edx, stage);
}

bool __fastcall Inventory::EquipHook(void* self, void* edx, int team, int slot, std::uint64_t id, bool swap) {
	const auto item = items.find(id);
	if (item == items.end()) {
		if (equipped.erase({ team, slot })) {
			wantFullUpdate = true;
		}
		return originalEquip(self, edx, team, slot, id, swap);
	}
	if (void* inventory = LocalInventory(); inventory && slot != SLOT_MUSIC && slot != SLOT_FLAIR) {
		originalEquip(self, edx, team, slot, 0xF000000000000000ull | static_cast<std::uint16_t>(item->second.def), false);
		if (void* view = Virtual<void*(__thiscall*)(void*, int, int)>(inventory, 8)(inventory, team, slot)) {
			using SocDataFn = void*(__thiscall*)(void*);
			static const auto socData = reinterpret_cast<SocDataFn>(
				PatternScan(GetModuleHandleA(_("client.dll")), _("55 8B EC 83 E4 F0 83 EC 18 56 8B F1 57 8B 86")));
			if (void* econ = socData ? socData(view) : nullptr) {
				SoEvent(inventory, INVENTORY_SO_UPDATED, econ);
			}
		}
		++pendingDefaultEquips;
	}
	equipped[{ team, slot }] = id;
	wantFullUpdate = true;
	return originalEquip(self, edx, team, slot, id, swap);
}

void __fastcall Inventory::SoUpdatedHook(
	void* self, void* edx, std::uint64_t owner, std::uint32_t type, std::uint32_t pad, void* object, int event) {
	if (pendingDefaultEquips > 0 && object && Virtual<int(__thiscall*)(void*)>(object, 1)(object) == SO_TYPE_DEFAULT_EQUIPPED) {
		At<std::int16_t>(object, 0x10) = 0;
		--pendingDefaultEquips;
	}
	originalSoUpdated(self, edx, owner, type, pad, object, event);
}

int Inventory::RemapSequence(int def, int sequence) noexcept {
	const auto pick = [](int low, int high) {
		return low + std::rand() % (high - low + 1);
	};
	switch (def) {
	case 515:
		if (sequence == 0)
			return pick(0, 1);
		if (sequence == 12)
			return pick(13, 15);
		return sequence + 1;
	case 512:
		if (sequence == 2)
			return 1;
		if (sequence == 9)
			return pick(8, 9);
		if (sequence == 12)
			return pick(12, 13);
		if (sequence == 0 || sequence == 1)
			return sequence;
		return sequence - 1;
	case 516:
		if (sequence == 2)
			return 1;
		if (sequence == 3 || sequence == 4)
			return pick(2, 6);
		if (sequence == 9)
			return pick(11, 12);
		if (sequence == 10 || sequence == 11 || sequence == 12)
			return sequence + 3;
		if (sequence == 0 || sequence == 1)
			return sequence;
		return sequence + 2;
	case 514:
		if (sequence == 0 || sequence == 1)
			return sequence;
		if (sequence == 2)
			return 1;
		return sequence - 1;
	case 517:
	case 518:
	case 519:
	case 521:
	case 525:
		if (sequence == 0)
			return pick(0, 1);
		if (sequence == 12)
			return pick(13, 14);
		return sequence + 1;
	case 522:
		return sequence == 12 ? pick(12, 13) : sequence;
	case 523:
		return sequence == 12 ? pick(14, 15) : sequence;
	default:
		return sequence;
	}
}

void __cdecl Inventory::SequenceProxy(const void* data, void* viewModel, void* out) {
	if (!items.empty() && viewModel) {
		if (void* weapon = Rage::Engine::EntityFromHandle(At<std::uint32_t>(viewModel, off.vmWeapon))) {
			const int def = At<std::uint16_t>(weapon, off.def);
			const std::uint64_t id =
				(static_cast<std::uint64_t>(At<std::uint32_t>(weapon, off.idHigh)) << 32) | At<std::uint32_t>(weapon, off.idLow);
			if (def >= 500 && IsKnife(def) && items.count(id)) {
				int& sequence = *reinterpret_cast<int*>(const_cast<std::uint8_t*>(static_cast<const std::uint8_t*>(data)) + 8);
				sequence = RemapSequence(def, sequence);
			}
		}
	}
	originalSequence(data, viewModel, out);
}

bool Inventory::ReadNumber(void* luaState, int index, double& out) noexcept {
	if (reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS)(luaState, index) != LUA_TYPE_NUMBER)
		return false;
	const auto base = *reinterpret_cast<const double* const*>(static_cast<std::uint8_t*>(luaState) + 0x10);
	out = base[index - 1];
	return std::isfinite(out);
}

bool Inventory::Install() noexcept {
	const HMODULE module = GetModuleHandleA(_("client.dll"));
	client = Interface(_("client.dll"), _("VClient018"));
	entityList = Interface(_("client.dll"), _("VClientEntityList003"));
	modelInfo = Interface(_("engine.dll"), _("VModelInfoClient004"));
	stringTables = Interface(_("engine.dll"), _("VEngineClientStringTable001"));
	auto* managerRef = PatternScan(module, _("C7 05 ? ? ? ? ? ? ? ? BF ? ? ? ? BE"));
	auto* factoryRef = PatternScan(module, _("55 8B EC 83 EC 1C 8D 45 E4 C7 45"));
	auto* nameRef = PatternScan(module, _("E8 ? ? ? ? 8B 46 78 C1 E8 0A A8 01 74 13 8B 46 34"));
	auto* stateRef = PatternScan(GetModuleHandleA(_("engine.dll")), _("A1 ? ? ? ? 33 D2 6A 00 6A 00 33 C9 89 B0"));
	itemSystem = reinterpret_cast<decltype(itemSystem)>(PatternScan(module, _("A1 ? ? ? ? 85 C0 75 53")));
	setAttribute = reinterpret_cast<decltype(setAttribute)>(PatternScan(module, _("55 8B EC 83 E4 F8 83 EC 3C 53 8B 5D 08 56 57 6A")));
	findBaseTypeCache = reinterpret_cast<decltype(findBaseTypeCache)>(PatternScan(module, _("55 8B EC 51 53 56 8B D9 8D 45 08")));
	itemById = reinterpret_cast<decltype(itemById)>(PatternScan(module, _("55 8B EC 8B 55 08 83 EC 10 8B C2")));
	clearInventoryImage = reinterpret_cast<decltype(clearInventoryImage)>(PatternScan(module, _("55 8B EC 81 EC ? ? ? ? 57 8B F9 C7 47")));
	equipWearable = reinterpret_cast<decltype(equipWearable)>(PatternScan(module, _("55 8B EC 83 EC 10 53 8B 5D 08 57 8B F9")));
	initializeAttributes =
		reinterpret_cast<decltype(initializeAttributes)>(PatternScan(module, _("55 8B EC 83 E4 F8 83 EC 0C 53 56 8B F1 8B 86")));
	if (!client || !entityList || !modelInfo || !managerRef || !factoryRef || !nameRef || !stateRef || !itemSystem || !setAttribute ||
		!findBaseTypeCache || !itemById || !clearInventoryImage || !equipWearable || !initializeAttributes || !Rage::Engine::Init())
		return false;
	manager = *reinterpret_cast<void**>(managerRef + 2);
	createEconItem = *reinterpret_cast<decltype(createEconItem)*>(factoryRef + 0x14);
	setCustomName = reinterpret_cast<decltype(setCustomName)>(nameRef + 5 + *reinterpret_cast<std::int32_t*>(nameRef + 1));
	clientState = *reinterpret_cast<std::uint8_t***>(stateRef + 1);

	struct ClientClass {
		void* create;
		void* create_event;
		const char* name;
		void* table;
		ClientClass* next;
		int id;
	};

	for (auto* cls = Virtual<ClientClass*(__thiscall*)(void*)>(client, 8)(client); cls; cls = cls->next) {
		if (cls->name && std::strcmp(cls->name, _("CEconWearable")) == 0) {
			createWearable = reinterpret_cast<decltype(createWearable)>(cls->create);
		}
	}

	off.def = Rage::Engine::Netvar(_("DT_BaseCombatWeapon"), _("m_iItemDefinitionIndex"));
	off.idHigh = Rage::Engine::Netvar(_("DT_BaseCombatWeapon"), _("m_iItemIDHigh"));
	off.idLow = Rage::Engine::Netvar(_("DT_BaseCombatWeapon"), _("m_iItemIDLow"));
	off.account = Rage::Engine::Netvar(_("DT_BaseCombatWeapon"), _("m_iAccountID"));
	off.initialized = Rage::Engine::Netvar(_("DT_BaseCombatWeapon"), _("m_bInitialized"));
	off.ownerLow = Rage::Engine::Netvar(_("DT_BaseCombatWeapon"), _("m_OriginalOwnerXuidLow"));
	off.worldModel = Rage::Engine::Netvar(_("DT_BaseCombatWeapon"), _("m_hWeaponWorldModel"));
	off.modelIndex = Rage::Engine::Netvar(_("DT_BaseEntity"), _("m_nModelIndex"));
	off.myWeapons = Rage::Engine::Netvar(_("DT_CSPlayer"), _("m_hMyWeapons"));
	off.myWearables = Rage::Engine::Netvar(_("DT_CSPlayer"), _("m_hMyWearables"));
	off.viewModel = Rage::Engine::Netvar(_("DT_CSPlayer"), _("m_hViewModel[0]"));
	off.team = Rage::Engine::Netvar(_("DT_CSPlayer"), _("m_iTeamNum"));
	off.lifeState = Rage::Engine::Netvar(_("DT_CSPlayer"), _("m_lifeState"));
	off.body = Rage::Engine::Netvar(_("DT_CSPlayer"), _("m_nBody"));
	off.vmWeapon = Rage::Engine::Netvar(_("DT_BaseViewModel"), _("m_hWeapon"));
	off.musicId = Rage::Engine::Netvar(_("DT_CSPlayerResource"), _("m_nMusicID"));
	off.coinRank = Rage::Engine::Netvar(_("DT_CSPlayerResource"), _("m_nActiveCoinRank"));
	if (!createWearable || !off.def || !off.idHigh || !off.idLow || !off.account || !off.initialized || !off.ownerLow || !off.worldModel ||
		!off.modelIndex || !off.myWeapons || !off.myWearables || !off.viewModel || !off.team || !off.lifeState || !off.body ||
		!off.vmWeapon || !off.musicId || !off.coinRank)
		return false;

	void** sequenceProxy = Rage::Engine::NetvarProxy(_("DT_BaseViewModel"), _("m_nSequence"));
	if (!sequenceProxy)
		return false;
	originalSequence = reinterpret_cast<ProxyFn>(*sequenceProxy);
	*sequenceProxy = reinterpret_cast<void*>(&SequenceProxy);

	return SwapSlot(client, CLIENT_FRAME_STAGE_NOTIFY, reinterpret_cast<void*>(&FrameStageHook), originalFrameStage) &&
		SwapSlot(manager, MANAGER_EQUIP, reinterpret_cast<void*>(&EquipHook), originalEquip);
}

int __cdecl Inventory::NativeReady(void* luaState) noexcept {
	void* inventory = originalEquip ? LocalInventory() : nullptr;
	reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS)(luaState, inventory && TypeCache(inventory) ? 1 : 0);
	return 1;
}

int __cdecl Inventory::NativeAdd(void* luaState) noexcept {
	double def = 0, paint = 0, wear = 0, seed = 0, stattrak = -1, rarity = 0;
	if (!ReadNumber(luaState, 1, def) || !ReadNumber(luaState, 2, paint))
		return Fail(luaState, _("inventory_add: def and paint must be numbers"));
	ReadNumber(luaState, 3, wear);
	ReadNumber(luaState, 4, seed);
	ReadNumber(luaState, 5, stattrak);
	ReadNumber(luaState, 7, rarity);
	std::string name;
	if (reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS)(luaState, 6) == LUA_TYPE_STRING) {
		std::size_t length = 0;
		if (const char* text = reinterpret_cast<ToLStringFn>(LUA_TO_LSTRING_ADDRESS)(luaState, 6, &length)) {
			name.assign(text, length);
		}
	}
	std::string strings[2];
	for (int i = 0; i < 2; ++i) {
		if (reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS)(luaState, 8 + i) == LUA_TYPE_STRING) {
			std::size_t length = 0;
			if (const char* text = reinterpret_cast<ToLStringFn>(LUA_TO_LSTRING_ADDRESS)(luaState, 8 + i, &length)) {
				strings[i].assign(text, length);
			}
		}
	}
	Item_t item;
	item.def = static_cast<int>(def);
	item.paint = static_cast<int>(paint);
	item.wear = static_cast<float>(wear);
	item.seed = static_cast<int>(seed);
	item.stattrak = static_cast<int>(stattrak);
	item.rarity = static_cast<int>(rarity) & 15;
	item.name = name;
	item.stickers = strings[0];
	item.model = strings[1];
	const char* error = nullptr;
	const std::uint64_t id = AddItem(std::move(item), error);
	if (!id)
		return Fail(luaState, error);
	reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS)(luaState, static_cast<double>(id));
	return 1;
}

std::uint64_t Inventory::AddItem(Item_t item, const char*& error) noexcept {
	void* inventory = originalEquip ? LocalInventory() : nullptr;
	void* cache = inventory ? TypeCache(inventory) : nullptr;
	if (!cache) {
		error = _("inventory_add: no inventory yet");
		return 0;
	}
	HookInventory(inventory);
	const bool special = IsKnife(item.def) || GloveModel(item.def);
	const int quality = special ? 3 : item.stattrak >= 0 ? 9 : 4;

	void* econ = createEconItem();
	if (!econ) {
		error = _("inventory_add: CreateEconItem failed");
		return 0;
	}
	const std::uint64_t id = nextId++;
	At<std::uint64_t>(econ, 0x08) = id;
	At<std::uint64_t>(econ, 0x10) = 0;
	At<std::uint32_t>(econ, 0x1C) = static_cast<std::uint32_t>(Owner(inventory));
	At<std::uint32_t>(econ, 0x20) = static_cast<std::uint32_t>(id - FIRST_ITEM_ID + 1);
	At<std::uint16_t>(econ, 0x24) = static_cast<std::uint16_t>(item.def);
	At<std::uint16_t>(econ, 0x26) =
		static_cast<std::uint16_t>((At<std::uint16_t>(econ, 0x26) & ~0x79E0u) | (quality << 5) | (item.rarity << 11));
	if (item.def == DEF_MUSIC_KIT) {
		SetAttribute(econ, 166, &item.paint);
	} else if (item.paint > 0) {
		const float paintValue = static_cast<float>(item.paint), seedValue = static_cast<float>(item.seed);
		SetAttribute(econ, 6, &paintValue);
		SetAttribute(econ, 7, &seedValue);
		SetAttribute(econ, 8, &item.wear);
	}
	if (item.stattrak >= 0 && !GloveModel(item.def)) {
		const int type = 0;
		SetAttribute(econ, 80, &item.stattrak);
		SetAttribute(econ, 81, &type);
	}
	if (!item.name.empty()) {
		setCustomName(econ, item.name.c_str());
	}
	int stickerSlot = 0;
	for (const char* p = item.stickers.c_str(); *p && stickerSlot < 5; ++stickerSlot) {
		const int sticker = std::atoi(p);
		if (sticker > 0) {
			const float stickerWear = 0.f;
			SetAttribute(econ, 113 + 4 * stickerSlot, &sticker);
			SetAttribute(econ, 114 + 4 * stickerSlot, &stickerWear);
		}
		while (*p && *p != ',') {
			++p;
		}
		if (*p == ',') {
			++p;
		}
	}

	Virtual<void(__thiscall*)(void*, void*)>(cache, TYPE_CACHE_ADD)(cache, econ);
	SoEvent(inventory, INVENTORY_SO_CREATED, econ);
	if (void* view = itemById(inventory, static_cast<std::uint32_t>(id), static_cast<std::uint32_t>(id >> 32))) {
		clearInventoryImage(view);
	}
	item.econ = econ;
	item.id = id;
	items[id] = std::move(item);
	return id;
}

void Inventory::RemoveItem(std::uint64_t id) noexcept {
	const auto item = items.find(id);
	void* inventory = LocalInventory();
	if (item == items.end() || !inventory)
		return;
	for (auto it = equipped.begin(); it != equipped.end();) {
		it = it->second == item->first ? equipped.erase(it) : std::next(it);
	}
	SoEvent(inventory, INVENTORY_SO_DESTROYED, item->second.econ);
	if (void* cache = TypeCache(inventory)) {
		Virtual<void(__thiscall*)(void*, void*)>(cache, TYPE_CACHE_REMOVE)(cache, item->second.econ);
	}
	items.erase(item);
	wantFullUpdate = true;
}

int __cdecl Inventory::NativeRemove(void* luaState) noexcept {
	double id = 0;
	if (!ReadNumber(luaState, 1, id))
		return 0;
	RemoveItem(static_cast<std::uint64_t>(id));
	return 0;
}

int __cdecl Inventory::NativeAgentSet(void* luaState) noexcept {
	double team = 0;
	if (!ReadNumber(luaState, 1, team) || (team != 2 && team != 3))
		return Fail(luaState, _("agent_set: team must be 2 or 3"));
	const int side = static_cast<int>(team) - 2;
	std::uint8_t* on = FindCfg(CFG_AGENT[side]);
	std::uint8_t* index = FindCfg(CFG_AGENT_INDEX[side]);
	if (!on || !index)
		return Fail(luaState, _("agent_set: skeet's agent changer not found"));
	bool done = false;
	if (reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS)(luaState, 2) != LUA_TYPE_STRING) {
		on[0x10] = 0;
		done = true;
	} else if (const char* model = reinterpret_cast<ToLStringFn>(LUA_TO_LSTRING_ADDRESS)(luaState, 2, nullptr)) {
		const auto* list = reinterpret_cast<const char* const*>(CFG_AGENT_LISTS[side]);
		for (int i = 0; list[0] && i < (list[1] - list[0]) / 16 && !done; ++i) {
			if (const char* path = *reinterpret_cast<const char* const*>(list[0] + i * 16); path && _stricmp(path, model) == 0) {
				*reinterpret_cast<std::int32_t*>(index + 0x10) = i;
				on[0x10] = 1;
				done = true;
			}
		}
	}
	reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS)(luaState, done ? 1 : 0);
	return 1;
}

int __cdecl Inventory::NativeAgentDef(void* luaState) noexcept {
	int def = 0;
	if (reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS)(luaState, 1) == LUA_TYPE_STRING) {
		if (const char* model = reinterpret_cast<ToLStringFn>(LUA_TO_LSTRING_ADDRESS)(luaState, 1, nullptr)) {
			def = AgentDef(model);
		}
	}
	reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS)(luaState, def);
	return 1;
}

int __cdecl Inventory::NativeEquip(void* luaState) noexcept {
	double id = 0, team = 0, slot = 0;
	if (!manager || !ReadNumber(luaState, 1, id) || !ReadNumber(luaState, 2, team) || !ReadNumber(luaState, 3, slot))
		return 0;
	if (!items.count(static_cast<std::uint64_t>(id)))
		return 0;
	Virtual<bool(__thiscall*)(void*, int, int, std::uint64_t, bool)>(manager, MANAGER_EQUIP)(
		manager, static_cast<int>(team), static_cast<int>(slot), static_cast<std::uint64_t>(id), false);
	return 0;
}

int __cdecl Inventory::NativeItems(void* luaState) noexcept {
	std::string out;
	try {
		for (const auto& [id, item] : items) {
			char line[160];
			std::snprintf(line, sizeof(line), _("%.0f\t%d\t%d\t%.9g\t%d\t%d\t%d\t"), static_cast<double>(id), item.def, item.paint,
				item.wear, item.seed, item.stattrak, item.rarity);
			out += line;
			out += item.name;
			out += '\t';
			for (const auto& [key, equippedId] : equipped) {
				if (equippedId == id) {
					out += std::to_string(key.first) + _(":") + std::to_string(key.second) + _(",");
				}
			}
			out += '\t' + item.stickers + '\t' + item.model + '\n';
		}
	} catch (...) {
		return 0;
	}
	reinterpret_cast<PushStringFn>(LUA_PUSH_STRING_ADDRESS)(luaState, out.c_str());
	return 1;
}
