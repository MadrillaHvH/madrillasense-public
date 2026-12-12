#pragma once

#include <Windows.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include "pattern_scan.hpp"
#include "skCrypter.h"

namespace Inventory {
	bool Install() noexcept;

	int __cdecl NativeReady(void* luaState) noexcept;
	int __cdecl NativeAdd(void* luaState) noexcept;
	int __cdecl NativeRemove(void* luaState) noexcept;
	int __cdecl NativeEquip(void* luaState) noexcept;
	int __cdecl NativeItems(void* luaState) noexcept;
	int __cdecl NativeAgentSet(void* luaState) noexcept;
	int __cdecl NativeAgentDef(void* luaState) noexcept;

	constexpr std::uintptr_t LUA_TYPE_ADDRESS = 0x4343654Au;
	constexpr std::uintptr_t LUA_TO_LSTRING_ADDRESS = 0x43435597u;
	constexpr std::uintptr_t LUA_PUSH_STRING_ADDRESS = 0x434370E4u;
	constexpr std::uintptr_t LUA_PUSH_NUMBER_ADDRESS = 0x4343525Fu;
	using TypeFn = int(__cdecl*)(void*, int);
	using ToLStringFn = const char*(__cdecl*)(void*, int, std::size_t*);
	using PushStringFn = void(__cdecl*)(void*, const char*);
	using PushNumberFn = void(__cdecl*)(void*, double);
	constexpr int LUA_TYPE_NUMBER = 3, LUA_TYPE_STRING = 4;
	constexpr std::uintptr_t CFG_LIST_HEAD = 0x434798BCu;
	constexpr std::uint32_t CFG_WEAPON_SKINS = 0xB6218FECu;
	constexpr std::uint32_t CFG_KNIFE[2] = { 0xD347BC87u, 0xD4F2A320u }, CFG_KNIFE_MODEL[2] = { 0xE0BDA969u, 0xB3C4B6CAu };
	constexpr std::uint32_t CFG_GLOVE[2] = { 0x3A8EF907u, 0xE5249CA0u }, CFG_GLOVE_MODEL[2] = { 0x7439E8B5u, 0x5101537Eu };
	constexpr std::uint32_t CFG_GLOVE_SKIN[2] = { 0xE13F61E0u, 0x7CFD0011u };
	constexpr std::uint32_t CFG_AGENT[2] = { 0x191A5A61u, 0x6CAF4832u }, CFG_AGENT_INDEX[2] = { 0x3EB3F20Bu, 0x8191D9BCu };
	constexpr std::uintptr_t CFG_AGENT_LISTS[2] = { 0x43479078u, 0x43479088u };
	constexpr int CFG_KNIFE_ENTRY[2] = { 59, 42 };
	constexpr int CFG_KNIFE_DEFS[] = { 500, 505, 506, 507, 508, 509, 512, 514, 515, 516, 517, 518, 519, 520, 521, 522, 523, 525, 503 };
	constexpr std::uintptr_t CFG_WEAR_K1 = 0x43470514u, CFG_WEAR_K2 = 0x4346F908u, CFG_WEAR_K3 = 0x4347275Cu;
	constexpr std::size_t CLIENT_FRAME_STAGE_NOTIFY = 37;
	constexpr std::size_t MANAGER_EQUIP = 20, MANAGER_LOCAL_INVENTORY = 23;
	constexpr std::size_t INVENTORY_SO_CREATED = 0, INVENTORY_SO_UPDATED = 1, INVENTORY_SO_DESTROYED = 2;
	constexpr std::size_t INVENTORY_OWNER = 0x08, INVENTORY_SOC = 0xB4;
	constexpr std::size_t TYPE_CACHE_ADD = 1, TYPE_CACHE_REMOVE = 3;
	constexpr std::size_t SCHEMA_ATTRIBUTE_DEFINITION = 27;
	constexpr std::size_t ENTLIST_HIGHEST_INDEX = 6;
	constexpr std::size_t MODELINFO_GET_INDEX = 2;
	constexpr std::size_t ENTITY_SET_MODEL_INDEX = 75;
	constexpr std::size_t NETWORKABLE_RELEASE = 1;
	constexpr std::size_t CLIENTSTATE_DELTA_TICK = 0x174;
	constexpr std::size_t NETWORKABLE_CLIENT_CLASS = 2, NETWORKABLE_ENTINDEX = 10;
	constexpr std::size_t STRINGTABLES_FIND = 3, STRINGTABLE_ADD = 8;
	constexpr int STAGE_POSTDATAUPDATE_START = 2, STAGE_POSTDATAUPDATE_END = 3, STAGE_RENDER_START = 5;
	constexpr int SLOT_KNIFE = 0, SLOT_AGENT = 38, SLOT_GLOVES = 41, SLOT_MUSIC = 54, SLOT_FLAIR = 55;
	constexpr int DEF_MUSIC_KIT = 1314;
	constexpr int SO_TYPE_DEFAULT_EQUIPPED = 0x2B;
	constexpr std::uint64_t FIRST_ITEM_ID = 1000000000000ull;

	struct Item_t {
		void* econ = nullptr;
		std::uint64_t id = 0;
		int def = 0, paint = 0, seed = 0, stattrak = -1, rarity = 0;
		float wear = 0.f;
		std::string name;
		std::string stickers;
		std::string model;
		bool fromCfg = false;
	};

	inline std::map<std::uint64_t, Item_t> items;
	inline std::map<std::pair<int, int>, std::uint64_t> equipped;
	inline std::uint64_t nextId = FIRST_ITEM_ID;
	inline int pendingDefaultEquips = 0;
	inline bool wantFullUpdate = false;
	inline void* manager = nullptr;
	inline void* client = nullptr;
	inline void* entityList = nullptr;
	inline void* modelInfo = nullptr;
	inline void* stringTables = nullptr;
	inline std::uint8_t** clientState = nullptr;
	inline void*(__stdcall* createEconItem)() = nullptr;
	inline void*(__stdcall* itemSystem)() = nullptr;
	inline void(__thiscall* setAttribute)(void* item, void* definition, const void* value) = nullptr;
	inline void(__thiscall* setCustomName)(void* item, const char* name) = nullptr;
	inline void*(__thiscall* findBaseTypeCache)(void* soc, int type) = nullptr;
	inline void*(__thiscall* itemById)(void* inventory, std::uint32_t low, std::uint32_t high) = nullptr;
	inline void(__thiscall* clearInventoryImage)(void* view) = nullptr;
	inline int(__thiscall* equipWearable)(void* wearable, void* owner) = nullptr;
	inline void(__thiscall* initializeAttributes)(void* wearable) = nullptr;
	inline void*(__cdecl* createWearable)(int entry, int serial) = nullptr;
	using EquipFn = bool(__fastcall*)(void*, void*, int, int, std::uint64_t, bool);
	using SoFn = void(__fastcall*)(void*, void*, std::uint64_t, std::uint32_t, std::uint32_t, void*, int);
	using FrameStageFn = void(__fastcall*)(void*, void*, int);
	using ProxyFn = void(__cdecl*)(const void* data, void* object, void* out);
	inline EquipFn originalEquip = nullptr;
	inline SoFn originalSoUpdated = nullptr;
	inline FrameStageFn originalFrameStage = nullptr;
	inline ProxyFn originalSequence = nullptr;

	struct Offsets_t {
		int def, idHigh, idLow, account, initialized, ownerLow, worldModel, modelIndex;
		int myWeapons, myWearables, viewModel, team, lifeState, body, vmWeapon;
		int musicId, coinRank;
	};
	inline Offsets_t off{};

	template <typename T>
	T& At(void* base, std::size_t offset) {
		return *reinterpret_cast<T*>(static_cast<std::uint8_t*>(base) + offset);
	}

	template <typename Fn>
	Fn Virtual(void* object, std::size_t slot) {
		return reinterpret_cast<Fn>((*reinterpret_cast<void***>(object))[slot]);
	}

	void* Interface(const char* module, const char* name) noexcept;

	template <typename Fn>
	bool SwapSlot(void* object, std::size_t slot, void* replacement, Fn& original) noexcept {
		void** entry = *reinterpret_cast<void***>(object) + slot;
		DWORD oldProtection{};
		if (!VirtualProtect(entry, sizeof(void*), PAGE_READWRITE, &oldProtection))
			return false;
		original = reinterpret_cast<Fn>(*entry);
		*entry = replacement;
		DWORD ignored{};
		VirtualProtect(entry, sizeof(void*), oldProtection, &ignored);
		return true;
	}

	__forceinline void* LocalInventory() noexcept {
		return manager ? Virtual<void*(__thiscall*)(void*)>(manager, MANAGER_LOCAL_INVENTORY)(manager) : nullptr;
	}

	__forceinline std::uint64_t Owner(void* inventory) noexcept {
		return At<std::uint64_t>(inventory, INVENTORY_OWNER);
	}

	__forceinline void* TypeCache(void* inventory) noexcept {
		void* soc = At<void*>(inventory, INVENTORY_SOC);
		return soc ? findBaseTypeCache(soc, 1) : nullptr;
	}

	__forceinline void SoEvent(void* inventory, std::size_t slot, void* object) noexcept {
		const std::uint64_t owner = Owner(inventory);
		const std::uint32_t type = At<std::uint32_t>(inventory, INVENTORY_OWNER + 8);
		Virtual<SoFn>(inventory, slot)(inventory, nullptr, owner, type, 0, object, 4);
	}

	__forceinline void SetAttribute(void* item, int index, const void* value) noexcept {
		void* schema = Virtual<void*(__thiscall*)(void*)>(itemSystem(), 0)(itemSystem());
		if (void* definition = Virtual<void*(__thiscall*)(void*, int)>(schema, SCHEMA_ATTRIBUTE_DEFINITION)(schema, index)) {
			setAttribute(item, definition, value);
		}
	}

	__forceinline bool IsKnife(int def) noexcept {
		return def == 42 || def == 59 || (def >= 500 && def <= 526);
	}

	const char* KnifeModel(int def) noexcept;
	const char* GloveModel(int def) noexcept;

	__forceinline int ModelIndex(const char* path) noexcept {
		return Virtual<int(__thiscall*)(void*, const char*)>(modelInfo, MODELINFO_GET_INDEX)(modelInfo, path);
	}

	const Item_t* Equipped(int team, int slot) noexcept;

	__forceinline std::uint64_t IdOf(const Item_t* item) noexcept {
		return item->id;
	}

	void PointAt(void* entity, const Item_t& item, std::uint32_t account) noexcept;
	inline void* gloveWearable = nullptr;
	void ApplyGloves(void* local, int team, std::uint32_t account) noexcept;
	int PrecachedModel(const char* path) noexcept;
	void ApplyAgent(void* local, int team) noexcept;
	void ApplyResource(void* local) noexcept;
	void Apply() noexcept;
	std::uint64_t AddItem(Item_t item, const char*& error) noexcept;
	void RemoveItem(std::uint64_t id) noexcept;
	inline std::map<std::string, std::uint64_t> cfgItems;
	inline std::uint64_t cfgEquipped[2][3] = {};
	inline DWORD nextSync = 0;
	int AgentDef(const std::string& model) noexcept;
	std::uint8_t* FindCfg(std::uint32_t hash) noexcept;
	void SyncFromCfgUnsafe();

	__forceinline void SyncFromCfgCaught() noexcept {
		try {
			SyncFromCfgUnsafe();
		} catch (...) {
			nextSync = GetTickCount() + 1000;
		}
	}

	void SyncFromCfg() noexcept;
	void AllowFfiCalls();
	void __fastcall FrameStageHook(void* self, void* edx, int stage);
	bool __fastcall EquipHook(void* self, void* edx, int team, int slot, std::uint64_t id, bool swap);
	void __fastcall SoUpdatedHook(
		void* self, void* edx, std::uint64_t owner, std::uint32_t type, std::uint32_t pad, void* object, int event);
	int RemapSequence(int def, int sequence) noexcept;
	void __cdecl SequenceProxy(const void* data, void* viewModel, void* out);
	inline bool soHooked = false;

	__forceinline bool HookInventory(void* inventory) noexcept {
		if (soHooked)
			return true;
		soHooked = SwapSlot(inventory, INVENTORY_SO_UPDATED, reinterpret_cast<void*>(&SoUpdatedHook), originalSoUpdated);
		return soHooked;
	}

	bool ReadNumber(void* luaState, int index, double& out) noexcept;

	__forceinline int Fail(void* luaState, const char* message) noexcept {
		reinterpret_cast<PushStringFn>(LUA_PUSH_STRING_ADDRESS)(luaState, nullptr);
		reinterpret_cast<PushStringFn>(LUA_PUSH_STRING_ADDRESS)(luaState, message);
		return 2;
	}

	std::uint64_t AddItem(Item_t item, const char*& error) noexcept;
	void RemoveItem(std::uint64_t id) noexcept;

}
