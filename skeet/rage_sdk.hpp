#pragma once

#include <cstddef>
#include <cstdint>

namespace Rage {
#pragma pack(push, 1)

	struct Vec3_t {
		float x, y, z;
	};

	struct Ws_t {
		std::uint32_t flags;
		std::uint8_t _04[4];
		bool* sendpacket;
		void* weapon;
		void* weaponData;
		std::uint8_t cmdCopy[0x64];
		float forwardmove;
		std::int32_t m_fFlags;
		float sidemove;
		float eyeHeight;
		std::int32_t tickbasePre;
		Vec3_t baseVelocity;
		float duckAmount;
		Vec3_t aimPunch;
		float eyePitch;
		std::int32_t cmdNumber;
		std::int32_t weaponMode;
		float aaPitch;
		std::uint8_t _B8[8];
		float speed;
		float inaccuracy;
		std::int32_t tickbase;
		std::int32_t tickbaseCopy;
		float spread;
		std::int32_t serverTick;
		std::int32_t itemId;
		Vec3_t eye;
		Vec3_t aimedPoint;
		float weaponF4;
		std::uint32_t f0F8;
		std::int32_t chokeLimit;
		float recoilIndex;
		std::int32_t movetype;
		float inaccuracyPre;
		Vec3_t absOrigin;
		Vec3_t view;
		std::int32_t weaponType;
		std::uint8_t winfo[0x1C];
		std::int32_t maxCmdTick;
		std::uint8_t _148[4];
		std::int32_t latencyTicks;
		Vec3_t velocity;
		std::int32_t choked;
		float cone;
		float viewOffsetZ;
		Vec3_t absOriginPre;
		Vec3_t aimDir;
		Vec3_t velocityPre;
		std::int32_t dtSend;
		std::uint8_t _190[8];
		float lerp;
		std::int32_t bullets;
		std::uint32_t classFlags;
		std::uint8_t _1A4[0x14];
		Vec3_t obbMins;
		Vec3_t obbMaxs;
		std::int32_t localTeam;
		std::int32_t exploitMode;
		std::int32_t shiftedTickbase;
		std::uint8_t _1DC[4];
		std::int32_t exploitTick;
		float revolverReady;
		float maxAngleStep;
	};

	static_assert(offsetof(Ws_t, eye) == 0xDC && offsetof(Ws_t, cone) == 0x160 && offsetof(Ws_t, exploitMode) == 0x1D4);
	static_assert(offsetof(Ws_t, serverTick) == 0xD4 && offsetof(Ws_t, maxCmdTick) == 0x144 && offsetof(Ws_t, lerp) == 0x198);

	struct Point_t {
		Vec3_t pos;
		float scale;
		std::uint32_t srcMask;
		std::uint32_t srcFlags;
		std::uint8_t _18[4];
		std::int32_t damage;
		std::int32_t hitbox;
		std::int32_t hitgroup;
		std::uint32_t flags;
		float hitchance;
		std::uint8_t _30[4];
		std::uint32_t key;
	};

	static_assert(sizeof(Point_t) == 0x38);

	struct Cfg_t {
		std::int32_t accuracyBoost;
		std::uint32_t hitboxes;
		std::uint32_t hitboxesSafe;
		float mpScale;
		std::uint32_t mpMask;
		std::int32_t minDamage;
		float hitchance;
		float fovCos;
		std::uint8_t preferSafe;
		std::uint8_t preferBody;
		std::uint8_t delayShot;
		std::uint8_t bodyOnPeek;
		std::uint8_t overrideActive;
		std::uint8_t _25[3];
	};

	static_assert(sizeof(Cfg_t) == 0x28);

	struct Target_t {
		std::uint32_t flags;
		std::int32_t index;
		std::int32_t health;
		Point_t best;
		Point_t bestBody;
		Point_t bestSafe;
		std::int32_t tick;
		std::int32_t _B8;
		Cfg_t cfg;
		std::uint32_t sortKey;
		std::uint32_t key2;
		std::uint8_t _EC[4];
		std::uint8_t record[0x10A0];
	};

	static_assert(sizeof(Target_t) == 0x1190);

	struct Plist_t {
		std::uint8_t _0;
		std::uint8_t _1[7];
		std::uint8_t whitelist;
		std::uint8_t disableVisuals;
		std::uint8_t sharedEsp;
		std::uint8_t highPriority;
		std::uint8_t forcePitch;
		std::uint8_t forceBodyYaw;
		std::uint8_t correction;
		std::uint8_t _F;
		std::int32_t bodyYawValue;
		std::int32_t pitchValue;
		std::int32_t preferBody;
		std::int32_t safePoint;
	};

	static_assert(sizeof(Plist_t) == 32);

	using HbMatrices = float[19][3][4];

	struct LagVariant_t {
		float goalFeetYaw;
		float bodyYaw;
		std::uint8_t _08[8];
		HbMatrices hbMat;
	};

	struct LagRecord_t {
		std::uint8_t _00[0xC];
		Vec3_t velocity;
		std::uint8_t _18[0x18];
		Vec3_t origin;
		std::uint8_t _3C[0x10];
		std::int32_t simTick;
		std::uint8_t _50[8];
		std::uint8_t side;
		std::uint8_t mode;
		std::uint8_t source;
		std::uint8_t _5B;
		std::uint32_t flags;
		std::uint8_t _60[0x1D0];
		HbMatrices hbMat;
		LagVariant_t variant[3];
	};

	static_assert(sizeof(LagVariant_t) == 0x3A0);
	static_assert(offsetof(LagRecord_t, simTick) == 0x4C && offsetof(LagRecord_t, flags) == 0x5C);
	static_assert(offsetof(LagRecord_t, hbMat) == 0x230 && offsetof(LagRecord_t, variant) == 0x5C0);
	static_assert(sizeof(LagRecord_t) == 0x10A0);

	namespace RecordFlag {
		constexpr std::uint32_t MATRICES = 4, VARIANTS = 0x80;
	}

	struct LagRing_t {
		std::int32_t head;
		std::uint32_t count;
		LagRecord_t* ptr[32];
	};

#pragma pack(pop)

	namespace Obj {
		constexpr std::size_t HITCHANCE = 0x2C;
		constexpr std::size_t ACCURACY_BOOST = 0xF4;
		constexpr std::size_t DELAY_SHOT = 0x108;
		constexpr std::size_t BODY_ON_PEEK = 0x16C;
		constexpr std::size_t MIN_DAMAGE = 0x68;
		constexpr std::size_t MINDMG_OVERRIDE = 0x7C;
		constexpr std::size_t MINDMG_OVERRIDE_VALUE = 0xB8;
		constexpr std::size_t MULTIPOINT_SCALE = 0xCC;
		constexpr std::size_t MULTIPOINT_MASK = 0xE0;
		constexpr std::size_t FLAGS = 0x178;
		constexpr std::size_t SHOT_COUNTER = 0x170;
		constexpr std::size_t TARGET_COUNT = 0x1C0;
		constexpr std::size_t TARGETS = 0x1C8;
		constexpr std::uint32_t FLAG_SHOT = 0x800;
	}

	namespace Addr {
		constexpr std::uintptr_t RAGE_VTABLE = 0x43472A00u;
		constexpr std::uintptr_t ANIM_VTABLE = 0x43471D70u;
		constexpr std::uintptr_t PLIST = 0x4347BE00u;
		constexpr std::uintptr_t PLAYER_STATE = 0x434797BCu;
		constexpr std::uintptr_t CURRENT_TARGET = 0x4346DB1Cu;
		constexpr std::uintptr_t LAST_SHOT_CMD = 0x434759C4u;
		constexpr std::uintptr_t RAGE_ENABLED = 0x43467224u;
		constexpr std::uintptr_t TARGET_HITBOXES = 0x434691CCu;
		constexpr std::uintptr_t PREFER_SAFE = 0x43468F78u;
		constexpr std::uintptr_t PREFER_BODY = 0x43467D70u;
		constexpr std::uintptr_t DT_HITCHANCE = 0x4346A4B0u;
		constexpr std::uintptr_t DOUBLE_TAP = 0x434684E0u;
		constexpr std::uintptr_t AUTOMATIC_FIRE = 0x43468410u;
		constexpr std::uintptr_t AUTOMATIC_SCOPE = 0x434693D4u;
		constexpr std::uintptr_t RESOLVER_ENABLED = 0x4346754Cu;
		constexpr std::uintptr_t FORCE_SAFE_KEY = 0x434678E0u;
		constexpr std::uintptr_t QUICK_STOP = 0x434671E0u;
		constexpr std::uintptr_t QUICK_STOP_KEY = 0x43469318u;
		constexpr std::uintptr_t QUICK_STOP_OPTS = 0x43467E40u;
		constexpr std::uintptr_t DT_QUICK_STOP_OPTS = 0x4346A674u;
		constexpr std::uintptr_t MOVE_FLAGS = 0x434759C0u;
		constexpr std::uintptr_t NET_LATENCY = 0x43476928u;
		constexpr std::uintptr_t MAX_UNLAG_MS = 0x43468230u;
		constexpr std::uintptr_t EXTRAPOLATE_RECORD = 0x43387BCEu;
		constexpr std::uintptr_t ACCURATE_SPEED = 0x433F0C03u;
		constexpr std::uintptr_t SIM_INIT = 0x433B0D5Cu;
		constexpr std::uintptr_t SIM_TICK = 0x433D7606u;
		constexpr std::uintptr_t SIM_FULL_STOP = 0x433CE0FEu;
		constexpr std::uintptr_t CL_LAGCOMPENSATION = 0x43467A78u;
		constexpr std::uintptr_t LAST_OUTGOING_CMD = 0x43475B2Cu;
		constexpr std::uintptr_t NOSPREAD_OFF = 0x43468D7Cu;
		constexpr std::uintptr_t ITEM_IS_FIREARM = 0x433D24BBu;
		constexpr std::uintptr_t FAKEDUCK_FORCE_CHECK = 0x433C8BD6u;
		constexpr std::uintptr_t AIM_FIRE_EVENT = 0x4340C8C4u;
		constexpr std::uintptr_t RECORD_SHOT = 0x4341D449u;
		constexpr std::uintptr_t RECORD_SET_RESOLVER_MODE = 0x433AB612u;
	}

	constexpr std::size_t PLAYER_STATE_RING = 0x5D4;

	inline Plist_t& PlayerList(int index) noexcept {
		return reinterpret_cast<Plist_t*>(Addr::PLIST)[index];
	}

	inline std::uint8_t* PlayerState(int index) noexcept {
		return reinterpret_cast<std::uint8_t**>(Addr::PLAYER_STATE)[index & 63];
	}
}
