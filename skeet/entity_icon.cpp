#include "entity_icon.hpp"
#include "text_format.hpp"

const EntityIcon::TValue* EntityIcon::Argument(void* luaState, int index) noexcept {
	const auto state = static_cast<const std::uint8_t*>(luaState);
	const auto stackBase = *reinterpret_cast<TValue* const*>(state + 0x10);
	const auto stackTop = *reinterpret_cast<TValue* const*>(state + 0x14);
	if (index < 1 || stackBase == nullptr || stackTop - stackBase < index)
		return nullptr;
	return stackBase + (index - 1);
}

bool EntityIcon::ReadWhole(void* luaState, int index, int low, int high, int& value) noexcept {
	const TValue* argument = Argument(luaState, index);
	if (argument == nullptr || GET_TYPE(luaState, index) != LUA_TYPE_NUMBER)
		return false;
	double number = 0.0;
	std::memcpy(&number, argument, sizeof(number));
	if (!std::isfinite(number) || number != std::floor(number) || number < low || number > high)
		return false;
	value = static_cast<int>(number);
	return true;
}

std::string_view EntityIcon::ReadString(void* luaState, int index) noexcept {
	if (GET_TYPE(luaState, index) != LUA_TYPE_STRING)
		return {};
	std::size_t size = 0;
	const char* text = TO_LSTRING(luaState, index, &size);
	return text != nullptr ? std::string_view(text, size) : std::string_view{};
}

std::uint32_t EntityIcon::Crc32(const std::uint8_t* data, std::size_t size, std::uint32_t crc) noexcept {
	static const auto table = [] {
		std::array<std::uint32_t, 256> values{};
		for (std::uint32_t i = 0; i < 256; ++i) {
			std::uint32_t c = i;
			for (int k = 0; k < 8; ++k) {
				c = (c & 1) != 0 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
			}
			values[i] = c;
		}
		return values;
	}();
	crc = ~crc;
	for (std::size_t i = 0; i < size; ++i) {
		crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
	}
	return ~crc;
}

void EntityIcon::PutBig(std::string& out, std::uint32_t value) {
	out += static_cast<char>(value >> 24);
	out += static_cast<char>(value >> 16);
	out += static_cast<char>(value >> 8);
	out += static_cast<char>(value);
}

void EntityIcon::Chunk(std::string& out, const char* type, const std::string& data) {
	PutBig(out, static_cast<std::uint32_t>(data.size()));
	const std::size_t start = out.size();
	out.append(type, 4);
	out += data;
	PutBig(out, Crc32(reinterpret_cast<const std::uint8_t*>(out.data() + start), out.size() - start));
}

std::string EntityIcon::EncodePng(std::string_view rgba, int width, int height) {
	std::string raw;
	raw.reserve(static_cast<std::size_t>(height) * (static_cast<std::size_t>(width) * 4 + 1));
	const std::size_t row = static_cast<std::size_t>(width) * 4;
	for (int y = 0; y < height; ++y) {
		raw += '\0';
		raw.append(rgba.substr(static_cast<std::size_t>(y) * row, row));
	}

	std::string zlib = _("\x78\x01");
	std::uint32_t a = 1, b = 0;
	for (const char c : raw) {
		a = (a + static_cast<std::uint8_t>(c)) % 65521;
		b = (b + a) % 65521;
	}
	for (std::size_t offset = 0; offset < raw.size() || offset == 0;) {
		const std::size_t size = std::min<std::size_t>(raw.size() - offset, 65535);
		const bool last = offset + size >= raw.size();
		zlib += static_cast<char>(last ? 1 : 0);
		zlib += static_cast<char>(size & 0xFF);
		zlib += static_cast<char>(size >> 8);
		zlib += static_cast<char>(~size & 0xFF);
		zlib += static_cast<char>((~size >> 8) & 0xFF);
		zlib.append(raw, offset, size);
		offset += size;
		if (last) {
			break;
		}
	}
	PutBig(zlib, (b << 16) | a);

	std::string header;
	PutBig(header, static_cast<std::uint32_t>(width));
	PutBig(header, static_cast<std::uint32_t>(height));
	header.append(_("\x08\x06\x00\x00\x00"), 5);

	std::string png = _("\x89PNG\r\n\x1A\n");
	Chunk(png, _("IHDR"), header);
	Chunk(png, _("IDAT"), zlib);
	Chunk(png, _("IEND"), {});
	return png;
}

std::wstring EntityIcon::IconDirectory() {
	wchar_t executable[MAX_PATH]{};
	const DWORD length = GetModuleFileNameW(nullptr, executable, MAX_PATH);
	if (length == 0 || length >= MAX_PATH)
		return {};
	std::wstring directory(executable, length);
	directory.resize(directory.find_last_of(L'\\'));
	for (const wchar_t* part : { _(L"\\csgo"), _(L"\\materials"), _(L"\\panorama"), _(L"\\images"), _(L"\\icons"), _(L"\\skeetsdk") }) {
		directory += part;
		if (!CreateDirectoryW(directory.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) {
			return {};
		}
	}
	return directory;
}

int __cdecl EntityIcon::NativeWrite(void* luaState) noexcept {
	const std::string_view bytes = ReadString(luaState, 1);
	const std::string_view extension = ReadString(luaState, 2);
	if (bytes.empty() || bytes.size() > MAX_BYTES)
		return Fail(luaState, _("bad image data"));
	if (extension != _("png") && extension != _("jpg") && extension != _("svg"))
		return Fail(luaState, _("bad image type"));
	try {
		const std::wstring directory = IconDirectory();
		if (directory.empty())
			return Fail(luaState, _("could not make the icon folder"));
		const std::string name = TextFormat::Format(_("{:016x}.{}"), Fnv1a(bytes), extension);
		const std::wstring path = directory + _(L"\\") + std::wstring(name.begin(), name.end());
		WIN32_FILE_ATTRIBUTE_DATA existing{};
		const bool written = GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &existing) && existing.nFileSizeHigh == 0 &&
			existing.nFileSizeLow == bytes.size();
		if (!written) {
			const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (file == INVALID_HANDLE_VALUE)
				return Fail(luaState, _("could not write the icon file"));
			DWORD done = 0;
			const BOOL ok = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &done, nullptr);
			CloseHandle(file);
			if (!ok || done != bytes.size())
				return Fail(luaState, _("could not write the icon file"));
		}
		const std::string image = _("file://{images}/icons/skeetsdk/") + name;
		PUSH_LSTRING(luaState, image.data(), image.size());
		return 1;
	} catch (...) {
		return Fail(luaState, _("out of memory"));
	}
}

int __cdecl EntityIcon::NativePng(void* luaState) noexcept {
	const std::string_view rgba = ReadString(luaState, 1);
	int width = 0, height = 0;
	if (!ReadWhole(luaState, 2, 1, MAX_SIDE, width) || !ReadWhole(luaState, 3, 1, MAX_SIDE, height))
		return Fail(luaState, _("bad size"));
	if (rgba.size() != static_cast<std::size_t>(width) * height * 4)
		return Fail(luaState, _("the RGBA data does not match the size"));
	try {
		const std::string png = EncodePng(rgba, width, height);
		PUSH_LSTRING(luaState, png.data(), png.size());
		return 1;
	} catch (...) {
		return Fail(luaState, _("out of memory"));
	}
}

void EntityIcon::InstallClientWrapper(void* luaState) noexcept {
	if (installingWrapper)
		return;
	if (FIND_TABLE(luaState, LUA_REGISTRY_INDEX, _("_LOADED._G.skeetsdk"), 4) != nullptr)
		return;
	GET_FIELD(luaState, -1, _("set_icon"));
	const bool done = GET_TYPE(luaState, -1) == LUA_TYPE_FUNCTION;
	SET_TOP(luaState, -3);
	if (done)
		return;
	installingWrapper = true;
	if (LOAD_BUFFER(luaState, CLIENT_WRAPPER_SOURCE, sizeof(CLIENT_WRAPPER_SOURCE) - 1, _("=skeetsdk")) == 0) {
		if (CALL_PROTECTED(luaState, 0, 0, 0) != 0) {
			SET_TOP(luaState, -2);
		}
	} else {
		SET_TOP(luaState, -2);
	}
	installingWrapper = false;
}

void EntityIcon::RegisterLuaApi(void* luaState) noexcept {
	if (FIND_TABLE(luaState, LUA_REGISTRY_INDEX, _("_LOADED._G.skeetsdk"), 4) != nullptr)
		return;
	GET_FIELD(luaState, -1, _("_icon_write"));
	const bool registered = GET_TYPE(luaState, -1) == LUA_TYPE_FUNCTION;
	SET_TOP(luaState, -2);
	if (!registered) {
		PUSH_CCLOSURE(luaState, &NativeWrite, 0);
		SET_FIELD(luaState, -2, _("_icon_write"));
		PUSH_CCLOSURE(luaState, &NativePng, 0);
		SET_FIELD(luaState, -2, _("_icon_png"));
	}
	SET_TOP(luaState, -2);
	InstallClientWrapper(luaState);
}
