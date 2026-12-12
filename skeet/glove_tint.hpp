#pragma once

#include <Windows.h>
#include <string>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <cctype>
#include <atomic>
#include <commdlg.h>
#include <map>
#include <set>
#include <thread>
#include <vector>
#include "pattern_scan.hpp"
#include "skCrypter.h"

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "comdlg32.lib")

namespace GloveTint {
	bool Install() noexcept;

	int __cdecl NativeGloveTint(void* luaState) noexcept;

	int __cdecl NativeGloveCurrent(void* luaState) noexcept;

	int __cdecl NativeGloveOverlay(void* luaState) noexcept;

	int __cdecl NativeGloveCs2Pattern(void* luaState) noexcept;

	int __cdecl NativeWorldColor(void* luaState) noexcept;

	int __cdecl NativeGloveBrowsePng(void* luaState) noexcept;
	int __cdecl NativeGloveBrowsedPng(void* luaState) noexcept;

	int __cdecl NativePasteText(void* luaState) noexcept;

	int __cdecl NativeGloveHd(void* luaState) noexcept;

	int __cdecl NativeGloveClean(void* luaState) noexcept;

	int __cdecl NativeGloveRefresh(void* luaState) noexcept;

	int __cdecl NativeModelPacks(void* luaState) noexcept;
	int __cdecl NativeModelPacksMount(void* luaState) noexcept;
	int __cdecl NativeModelPacksResolve(void* luaState) noexcept;
	std::string ModelPacksReport(const std::string& gamePath);

	constexpr std::size_t SLOT_CREATE_MATERIAL = 83;
	constexpr std::size_t KV_VALUE = 0x04;
	constexpr std::size_t KV_TYPE = 0x10;
	constexpr std::size_t KV_SYSTEM = 0x14;
	constexpr std::size_t KV_PEER = 0x1C;
	constexpr std::size_t KV_SUB = 0x20;
	constexpr std::uint8_t KV_TYPE_STRING = 1;
	constexpr std::size_t KVS_GET_SYMBOL = 4;
	constexpr std::uintptr_t RELOAD_COMMAND_RVA = 0xDFCBDCu;
	constexpr std::uintptr_t FIND_KEY_RVA = 0x99A6D0u;
	constexpr std::size_t COMMAND_NAME = 0x0C;
	constexpr std::size_t COMMAND_FLAGS = 0x14;
	constexpr int FCVAR_CHEAT_DEVONLY = 0x4000 | 0x2;
	constexpr std::uintptr_t LUA_TYPE_ADDRESS = 0x4343654Au;
	constexpr std::uintptr_t LUA_TO_LSTRING_ADDRESS = 0x43435597u;
	constexpr std::uintptr_t LUA_PUSH_STRING_ADDRESS = 0x434370E4u;
	using PushStringFn = void(__cdecl*)(void*, const char*);
	constexpr int LUA_TYPE_NUMBER = 3;
	constexpr int LUA_TYPE_STRING = 4;
	using FindKeyFn = void*(__thiscall*)(void* kv, const char* name, bool create);
	using CreateMaterialFn = void*(__thiscall*)(void* self, const char* name, void* kv);
	using GetSymbolFn = int(__thiscall*)(void* system, const char* name, bool create);
	using KeyValuesSystemFn = void*(__cdecl*)();
	using CreateInterfaceFn = void*(__cdecl*)(const char* name, int* status);
	using TypeFn = int(__cdecl*)(void*, int);
	using ToLStringFn = const char*(__cdecl*)(void*, int, std::size_t*);
	constexpr std::size_t KV_INT = 0x0C;
	constexpr std::uint8_t KV_TYPE_INT = 2;
	constexpr std::uint8_t KV_TYPE_FLOAT = 3;
	constexpr std::size_t MEMALLOC_REALLOC = 3;
	inline CreateMaterialFn originalCreateMaterial = nullptr;
	inline std::mutex tintLock;
	using Colors = std::array<std::array<int, 3>, 8>;
	inline std::map<std::string, Colors> overrides;

	struct Overlay_t {
		int region = 0, opacity = 100;
		int brightness = 100;
		bool whole = false;
		bool keepDetail = true;
		double scale = 1, rotation = 0;
		double scaleY = 0;
		double offsetX = 0, offsetY = 0;
		unsigned id = 0;
		std::string path;
		std::string mask;
		std::string base;
		std::string normalPath;
		std::string normalName;
		std::string passes;
		UINT width = 0, height = 0;
		std::vector<std::uint8_t> bgra;
		bool loadFailed = false;
	};

	inline std::map<std::string, Overlay_t> overlays;
	inline unsigned overlayCount = 0;
	inline const unsigned SESSION_TAG = GetTickCount();
	inline std::string overlayFile;
	inline bool cleanGloves = false;
	inline std::atomic<bool> browsing{ false };
	inline std::string browsed;
	inline std::string lastGlove, lastMask, lastSkin, lastPalette, lastPattern;
	inline unsigned lastGloveSize = 0;
	bool GloveMask(const char* mask, std::string& folder, std::string& file);

	template <typename T>
	T& At(void* base, std::size_t offset) noexcept {
		return *reinterpret_cast<T*>(static_cast<std::uint8_t*>(base) + offset);
	}

	bool IsReadable(const void* p, std::size_t size) noexcept;
	void* KeyValuesSystemOf(void* kv) noexcept;
	void* FindChild(void* kv, void* system, const char* name) noexcept;
	void HideChild(void* kv, void* system, const char* name) noexcept;

	__forceinline char* StringValue(void* key) noexcept {
		if (key == nullptr || At<std::uint8_t>(key, KV_TYPE) != KV_TYPE_STRING)
			return nullptr;
		char* text = At<char*>(key, KV_VALUE);
		return IsReadable(text, 1) ? text : nullptr;
	}

	int IntValue(void* key, int fallback) noexcept;
	void SetString(void* key, const char* text) noexcept;
	void* FindOrAddChild(void* kv, const char* name) noexcept;
	bool WriteVtf(const std::string& path, UINT width, UINT height, const std::vector<std::uint8_t>& bgra);
	bool WriteBmp(const std::string& path, UINT size, const std::vector<std::uint8_t>& bgra);
	std::string GameDirectory();
	HRESULT DecodeImage(const char* path, UINT& width, UINT& height, std::vector<std::uint8_t>& bgra);
	std::string OverlayDirectory();
	std::uint32_t Fnv1a(const std::string& text) noexcept;
	void ApplyPasses(void* kv, const std::string& passes, char pass) noexcept;

	struct ProjectionMap_t {
		unsigned width = 0, height = 0;
		std::vector<std::uint16_t> st;
	};

	inline std::map<std::string, ProjectionMap_t> projectionMaps;
	const ProjectionMap_t& LoadProjectionMap(const std::string& folder);
	inline unsigned compositeSize = 1024;

	__forceinline unsigned CompositeSize() noexcept {
		return compositeSize;
	}

	inline std::map<void*, bool> gloveComposites;
	constexpr std::size_t COMPOSITE_SIZE_OFFSET = 620;
	std::uint8_t* CompositeFromName(const char* name) noexcept;
	unsigned CompositeSizeFromName(const char* name) noexcept;
	std::vector<std::uint8_t> BakeProjected(const Overlay_t& overlay, const ProjectionMap_t& map, unsigned size);
	bool LoadOverlayImages(Overlay_t& overlay);
	void ApplyOverlay(void* kv, const Overlay_t& overlay, const std::array<int, 3>& color);

	__forceinline std::uint32_t Fnv1a(const std::string& text) noexcept {
		std::uint32_t hash = 0x811C9DC5u;
		for (const unsigned char c : text) {
			hash = (hash ^ c) * 16777619u;
		}
		return hash;
	}

	bool TintComposite(void* kv) noexcept;
	void* __fastcall CreateMaterialHook(void* self, void*, const char* name, void* kv);
	bool ReadNumber(void* luaState, int index, double& out) noexcept;
	std::string PacksDir() noexcept;
	inline std::mutex packsLock;
	inline std::vector<std::string> mountedPacks;
	std::string ResolveLocked(std::string gamePath);

	inline const auto& FORCED_SLEEVE = _("models/weapons/v_models/arms/anarchist/v_sleeve_anarchist.mdl");

	struct ArmConfig_t {
		const char* agent;
		const char* skin;
		const char* glove;
		const char* sleeve;
		const char* alternateSleeve;
	};

	static_assert(sizeof(ArmConfig_t) == 20);
	inline std::array<ArmConfig_t, 77> originalArms{};
	inline ArmConfig_t* armConfigs = nullptr;
	inline bool sleevesForced = false;
	bool ApplySleeveOverrideLocked() noexcept;
	void UnlockReloadCommand() noexcept;

}
