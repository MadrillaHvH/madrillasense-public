#pragma once

#include <Windows.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <utility>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include "rage_sdk.hpp"
#include "rage_aimbot.hpp"
#include "pattern_scan.hpp"
#include "skCrypter.h"

namespace Rage {
	bool Install() noexcept;

	struct Overrides_t {
		int minDamage = -1;
		int hitchance = -1;
	};

	Overrides_t& GetOverrides() noexcept;

	using TickFn = void (*)(std::uint8_t* obj, Ws_t* ws, void* cmd);
	void SetPreTick(TickFn fn) noexcept;
	void SetPostTick(TickFn fn) noexcept;

	using ShotFn = void (*)(int targetIndex, const Target_t* target, const Ws_t* ws);
	void SetOnShot(ShotFn fn) noexcept;

	using AnimFn = void (*)(void* obj, void* player);
	void SetPreAnim(AnimFn fn) noexcept;
	void SetPostAnim(AnimFn fn) noexcept;

	std::uint8_t* Object() noexcept;

	void SetOwnRage(bool enabled) noexcept;
	bool OwnRage() noexcept;

	int __cdecl NativeOverride(void* luaState) noexcept;
	int __cdecl NativeTargetDamage(void* luaState) noexcept;
	int TargetMinDamage(int index) noexcept;
	bool ChokeHoldRequested() noexcept;
	int __cdecl NativeRageMode(void* luaState) noexcept;
	int __cdecl NativeManualFire(void* luaState) noexcept;
	int __cdecl NativeForceShot(void* luaState) noexcept;
	int __cdecl NativeDtShotTicks(void* luaState) noexcept;
	int __cdecl NativeDischargeStop(void* luaState) noexcept;
	int __cdecl NativeRageStatus(void* luaState) noexcept;
	int __cdecl NativeLastShot(void* luaState) noexcept;
	int __cdecl NativeCmdShootPos(void* luaState) noexcept;
	int __cdecl NativeStandingProbe(void* luaState) noexcept;
	int __cdecl NativeHoldChoke(void* luaState) noexcept;
	int __cdecl NativeMassiveFake(void* luaState) noexcept;
	int __cdecl NativeFakewalk(void* luaState) noexcept;
	int __cdecl NativeResolverInfo(void* luaState) noexcept;
	int __cdecl NativeSkeetState(void* luaState) noexcept;
	int __cdecl NativeScopeOnFail(void* luaState) noexcept;
	int __cdecl NativeHcSeeds(void* luaState) noexcept;
	int __cdecl NativeHcBench(void* luaState) noexcept;
	int __cdecl NativeExploitState(void* luaState) noexcept;
	int __cdecl NativeNetInfo(void* luaState) noexcept;
	int __cdecl NativeServerHitboxes(void* luaState) noexcept;
	int __cdecl NativeFakeLatency(void* luaState) noexcept;

	constexpr std::size_t RAGE_SLOT = 4;
	constexpr std::size_t ANIM_SLOT = 2;
	constexpr std::uintptr_t LUA_TYPE_ADDRESS = 0x4343654Au;
	constexpr std::uintptr_t LUA_PUSH_NUMBER_ADDRESS = 0x4343525Fu;
	using TypeFn = int(__cdecl*)(void*, int);
	using PushNumberFn = void(__cdecl*)(void*, double);
	constexpr int LUA_TYPE_NUMBER = 3;
	constexpr int LUA_TYPE_BOOLEAN = 1;
	constexpr int LUA_TYPE_NONE = -1;
	constexpr std::uintptr_t LUA_PUSH_STRING_ADDRESS = 0x434370E4u;
	using PushStringFn = void(__cdecl*)(void*, const char*);
	using RageFn = void(__fastcall*)(void* rage, Ws_t* ws, void* local, void* cmd);
	using AnimCallFn = int(__fastcall*)(void* obj, void* player, int arg);
	inline RageFn originalRage = nullptr;
	inline AnimCallFn originalAnim = nullptr;
	inline Overrides_t overrides;
	inline float lastLerp = 1.f / 32.f;
	bool InstallFakeLatency() noexcept;
	inline TickFn preTick = nullptr, postTick = nullptr;
	inline ShotFn onShot = nullptr;
	inline AnimFn preAnim = nullptr, postAnim = nullptr;
	inline std::atomic<std::uint8_t*> rageObject{ nullptr };
	inline std::atomic<bool> ownRage{ false };
	inline std::atomic<bool> manualFire{ false }, manualClick{ false };
	inline int manualHeldCmd = 0;
	inline std::atomic<int> forceHc{ -1 };
	inline std::atomic<float> forceAccuracy{ 2.f }, lastAccuracy{ 0.f };
	inline std::atomic<bool> forceActive{ false };
	inline std::atomic<bool> cmdShootPos{ false };
	inline std::atomic<bool> standingProbe{ false };
	inline Aimbot::Probe_t lastProbe;
	constexpr float STANDING_EYE_HEIGHT = 64.f;
	inline std::atomic<bool> holdChoke{ false };
	constexpr std::uintptr_t G_MOVE_FLAGS = 0x434759C0u;
	constexpr std::uint32_t MOVE_FLAG_SEND = 0x200;
	constexpr std::int32_t MAX_HELD_CHOKE = 14;
	constexpr std::uintptr_t FAKELAG_VTABLE = 0x43470390u;
	constexpr std::size_t FAKELAG_SLOT = 4, FAKELAG_ON_SHOT_SLOT = 6;
	inline RageFn originalFakelag = nullptr, originalFakelagOnShot = nullptr;
	inline const Ws_t* heldWs = nullptr;
	inline std::int32_t heldCmd = -1;

	__forceinline void ApplyHold(Ws_t* ws) noexcept {
		if (!ws || ws != heldWs || ws->cmdNumber != heldCmd || !ws->sendpacket || ws->choked >= MAX_HELD_CHOKE)
			return;
		*ws->sendpacket = false;
		*reinterpret_cast<std::uint32_t*>(G_MOVE_FLAGS) &= ~MOVE_FLAG_SEND;
	}

	inline std::atomic<int> massiveSide{ 0 }, massiveChoke{ 15 }, massiveOffset{ 120 };
	inline int massiveCmd = -1, massiveApplied = 0;
	inline bool massiveActive = false;
	constexpr std::uintptr_t AA_VTABLE = 0x4346F2E0u;
	constexpr std::size_t AA_SLOT = 4;
	constexpr std::uintptr_t BODY_YAW_MODE = 0x434685B8u;
	inline RageFn originalAa = nullptr;
	inline bool bodySuspended = false;
	inline int bodySaved = 0;
	inline std::atomic<int> fakewalkChoke{ 0 };
	inline bool fakewalkActive = false;
	void ApplyMassiveChoke(Ws_t* ws, const void* cmd) noexcept;
	int FakewalkLimit(int wanted) noexcept;
	void ApplyFakewalkChoke(Ws_t* ws, const void* cmd) noexcept;
	void __fastcall AaHook(void* aa, Ws_t* ws, void* local, void* cmd);
	void __fastcall FakelagHook(void* fakelag, Ws_t* ws, void* local, void* cmd);
	void __fastcall FakelagOnShotHook(void* fakelag, Ws_t* ws, void* local, void* cmd);
	constexpr std::uintptr_t EXPLOIT_VTABLE = 0x4346EDD4u;
	constexpr std::size_t EXPLOIT_EXECUTE_SLOT = 7;
	inline RageFn originalExploitExecute = nullptr;
	void __fastcall ExploitExecuteHook(void* e, Ws_t* ws, void* local, void* cmd);
	constexpr std::size_t RAGE_SHOT_SLOT = 6;
	constexpr std::uintptr_t G_SHOT_ANGLES_REC = 0x434759DCu;
	inline RageFn originalRageShot = nullptr;
	void __fastcall RageShotHook(void* rage, Ws_t* ws, void* local, void* cmd);

	struct LastShot_t {
		int target = -1, cmd = 0, damage = 0, hitgroup = 0;
		float hitchance = 0.f;
	};
	inline LastShot_t lastShot;

	inline int lastRageTarget = -1;
	int RageTarget(const Target_t* shot) noexcept;
	inline std::uint32_t lastRageFlags = 0;
	inline bool scopeOnFail = false;
	inline float lastWeaponDamage = 0.f;
	constexpr std::uint32_t RAGE_FLAG_HC_FAILED = 0x40;

	template <typename T>
	T& At(std::uint8_t* base, std::size_t offset) noexcept {
		return *reinterpret_cast<T*>(base + offset);
	}

	constexpr std::size_t PLAYER_ANIMSTATE = 0x9960, PLAYER_LAYERS = 0x29A0, PLAYER_POSES = 0x2778;
	constexpr std::size_t PLAYER_LAST_BONE_SETUP_TIME = 0x2928, PLAYER_MODEL_BONE_COUNTER = 0x2690;
	constexpr std::size_t ANIMSTATE_SIZE = 0x348, ANIMSTATE_LAST_UPDATE_TIME = 0x6C;
	constexpr std::size_t LAYERS_SIZE = 13 * 0x38, POSES_SIZE = 24 * sizeof(float);
	constexpr std::size_t CMD_PITCH = 0x0C, CMD_YAW = 0x10;
	constexpr std::uintptr_t SHOOT_POS_ADDRESS = 0x433B5BC4u;
	constexpr std::uintptr_t AA_PITCH_COMBO = 0x43467F60u;
	constexpr std::uintptr_t ANIMSTATE_UPDATE_WRAP = 0x433A0F80u;
	constexpr std::uintptr_t G_PFN_ANIMSTATE_UPDATE = 0x434693F0u;
	constexpr std::uintptr_t G_PB_ENABLE_INVALIDATE_BONE_CACHE = 0x43467B24u;
	using UpdateWrapFn = void(__vectorcall*)(void* animstate, void* edx, float xmm0, float pitch, float yaw);
	using ShootPosFn = void(__fastcall*)(Ws_t* ws, void* player, void* cmd);

	__forceinline bool UpdateAvailable() noexcept {
		return *reinterpret_cast<void**>(G_PFN_ANIMSTATE_UPDATE) != nullptr;
	}

	struct Shadow_t {
		std::uint8_t animstate[ANIMSTATE_SIZE], layers[LAYERS_SIZE], poses[POSES_SIZE];
		const void* player = nullptr;
		std::int32_t nextCmd = -1;
	};
	inline Shadow_t shadow;

	void RebuildShootPosition(Ws_t* ws, void* cmd) noexcept;
	void LogStatus(const Ws_t* ws, std::uint8_t* object, const char* line) noexcept;

	struct ExploitState_t {
		int cmd = 0, mode = 0, choked = 0, defensive = 0, charged = 0;
		bool shiftWindow = false, swappedShot = false, recentShot = false;
	};
	inline ExploitState_t exploit;

	inline int maxTickbase = 0;
	void CaptureExploit(const Ws_t* ws) noexcept;
	void NativeTargetUpdate(Ws_t* ws, void* local, void* cmd) noexcept;
	bool HeadshotOnly() noexcept;
	std::uint32_t PrologueBits(std::uint8_t* object, const Ws_t* ws) noexcept;

	__forceinline void NativeVisualizeScan(std::uint8_t* object, Ws_t* ws, void* local, void* cmd) noexcept {
		if (!ws->weapon)
			return;
		using ScanFn = void(__fastcall*)(void* obj, void* edx, Ws_t* ws, void* local, void* cmd);
		reinterpret_cast<ScanFn>(0x433320D4u)(object, nullptr, ws, local, cmd);
	}

	void __fastcall RageHook(void* rage, Ws_t* ws, void* local, void* cmd);
	inline std::atomic<int> targetMinDamage[65];

	using ScanFn = int(__fastcall*)(void* obj, void* edx, Ws_t* ws, void* unused1, void* player, void* unused2, std::uint32_t restoreFlags,
		Target_t* t, volatile std::uint32_t* doneBits, int tIndex);

	inline ScanFn originalScan = nullptr;
	constexpr std::uintptr_t SCAN_RECORD_ADDRESS = 0x4335CD37u;
	constexpr std::uint8_t SCAN_PROLOGUE[12] = { 0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF0, 0x81, 0xEC, 0xA8, 0x80, 0x00, 0x00 };

	int __fastcall ScanHook(void* obj, void* edx, Ws_t* ws, void* unused1, void* player, void* unused2, std::uint32_t restoreFlags,
		Target_t* t, volatile std::uint32_t* doneBits, int tIndex);

	bool InstallScanHook() noexcept;
	inline std::uint8_t missVerified = 0;
	constexpr std::uintptr_t MISS_HIT_JNS = 0x43386BC0u, MISS_HIT_TARGET = 0x43386C61u, MISS_HIT_NEXT = 0x43386BC6u;
	constexpr std::uintptr_t MISS_REASON_TEST = 0x43386C76u, MISS_RESOLVER_WRITES = 0x43386C7Eu, MISS_EXIT = 0x43386DDCu;
	constexpr std::uintptr_t PROBE_BOTH_BLOCKED = 0x43348EE7u;
	inline std::uintptr_t missHitNextPtr = MISS_HIT_NEXT, missHitTargetPtr = MISS_HIT_TARGET;
	inline std::uintptr_t missWritesPtr = MISS_RESOLVER_WRITES, missExitPtr = MISS_EXIT;
	void MissHitStub() noexcept;
	void MissReasonStub() noexcept;
	void __cdecl OnMiss(const std::uint8_t* shot, int reason, const float* start, const float* dir) noexcept;
	void MissStub() noexcept;
	bool Patch(std::uintptr_t address, const std::uint8_t* expected, const std::uint8_t* bytes, std::size_t n) noexcept;
	bool PatchJump(std::uintptr_t address, const std::uint8_t* expected, std::size_t n, const void* to) noexcept;
	bool InstallResolverFixes() noexcept;
	constexpr double SIMTIME_FIX_LIMIT = 200000.0;
	using ProxyFn = void(__cdecl*)(const void* data, void* entity, void* out);
	inline ProxyFn originalSimtimeProxy = nullptr;
	inline void* simtimefixConvar = nullptr;
	inline const std::uint8_t* globals = nullptr;
	inline bool simtimefixDisabled = false;
	void __cdecl SimtimeProxy(const void* data, void* entity, void* out);
	bool InstallSimtimeFix() noexcept;
	int __fastcall AnimHook(void* object, void* player, int arg);

	template <typename Fn>
	bool SwapSlot(std::uintptr_t vtable, std::size_t slot, void* replacement, Fn& original) noexcept {
		auto** entry = reinterpret_cast<void**>(vtable) + slot;
		DWORD oldProtection{};
		if (!VirtualProtect(entry, sizeof(void*), PAGE_READWRITE, &oldProtection))
			return false;
		original = reinterpret_cast<Fn>(*entry);
		*entry = replacement;
		DWORD ignored{};
		VirtualProtect(entry, sizeof(void*), oldProtection, &ignored);
		return true;
	}

	bool ReadNumber(void* luaState, int index, double& out) noexcept;
	bool ReadToggle(void* luaState, bool fallback) noexcept;
	constexpr std::size_t NETCHAN_SEND_DATAGRAM = 46;
	constexpr std::size_t CHAN_IN_SEQUENCE = 0x1C, CHAN_IN_RELIABLE = 0x28;
	constexpr std::size_t CLIENT_FRAME_STAGE = 37;
	constexpr std::uintptr_t MAX_UNLAG_MS = 0x43468230u;
	constexpr double RAMP_RATE = 0.5;
	using SendDatagramFn = int(__fastcall*)(void* chan, void* edx, void* datagram);
	using FrameStageFn = void(__fastcall*)(void* client, void* edx, int stage);
	inline SendDatagramFn originalSend = nullptr;
	inline void** patchedTable = nullptr;
	inline FrameStageFn originalFrameStage = nullptr;
	inline double (*platFloatTime)() = nullptr;

	struct InPacket_t {
		std::int32_t sequence, reliable;
		double time;
	};

	inline InPacket_t received[256]{};
	inline std::uint32_t receivedHead = 0;
	inline const void* receivedChan = nullptr;
	inline std::atomic<int> fakeMs{ 0 };
	inline double applied = 0.0, appliedAt = 0.0;
	void* EngineClient() noexcept;
	void* NetChannel() noexcept;
	bool InEngine(const void* p) noexcept;
	void RecordIncoming(const void* chan, double now) noexcept;
	float Latency(void* chan, int flow) noexcept;
	int __fastcall SendDatagramHook(void* chan, void* edx, void* datagram);
	void PatchNetChannel() noexcept;
	void __fastcall FrameStageHook(void* client, void* edx, int stage);
	bool InstallFakeLatency() noexcept;

}
