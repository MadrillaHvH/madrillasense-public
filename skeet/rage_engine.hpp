#pragma once

#include <Windows.h>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include "skCrypter.h"

namespace Rage::Engine {
	struct Vec_t {
		float x{}, y{}, z{};
	};

	inline Vec_t operator+(Vec_t a, Vec_t b) {
		return { a.x + b.x, a.y + b.y, a.z + b.z };
	}

	inline Vec_t operator-(Vec_t a, Vec_t b) {
		return { a.x - b.x, a.y - b.y, a.z - b.z };
	}

	inline Vec_t operator*(Vec_t a, float s) {
		return { a.x * s, a.y * s, a.z * s };
	}

	inline float Dot(Vec_t a, Vec_t b) {
		return a.x * b.x + a.y * b.y + a.z * b.z;
	}

	inline Vec_t Cross(Vec_t a, Vec_t b) {
		return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
	}

	inline float Length(Vec_t a) {
		return std::sqrt(Dot(a, a));
	}

	inline Vec_t Normalize(Vec_t a) {
		const float l = Length(a);
		return l > 0.f ? a * (1.f / l) : Vec_t{};
	}

	struct Matrix3x4_t {
		float m[3][4];
	};

	inline Vec_t Transform(const Vec_t& v, const Matrix3x4_t& b) {
		return { v.x * b.m[0][0] + v.y * b.m[0][1] + v.z * b.m[0][2] + b.m[0][3],
			v.x * b.m[1][0] + v.y * b.m[1][1] + v.z * b.m[1][2] + b.m[1][3],
			v.x * b.m[2][0] + v.y * b.m[2][1] + v.z * b.m[2][2] + b.m[2][3] };
	}

	inline Vec_t InverseTransform(const Vec_t& v, const Matrix3x4_t& b) {
		const Vec_t d{ v.x - b.m[0][3], v.y - b.m[1][3], v.z - b.m[2][3] };
		return { d.x * b.m[0][0] + d.y * b.m[1][0] + d.z * b.m[2][0], d.x * b.m[0][1] + d.y * b.m[1][1] + d.z * b.m[2][1],
			d.x * b.m[0][2] + d.y * b.m[1][2] + d.z * b.m[2][2] };
	}

	inline Vec_t InverseRotate(const Vec_t& v, const Matrix3x4_t& b) {
		return { v.x * b.m[0][0] + v.y * b.m[1][0] + v.z * b.m[2][0], v.x * b.m[0][1] + v.y * b.m[1][1] + v.z * b.m[2][1],
			v.x * b.m[0][2] + v.y * b.m[1][2] + v.z * b.m[2][2] };
	}

	inline float SegmentDistance(Vec_t p1, Vec_t q1, Vec_t p2, Vec_t q2, float& s) noexcept {
		const Vec_t d1 = q1 - p1, d2 = q2 - p2, r = p1 - p2;
		const float a = Dot(d1, d1), e = Dot(d2, d2), f = Dot(d2, r);
		float t = 0.f;
		s = 0.f;
		if (a <= 1e-6f && e <= 1e-6f)
			return Dot(r, r);
		if (a <= 1e-6f) {
			t = std::fmin(std::fmax(f / e, 0.f), 1.f);
		} else {
			const float c = Dot(d1, r);
			if (e <= 1e-6f) {
				s = std::fmin(std::fmax(-c / a, 0.f), 1.f);
			} else {
				const float b = Dot(d1, d2), denom = a * e - b * b;
				s = denom != 0.f ? std::fmin(std::fmax((b * f - c * e) / denom, 0.f), 1.f) : 0.f;
				t = (b * s + f) / e;
				if (t < 0.f) {
					t = 0.f;
					s = std::fmin(std::fmax(-c / a, 0.f), 1.f);
				} else if (t > 1.f) {
					t = 1.f;
					s = std::fmin(std::fmax((b - c) / a, 0.f), 1.f);
				}
			}
		}
		const Vec_t c1 = p1 + d1 * s, c2 = p2 + d2 * t;
		return Dot(c1 - c2, c1 - c2);
	}

	inline bool SegmentHitsCapsule(Vec_t start, Vec_t end, Vec_t a, Vec_t b, float radius, float& fraction) noexcept {
		float s = 0.f;
		if (SegmentDistance(start, end, a, b, s) > radius * radius)
			return false;
		fraction = s;
		return true;
	}

	inline bool SegmentHitsBox(Vec_t start, Vec_t end, const Matrix3x4_t& bone, Vec_t mins, Vec_t maxs, float& fraction) noexcept {
		const Vec_t o = InverseTransform(start, bone), d = InverseRotate(end - start, bone);
		const float origin[3]{ o.x, o.y, o.z }, delta[3]{ d.x, d.y, d.z };
		const float mn[3]{ mins.x, mins.y, mins.z }, mx[3]{ maxs.x, maxs.y, maxs.z };
		float lo = 0.f, hi = 1.f;
		for (int i = 0; i < 3; ++i) {
			if (std::fabs(delta[i]) < 1e-6f) {
				if (origin[i] < mn[i] || origin[i] > mx[i])
					return false;
				continue;
			}
			float t1 = (mn[i] - origin[i]) / delta[i], t2 = (mx[i] - origin[i]) / delta[i];
			if (t1 > t2) {
				const float tmp = t1;
				t1 = t2;
				t2 = tmp;
			}
			lo = std::fmax(lo, t1);
			hi = std::fmin(hi, t2);
			if (lo > hi) {
				return false;
			}
		}
		fraction = lo;
		return true;
	}

	constexpr float PI = 3.14159265358979f;

	struct Angle_t {
		float pitch{}, yaw{}, roll{};
	};

	Angle_t VectorAngles(Vec_t forward);
	Vec_t AngleForward(Angle_t a);
	void AngleVectors(Angle_t a, Vec_t& forward, Vec_t& right, Vec_t& up);

	struct StudioBox_t {
		int bone;
		int group;
		Vec_t mins;
		Vec_t maxs;
		int nameIndex;
		Angle_t angle;
		float radius;
		std::uint8_t _34[0x10];
	};

	static_assert(sizeof(StudioBox_t) == 0x44);

	enum HIT_GROUP : int {
		GROUP_GENERIC = 0,
		GROUP_HEAD = 1,
		GROUP_CHEST = 2,
		GROUP_STOMACH = 3,
		GROUP_LEFT_ARM = 4,
		GROUP_RIGHT_ARM = 5,
		GROUP_LEFT_LEG = 6,
		GROUP_RIGHT_LEG = 7,
		GROUP_GEAR = 10
	};

	struct Netvars_t {
		int health = 0, team = 0, lifeState = 0, immunity = 0, armor = 0, helmet = 0, heavyArmor = 0, origin = 0, scoped = 0, flags = 0,
			nextAttack = 0;
	};

	bool Init() noexcept;
	const Netvars_t& Offsets() noexcept;

	int Netvar(const char* table, const char* prop) noexcept;
	void** NetvarProxy(const char* table, const char* prop) noexcept;

	void* LocalPlayer() noexcept;
	void* Entity(int index) noexcept;
	void* EntityFromHandle(unsigned handle) noexcept;
	Angle_t ViewAngles() noexcept;
	bool IsDormant(void* entity) noexcept;
	bool SetupBones(void* entity, Matrix3x4_t* out, int maxBones, int mask, float time) noexcept;
	const StudioBox_t* Hitboxes(void* entity, int& count) noexcept;

	float Curtime() noexcept;
	float IntervalPerTick() noexcept;
	void SetCurtime(float time) noexcept;

	template <typename T>
	T& Field(void* entity, int offset) noexcept {
		return *reinterpret_cast<T*>(static_cast<std::uint8_t*>(entity) + offset);
	}

	void RandomSeed(int seed) noexcept;
	float RandomFloat(float min, float max) noexcept;

	constexpr std::size_t CLIENT_GET_ALL_CLASSES = 8;
	constexpr std::size_t ENTLIST_GET_ENTITY = 3;
	constexpr std::size_t ENTLIST_GET_FROM_HANDLE = 4;
	constexpr std::size_t ENGINE_GET_LOCAL_PLAYER = 12;
	constexpr std::size_t ENGINE_GET_VIEW_ANGLES = 18;
	constexpr std::size_t MODELINFO_GET_STUDIO_MODEL = 32;
	constexpr std::size_t RENDERABLE_GET_MODEL = 8;
	constexpr std::size_t RENDERABLE_SETUP_BONES = 13;
	constexpr std::size_t NETWORKABLE_IS_DORMANT = 9;
	constexpr std::uintptr_t CURTIME_POINTER = 0x43467EB8u;
	inline void* client = nullptr;
	inline void* entityList = nullptr;
	inline void* engineClient = nullptr;
	inline void* modelInfo = nullptr;
	inline Netvars_t netvars;
	inline bool ready = false;
	using RandomSeedFn = void(__cdecl*)(int);
	using RandomFloatFn = float(__cdecl*)(float, float);
	inline RandomSeedFn randomSeed = nullptr;
	inline RandomFloatFn randomFloat = nullptr;

	template <typename Fn>
	Fn Virtual(void* object, std::size_t slot) noexcept {
		return reinterpret_cast<Fn>((*reinterpret_cast<void***>(object))[slot]);
	}

	void* Interface(const char* module, const char* name) noexcept;

	struct RecvProp {
		const char* name;
		int type;
		std::uint8_t _08[0x20];
		struct RecvTable* table;
		int offset;
		std::uint8_t _30[0xC];
	};

	static_assert(sizeof(RecvProp) == 0x3C);

	struct RecvTable {
		RecvProp* props;
		int count;
		void* decoder;
		const char* name;
	};

	struct ClientClass {
		void* create;
		void* create_event;
		const char* name;
		RecvTable* table;
		ClientClass* next;
		int id;
	};

	int FindProp(RecvTable* table, const char* name, int base = 0) noexcept;
	bool WalkNetvars() noexcept;

}
