#pragma once

#include <Windows.h>
#include <string>
#include <algorithm>
#include <array>
#include <cfloat>
#include <climits>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <utility>
#include <vector>
#include "rage_sdk.hpp"
#include "rage_engine.hpp"
#include "Json/json.hpp"
#include "skCrypter.h"

namespace Rage::Aimbot {
	void Tick(std::uint8_t* obj, Ws_t* ws, void* cmd) noexcept;

	struct Probe_t {
		int target = -1;
		float damage = 0.f, hitchance = 0.f;
		bool hitchanceOk = false;
	};

	Probe_t ProbeFrom(std::uint8_t* obj, const Ws_t* ws, void* cmd, float eyeHeight) noexcept;
	const char* LastProbeStatus() noexcept;

	void OnShotMissed(const std::uint8_t* shot, int reason, const float* start, const float* dir) noexcept;

	const char* LastStatus() noexcept;
	bool InstallShiftPatches() noexcept;
	void KeepDischargeSend(Ws_t* ws, bool request) noexcept;
	void EndExploitExecute(Ws_t* ws) noexcept;
	int DischargeCmd() noexcept;
	int ExploitMenuMode() noexcept;
	bool ExploitCharge(int& charged, int& needed) noexcept;
	void SetDischargeAllowed(bool on) noexcept;
	void SetScopeOnFail(bool on) noexcept;
	void SetHitchanceSeeds(int seeds) noexcept;
	int HitchanceSeeds() noexcept;
	void HitchanceBench(bool exact, double& avgUs, double& maxUs, int& calls, bool reset) noexcept;
	bool DischargeAllowed() noexcept;
	void SetShotShiftLimit(int ticks) noexcept;
	void LimitShotShift(Ws_t* ws, const void* cmd) noexcept;
	int LastTarget() noexcept;

	std::string DebugWindow(const Ws_t* ws);
	std::string DebugRecords(const Ws_t* ws, int index);
	std::string DebugPlayers(const Ws_t* ws);
	std::string DebugConfig(std::uint8_t* obj, const Ws_t* ws);
	std::string DebugResolver(int index);

	struct ResolverInfo_t {
		bool ok = false;
		int misses = 0, lock = 0, side = 0, mode = 0;
		float lastMiss = 0.f;
	};

	ResolverInfo_t GetResolverInfo(int index) noexcept;

	constexpr std::uintptr_t CFG_ENABLED = 0x43467224u;
	constexpr std::uintptr_t CFG_TARGET_HITBOXES = 0x434691CCu;
	constexpr std::uintptr_t CFG_MULTIPOINT_KEY = 0x43469410u;
	constexpr std::uintptr_t CFG_AUTO_PENETRATION = 0x4346A3E0u;
	constexpr std::uintptr_t CFG_AUTO_SCOPE = 0x434693D4u;
	constexpr std::uintptr_t CFG_AUTO_FIRE = 0x43468410u;
	constexpr std::uintptr_t CFG_PREFER_BODY = 0x43467D70u;
	constexpr std::uintptr_t HOTKEY_TEST_TABLE = 0x434721C4u;
	constexpr std::uintptr_t HITGROUP_DAMAGE_MULT = 0x43474540u;
	constexpr std::uintptr_t HITCHANCE_SEED_ORDER = 0x4346FC50u;
	constexpr std::uintptr_t AIM_POINT_CMD_GLOBAL = 0x434759CCu;
	constexpr std::uintptr_t AIM_POINT_GLOBAL = 0x434759D0u;
	inline int lastTarget = -1;
	constexpr std::uintptr_t LAST_SHOT_CMD_GLOBAL = 0x434759C4u;
	constexpr std::uintptr_t PLAYER_LIST = 0x4347BE00u;
	constexpr std::uintptr_t FBD_INIT_ADDRESS = 0x433EB28Bu;
	constexpr std::uintptr_t AUTOWALL_ADDRESS = 0x43329D2Bu;
	constexpr std::uintptr_t AUTOWALL_FILTER_VTABLE = 0x43470404u;
	constexpr int IN_ATTACK = 1 << 0, IN_ATTACK2 = 1 << 11;
	constexpr std::size_t CMD_TICK_COUNT = 0x08, CMD_VIEWANGLES = 0x0C, CMD_BUTTONS = 0x30;
	constexpr float MAX_RANGE = 8192.f;
#pragma pack(push, 1)

	struct Trace_t {
		Engine::Vec_t start, end;
		Engine::Vec_t normal;
		float dist;
		std::uint8_t type, signbits, p[2];
		float fraction;
		int contents;
		std::uint16_t dispFlags;
		bool allSolid, startSolid;
		float fractionLeftSolid;
		const char* surfaceName;
		std::int16_t surfaceProps;
		std::uint16_t surfaceFlags;
		int hitgroup;
		std::int16_t physicsBone;
		std::uint16_t worldSurface;
		void* entity;
		int hitbox;
	};

	static_assert(sizeof(Trace_t) == 0x54);

	struct FireBulletData_t {
		std::uint8_t allowPenetration;
		std::uint8_t _01[3];
		std::uint32_t flags;
		float damage;

		struct {
			std::uint16_t itemId, pad;
			float penetration, range, rangeModifier, armorRatio, damage;
			int bullets;
		} winfo;

		int penCount;
		Trace_t trace;
		int impactCount;
		Engine::Vec_t impacts[5];
	};

	static_assert(offsetof(FireBulletData_t, trace) == 0x2C && offsetof(FireBulletData_t, impactCount) == 0x80);

	struct AutowallFilter_t {
		void* vtable;
		void* skip[4];
		std::uint32_t _14;
		std::uint32_t mask, mask2;
		float needDamage;
	};

#pragma pack(pop)
	using FbdInitFn = FireBulletData_t*(__thiscall*)(FireBulletData_t*, void*, std::uint8_t);
	using AutowallFn = int(__fastcall*)(
		void* local, const Engine::Vec_t* start, const Engine::Vec_t* end, AutowallFilter_t*, FireBulletData_t*);
	using HotkeyTestFn = bool(__fastcall*)(void*);

	__forceinline Engine::Vec_t Eye(const Ws_t* ws) noexcept {
		return { ws->eye.x, ws->eye.y, ws->eye.z };
	}

	template <typename T>
	T& At(std::uintptr_t address) noexcept {
		return *reinterpret_cast<T*>(address);
	}

	template <typename T>
	T& At(std::uint8_t* base, std::size_t offset) noexcept {
		return *reinterpret_cast<T*>(base + offset);
	}

	bool HotkeyActive(std::uintptr_t item) noexcept;
	float GroupMultiplier(int group) noexcept;

	__forceinline int GroupMaskBit(int hitbox, int group) noexcept {
		return hitbox == 11 || hitbox == 12 ? 0x200 : 1 << group;
	}

	float ScaleDamage(void* player, float damage, float armorRatio, int group) noexcept;

	struct Box_t {
		int index, group;
		Engine::Vec_t a, b;
		float radius;
		const Engine::Matrix3x4_t* bone;
		Engine::Vec_t mins, maxs;
	};

	bool RayHits(const Box_t& box, Engine::Vec_t eye, Engine::Vec_t dir, float range, float& fraction) noexcept;

	__forceinline float WeaponRange(const Ws_t* ws) noexcept {
		const float range = *reinterpret_cast<const float*>(ws->winfo + 0x08);
		return range > 0.f ? range : MAX_RANGE;
	}

	int ConVarInt(std::uintptr_t global, std::uint32_t key, int fallback) noexcept;

	struct Spread_t {
		float x, y;
	};

	constexpr int SPREAD_ENTRIES = 128;
	using SpreadTable = std::array<Spread_t, SPREAD_ENTRIES>;
	inline SpreadTable spread{}, spreadStopped{};
	float SpreadCurve(int itemId, int mode, float recoilIndex, float r) noexcept;

	__forceinline float StoppedInaccuracy(const Ws_t* ws) noexcept {
		return ws->cone - ws->spread;
	}

	struct SeedDraw_t {
		float r0, c0, s0, r1, c1, s1;
	};

	const std::array<SeedDraw_t, 256>& SeedDraws(bool patterns) noexcept;
	void BuildSpreadSeeds(const Ws_t* ws, float inaccuracy, const std::uint8_t* seeds, int count, Spread_t* out) noexcept;

	__forceinline void BuildSpread(const Ws_t* ws, float inaccuracy, SpreadTable& out) noexcept {
		BuildSpreadSeeds(ws, inaccuracy, reinterpret_cast<const std::uint8_t*>(HITCHANCE_SEED_ORDER), SPREAD_ENTRIES, out.data());
	}

	constexpr int GAME_SEEDS = 256;
	using FullSpread = std::array<Spread_t, GAME_SEEDS>;
	inline FullSpread spreadFull{}, spreadStoppedFull{};
	inline int hcSeeds = 64;
	const std::uint8_t* FullSeedOrder() noexcept;

	struct HcBench_t {
		double totalUs = 0, maxUs = 0;
		int calls = 0;
	};
	inline HcBench_t hcBench[2];

	int FirstGroup(
		const std::vector<Box_t>& boxes, Engine::Vec_t eye, Engine::Vec_t dir, float range, float* fractionOut = nullptr) noexcept;

	float ScanEstimate(const std::vector<Box_t>* sets, int setCount, Engine::Vec_t eye, Engine::Vec_t point, int pointGroup,
		float pointDamage, float minDamage, int bullets, float range) noexcept;

	struct Candidate_t {
		Engine::Vec_t pos;
		int hitbox = -1, group = -1;
		float damage = 0.f, hitchance = 0.f;
		float hitchanceStopped = 0.f;
		bool safe = false;
		bool needSafe = false;
		std::uint32_t pointFlags = 0;
		int tick = -1;
		float minDamage = 0.f;
		int health = 0;
		const LagRecord_t* record = nullptr;
		bool extrapolated = false;
	};

	__forceinline int TimeToTicks(float t, float interval) noexcept {
		return static_cast<int>(t / interval + 0.5f);
	}

	float LagLatency(const Ws_t* ws) noexcept;
	bool InWindow(const Ws_t* ws, int tickbase, int tick) noexcept;
	bool LagcompActive(const Ws_t* ws, int index) noexcept;
	void ApplyResolverRetag(const LagRecord_t* record) noexcept;

	struct ShotMemory_t {
		struct Entry_t {
			float yaw, time;
			int simTick;
			std::uint8_t side, mode;
			std::uint8_t crossed;
			std::uint8_t wrong;
			bool air, hit;
		};

		void* player = nullptr;
		std::uint8_t hitsSeen = 0;
		std::vector<Entry_t> pending, known;
	};

	inline ShotMemory_t shotMemory[65];
	float YawDiff(float a, float b) noexcept;
	void BuildBoxes(const Engine::StudioBox_t* studio, int count, const Engine::Matrix3x4_t* matrices, bool perHitbox,
		std::vector<Box_t>& out) noexcept;
	bool TellsPose(const LagRecord_t* r, std::uint32_t pointFlags) noexcept;
	std::uint8_t PosesCrossed(void* player, const LagRecord_t* r, Engine::Vec_t from, Engine::Vec_t dir) noexcept;

	__forceinline void Learn(ShotMemory_t& memory, const ShotMemory_t::Entry_t& entry) noexcept {
		if (entry.wrong == 0 || entry.wrong == 7)
			return;
		if (memory.known.size() >= 16) {
			memory.known.erase(memory.known.begin());
		}
		memory.known.push_back(entry);
	}

	ShotMemory_t& UpdateMemory(int index, const std::uint8_t* state) noexcept;
	void SetSituation(ShotMemory_t::Entry_t& e, int index, const LagRecord_t* r, Engine::Vec_t eye) noexcept;
	int RememberedMode(int index, const std::uint8_t* state, const LagRecord_t* r, Engine::Vec_t eye) noexcept;
	void SkipRuledOutModes(LagRecord_t* r, int index, Engine::Vec_t eye) noexcept;

	struct Window_t {
		int earliest, latest, dead;
		float now, lat;
	};

	Window_t LagWindow(const Ws_t* ws) noexcept;
	bool MatricesUsable(const LagRecord_t* record) noexcept;
	int ValidRecords(int index, const Ws_t* ws, const LagRecord_t* out[32]) noexcept;
	bool FallbackTick(std::uint8_t* obj, int index, const Ws_t* ws, int& tick) noexcept;
	bool RestoreRecord(std::uint8_t* obj, Ws_t* ws, void* player, int index, int tick, LagRecord_t& out, std::uint32_t& outFlags) noexcept;

	struct Overshoot_t {
		int seenTick = INT_MIN;
		float seenLby = 0.f;
		const LagRecord_t* record = nullptr;
		int tick = INT_MIN;
		float extra = 0.f;
		HbMatrices mat{};
	};

	inline Overshoot_t overshoot[65];
	constexpr bool USE_OVERSHOOT = false;
	constexpr bool USE_EXTRAPOLATION_FILTER = false;

	__forceinline float YawDiff(float a, float b) noexcept {
		return std::remainder(a - b, 360.f);
	}

	const HbMatrices& PoseMatrices(int index, const LagRecord_t* record) noexcept;
	void ObserveOvershoot(int index, void* player) noexcept;
	bool Extrapolate(Ws_t* ws, void* player, LagRecord_t& out) noexcept;
	bool ExtrapolationPredictable(int index, const LagRecord_t& out) noexcept;
	int ChooseRecords(std::uint8_t* obj, const LagRecord_t* const valid[32], int count, const LagRecord_t* out[5]) noexcept;
	void BuildBoxes(const Engine::StudioBox_t* studio, int count, const Engine::Matrix3x4_t* matrices, bool perHitbox,
		std::vector<Box_t>& out) noexcept;
	const Engine::Matrix3x4_t* Matrices(const HbMatrices& m) noexcept;

	inline struct {
		bool set;
		int ret;
		float damage;
		int hitPlayer, hitAny, hitgroup;
		float fraction;
		std::uint32_t flags;
		float need;
	} awProbe{};

	float Damage(Ws_t* ws, void* local, void* player, Engine::Vec_t point, int group, float minDamage) noexcept;
	bool MultipointPoint(std::uint8_t* obj, const Ws_t* ws, Engine::Vec_t center, Engine::Vec_t offset, Engine::Vec_t& out) noexcept;
	int AutoMinDamage(const Ws_t* ws, int health, float weaponDamage) noexcept;
	inline char status[512]{};
	float RequiredHitchance(std::uint8_t* obj, const Ws_t* ws) noexcept;
	bool Pick(std::uint8_t* obj, Ws_t* ws, void* cmd, Candidate_t& best, int& bestIndex, int onlyIndex = 0, int maxRecords = 5) noexcept;
	bool SafeSetHit(
		const std::vector<Box_t>& set, Engine::Vec_t eye, Engine::Vec_t dir, float range, int pointGroup, float minMult) noexcept;
	float ApproxFinalHitchance(std::uint8_t* obj, Ws_t* ws, const Candidate_t& c, int index, float required, bool early) noexcept;

	float NativeHitchance(std::uint8_t* obj, Ws_t* ws, const Candidate_t& c, int index, float required, bool early, const SpreadTable& now,
		const SpreadTable& stopped) noexcept;

	float ExactHitchance(std::uint8_t* obj, Ws_t* ws, const Candidate_t& c, int index, float required, bool early) noexcept;
	float FinalHitchance(std::uint8_t* obj, Ws_t* ws, const Candidate_t& c, int index, float required, bool early) noexcept;
	inline char probeStatus[sizeof(status)]{};

	bool PickQuiet(
		std::uint8_t* obj, Ws_t* ws, void* cmd, Candidate_t& best, int& index, int onlyIndex = 0, char* scanStatus = nullptr) noexcept;

	float MinInaccuracy(const Ws_t* ws) noexcept;
	float ScopedHitchance(std::uint8_t* obj, const Ws_t* ws, const Candidate_t& c, int index, float required) noexcept;
	inline float simAccurate = -1.f, simSpeed0 = -1.f;
	inline int simFail = 0;
	float __cdecl AccurateSpeed(void*);
	int SimulateBrake(Ws_t* ws, std::uint8_t (&state)[0x140]) noexcept;
	bool HittableOnceBraked(std::uint8_t* obj, Ws_t* ws, void* cmd, int target, float requiredHc) noexcept;
	void ForceFakeDuck(const Ws_t* ws, int target) noexcept;
	inline int shiftLimit = 0;
	inline int shiftUsed = 0;
	inline void* exploitObject = nullptr;
	inline int shiftClampState = 0;
	inline bool dischargeAllowed = true;
	inline bool scopeOnFail = false;
	inline bool extraFullStop = false;
	void Slot7Clamp();
	void Slot5Clamp();
	void StopDecisionOr();
	inline bool partialChargePatched = false;
	void ChargeCompareEax();
	void ChargeCompareEcx();

	template <std::size_t N>
	bool PatchCall(std::uintptr_t address, const std::uint8_t (&original)[N], void (*stub)()) noexcept {
		auto* target = reinterpret_cast<std::uint8_t*>(address);
		if (std::memcmp(target, original, N) != 0)
			return false;
		std::uint8_t code[N];
		std::memset(code, 0x90, N);
		code[0] = 0xE8;
		const auto relative = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(stub) - (address + 5));
		std::memcpy(code + 1, &relative, 4);
		DWORD old{};
		if (!VirtualProtect(target, N, PAGE_EXECUTE_READWRITE, &old))
			return false;
		std::memcpy(target, code, N);
		VirtualProtect(target, N, old, &old);
		FlushInstructionCache(GetCurrentProcess(), target, N);
		return true;
	}

	bool InstallShiftClamp() noexcept;
	std::uint8_t* ExploitObject() noexcept;
	constexpr int DISCHARGE_MIN_BRAKE_TICKS = 3;
	inline int dischargeCmd = -1;
	inline bool dischargedTick = false;
	inline int dischargedTicks = 0;
	inline const char* dischargeWhy = _("-");
	inline int dischargeBrake = -1;
	bool DischargeStop(Ws_t* ws, bool canFireNow, bool onGround) noexcept;
	void QuickStop(std::uint8_t* obj, Ws_t* ws, void* cmd, const Candidate_t& best, int target, float requiredHc) noexcept;
	void RecordShot(std::uint8_t* obj, Ws_t* ws, const Candidate_t& best, int index) noexcept;
	inline int shotShiftLimit = 0;

	inline struct {
		int left = 0;
		int startCmd = 0;
	} stopTrace;

	void TraceStop(std::uint8_t* obj, const Ws_t* ws) noexcept;
	using json = nlohmann::json;

	__forceinline json Xyz(const Engine::Vec_t& v) {
		return json::array({ v.x, v.y, v.z });
	}

	std::string HexFlags(std::uint32_t value);

}
