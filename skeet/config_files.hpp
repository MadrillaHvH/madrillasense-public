#pragma once

#include <Windows.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <cwchar>
#include <cwctype>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include "skCrypter.h"

namespace ConfigFiles {
	void Tick() noexcept;

	constexpr std::uintptr_t STORE_PATH_ADDRESS = 0x434798CCu;
	constexpr std::uint8_t STORE_MARKER = 0xAF;
	constexpr std::uint8_t FIELD_STRING = 0x01;
	constexpr std::uint8_t FIELD_BYTE = 0x03;
	constexpr std::uint8_t NO_KEY = 0x1B;
	constexpr std::uint32_t CONFIG_SIGNATURE = 0xDEC00D60u;
	inline const auto& KEYS_FILE_NAME = _(L"keys.txt");
	constexpr std::uintptr_t CONFIG_TAB_VTABLE_ADDRESS = 0x4346F6DCu;
	constexpr std::uintptr_t MENU_POINTER_ADDRESS = 0x43476924u;
	constexpr std::size_t MENU_TABS_BEGIN = 0x54;
	constexpr std::size_t MENU_TABS_END = 0x58;
	constexpr std::uintptr_t REFRESH_LIST_ADDRESS = 0x4335C747u;
	constexpr std::array<std::uint8_t, 7> REFRESH_LIST_PROLOGUE{ 0x83, 0xEC, 0x44, 0x53, 0x55, 0x33, 0xC0 };
	using RefreshListFn = void(__thiscall*)(void*);

	struct NtString_t {
		std::uint16_t length;
		std::uint16_t maximum;
		wchar_t* buffer;
	};

	struct Config_t {
		std::string data;
		std::uint8_t key = NO_KEY;
		bool operator==(const Config_t&) const = default;
	};

	using Configs = std::map<std::string, Config_t>;

	struct Stamp_t {
		bool exists = false;
		std::uint64_t size = 0;
		std::uint64_t written = 0;
		bool operator==(const Stamp_t&) const = default;
	};

	using Snapshot = std::map<std::wstring, Stamp_t>;

	struct FileNameLess_t {
		bool operator()(const std::wstring& a, const std::wstring& b) const {
			return _wcsicmp(a.c_str(), b.c_str()) < 0;
		}
	};

	using FileNames = std::set<std::wstring, FileNameLess_t>;

	struct State_t {
		bool started = false;
		std::wstring store;
		std::wstring folder;
		Stamp_t storeStamp;
		Snapshot folderSnapshot;
		FileNames mirrored;
		HANDLE notification = INVALID_HANDLE_VALUE;
	};

	inline State_t state;
	bool IsReadable(const void* address, std::size_t size) noexcept;
	Stamp_t StampOf(const std::wstring& path) noexcept;
	std::optional<std::string> ReadWholeFile(const std::wstring& path);
	bool WriteWholeFile(const std::wstring& path, std::string_view bytes);

	__forceinline bool WriteIfDifferent(const std::wstring& path, std::string_view bytes) {
		const std::optional<std::string> current = ReadWholeFile(path);
		if (current.has_value() && *current == bytes)
			return true;
		return WriteWholeFile(path, bytes);
	}

	std::wstring Widen(std::string_view utf8);
	std::string Narrow(std::wstring_view wide);
	std::wstring FileNameOf(const std::string& name, bool escapeUpper = false);
	std::optional<std::string> NameOf(std::wstring_view fileName);
	std::map<std::string, std::wstring> FileNamesOf(const Configs& configs);
	bool ParseStore(std::string_view bytes, Configs& configs);
	std::string BuildStore(const Configs& configs);
	Snapshot SnapshotOf(const std::wstring& folder);
	std::map<std::string, std::uint8_t> ReadKeys(const std::wstring& folder);
	Configs LoadFolder(const std::wstring& folder);
	void WriteFolder(const Configs& configs);
	void RefreshConfigList() noexcept;

	__forceinline void Watch() noexcept {
		if (state.notification != INVALID_HANDLE_VALUE) {
			FindCloseChangeNotification(state.notification);
		}
		state.notification = FindFirstChangeNotificationW(
			state.folder.c_str(), FALSE, FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE);
	}

	void StoreFromFolder(const Configs& configs);
	std::wstring StorePath();
	void Start();

}
