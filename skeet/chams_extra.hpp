#pragma once

#include <Windows.h>
#include <intrin.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include "skCrypter.h"

namespace ChamsExtra {
	bool Install() noexcept;
	int __cdecl NativeChamsMaterial(void* luaState) noexcept;
	int __cdecl NativeChamsExtend(void* luaState) noexcept;
	void* PreviewMaterial(bool hidden) noexcept;

	// same order as the rows in lua/chams_extra.lua
	enum PASS : int {
		PLAYER,
		PLAYER_HIDDEN,
		TEAMMATE,
		TEAMMATE_HIDDEN,
		LOCAL_PLAYER,
		LOCAL_FAKE,
		ON_SHOT,
		HANDS,
		VIEWMODEL,
		WEAPONS,
		HISTORY,
		PASS_COUNT
	};

	enum MATERIAL : int {
		SOLID,
		SHADED,
		METALLIC,
		GLOW,
		BUBBLE,
		PULSE_GLOW,
		WIREFRAME,
		GHOST,
		PEARLESCENT,
		RAINBOW_GLOW,
		CRYSTAL,
		CRYSTAL_BLUE,
		GOLD,
		VELVET,
		GLASS,
		SCANLINE,
		FISHNET,
		HYDRA_CRYSTAL,
		MATERIAL_COUNT
	};

	struct Choice_t {
		int material = -1;
		float tint[4]{ 1, 1, 1, 1 };
	};

	inline Choice_t choices[PASS_COUNT];

	struct Definition_t {
		const char* name;
		const char* vmt;
	};

	inline const char* const LIT = _("\"$basetexture\" \"vgui/white\" \"$allowdiffusemodulation\" \"1\" \"$basealphaenvmapmask\" \"1\" ");

	inline const std::string GLOW_VARS = std::string(LIT) +
		_("\"$phong\" \"0\" \"$envmap\" \"models/effects/cube_white\" "
		  "\"$envmapcontrast\" \"0.95\" \"$envmapfresnel\" \"1\" \"$envmaptint\" \"[1 1 1]\" ");

	inline const std::string VMTS[MATERIAL_COUNT] = {
		_("\"UnlitGeneric\" { \"$basetexture\" \"vgui/white\" }"),
		std::string(_("\"VertexLitGeneric\" { ")) + LIT +
			_("\"$basemapalphaphongmask\" \"1\" \"$phong\" \"1\" \"$phongboost\" \"1\" "
			  "\"$phongexponent\" \"1\" \"$phongtint\" \"[1 1 1]\" \"$phongfresnelranges\" \"[1 0 0]\" }"),
		std::string(_("\"VertexLitGeneric\" { ")) + LIT +
			_("\"$basemapalphaphongmask\" \"1\" \"$phong\" \"1\" \"$phongboost\" \"0\" "
			  "\"$envmap\" \"editor/cube_vertigo_blurred_hdr\" \"$envmapcontrast\" \"0\" \"$envmaptint\" \"[1 1 1]\" \"$envmapfresnel\" \"0\" }"),
		_("\"VertexLitGeneric\" { ") + GLOW_VARS + _("}"),
		std::string(_("\"VertexLitGeneric\" { ")) + LIT +
			_("\"$additive\" \"1\" \"$phong\" \"0\" \"$envmap\" \"env_cubemap\" "
			  "\"$envmapcontrast\" \"0\" \"$envmapfresnel\" \"1\" \"$envmaptint\" \"[1 1 1]\" }"),
		_("\"VertexLitGeneric\" { ") + GLOW_VARS + _("\"$additive\" \"1\" }"),
		_("\"UnlitGeneric\" { \"$basetexture\" \"vgui/white\" \"$wireframe\" \"1\" \"$nocull\" \"1\" }"),
		std::string(_("\"VertexLitGeneric\" { ")) + LIT +
			_("\"$additive\" \"1\" \"$nocull\" \"1\" \"$basemapalphaphongmask\" \"1\" "
			  "\"$phong\" \"1\" \"$phongboost\" \"2\" \"$phongexponent\" \"8\" \"$envmap\" \"models/effects/cube_white\" "
			  "\"$envmapcontrast\" \"1\" \"$envmapfresnel\" \"1\" \"$envmaptint\" \"[1 1 1]\" \"$phongtint\" \"[1 1 1]\" "
			  "\"$phongfresnelranges\" \"[0 0.5 1]\" }"),
		std::string(_("\"VertexLitGeneric\" { ")) + LIT +
			_("\"$basemapalphaphongmask\" \"1\" \"$phong\" \"1\" \"$phongboost\" \"3\" "
			  "\"$phongexponent\" \"12\" \"$envmap\" \"editor/cube_vertigo_blurred_hdr\" \"$envmapcontrast\" \"0.35\" "
			  "\"$envmapfresnel\" \"1\" \"$envmaptint\" \"[1 1 1]\" \"$phongtint\" \"[1 1 1]\" \"$phongfresnelranges\" \"[0.25 0.75 1]\" }"),
		std::string(_("\"VertexLitGeneric\" { ")) + LIT +
			_("\"$phong\" \"0\" \"$additive\" \"1\" \"$envmap\" \"models/effects/cube_white\" "
			  "\"$envmapcontrast\" \"0.85\" \"$envmapfresnel\" \"1\" \"$envmaptint\" \"[1 1 1]\" }"),
		_(""),
		_(""),
		_(""),
		_(""),
		_(""),
		_("\"UnlitGeneric\" { \"$basetexture\" \"models/inventory_items/dogtags/dogtags_lightray\" \"$additive\" \"1\" "
		  "\"$nocull\" \"1\" \"$nodecal\" \"1\" \"Proxies\" { \"TextureScroll\" { \"texturescrollvar\" "
		  "\"$basetexturetransform\" \"texturescrollrate\" \"0.55\" \"texturescrollangle\" \"90\" \"texturescale\" \"2\" } } }"),
	};

	inline const char* const GAME_MATERIALS[MATERIAL_COUNT] = {
		nullptr,
		nullptr,
		nullptr,
		nullptr,
		nullptr,
		nullptr,
		nullptr,
		nullptr,
		nullptr,
		nullptr,
		_("models/inventory_items/trophy_majors/crystal_clear"),
		_("models/inventory_items/trophy_majors/crystal_blue"),
		_("models/inventory_items/trophy_majors/gold"),
		_("models/inventory_items/trophy_majors/velvet"),
		_("models/inventory_items/cologne_prediction/cologne_prediction_glass"),
		nullptr,
		_("models/props_shacks/fishing_net01"),
		_("models/inventory_items/hydra_crystal/hydra_crystal"),
	};

	inline void* materials[PASS_COUNT][MATERIAL_COUNT]{};
	inline bool materialsTried[PASS_COUNT][MATERIAL_COUNT]{};
	constexpr std::uintptr_t UPDATE_MATERIAL_ADDRESS = 0x433C6694u;
	constexpr std::array<std::uint8_t, 12> UPDATE_MATERIAL_CODE{ 0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8, 0x81, 0xEC, 0x98, 0x01, 0x00, 0x00 };
	constexpr std::uintptr_t HISTORY_ADDRESS = 0x434066D9u;
	constexpr std::array<std::uint8_t, 6> HISTORY_CODE{ 0x8B, 0x8E, 0x78, 0x06, 0x00, 0x00 };
	constexpr int PLAYER_SLOT = 0x454, TEAMMATE_SLOT = 0x498, LOCAL_SLOT = 0x4DC;

	template <class Fn>
	Fn Virtual(void* object, std::size_t index) noexcept {
		return (*reinterpret_cast<Fn**>(object))[index];
	}

	void* Interface(const char* module, const char* name) noexcept;
	void* MaterialFor(int pass, int index) noexcept;

	__forceinline void SetVector(void* material, const char* var, float x, float y, float z) noexcept {
		bool found = false;
		void* v = Virtual<void*(__thiscall*)(void*, const char*, bool*, bool)>(material, 11)(material, var, &found, false);
		if (v != nullptr && found) {
			Virtual<void(__thiscall*)(void*, float, float, float)>(v, 11)(v, x, y, z);
		}
	}

	__forceinline void SetFloat(void* material, const char* var, float value) noexcept {
		bool found = false;
		void* v = Virtual<void*(__thiscall*)(void*, const char*, bool*, bool)>(material, 11)(material, var, &found, false);
		if (v != nullptr && found) {
			Virtual<void(__thiscall*)(void*, float)>(v, 3)(v, value);
		}
	}

	void Hsv(float h, float s, float out[3]) noexcept;
	void* Prepare(const Choice_t& choice, int pass) noexcept;
	int PassOf(std::uintptr_t returnAddress, int slot) noexcept;
	using UpdateMaterialFn = void*(__thiscall*)(void*, void*);
	inline UpdateMaterialFn originalUpdateMaterial = nullptr;
	constexpr int SKEET_TYPES = 7, SKEET_STAND_IN = 6;

	constexpr MATERIAL EXTRA_MATERIALS[] = { PULSE_GLOW, WIREFRAME, GHOST, PEARLESCENT, RAINBOW_GLOW, CRYSTAL, CRYSTAL_BLUE, GOLD, VELVET,
		GLASS, SCANLINE, FISHNET, HYDRA_CRYSTAL };

	inline const wchar_t* const EXTRA_NAMES[] = { _(L"Pulse glow"), _(L"Wireframe"), _(L"Ghost"), _(L"Pearlescent"), _(L"Rainbow glow"),
		_(L"Crystal"), _(L"Crystal blue"), _(L"Gold"), _(L"Velvet"), _(L"Glass"), _(L"Scanline"), _(L"Fishnet"), _(L"Hydra crystal") };

	constexpr int EXTRA_COUNT = static_cast<int>(std::size(EXTRA_MATERIALS));
	constexpr int SLOT_COUNT = 8, FIRST_SLOT = 0x454, SLOT_STRIDE = 0x44;
	void* Resolve(void* chams, void* slot, int pass) noexcept;
	void* __fastcall UpdateMaterial(void* chams, void*, void* slot) noexcept;
	void* __cdecl HistoryMaterial(void* original) noexcept;
	void __cdecl History(std::uint8_t* regs) noexcept;
	void HistoryStub();
	bool Write(std::uintptr_t address, const void* code, std::size_t size) noexcept;
	void Jump(std::uint8_t* at, const void* to) noexcept;

	template <std::size_t N>
	bool Matches(std::uintptr_t address, const std::array<std::uint8_t, N>& code) noexcept {
		return !IsBadReadPtr(reinterpret_cast<const void*>(address), N) &&
			std::memcmp(reinterpret_cast<const void*>(address), code.data(), N) == 0;
	}

}
