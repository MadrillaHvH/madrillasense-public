#pragma once

#include <Windows.h>
#include <atomic>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>
#include "skCrypter.h"

namespace MenuAnim {
	bool Install() noexcept;
	void* Device() noexcept;

	int __cdecl NativePreviewRect(void* luaState) noexcept;

	using OverlayFn = void (*)(void* menu, void* renderer);
	void SetOverlay(OverlayFn fn) noexcept;

	bool TabSlide(void* tab, int& yOffset, float& alpha, int clipRect[4]) noexcept;

	constexpr std::uintptr_t MENU_RENDER_ADDRESS = 0x433AC5E2u;
	constexpr std::array<std::uint8_t, 7> MENU_RENDER_PROLOGUE{ 0x56, 0xFF, 0x74, 0x24, 0x08, 0x8B, 0xF1 };
	constexpr std::uintptr_t ACCENT_COLOR_ADDRESS = 0x43468FB0u;
	constexpr std::size_t MENU_POS = 0x0C;
	constexpr std::size_t MENU_SIZE = 0x14;
	constexpr std::size_t MENU_STATUS = 0x34;
	constexpr std::size_t MENU_TABS_BEGIN = 0x54;
	constexpr std::size_t MENU_TABS_END = 0x58;
	constexpr std::size_t MENU_CURRENT_TAB = 0x64;
	constexpr std::size_t MENU_BACKGROUND = 0xDC;
	constexpr std::size_t TAB_POS = 0x20;
	constexpr std::size_t TAB_SIZE = 0x28;
	constexpr std::size_t OBJECT_VISIBLE = 0x15;
	constexpr std::size_t OBJECT_POS = 0x20;
	constexpr std::size_t OBJECT_SIZE = 0x28;
	constexpr int PREVIEW_INSET_X = 8;
	constexpr int PREVIEW_INSET_TOP = 20;
	constexpr int PREVIEW_INSET_BOTTOM = 8;
	constexpr int PREVIEW_CAPTION_HEIGHT = 22;
	constexpr int CAPTION_FLAGS = 0;
	constexpr std::uint32_t CAPTION_COLOR = 0xFFC8C8C8;
	constexpr std::size_t MENU_ALPHA = 0xB0;
	constexpr std::uintptr_t LUA_TYPE_ADDRESS = 0x4343654Au;
	constexpr std::uintptr_t LUA_TO_LSTRING_ADDRESS = 0x43435597u;
	constexpr int PREVIEW_MIN_SIZE = 40;
	constexpr int PREVIEW_SUPERSAMPLE = 2;
	constexpr int PREVIEW_HIDE_MARGIN = 8;
	constexpr int CROSSHAIR_MARGIN = 48;
	constexpr int PREVIEW_SETTLE_FRAMES = 5;
	constexpr auto PREVIEW_REQUEST_TIMEOUT = std::chrono::milliseconds(250);
	constexpr std::uintptr_t FLUSH_SLOT_ADDRESS = 0x4346F470u;
	constexpr std::uintptr_t FLUSH_FUNCTION = 0x433C95CEu;
	constexpr std::size_t SLOT_UPDATE_TEXTURE = 20;
	constexpr std::size_t BACKEND_DEVICE = 0xC8;
	constexpr std::size_t BACKEND_TEXTURES_BEGIN = 0xD0;
	constexpr std::size_t BACKEND_TEXTURES_END = 0xD4;
	constexpr std::size_t TEXTURE_ENTRY_SIZE = 0x2C;
	constexpr std::size_t ENTRY_WIDTH = 0x04, ENTRY_HEIGHT = 0x08, ENTRY_TEXTURE = 0x24, ENTRY_DIRTY = 0x28;
	constexpr std::uintptr_t LUA_PUSH_NUMBER_ADDRESS = 0x4343525Fu;
	constexpr int TEXTURE_FLAG_REPEAT = 0x2;
	constexpr float BAR_SPEED = 18.f;
	constexpr int BAR_WIDTH = 2;
	constexpr std::uint32_t FALLBACK_BACKGROUND = 0xFF141414;
	constexpr bool DEBUG_RECTS = false;
	constexpr float SLIDE_DURATION = 0.35f;
	constexpr float SLIDE_FADE_DURATION = 0.15f;
	constexpr bool DIVINITY_TAB_EFFECTS = false;

	class __declspec(novtable) IRenderer {
		virtual void f0() = 0;
		virtual void f1() = 0;
		virtual void f2() = 0;
		virtual void f3() = 0;

	public:
		virtual void Rect(int x, int y, int w, int h, int color) = 0;

	private:
		virtual void f5() = 0;
		virtual void f6() = 0;
		virtual void f7() = 0;
		virtual void f8() = 0;
		virtual void f9() = 0;
		virtual void f10() = 0;
		virtual void f11() = 0;
		virtual void f12() = 0;
		virtual void f13() = 0;
		virtual void f14() = 0;

	public:
		virtual void __fastcall Text(int flags, int x, int y, int color, std::size_t maxlen, const wchar_t* text, std::size_t len) = 0;

	private:
		virtual void f16() = 0;

	public:
		virtual void __fastcall MeasureText(int* out, const wchar_t* text, std::size_t len, int flags) = 0;

	private:
		virtual void f18() = 0;

	public:
		virtual int __fastcall AddTexture(const unsigned char* data, int w, int h, std::size_t bytes, int i0, int i1) = 0;

	private:
		virtual void f20() = 0;
		virtual void f21() = 0;
		virtual void f22() = 0;

	public:
		virtual void __vectorcall Texture(int id, int x, int y, int color, int offset, int i0, int w, int h, int flag, float scale) = 0;

	private:
		virtual void f24() = 0;
		virtual void f25() = 0;
		virtual void f26() = 0;
		virtual void f27() = 0;

	public:
		virtual void __vectorcall SetAlpha(float alpha) = 0;
	};

	struct Vec2_t {
		int x, y;
	};

	template <typename T>
	T& At(void* base, std::size_t offset) noexcept {
		return *reinterpret_cast<T*>(static_cast<std::uint8_t*>(base) + offset);
	}

	using RenderFn = void(__thiscall*)(void* menu, IRenderer* renderer);
	inline RenderFn originalRender = nullptr;
	inline OverlayFn overlay = nullptr;

	__forceinline void Approach(float& value, float target, float speed, float dt) noexcept {
		value += (target - value) * std::min(1.f, dt * speed);
		if (std::abs(target - value) < 0.001f) {
			value = target;
		}
	}

	__forceinline std::uint32_t WithAlpha(std::uint32_t color, float alpha) noexcept {
		return (color & 0x00FFFFFFu) | (static_cast<std::uint32_t>(alpha * 255.f) << 24);
	}

	inline int lastTab = -1;
	inline float barY = -1.f;
	inline float barFrom = 0.f;
	inline std::chrono::steady_clock::time_point lastFrame{};
	void DrawAnimations(void* menu, IRenderer* renderer) noexcept;

	struct Rect4_t {
		int x, y, w, h;
	};

	using ReleaseFn = unsigned long(__stdcall*)(void*);
	using CreateTextureFn = long(__stdcall*)(void*, unsigned, unsigned, unsigned, unsigned long, int, int, void**, void*);
	using GetRenderTargetFn = long(__stdcall*)(void*, unsigned long, void**);
	using StretchRectFn = long(__stdcall*)(void*, void*, const RECT*, void*, const RECT*, int);
	using GetSurfaceLevelFn = long(__stdcall*)(void*, unsigned, void**);

	struct SurfaceDesc_t {
		int format, type;
		unsigned long usage;
		int pool, multisample;
		unsigned long quality;
		unsigned width, height;
	};

	using GetDescFn = long(__stdcall*)(void*, SurfaceDesc_t*);

	constexpr std::size_t D3D_RELEASE = 2, D3D_CREATE_TEXTURE = 23, D3D_STRETCH_RECT = 34, D3D_GET_RENDER_TARGET = 38,
						  TEX_GET_SURFACE_LEVEL = 18, SURF_GET_DESC = 12;

	constexpr int D3DFMT_X8R8G8B8 = 22, USAGE_RENDERTARGET = 1, D3DPOOL_DEFAULT = 0, D3DTEXF_NONE = 0, D3DTEXF_LINEAR = 2;

	template <typename Fn>
	Fn Virtual(void* object, std::size_t slot) noexcept {
		return reinterpret_cast<Fn>((*reinterpret_cast<void***>(object))[slot]);
	}

	__forceinline void Release(void* object) noexcept {
		if (object) {
			Virtual<ReleaseFn>(object, D3D_RELEASE)(object);
		}
	}

	using UpdateTextureFn = void(__fastcall*)(void* self, int id, int w, int h, const unsigned char* data, std::size_t bytes);
	using FlushFn = void(__thiscall*)(void* self);
	using PushNumberFn = void(__cdecl*)(void* luaState, double value);
	inline FlushFn originalFlush = nullptr;
	inline std::mutex previewLock;
	inline Rect4_t preview{};
	inline Rect4_t source{};
	inline bool previewValid = false;
	inline bool menuSteady = false;
	inline int settledFrames = 0;
	inline int previewTexture = -1;
	inline int textureW = 0, textureH = 0;
	inline void* ownTexture = nullptr;
	inline std::chrono::steady_clock::time_point previewWantedUntil{};
	inline std::wstring captionWeapon, captionSkin;

	__forceinline bool PreviewWanted() noexcept {
		return std::chrono::steady_clock::now() < previewWantedUntil;
	}

	bool FindPreview(void* menu, Rect4_t& out, bool skinsShown) noexcept;
	Rect4_t PlaceSource(void* menu, const Rect4_t& model) noexcept;
	void DrawCaption(IRenderer* renderer, const Rect4_t& model) noexcept;
	void DrawPreview(void* menu, IRenderer* renderer, bool skinsShown, int yOffset) noexcept;
	void CapturePreview(void* textures) noexcept;
	inline std::atomic<void*> skeetDevice{ nullptr };
	void __fastcall FlushHook(void* textures, void*);
	constexpr std::uintptr_t RENDERER_VTABLE = 0x43472A80u;

	constexpr std::size_t SLOT_SET_BOUNDS = 24, SLOT_GET_BOUNDS = 25, SLOT_RESET_BOUNDS = 26, SLOT_BOUNDS_PRESENT = 27;

	constexpr std::size_t TAB_INDEX_FIELD = 0x0C;
	constexpr std::size_t TAB_CHILDREN_BEGIN = 0x70, TAB_CHILDREN_END = 0x74;
	constexpr std::size_t MENU_SKINS_TAB = 0xC4;
	using SetBoundsFn = void(__fastcall*)(void* self, const int* bounds);
	using GetBoundsFn = const int*(__fastcall*)(void* self, int* out);
	using ResetBoundsFn = void(__fastcall*)(void* self, bool reset);
	using BoundsPresentFn = bool(__thiscall*)(void* self);
	using ChildRenderFn = void(__thiscall*)(void* child, IRenderer* renderer, const Vec2_t* origin);
	inline SetBoundsFn originalSetBounds = nullptr;
	inline GetBoundsFn getBounds = nullptr;
	inline ResetBoundsFn originalResetBounds = nullptr;
	inline BoundsPresentFn boundsPresent = nullptr;
	inline bool clipping = false;
	inline Rect4_t clip{};
	Rect4_t Intersect(const Rect4_t& a, const Rect4_t& b) noexcept;
	void __fastcall SetBoundsHook(void* self, const int* bounds);
	void __fastcall ResetBoundsHook(void* self, bool reset);
	bool PatchBounds() noexcept;

	struct Slide_t {
		void* from = nullptr;
		void* to = nullptr;
		float fromY = 0, toY = 0, fromAlpha = 1, toAlpha = 1;
	};

	inline Slide_t frameSlide{};
	inline void* shownTab = nullptr;
	inline void* slideFrom = nullptr;
	inline bool slideDown = true;
	inline std::chrono::steady_clock::time_point slideStart{};
	void* TabByIndex(void* menu, int index) noexcept;
	bool ContentRect(void* menu, void* tab, Rect4_t& out) noexcept;
	bool UpdateSlide(void* menu, void* current, Slide_t& out) noexcept;
	void DrawTabChildren(void* tab, IRenderer* renderer, Vec2_t origin) noexcept;
	void SetChildrenVisible(void* tab, std::vector<std::uint8_t>* saved, bool restore) noexcept;
	void __fastcall RenderHook(void* menu, void*, IRenderer* renderer);
	void WriteJump(std::uint8_t* source, const void* destination) noexcept;

}
