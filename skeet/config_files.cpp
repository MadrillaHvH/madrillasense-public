#include "config_files.hpp"

bool ConfigFiles::IsReadable(const void* address, std::size_t size) noexcept {
	MEMORY_BASIC_INFORMATION info{};
	if (VirtualQuery(address, &info, sizeof(info)) == 0)
		return false;
	if (info.State != MEM_COMMIT || (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0)
		return false;
	const auto end = reinterpret_cast<std::uintptr_t>(info.BaseAddress) + info.RegionSize;
	return reinterpret_cast<std::uintptr_t>(address) + size <= end;
}

ConfigFiles::Stamp_t ConfigFiles::StampOf(const std::wstring& path) noexcept {
	WIN32_FILE_ATTRIBUTE_DATA data{};
	if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data) || (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
		return {};
	return { true, (static_cast<std::uint64_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow,
		(static_cast<std::uint64_t>(data.ftLastWriteTime.dwHighDateTime) << 32) | data.ftLastWriteTime.dwLowDateTime };
}

std::optional<std::string> ConfigFiles::ReadWholeFile(const std::wstring& path) {
	const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
		OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE)
		return std::nullopt;
	std::string bytes;
	LARGE_INTEGER size{};
	bool ok = GetFileSizeEx(file, &size) && size.QuadPart >= 0 && size.QuadPart < 256ll * 1024 * 1024;
	if (ok) {
		bytes.resize(static_cast<std::size_t>(size.QuadPart));
		DWORD done = 0;
		ok = bytes.empty() || (ReadFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &done, nullptr) && done == bytes.size());
	}
	CloseHandle(file);
	if (!ok)
		return std::nullopt;
	return bytes;
}

bool ConfigFiles::WriteWholeFile(const std::wstring& path, std::string_view bytes) {
	const std::wstring temporary = path + _(L".tmp");
	const HANDLE file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE)
		return false;
	DWORD done = 0;
	const bool ok =
		bytes.empty() || (WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &done, nullptr) && done == bytes.size());
	CloseHandle(file);
	if (ok && MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
		return true;
	DeleteFileW(temporary.c_str());
	return false;
}

std::wstring ConfigFiles::Widen(std::string_view utf8) {
	if (utf8.empty())
		return {};
	const int length = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
	std::wstring wide(static_cast<std::size_t>(length > 0 ? length : 0), L'\0');
	if (length > 0) {
		MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(), length);
	}
	return wide;
}

std::string ConfigFiles::Narrow(std::wstring_view wide) {
	if (wide.empty())
		return {};
	const int length = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
	std::string utf8(static_cast<std::size_t>(length > 0 ? length : 0), '\0');
	if (length > 0) {
		WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), utf8.data(), length, nullptr, nullptr);
	}
	return utf8;
}

std::wstring ConfigFiles::FileNameOf(const std::string& name, bool escapeUpper) {
	const std::wstring wide = Widen(name);
	std::wstring stem;
	for (std::size_t i = 0; i < wide.size(); ++i) {
		const wchar_t c = wide[i];
		const bool last = i + 1 == wide.size();
		if (c < 0x20 || std::wcschr(_(L"\\/:*?\"<>|%"), c) != nullptr || (last && (c == L'.' || c == L' ')) ||
			(escapeUpper && c >= L'A' && c <= L'Z')) {
			wchar_t escaped[8]{};
			std::swprintf(escaped, 8, _(L"%%%02X"), static_cast<unsigned>(c) & 0xFF);
			stem += escaped;
		} else {
			stem += c;
		}
	}
	static const wchar_t* const DEVICES[] = { _(L"CON"), _(L"PRN"), _(L"AUX"), _(L"NUL"), _(L"COM1"), _(L"COM2"), _(L"COM3"), _(L"COM4"),
		_(L"COM5"), _(L"COM6"), _(L"COM7"), _(L"COM8"), _(L"COM9"), _(L"LPT1"), _(L"LPT2"), _(L"LPT3"), _(L"LPT4"), _(L"LPT5"), _(L"LPT6"),
		_(L"LPT7"), _(L"LPT8"), _(L"LPT9") };
	for (const wchar_t* device : DEVICES) {
		if (_wcsicmp(stem.c_str(), device) == 0) {
			wchar_t escaped[8]{};
			std::swprintf(escaped, 8, _(L"%%%02X"), static_cast<unsigned>(stem[0]) & 0xFF);
			stem = escaped + stem.substr(1);
			break;
		}
	}
	return stem + _(L".cfg");
}

std::optional<std::string> ConfigFiles::NameOf(std::wstring_view fileName) {
	if (fileName.size() <= 4 || _wcsicmp(std::wstring(fileName.substr(fileName.size() - 4)).c_str(), _(L".cfg")) != 0)
		return std::nullopt;
	const std::wstring_view stem = fileName.substr(0, fileName.size() - 4);
	std::wstring wide;
	for (std::size_t i = 0; i < stem.size(); ++i) {
		if (stem[i] == L'%' && i + 2 < stem.size() && std::iswxdigit(stem[i + 1]) && std::iswxdigit(stem[i + 2])) {
			wide += static_cast<wchar_t>(std::wcstoul(std::wstring(stem.substr(i + 1, 2)).c_str(), nullptr, 16));
			i += 2;
		} else {
			wide += stem[i];
		}
	}
	if (wide.empty())
		return std::nullopt;
	return Narrow(wide);
}

std::map<std::string, std::wstring> ConfigFiles::FileNamesOf(const Configs& configs) {
	std::map<std::wstring, int, FileNameLess_t> plain;
	for (const auto& [name, config] : configs) {
		++plain[FileNameOf(name)];
	}
	std::map<std::string, std::wstring> files;
	for (const auto& [name, config] : configs) {
		files[name] = plain[FileNameOf(name)] > 1 ? FileNameOf(name, true) : FileNameOf(name);
	}
	return files;
}

bool ConfigFiles::ParseStore(std::string_view bytes, Configs& configs) {
	configs.clear();
	if (bytes.empty() || static_cast<std::uint8_t>(bytes[0]) != STORE_MARKER)
		return false;
	std::size_t at = 1;
	auto readString = [&](std::string& out) {
		if (at + 5 > bytes.size() || static_cast<std::uint8_t>(bytes[at]) != FIELD_STRING)
			return false;
		std::uint32_t length = 0;
		std::memcpy(&length, bytes.data() + at + 1, sizeof(length));
		if (length > bytes.size() - at - 5)
			return false;
		out.assign(bytes.substr(at + 5, length));
		at += 5 + length;
		return true;
	};
	while (at < bytes.size()) {
		std::string name;
		Config_t config;
		if (!readString(name) || !readString(config.data))
			return false;
		if (at + 2 > bytes.size() || static_cast<std::uint8_t>(bytes[at]) != FIELD_BYTE)
			return false;
		config.key = static_cast<std::uint8_t>(bytes[at + 1]);
		at += 2;
		configs.insert_or_assign(std::move(name), std::move(config));
	}
	return true;
}

std::string ConfigFiles::BuildStore(const Configs& configs) {
	std::string bytes(1, static_cast<char>(STORE_MARKER));
	auto writeString = [&](std::string_view text) {
		bytes += static_cast<char>(FIELD_STRING);
		const auto length = static_cast<std::uint32_t>(text.size());
		bytes.append(reinterpret_cast<const char*>(&length), sizeof(length));
		bytes += text;
	};
	for (const auto& [name, config] : configs) {
		writeString(name);
		writeString(config.data);
		bytes += static_cast<char>(FIELD_BYTE);
		bytes += static_cast<char>(config.key);
	}
	return bytes;
}

ConfigFiles::Snapshot ConfigFiles::SnapshotOf(const std::wstring& folder) {
	Snapshot snapshot;
	WIN32_FIND_DATAW found{};
	const HANDLE search = FindFirstFileW((folder + _(L"\\*")).c_str(), &found);
	if (search == INVALID_HANDLE_VALUE)
		return snapshot;
	do {
		if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
			continue;
		snapshot[found.cFileName] = { true, (static_cast<std::uint64_t>(found.nFileSizeHigh) << 32) | found.nFileSizeLow,
			(static_cast<std::uint64_t>(found.ftLastWriteTime.dwHighDateTime) << 32) | found.ftLastWriteTime.dwLowDateTime };
	} while (FindNextFileW(search, &found));
	FindClose(search);
	return snapshot;
}

std::map<std::string, std::uint8_t> ConfigFiles::ReadKeys(const std::wstring& folder) {
	std::map<std::string, std::uint8_t> keys;
	const std::optional<std::string> text = ReadWholeFile(folder + _(L"\\") + KEYS_FILE_NAME);
	if (!text.has_value())
		return keys;
	std::size_t start = 0;
	while (start < text->size()) {
		std::size_t end = text->find('\n', start);
		if (end == std::string::npos) {
			end = text->size();
		}
		std::string line = text->substr(start, end - start);
		if (!line.empty() && line.back() == '\r') {
			line.pop_back();
		}
		const std::size_t tab = line.find('\t');
		if (tab != std::string::npos && tab > 0) {
			char* stop = nullptr;
			const unsigned long key = std::strtoul(line.substr(0, tab).c_str(), &stop, 10);
			if (stop != nullptr && *stop == '\0' && key <= 0xFF) {
				keys[line.substr(tab + 1)] = static_cast<std::uint8_t>(key);
			}
		}
		start = end + 1;
	}
	return keys;
}

ConfigFiles::Configs ConfigFiles::LoadFolder(const std::wstring& folder) {
	Configs configs;
	const std::map<std::string, std::uint8_t> keys = ReadKeys(folder);
	for (const auto& [file_name, stamp] : SnapshotOf(folder)) {
		const std::optional<std::string> name = NameOf(file_name);
		if (!name.has_value())
			continue;
		std::optional<std::string> data = ReadWholeFile(folder + _(L"\\") + file_name);
		std::uint32_t signature = 0;
		if (!data.has_value() || data->size() < sizeof(signature))
			continue;
		std::memcpy(&signature, data->data(), sizeof(signature));
		if (signature != CONFIG_SIGNATURE)
			continue;
		Config_t config{ std::move(*data), NO_KEY };
		if (const auto key = keys.find(*name); key != keys.end()) {
			config.key = key->second;
		}
		configs.insert_or_assign(*name, std::move(config));
	}
	return configs;
}

void ConfigFiles::WriteFolder(const Configs& configs) {
	std::string keys;
	const auto files = FileNamesOf(configs);
	FileNames written;
	for (const auto& [name, file] : files) {
		written.insert(file);
	}
	for (const auto& [name, config] : configs) {
		const std::wstring& file = files.at(name);
		WriteIfDifferent(state.folder + _(L"\\") + file, config.data);
		if (config.key != NO_KEY) {
			keys += std::to_string(config.key) + _("\t") + name + _("\r\n");
		}
		if (const std::wstring plain = FileNameOf(name); plain != file && !written.contains(plain)) {
			DeleteFileW((state.folder + _(L"\\") + plain).c_str());
		}
	}
	for (const std::wstring& file : state.mirrored) {
		if (!written.contains(file)) {
			DeleteFileW((state.folder + _(L"\\") + file).c_str());
		}
	}
	const std::wstring keysPath = state.folder + _(L"\\") + KEYS_FILE_NAME;
	if (keys.empty()) {
		DeleteFileW(keysPath.c_str());
	} else {
		WriteIfDifferent(keysPath, keys);
	}
	state.mirrored = std::move(written);
}

void ConfigFiles::RefreshConfigList() noexcept {
	const auto* menuSlot = reinterpret_cast<std::uint8_t* const*>(MENU_POINTER_ADDRESS);
	if (!IsReadable(menuSlot, sizeof(void*)) || *menuSlot == nullptr)
		return;
	if (!IsReadable(reinterpret_cast<const void*>(REFRESH_LIST_ADDRESS), REFRESH_LIST_PROLOGUE.size()) ||
		std::memcmp(reinterpret_cast<const void*>(REFRESH_LIST_ADDRESS), REFRESH_LIST_PROLOGUE.data(), REFRESH_LIST_PROLOGUE.size()) != 0)
		return;
	std::uint8_t* menu = *menuSlot;
	if (!IsReadable(menu + MENU_TABS_BEGIN, 2 * sizeof(void*)))
		return;
	void** first = *reinterpret_cast<void***>(menu + MENU_TABS_BEGIN);
	void** last = *reinterpret_cast<void***>(menu + MENU_TABS_END);
	if (first == nullptr || last < first || !IsReadable(first, (last - first) * sizeof(void*)))
		return;
	for (void** tab = first; tab != last; ++tab) {
		if (*tab == nullptr || !IsReadable(*tab, sizeof(void*)) || *static_cast<const std::uintptr_t*>(*tab) != CONFIG_TAB_VTABLE_ADDRESS)
			continue;
		reinterpret_cast<RefreshListFn>(REFRESH_LIST_ADDRESS)(*tab);
		return;
	}
}

void ConfigFiles::StoreFromFolder(const Configs& configs) {
	WriteWholeFile(state.store, BuildStore(configs));
	state.storeStamp = StampOf(state.store);
	state.mirrored.clear();
	for (const auto& [name, file] : FileNamesOf(configs)) {
		state.mirrored.insert(file);
	}
	RefreshConfigList();
}

std::wstring ConfigFiles::StorePath() {
	const auto* path = reinterpret_cast<const NtString_t*>(STORE_PATH_ADDRESS);
	if (!IsReadable(path, sizeof(*path)) || path->buffer == nullptr || path->length == 0 || !IsReadable(path->buffer, path->length))
		return {};
	std::wstring store(path->buffer, path->length / sizeof(wchar_t));
	if (store.rfind(_(L"\\??\\"), 0) == 0) {
		store.erase(0, 4);
	}
	return store;
}

void ConfigFiles::Start() {
	state.store = StorePath();
	if (state.store.empty())
		return;
	wchar_t executable[MAX_PATH]{};
	const DWORD length = GetModuleFileNameW(nullptr, executable, MAX_PATH);
	if (length == 0 || length >= MAX_PATH)
		return;
	std::wstring folder(executable, length);
	folder.resize(folder.find_last_of(L'\\'));
	folder += _(L"\\skeet");
	CreateDirectoryW(folder.c_str(), nullptr);
	folder += _(L"\\configs");
	if (!CreateDirectoryW(folder.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
		return;
	state.folder = folder;

	const std::wstring backup = state.store + _(L".skeetsdk-backup");
	if (StampOf(state.store).exists && !StampOf(backup).exists) {
		CopyFileW(state.store.c_str(), backup.c_str(), TRUE);
	}

	Configs fromStore;
	if (const std::optional<std::string> bytes = ReadWholeFile(state.store); bytes.has_value()) {
		ParseStore(*bytes, fromStore);
	}
	Configs configs = fromStore;
	std::map<std::wstring, int, FileNameLess_t> storePlain;
	for (const auto& [name, config] : fromStore) {
		++storePlain[FileNameOf(name)];
	}
	for (auto& [name, config] : LoadFolder(state.folder)) {
		if (const auto shared = storePlain.find(FileNameOf(name)); shared != storePlain.end() && shared->second > 1)
			continue;
		configs.insert_or_assign(name, std::move(config));
	}
	WriteFolder(configs);
	if (configs != fromStore) {
		StoreFromFolder(configs);
	}
	state.storeStamp = StampOf(state.store);
	state.folderSnapshot = SnapshotOf(state.folder);
	Watch();
	state.started = true;
}

void ConfigFiles::Tick() noexcept {
	try {
		if (!state.started) {
			Start();
			return;
		}

		const Stamp_t storeNow = StampOf(state.store);
		if (storeNow != state.storeStamp) {
			state.storeStamp = storeNow;
			Configs configs;
			if (storeNow.exists) {
				const std::optional<std::string> bytes = ReadWholeFile(state.store);
				if (!bytes.has_value() || !ParseStore(*bytes, configs))
					return;
			}
			WriteFolder(configs);
			state.folderSnapshot = SnapshotOf(state.folder);
			return;
		}

		if (state.notification == INVALID_HANDLE_VALUE || WaitForSingleObject(state.notification, 0) != WAIT_OBJECT_0)
			return;
		FindNextChangeNotification(state.notification);
		Snapshot snapshot = SnapshotOf(state.folder);
		if (snapshot == state.folderSnapshot)
			return;
		state.folderSnapshot = std::move(snapshot);
		StoreFromFolder(LoadFolder(state.folder));
	} catch (...) {
	}
}
