#pragma once

#include <Windows.h>
#include <d3d9.h>
#include <d3dcommon.h>
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>
#include "pattern_scan.hpp"
#include "skCrypter.h"

namespace RendererBlur {
	bool Install() noexcept;
	void Remove() noexcept;
	bool IsInstalled() noexcept;

	int __cdecl NativeGlass(void* luaState) noexcept;
	int __cdecl NativeGlyph(void* luaState) noexcept;
	int __cdecl NativeSnow(void* luaState) noexcept;
	int __cdecl NativeCursor(void* luaState) noexcept;
	int __cdecl NativeProcAddress(void* luaState) noexcept;

	constexpr std::uintptr_t QUEUE_BLUR_ADDRESS = 0x433F2AE2u;
	constexpr std::uintptr_t BLUR_CALL_ADDRESS = 0x433F3DB6u;
	constexpr std::uintptr_t PAINT_UI_ADDRESS = 0x4336F85Eu;
	constexpr std::uintptr_t PAINT_UI_CALL_ADDRESS = 0x433AD637u;
	constexpr std::uintptr_t REPLAY_OVERLAY_ADDRESS = 0x4338ACAEu;
	constexpr std::uintptr_t REPLAY_OVERLAY_CALL_ADDRESS = 0x433841B3u;
	constexpr std::uintptr_t BLUR_CONTEXT_ADDRESS = 0x43475A20u;

	constexpr std::array<std::uint8_t, 13> BLUR_CALL_SITE{ 0x85, 0xC9, 0x74, 0x09, 0x50, 0x55, 0x53, 0x57, 0xE8, 0x27, 0xED, 0xFF, 0xFF };

	constexpr std::array<std::uint8_t, 11> PAINT_UI_CALL_SITE{ 0x8D, 0x54, 0x24, 0x08, 0x8B, 0xCF, 0xE8, 0x22, 0x22, 0xFC, 0xFF };

	constexpr std::array<std::uint8_t, 14> REPLAY_OVERLAY_CALL_SITE{ 0x83, 0x3D, 0xFC, 0xC9, 0x47, 0x43, 0x00, 0x75, 0x05, 0xE8, 0xF6, 0x6A,
		0x00, 0x00 };

	constexpr std::size_t BLUR_CALL_OFFSET = 8;
	constexpr std::size_t PAINT_UI_CALL_OFFSET = 6;
	constexpr std::size_t REPLAY_OVERLAY_CALL_OFFSET = 9;
	constexpr std::size_t CALL_SIZE = 5;
	constexpr std::size_t CONTEXT_RECTS_BEGIN = 0x28;
	constexpr std::size_t CONTEXT_RECTS_END = 0x2C;
	constexpr std::size_t MAX_QUEUED = 4096;
	inline const char* const DEVICE_SIGNATURE = _("A1 ? ? ? ? 50 8B 08 FF 51 0C");
	constexpr int DOWNSCALE = 4;
	constexpr int BLUR_ITERATIONS = 3;

	inline const char* const BLUR_SHADER_SOURCE = _(R"(
sampler source : register(s0);
float4 step_size : register(c0);
float4 main(float2 uv : TEXCOORD0) : COLOR
{
    float4 color = tex2D(source, uv) * 0.2270270;
    color += (tex2D(source, uv + step_size.xy * 1.3846154) + tex2D(source, uv - step_size.xy * 1.3846154)) * 0.3162162;
    color += (tex2D(source, uv + step_size.xy * 3.2307692) + tex2D(source, uv - step_size.xy * 3.2307692)) * 0.0702703;
    return color;
}
)");

	struct Rect_t {
		std::int16_t x, y, w, h;
	};

	static_assert(sizeof(Rect_t) == 8);

	struct Glass_t {
		float x, y, w, h, radius, r, g, b, tint, rim, refraction, band;
	};

	constexpr std::size_t MAX_GLASS = 512;

	inline const char* const GLASS_SHADER_SOURCE = _(R"(
sampler scene : register(s0);
float4 rect : register(c0);
float4 params : register(c1);
float4 screen : register(c2);
float4 tint : register(c3);
float4 main(float2 uv : TEXCOORD0) : COLOR
{
    float2 halfsize = rect.zw * 0.5;
    float2 p = uv * screen.xy - rect.xy - halfsize;
    float2 q = abs(p) - halfsize + params.x;
    float d = length(max(q, 0)) + min(max(q.x, q.y), 0) - params.x;
    float coverage = saturate(0.5 - d);
    float rim = saturate(1 + d / params.w);
    float bend = rim * rim;
    float2 dir = p / max(halfsize, 1);
    float2 offset = -dir * bend * params.z * screen.zw;
    float3 c;
    c.r = tex2D(scene, uv + offset * 1.15).r;
    c.g = tex2D(scene, uv + offset).g;
    c.b = tex2D(scene, uv + offset * 0.85).b;
    c = c * 1.1 + 0.035;
    c = lerp(c, tint.rgb, tint.a);
    float top = saturate(0.5 - p.y / max(rect.w, 1));
    float line = saturate(1 - abs(d + 1.25));
    c += (bend * rim * 0.6 + line) * params.y * (0.35 + top);
    return float4(c, coverage);
}
)");

	struct Vertex_t {
		float x, y, z, rhw, u, v;
	};

	constexpr DWORD VERTEX_FORMAT = D3DFVF_XYZRHW | D3DFVF_TEX1;
	using QueueBlurFn = void(__thiscall*)(void*, int, int, int, int);
	using PaintUiFn = void(__fastcall*)(void*, void*);
	using ReplayOverlayFn = void(__cdecl*)();

	using D3DCompileFn = HRESULT(WINAPI*)(LPCVOID, SIZE_T, LPCSTR, const void*, void*, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob**, ID3DBlob**);

	inline const auto QUEUE_BLUR = reinterpret_cast<QueueBlurFn>(QUEUE_BLUR_ADDRESS);
	inline const auto PAINT_UI = reinterpret_cast<PaintUiFn>(PAINT_UI_ADDRESS);
	inline const auto REPLAY_OVERLAY = reinterpret_cast<ReplayOverlayFn>(REPLAY_OVERLAY_ADDRESS);
	inline IDirect3DDevice9** deviceSlot = nullptr;
	inline std::mutex rectsMutex;
	inline std::vector<Rect_t> latestRects;
	inline std::vector<Glass_t> pendingGlass;
	inline std::vector<Glass_t> latestGlass;
	inline std::vector<Rect_t> drawnRects;
	inline std::vector<Glass_t> drawnGlass;
	inline IDirect3DPixelShader9* glassShader = nullptr;
	inline std::atomic<int> glassState{ 0 };
	inline IDirect3DPixelShader9* blurShader = nullptr;
	inline IDirect3DDevice9* blurShaderDevice = nullptr;
	inline bool blurShaderFailed = false;

	struct CallPatch_t {
		std::uintptr_t address;
		std::array<std::uint8_t, CALL_SIZE> original{};
	};

	struct PatchState_t {
		std::mutex mutex;
		bool installed{};
		CallPatch_t blurCall{ BLUR_CALL_ADDRESS };
		CallPatch_t paintUiCall{ PAINT_UI_CALL_ADDRESS };
		CallPatch_t replayOverlayCall{ REPLAY_OVERLAY_CALL_ADDRESS };
	};

	inline PatchState_t patchState;

	template <typename T>
	T& At(void* base, std::size_t offset) noexcept {
		return *reinterpret_cast<T*>(static_cast<std::uint8_t*>(base) + offset);
	}

	void __fastcall QueueBlur(void* context, void*, int x, int y, int w, int h) noexcept;
	void __fastcall PaintUi(void* renderer, void* frame) noexcept;
	void Log(const char* message) noexcept;
	IDirect3DPixelShader9* Compile(IDirect3DDevice9* device, const char* source) noexcept;
	IDirect3DPixelShader9* BlurShader(IDirect3DDevice9* device) noexcept;
	void DrawQuad(IDirect3DDevice9* device, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1) noexcept;
	void SetStates(IDirect3DDevice9* device) noexcept;

	void BlurPass(IDirect3DDevice9* device, IDirect3DPixelShader9* shader, IDirect3DTexture9* source, IDirect3DTexture9* target, int width,
		int height, bool horizontal) noexcept;

	void DrawBlur(IDirect3DDevice9* device, const std::vector<Rect_t>& rects, const std::vector<Glass_t>& glass) noexcept;
	IDirect3DDevice9** FindDeviceSlot() noexcept;
	inline std::atomic<int> snowCount{ 0 };
	inline std::atomic<int> snowFrames{ 0 }, snowVertices{ 0 };
	inline std::atomic<long> snowResult{ 0 };
	inline std::atomic<int> menuX{ 0 }, menuY{ 0 }, menuW{ 0 };

	struct ColorVertex_t {
		float x, y, z, rhw;
		D3DCOLOR color;
	};

	__forceinline void Tri(
		std::vector<ColorVertex_t>& v, float x0, float y0, float x1, float y1, float x2, float y2, D3DCOLOR c0, D3DCOLOR c1, D3DCOLOR c2) {
		v.push_back({ x0, y0, 0.f, 1.f, c0 });
		v.push_back({ x1, y1, 0.f, 1.f, c1 });
		v.push_back({ x2, y2, 0.f, 1.f, c2 });
	}

	void Disc(std::vector<ColorVertex_t>& v, float x, float y, float r, D3DCOLOR center, D3DCOLOR edge, int sides = 12);

	__forceinline void Quad(std::vector<ColorVertex_t>& v, float x0, float y0, float x1, float y1, D3DCOLOR c) {
		Tri(v, x0, y0, x1, y0, x1, y1, c, c, c);
		Tri(v, x0, y0, x1, y1, x0, y1, c, c, c);
	}

	__forceinline float Hash(int i) noexcept {
		std::uint32_t h = static_cast<std::uint32_t>(i) * 2654435761u;
		h ^= h >> 15;
		h *= 2246822519u;
		h ^= h >> 13;
		return (h & 0xFFFF) / 65536.f;
	}

	void MenuDecorations(std::vector<ColorVertex_t>& v, float x, float y, float w, float t);

	struct Flake_t {
		float x, y, speed, size, phase, sway;
	};

	inline std::vector<Flake_t> flakes;
	inline std::uint32_t snowSeed = 0x2545F491u;
	inline LARGE_INTEGER snowLast{};

	__forceinline float Random() noexcept {
		snowSeed ^= snowSeed << 13;
		snowSeed ^= snowSeed >> 17;
		snowSeed ^= snowSeed << 5;
		return (snowSeed & 0xFFFFFF) / static_cast<float>(0x1000000);
	}

	__forceinline Flake_t NewFlake(float w, float h, bool anywhere) noexcept {
		return { Random() * w, anywhere ? Random() * h : -5.f, 25.f + Random() * 55.f, 1.f + Random() * 2.2f, Random() * 6.28f,
			10.f + Random() * 25.f };
	}

	void DrawSnow(IDirect3DDevice9* device) noexcept;
	void __cdecl ReplayOverlay() noexcept;
	bool WriteCode(std::uintptr_t address, const std::uint8_t* bytes, std::size_t size) noexcept;
	bool WriteCall(CallPatch_t& patch, const void* destination) noexcept;

	__forceinline void RestoreCall(const CallPatch_t& patch) noexcept {
		WriteCode(patch.address, patch.original.data(), CALL_SIZE);
	}

	template <std::size_t N>
	bool HasBytes(std::uintptr_t address, const std::array<std::uint8_t, N>& expected) noexcept {
		return std::memcmp(reinterpret_cast<const void*>(address), expected.data(), N) == 0;
	}

	IDirect3DDevice9** FindDeviceSlot() noexcept;
	constexpr std::uintptr_t LUA_TYPE_ADDRESS = 0x4343654Au;
	constexpr std::uintptr_t LUA_PUSH_NUMBER_ADDRESS = 0x4343525Fu;
	constexpr std::uintptr_t LUA_PUSH_LSTRING_ADDRESS = 0x43426891u;
	constexpr std::uintptr_t LUA_TO_LSTRING_ADDRESS = 0x43435597u;
	constexpr int LUA_TYPE_NUMBER = 3;
	using TypeFn = int(__cdecl*)(void*, int);
	using PushNumberFn = void(__cdecl*)(void*, double);
	using PushLStringFn = void(__cdecl*)(void*, const char*, std::size_t);
	using ToLStringFn = const char*(__cdecl*)(void*, int, std::size_t*);
	double Number(void* luaState, int index, double fallback) noexcept;

	struct FontKey_t {
		std::wstring face;
		int height, weight;
		HFONT font;
	};

	inline std::vector<FontKey_t> fonts;
	inline std::mutex fontsMutex;
	HFONT FontFor(const std::wstring& face, int height, int weight) noexcept;

}
