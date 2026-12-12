#pragma once

#include <Windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>
#include "rage_engine.hpp"
#include "rage_sdk.hpp"
#include "pattern_scan.hpp"
#include "skCrypter.h"

namespace GrenadeCamera {
	struct Landing_t {
		Rage::Engine::Vec_t position;
		int id = 0;
	};

	bool Install() noexcept;
	bool LandingPoint(Landing_t& out) noexcept;

	int __cdecl NativeGrenadeLanding(void* luaState) noexcept;
	int __cdecl NativeGrenadeCamera(void* luaState) noexcept;
	int __cdecl NativeGrenadeCameraPath(void* luaState) noexcept;
	int __cdecl NativeSnapToCorner(void* luaState) noexcept;

	constexpr std::uintptr_t DRAW_SIM_RUN_CALL = 0x433BB1B8u;
	constexpr std::uintptr_t GRENADE_SIM_RUN = 0x43369342u;
	constexpr std::uint8_t DRAW_SIM_RUN_BYTES[5]{ 0xE8, 0x85, 0xE1, 0xFA, 0xFF };
	constexpr std::size_t SIM_THROWER = 0x0C, SIM_WEAPON_ID = 0x1C, SIM_POSITION = 0x2C;
	constexpr int HEGRENADE = 44;
	constexpr ULONGLONG LANDING_FRESH_MS = 150;
	constexpr std::uintptr_t DRAW_RECORD_SLOT = 0x4346F6D4u;
	constexpr std::uintptr_t DRAW_RECORD_POINT = 0x43396CE8u;
	constexpr std::size_t MAX_PATH_POINTS = 512;
	inline std::mutex landingLock;
	inline Landing_t lastLanding{};
	inline void* lastThrower = nullptr;
	inline ULONGLONG lastLandingAt = 0;
	inline std::vector<Rage::Engine::Vec_t> building, lastPath;
	inline const void* buildingSim = nullptr;
	inline bool buildingDone = true;
	void __fastcall RecordHook(void* sim, void*);
	void __fastcall SimRunHook(void* sim, void*);
	inline Rage::Engine::Vec_t shownOrigin{};
	inline Rage::Engine::Angle_t shownAngles{};
	inline bool shownValid = false;
	constexpr unsigned MASK_SOLID = 0x200400B;
	constexpr std::size_t TRACE_RAY_SLOT = 5;

	struct alignas(16) VectorAligned_t {
		float x, y, z, w;
	};

	struct Ray_t {
		VectorAligned_t start, delta, startOffset{}, extents{};
		const void* worldAxisTransform = nullptr;
		bool isRay = true, isSwept = true;

		Ray_t(Rage::Engine::Vec_t from, Rage::Engine::Vec_t to)
			: start{ from.x, from.y, from.z, 0.f }, delta{ to.x - from.x, to.y - from.y, to.z - from.z, 0.f } {}

		Ray_t(Rage::Engine::Vec_t from, Rage::Engine::Vec_t to, float half) : Ray_t(from, to) {
			extents = { half, half, half, 0.f };
			isRay = false;
		}
	};

	static_assert(sizeof(Ray_t) == 0x50);

	struct Trace_t {
		Rage::Engine::Vec_t start, end, normal;
		float dist;
		std::uint8_t type, signbits, _2a[2];
		float fraction;
		int contents;
		std::uint16_t dispFlags;
		bool allSolid, startSolid;
		float fractionLeftSolid;
		const char* surfaceName;
		short surfaceProps;
		std::uint16_t surfaceFlags;
		int hitgroup;
		short physicsBone;
		std::uint16_t worldSurfaceIndex;
		void* entity;
		int hitbox;
	};

	static_assert(sizeof(Trace_t) == 0x54 && offsetof(Trace_t, fraction) == 0x2C);

	struct SkipFilter_t {
		void* skip;

		explicit SkipFilter_t(void* entity) : skip(entity) {}

		virtual bool ShouldHitEntity(void* entity, int) {
			return entity != skip;
		}

		virtual int GetTraceType() {
			return 1;
		}
	};

	template <typename Fn>
	Fn Slot(void* object, std::size_t index) noexcept {
		return reinterpret_cast<Fn>((*static_cast<void***>(object))[index]);
	}

	void* Interface(const char* module, const char* name) noexcept;
	inline void* engineTrace = nullptr;

	struct WorldAndPropsFilter_t {
		void* skip;

		explicit WorldAndPropsFilter_t(void* entity) : skip(entity) {}

		virtual bool ShouldHitEntity(void* entity, int) {
			if (!entity || entity == skip)
				return entity != skip;
			void* networkable = static_cast<std::uint8_t*>(entity) + 8;
			const int index = Slot<int(__thiscall*)(void*)>(networkable, 10)(networkable);
			return index < 1 || index > 64;
		}

		virtual int GetTraceType() {
			return 0;
		}
	};

	Trace_t TraceHull(Rage::Engine::Vec_t from, Rage::Engine::Vec_t to, float half, void* skip) noexcept;
	float TraceLine(Rage::Engine::Vec_t from, Rage::Engine::Vec_t to, void* skip) noexcept;
	inline const char* const SIG_VIEW_RENDER = _("A1 ? ? ? ? B9 ? ? ? ? C7 05 ? ? ? ? ? ? ? ? FF 10");
	constexpr std::size_t VIEW_RENDER_RENDER_VIEW = 6;
	constexpr std::size_t MS_CREATE_NAMED_RT_EX = 97, MS_FIND_MATERIAL = 84, MS_RENDER_CONTEXT = 115;
	constexpr std::size_t CTX_RELEASE = 1, CTX_DRAW_SCREEN_RECT = 114, CTX_PUSH_RT = 118, CTX_POP_RT = 120;

	constexpr std::size_t SETUP_SIZE = 0x14C, SETUP_X = 0x00, SETUP_Y = 0x08, SETUP_WIDTH = 0x10, SETUP_HEIGHT = 0x18, SETUP_FOV = 0xB0,
						  SETUP_ORIGIN = 0xB8, SETUP_ANGLES = 0xC4, SETUP_ASPECT = 0xE0, SETUP_MOTION_BLUR = 0x100, SETUP_FLAGS = 0x148;

	constexpr int RT_SIZE = 256;
	inline const char* const RT_NAME = _("_rt_msense_nadecam");
	inline const char* const MATERIAL_NAME = _("madrillasense/nadecam");
	constexpr ULONGLONG REQUEST_TIMEOUT_MS = 200;
	constexpr float CAM_BACK = 80.f, CAM_UP = 64.f, CAM_FOV = 90.f;
	using RenderViewFn = void(__thiscall*)(void*, const void*, const void*, int, int);
	inline RenderViewFn originalRenderView = nullptr;
	inline void* materialSystem = nullptr;
	inline void* cameraTexture = nullptr;
	inline void* cameraMaterial = nullptr;
	inline int viewOffset = 0;
	inline int depth = 0;
	inline const char* status = _("not set up");
	inline std::atomic<int> screenX{ 16 }, screenY{ 350 }, screenSize{ 256 };
	inline std::atomic<ULONGLONG> requestedAt{ 0 };
	bool CameraFor(Rage::Engine::Vec_t& origin, Rage::Engine::Angle_t& angles) noexcept;
	void __fastcall RenderViewHook(void* self, void*, const void* view, const void* hud, int clear, int what);
	bool WriteMaterial() noexcept;
	bool SetUp() noexcept;
	constexpr std::uintptr_t LUA_TYPE_ADDRESS = 0x4343654Au;
	constexpr std::uintptr_t LUA_PUSH_NUMBER_ADDRESS = 0x4343525Fu;
	constexpr std::uintptr_t LUA_PUSH_STRING_ADDRESS = 0x434370E4u;
	constexpr int LUA_TYPE_NUMBER = 3;
	bool ReadNumber(void* luaState, int index, double& out) noexcept;

	__forceinline void PushNumber(void* luaState, double value) noexcept {
		reinterpret_cast<void(__cdecl*)(void*, double)>(LUA_PUSH_NUMBER_ADDRESS)(luaState, value);
	}

}
