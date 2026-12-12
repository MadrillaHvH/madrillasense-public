#pragma once

#include <Windows.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <mutex>
#include "pattern_scan.hpp"
#include "skCrypter.h"

namespace PlayerPreview {
	int __cdecl NativePlayerPreview(void* luaState) noexcept;
	int __cdecl NativePlayerPreviewSize(void* luaState) noexcept;

	bool HiddenRect(int out[4]) noexcept;

	constexpr int DEFAULT_WIDTH = 200, DEFAULT_HEIGHT = 360;
	constexpr float MAX_SUPERSAMPLE = 2.f;
	constexpr int SOURCE_MARGIN = 8;
	constexpr int SETTLE_FRAMES = 3;
	constexpr unsigned char BACKGROUND = 23;
	inline const char* const ROOT_MODEL = _("models/player/custom_player/uiplayer/animset_uiplayer.mdl");
	inline const char* const PLAYER_MODEL = _("models/player/custom_player/legacy/tm_phoenix.mdl");
	inline const char* const WEAPON_MODEL = _("models/weapons/w_pist_elite.mdl");
	constexpr int IDLE_SEQUENCE = 32;
	constexpr float ANIMATION_SPEED = 0.5f;
	inline const char* const MATERIALS[] = { _("debug/debugambientcube"), _("debug/debugdrawflat") };
	constexpr float CAMERA_X = -65.f, CAMERA_Z = 37.f, VERTICAL_FOV = 80.f, NEAR_Z = 7.f, FAR_Z = 1000.f;
	constexpr float LIGHT[6] = { 0.45f, 1.05f, 0.75f, 0.75f, 0.95f, 0.35f };
	constexpr float YAW_FACING_CAMERA = -180.f;
	inline const char* const SIG_MERGED_MDL_CTOR = _("53 8B D9 56 57 8D 4B 04 C7 03 ? ? ? ? E8 ? ? ? ? 6A");
	inline const char* const SIG_SET_MERGED_MDL = _("55 8B EC 57 8B F9 8B 0D ? ? ? ? 85 C9 75");
	inline const char* const SIG_SETUP_BONES_FOR_ATTACHMENTS = _("55 8B EC 83 EC 14 83 3D ? ? ? ? ? 53");
	constexpr std::size_t MERGED_MDL_SIZE = 0x75C;
	constexpr std::size_t MDL_SEQUENCE = 0x58, MDL_TIME = 0x64, MDL_USE_SEQUENCE_FPS = 0x679, MDL_TIME_BASIS = 0x680;
	constexpr std::size_t MERGED_SET_MDL_PATH = 4;
	constexpr std::size_t MS_FIND_MATERIAL = 84, MS_FIND_TEXTURE = 91, MS_RENDER_CONTEXT = 115;

	constexpr std::size_t CTX_RELEASE = 1, CTX_BEGIN_RENDER = 2, CTX_END_RENDER = 3, CTX_BIND_CUBEMAP = 5, CTX_CLEAR_BUFFERS = 12,
						  CTX_AMBIENT_LIGHT_CUBE = 18, CTX_CLEAR_COLOR = 79, CTX_PUSH_RT_VIEWPORT = 119, CTX_POP_RT_VIEWPORT = 120,
						  CTX_LIGHTING_ORIGIN = 158;

	constexpr std::size_t STUDIO_AMBIENT_LIGHT_COLORS = 20, STUDIO_LOCAL_LIGHTS = 22, STUDIO_COLOR_MODULATION = 27,
						  STUDIO_ALPHA_MODULATION = 28, STUDIO_FORCED_MATERIAL_OVERRIDE = 33;

	constexpr std::size_t MODEL_RENDER_SUPPRESS_LIGHTING = 24;
	constexpr std::size_t MEMALLOC_ALLOC = 1;
	constexpr std::uintptr_t FLUSH_SLOT_ADDRESS = 0x4346F470u;

	constexpr std::size_t BACKEND_DEVICE = 0xC8, BACKEND_TEXTURES_BEGIN = 0xD0, BACKEND_TEXTURES_END = 0xD4, TEXTURE_ENTRY_SIZE = 0x2C,
						  ENTRY_WIDTH = 0x04, ENTRY_HEIGHT = 0x08, ENTRY_TEXTURE = 0x24, ENTRY_DIRTY = 0x28;

	constexpr std::size_t MENU_POS = 0x0C, MENU_SIZE = 0x14;

	constexpr std::size_t D3D_RELEASE = 2, D3D_CREATE_TEXTURE = 23, D3D_STRETCH_RECT = 34, D3D_GET_RENDER_TARGET = 38,
						  TEX_GET_SURFACE_LEVEL = 18, SURF_GET_DESC = 12;

	constexpr int D3DFMT_X8R8G8B8 = 22, USAGE_RENDERTARGET = 1, D3DPOOL_DEFAULT = 0, D3DTEXF_LINEAR = 2;

	struct SurfaceDesc_t {
		int format, type;
		unsigned long usage;
		int pool, multisample;
		unsigned long quality;
		unsigned width, height;
	};

	constexpr std::uintptr_t CHAMS_OBJECT_POINTER = 0x43475A1Cu;
	constexpr std::uintptr_t ENEMY_CHAMS_MATERIAL = 0x43336B64u;
	constexpr std::size_t CHAMS_VISIBLE = 0x104, CHAMS_VISIBLE_COLOR = 0x118, CHAMS_HIDDEN = 0x12C, CHAMS_HIDDEN_COLOR = 0x140;
	constexpr std::size_t MATERIAL_SET_VAR_FLAG = 29;
	constexpr int VAR_IGNOREZ = 0x8000, VAR_NOFOG = 0x4000;
	constexpr std::uintptr_t LUA_TYPE_ADDRESS = 0x4343654Au;
	constexpr std::uintptr_t LUA_PUSH_NUMBER_ADDRESS = 0x4343525Fu;
	constexpr std::uintptr_t LUA_PUSH_STRING_ADDRESS = 0x434370E4u;
	constexpr std::uintptr_t MENU_POINTER_ADDRESS = 0x43476924u;
	constexpr std::size_t MENU_ALPHA = 0xB0;
	constexpr int LUA_TYPE_NUMBER = 3;

	struct Matrix3x4_t {
		float m[3][4];
	};

	class RenderToRtHelper {
	public:
		virtual void Draw(const Matrix3x4_t& rootToWorld) = 0;
		virtual bool BoundingSphere(float* center, float& radius) = 0;
		virtual void* GetEnvCubeMap() = 0;
	};

	class MergedMdl : public RenderToRtHelper {
	public:
		virtual ~MergedMdl() {}

		virtual void SetMdl(unsigned short handle, void* owner = nullptr, void* proxy = nullptr) = 0;
		virtual void SetMdl(const char* path, void* owner = nullptr, void* proxy = nullptr) = 0;
	};

	class RenderView {
		virtual void F0() = 0;
		virtual void F1() = 0;
		virtual void F2() = 0;
		virtual void F3() = 0;

	public:
		virtual void SetBlend(float blend) = 0;
		virtual float GetBlend() = 0;
		virtual void SetColorModulation(const float* color) = 0;

	private:
		virtual void F7() = 0;
		virtual void F8() = 0;
		virtual void F9() = 0;
		virtual void F10() = 0;
		virtual void F11() = 0;
		virtual void F12() = 0;
		virtual void F13() = 0;
		virtual void F14() = 0;
		virtual void F15() = 0;
		virtual void F16() = 0;
		virtual void F17() = 0;
		virtual void F18() = 0;
		virtual void F19() = 0;
		virtual void F20() = 0;
		virtual void F21() = 0;
		virtual void F22() = 0;
		virtual void F23() = 0;
		virtual void F24() = 0;
		virtual void F25() = 0;
		virtual void F26() = 0;
		virtual void F27() = 0;
		virtual void F28() = 0;
		virtual void F29() = 0;
		virtual void F30() = 0;
		virtual void F31() = 0;
		virtual void F32() = 0;
		virtual void F33() = 0;
		virtual void F34() = 0;
		virtual void F35() = 0;
		virtual void F36() = 0;
		virtual void F37() = 0;
		virtual void F38() = 0;
		virtual void F39() = 0;
		virtual void F40() = 0;
		virtual void F41() = 0;
		virtual void F42() = 0;

	public:
		virtual void Push3DView(void* context, const void* view, int flags, void* target, void* frustum) = 0;
		virtual void Push2DView(void* context, const void* view, int flags, void* target, void* frustum) = 0;
		virtual void PopView(void* context, void* frustum) = 0;

	private:
		virtual void G0() = 0;
		virtual void G1() = 0;
		virtual void G2() = 0;
		virtual void G3() = 0;
		virtual void G4() = 0;
		virtual void G5() = 0;
		virtual void G6() = 0;
		virtual void G7() = 0;
		virtual void G8() = 0;

	public:
		virtual void Push3DView(void* context, const void* view, int flags, void* target, void* frustum, void* depth) = 0;
	};

	constexpr std::size_t VIEW_X = 0x00, VIEW_Y = 0x08, VIEW_WIDTH = 0x10, VIEW_HEIGHT = 0x18, VIEW_ORTHO = 0x20, VIEW_FOV = 0xB0,
						  VIEW_ORIGIN = 0xB8, VIEW_ANGLES = 0xC4, VIEW_NEAR = 0xD0, VIEW_FAR = 0xD4, VIEW_ASPECT = 0xE0, VIEW_BLOOM = 0x14A,
						  VIEW_SIZE = 0x200;

	constexpr int VIEW_CLEAR_COLOR = 0x1, VIEW_CLEAR_DEPTH = 0x2, VIEW_CLEAR_STENCIL = 0x20;

	template <typename Fn>
	Fn Virtual(void* object, std::size_t slot) noexcept {
		return reinterpret_cast<Fn>((*reinterpret_cast<void***>(object))[slot]);
	}

	template <typename T>
	T& At(void* base, std::size_t offset) noexcept {
		return *reinterpret_cast<T*>(static_cast<std::uint8_t*>(base) + offset);
	}

	void* Interface(const char* module, const char* name) noexcept;
	inline void* materialSystem = nullptr;
	inline void* studioRender = nullptr;
	inline void* modelRender = nullptr;
	inline RenderView* renderView = nullptr;
	inline void* memAlloc = nullptr;
	inline void(__thiscall* mergedMdlCtor)(void*) = nullptr;
	inline void(__thiscall* setMergedMdl)(void*, const char*, void*, void*, bool) = nullptr;
	inline void(__thiscall* setupBonesForAttachments)(void*) = nullptr;
	inline void* cubemap = nullptr;
	inline MergedMdl* model = nullptr;
	inline int mdlColor = -1;
	constexpr std::size_t MATERIAL_ALPHA_MODULATE = 27, MATERIAL_COLOR_MODULATE = 28;
	void TintMaterial(void* material, const unsigned char rgba[4]) noexcept;

	__forceinline int FindMdlColor() noexcept {
		for (const int offset : { 0x4A, 0x48, 0x46 }) {
			if (At<std::uint32_t>(model, offset) == 0xFFFFFFFFu) {
				return offset;
			}
		}
		return -2;
	}

	inline void* material[std::size(MATERIALS)]{};
	inline std::chrono::steady_clock::time_point lastFrame{};
	inline std::mutex swapLock;

	struct Rect_t {
		int x, y, w, h;
	};

	inline int swapTexture = -1;
	inline Rect_t source{};
	inline int settled = 0;
	inline void* ownTexture = nullptr;
	inline char flushStatus[96]{};
	inline const char* status = _("");
	inline const char* step = _("");
	inline char crashStatus[96]{};
	using FlushFn = void(__thiscall*)(void* self);
	inline FlushFn originalFlush = nullptr;
	bool Ready() noexcept;
	bool Prepare() noexcept;

	__forceinline Matrix3x4_t YawMatrix(float yaw) noexcept {
		const float r = yaw * 3.14159265f / 180.f, c = std::cos(r), s = std::sin(r);
		return { { { c, -s, 0.f, 0.f }, { s, c, 0.f, 0.f }, { 0.f, 0.f, 1.f, 0.f } } };
	}

	bool SkeetChams(void*& materialOut, unsigned char rgba[4], bool hidden) noexcept;
	inline int renderStage = 0;
	inline void* renderContext = nullptr;
	inline std::uint8_t renderFrustum[6 * 20]{};

	void Render(
		const Rect_t& at, float yaw, int chams, const unsigned char ownRgba[4], int materialIndex, const unsigned char glow[4]) noexcept;

	bool RenderCleanup(void*) noexcept;
	bool Guarded(bool (*body)(void*), void* arguments) noexcept;

	struct RenderArguments_t {
		Rect_t at;
		float yaw;
		int chams;
		unsigned char rgba[4];
		int materialIndex;
		unsigned char glow[4];
	};

	bool PrepareBody(void*) noexcept;
	bool RenderBody(void* p) noexcept;
	constexpr auto REQUEST_TIMEOUT = std::chrono::milliseconds(250);

	struct Request_t {
		int texture = -1, width = DEFAULT_WIDTH, height = DEFAULT_HEIGHT;
		RenderArguments_t arguments{};
		std::chrono::steady_clock::time_point until{};
	};
	inline Request_t request;

	inline bool lastDrawn = false;
	inline DWORD luaThread = 0, paintThread = 0;
	bool HookFlush() noexcept;
	void Paint() noexcept;
	constexpr std::size_t PANEL_GET_NAME = 36, PANEL_PAINT_TRAVERSE = 41;
	using PaintTraverseFn = void(__thiscall*)(void*, unsigned, bool, bool);
	inline PaintTraverseFn originalPaintTraverse = nullptr;
	inline unsigned focusOverlay = 0;
	void __fastcall PaintTraverseHook(void* self, void*, unsigned panel, bool forceRepaint, bool allowForce);
	bool HookPaint() noexcept;

	__forceinline void Release(void* object) noexcept {
		if (object) {
			Virtual<unsigned long(__stdcall*)(void*)>(object, D3D_RELEASE)(object);
		}
	}

	void Capture(void* textures) noexcept;
	void __fastcall FlushHook(void* textures, void*);
	bool HookFlush() noexcept;
	bool ReadNumber(void* luaState, int index, double& out) noexcept;

	__forceinline void PushNumber(void* luaState, double value) noexcept {
		reinterpret_cast<void(__cdecl*)(void*, double)>(LUA_PUSH_NUMBER_ADDRESS)(luaState, value);
	}

}
