#pragma once

#include <Windows.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <vector>

namespace UiChildren {
	bool Install() noexcept;
	void Remove() noexcept;
	bool IsInstalled() noexcept;

	constexpr std::uintptr_t INPUT_FILLER_ADDRESS = 0x433C8238u;
	constexpr std::uintptr_t RENDER_FILLER_ADDRESS = 0x433FC71Au;
	constexpr std::uintptr_t SORT_ADDRESS = 0x433EE548u;
	constexpr std::uintptr_t INPUT_COMPARATOR_ADDRESS = 0x4341F30Eu;
	constexpr std::uintptr_t RENDER_COMPARATOR_ADDRESS = 0x4333C986u;
	constexpr std::array<std::uint8_t, 8> INPUT_FILLER_PROLOGUE{ 0x53, 0x55, 0x56, 0x57, 0x8B, 0x7C, 0x24, 0x14 };
	constexpr std::array<std::uint8_t, 8> RENDER_FILLER_PROLOGUE{ 0x53, 0x55, 0x56, 0x8B, 0x74, 0x24, 0x10, 0x57 };
	constexpr std::size_t JUMP_SIZE = 5;
	constexpr std::size_t CONTAINER_CHILDREN_BEGIN = 0x80;
	constexpr std::size_t CONTAINER_CHILDREN_END = 0x84;
	constexpr std::size_t VISIBLE_FLAG_OFFSET = 0x15;
	constexpr std::size_t STACK_SLOTS = 0x400;

	struct ChildList_t {
		void** begin;
		void** end;
		void** capacity;
		std::uint32_t unused;
		void* slots[STACK_SLOTS];
	};

	static_assert(offsetof(ChildList_t, slots) == 0x10 && sizeof(ChildList_t) == 0x1010);
	using SortFn = void(__fastcall*)(void**, void**, std::uintptr_t);
#ifdef SKEETSDK_UI_CHILDREN_TEST
#define SKEETSDK_GAME_FN
#else
#define SKEETSDK_GAME_FN const
#endif
	inline SKEETSDK_GAME_FN auto SORT = reinterpret_cast<SortFn>(SORT_ADDRESS);
	constexpr std::size_t BUFFERS_PER_FILLER = 4;

	struct Overflow_t {
		std::array<std::vector<void*>, BUFFERS_PER_FILLER> buffers;
		std::size_t next{};
	};

	inline Overflow_t inputOverflow;
	inline Overflow_t renderOverflow;

	struct PatchState_t {
		std::mutex mutex;
		bool installed{};
		std::array<std::uint8_t, JUMP_SIZE> inputOriginal{};
		std::array<std::uint8_t, JUMP_SIZE> renderOriginal{};
	};

	inline PatchState_t patchState;

	template <typename T>
	T& At(void* base, std::size_t offset) noexcept {
		return *reinterpret_cast<T*>(static_cast<std::uint8_t*>(base) + offset);
	}

	void Fill(void* container, ChildList_t* out, bool visibleOnly, Overflow_t& overflow, std::uintptr_t comparator) noexcept;
	ChildList_t* __fastcall FillForInput(void* container, void*, ChildList_t* out) noexcept;
	ChildList_t* __fastcall FillForRender(void* container, void*, ChildList_t* out) noexcept;
	bool IsReadable(const void* address, std::size_t size) noexcept;

	template <std::size_t N>
	bool HasBytes(std::uintptr_t address, const std::array<std::uint8_t, N>& expected) noexcept {
		const auto* bytes = reinterpret_cast<const std::uint8_t*>(address);
		return IsReadable(bytes, N) && std::memcmp(bytes, expected.data(), N) == 0;
	}

	bool WriteCode(std::uintptr_t address, const std::uint8_t* bytes, std::size_t size) noexcept;
	bool WriteJump(std::uintptr_t address, const void* destination, std::array<std::uint8_t, JUMP_SIZE>& original) noexcept;

}
