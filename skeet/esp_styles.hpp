#pragma once

#include <Windows.h>
#include <shellapi.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cctype>
#include <cstring>
#include <string>
#include <string.h>
#include "pattern_scan.hpp"
#include "skCrypter.h"

#pragma comment(lib, "shell32.lib")

namespace EspStyles {
	bool Install() noexcept;
	int __cdecl NativeEspStyle(void* luaState) noexcept;
	int __cdecl NativeEspFlagMask(void* luaState) noexcept;
	int __cdecl NativeListFiles(void* luaState) noexcept;
	int __cdecl NativeOpenPath(void* luaState) noexcept;
	int __cdecl NativeSteamAvatar(void* luaState) noexcept;
	int __cdecl NativeUiMove(void* luaState) noexcept;
	int __cdecl NativeGlowStyle(void* luaState) noexcept;
	int GlowStyle() noexcept;
	int __cdecl NativeGlowVisible(void* luaState) noexcept;
	int __cdecl NativeHitSoundMute(void* luaState) noexcept;

	// same order as lua/esp_styles.lua sends them
	enum SLOT : int {
		ENABLED = 0,
		BOX_TYPE,
		FILL,
		FILL_GRADIENT,
		FILL_R,
		FILL_G,
		FILL_B,
		FILL_A,
		FILL2_R,
		FILL2_G,
		FILL2_B,
		FILL2_A,
		FILL_OPACITY,
		OUTLINE,
		CORNER_LENGTH,
		HEALTH_STYLE,
		HEALTH_POSITION,
		HEALTH_NUMBER,
		HEALTH_R,
		HEALTH_G,
		HEALTH_B,
		HEALTH_A,
		HEALTH2_R,
		HEALTH2_G,
		HEALTH2_B,
		HEALTH2_A,
		AMMO_STYLE,
		AMMO_COUNT,
		AMMO_R,
		AMMO_G,
		AMMO_B,
		AMMO_A,
		AMMO2_R,
		AMMO2_G,
		AMMO2_B,
		AMMO2_A,
		NAME_UPPERCASE,
		WEAPON_CASE,
		DISTANCE_UNIT,
		ARROW_STYLE,
		SKELETON_OUTLINE,
		SLOT_COUNT
	};

	inline float settings[SLOT_COUNT]{};
	int Setting(SLOT s) noexcept;
	constexpr int HEALTH_THRESHOLD = 92;
	constexpr int FRAME_ENTITY = 0x10, FRAME_RENDERER = 0x1C, FRAME_ESP = 0x30, FRAME_BBOX = 0x88;
	constexpr int ESP_BOX_COLOR = 0xC4;
	constexpr std::uintptr_t BOX_ADDRESS = 0x4340AB75u, BOX_SKIP = 0x4340AC1Cu;
	constexpr std::array<std::uint8_t, 7> BOX_CODE{ 0x8B, 0x8C, 0x24, 0x94, 0x00, 0x00, 0x00 };
	constexpr std::uintptr_t HEALTH_ADDRESS = 0x4340A270u, HEALTH_SKIP = 0x4340A5C4u;
	constexpr std::array<std::uint8_t, 7> HEALTH_CODE{ 0x8B, 0x84, 0x24, 0x94, 0x00, 0x00, 0x00 };
	constexpr std::uintptr_t LAYOUT_ADDRESS = 0x4340A6A6u;

	constexpr std::array<std::uint8_t, 15> LAYOUT_CODE{ 0x8B, 0x54, 0x24, 0x60, 0x8B, 0x44, 0x24, 0x20, 0x83, 0xC2, 0x02, 0x03, 0x54, 0x24,
		0x2C };

	constexpr int FRAME_BOTTOM_CURSOR = 0x3C, ESP_HEALTH_ENABLED = 0xD8;
	constexpr int HEALTH_BAR_RIGHT_ROOM = 6, HEALTH_BAR_BOTTOM_ROOM = 5;
	constexpr std::uintptr_t AMMO_ADDRESS = 0x4340A8AEu;
	constexpr std::array<std::uint8_t, 6> AMMO_CODE{ 0xF3, 0x0F, 0x10, 0x44, 0x24, 0x48 };
	constexpr int FRAME_CLIP = 0x38, FRAME_RELOAD = 0x48, ESP_AMMO_COLOR = 0x1F0;
	constexpr std::uintptr_t NAME_ADDRESS = 0x4340A624u;
	constexpr std::array<std::uint8_t, 6> NAME_CODE{ 0x8B, 0x0D, 0x14, 0xA5, 0x46, 0x43 };
	constexpr std::uintptr_t ENGINE_POINTER_ADDRESS = 0x4346A514u;
	constexpr int FRAME_ENTITY_INDEX = 0x84, FRAME_CENTER_X = 0x24, FRAME_TOP = 0x6C, FRAME_NAME_HEIGHT = 0x50;
	constexpr int ESP_NAME_COLOR = 0x100;
	constexpr std::uintptr_t DISTANCE_ADDRESS = 0x4340AA10u;
	constexpr std::array<std::uint8_t, 7> DISTANCE_CODE{ 0x8B, 0x4C, 0x24, 0x44, 0x8D, 0x70, 0x06 };
	constexpr std::uintptr_t CAMERA_ORIGIN_ADDRESS = 0x43479CCCu;
	constexpr int FRAME_RECORD = 0x44, RECORD_ORIGIN = 0x208, FRAME_SMALL_FONT_HEIGHT = 0x28;
	constexpr std::uintptr_t WEAPON_CASE_WIDE_ADDRESS = 0x433F26E0u, WEAPON_CASE_NARROW_ADDRESS = 0x433F2656u;
	constexpr std::uintptr_t FLAGS_MASK_CALL = 0x4340A7A1u, FLAGS_MASK_FUNCTION = 0x43417468u;
	inline std::uint32_t flagMask = 0xFFFFFFFFu;
	std::uint32_t __fastcall FilterFlags(void* player) noexcept;
	constexpr std::uintptr_t ARROW_ADDRESS = 0x4340A166u;
	constexpr std::array<std::uint8_t, 8> ARROW_CODE{ 0xFF, 0x74, 0x24, 0x78, 0x8B, 0x44, 0x24, 0x20 };
	constexpr std::uintptr_t BONE_ADDRESS = 0x4340ADDDu;
	constexpr std::array<std::uint8_t, 6> BONE_CODE{ 0xFF, 0xB6, 0x40, 0x02, 0x00, 0x00 };
	constexpr std::uintptr_t HEALTH_OF_ADDRESS = 0x433C652Fu;
	constexpr std::uintptr_t TEXT_FORMAT_ADDRESS = 0x4334DBF5u;
	constexpr std::uintptr_t LUA_TYPE_ADDRESS = 0x4343654Au;
	void Rect(void* r, int x, int y, int w, int h, std::uint32_t color) noexcept;
	void Outline(void* r, int x, int y, int w, int h, std::uint32_t color) noexcept;
	void Line(void* r, int x1, int y1, int x2, int y2, std::uint32_t color) noexcept;
	std::uint32_t Abgr(int r, int g, int b, int a) noexcept;
	std::uint32_t Lerp(std::uint32_t a, std::uint32_t b, float t) noexcept;

	__forceinline std::uint32_t HealthColor(int hp) noexcept {
		const float t = (std::clamp(hp, 25, 75) - 25) / 50.0f;
		return Abgr(static_cast<int>(255 - 135 * t), static_cast<int>(50 + 175 * t), 80, 255);
	}

	struct Box_t {
		int x, y, w, h;
	};

	__forceinline Box_t BoxOf(const std::uint8_t* frame) noexcept {
		Box_t b{};
		std::memcpy(&b, frame + FRAME_BBOX, sizeof(b));
		return b;
	}

	__forceinline void* RendererOf(const std::uint8_t* frame) noexcept {
		return *reinterpret_cast<void* const*>(frame + FRAME_RENDERER);
	}

	bool __cdecl DrawBox(const std::uint8_t* frame) noexcept;
	bool __cdecl DrawHealth(const std::uint8_t* frame) noexcept;
	bool __cdecl DrawAmmo(std::uint8_t* regs) noexcept;
	void AmmoStub();

	template <class T>
	T& At(std::uint8_t* base, int offset) noexcept {
		return *reinterpret_cast<T*>(base + offset);
	}

	bool __cdecl DrawName(std::uint8_t* regs) noexcept;
	bool __cdecl DrawDistance(std::uint8_t* regs) noexcept;
	int __cdecl WeaponCaseWide(wchar_t* text, std::size_t size) noexcept;
	int __cdecl WeaponCaseNarrow(char* text, std::size_t size) noexcept;
	bool __cdecl DrawArrow(std::uint8_t* regs) noexcept;
	void __cdecl DrawBoneShadow(std::uint8_t* regs) noexcept;
	void NameStub();
	void DistanceStub();
	void ArrowStub();
	void BoneStub();
	void __cdecl Layout(std::uint8_t* regs) noexcept;
	void LayoutStub();
	void BoxStub();
	void HealthStub();

	template <std::size_t N>
	bool PatchJump(std::uintptr_t address, const std::array<std::uint8_t, N>& expected, const void* stub) noexcept {
		auto* target = reinterpret_cast<std::uint8_t*>(address);
		if (IsBadReadPtr(target, N) || std::memcmp(target, expected.data(), N) != 0)
			return false;
		std::array<std::uint8_t, N> code{};
		code.fill(0x90);
		code[0] = 0xE9;
		const auto relative = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(stub) - (address + 5));
		std::memcpy(code.data() + 1, &relative, sizeof(relative));
		DWORD oldProtection{};
		if (!VirtualProtect(target, N, PAGE_EXECUTE_READWRITE, &oldProtection))
			return false;
		std::memcpy(target, code.data(), N);
		DWORD ignored{};
		VirtualProtect(target, N, oldProtection, &ignored);
		FlushInstructionCache(GetCurrentProcess(), target, N);
		return true;
	}

	bool PatchCallSite(std::uintptr_t address, const void* function) noexcept;
	inline int glowStyle = 0;
	inline int bloomOccluded = 1, bloomUnoccluded = 0, bloomStencil = 0;
	inline float visibleColor[4]{};
	inline std::uint32_t visiblePlayers[2]{};
	constexpr std::uintptr_t GLOW_EPILOGUE_ADDRESS = 0x433861EBu;
	constexpr std::array<std::uint8_t, 7> GLOW_EPILOGUE_CODE{ 0x5F, 0x5E, 0x5D, 0x5B, 0x83, 0xC4, 0x4C };
	constexpr std::uintptr_t GLOW_MANAGER_POINTER = 0x43467460u;
	void __cdecl ApplyGlowStyle() noexcept;
	void GlowEpilogueStub();
	inline int hitSoundMute = 0;
	constexpr std::uintptr_t HIT_SOUND_ADDRESS = 0x4337F294u;
	constexpr std::array<std::uint8_t, 9> HIT_SOUND_CODE{ 0xFF, 0x76, 0x3C, 0xFF, 0x90, 0x48, 0x01, 0x00, 0x00 };
	void HitSoundStub();

	__forceinline const char* StringArgument(void* luaState, int index) noexcept {
		constexpr int LUA_TYPE_STRING = 4;
		if (reinterpret_cast<int(__cdecl*)(void*, int)>(LUA_TYPE_ADDRESS)(luaState, index) != LUA_TYPE_STRING)
			return nullptr;
		return reinterpret_cast<const char*(__cdecl*)(void*, int, std::size_t*)>(0x43435597u)(luaState, index, nullptr);
	}

	bool InGameFolder(const char* path) noexcept;

}
