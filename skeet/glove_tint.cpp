#include "glove_tint.hpp"
#include "cs2_glove_bake.hpp"

bool GloveTint::GloveMask(const char* mask, std::string& folder, std::string& file) {
	std::string path(mask);
	for (auto& c : path) {
		c = (c == '\\') ? '/' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	}
	const auto start = path.find(_("customization/glove_"));
	if (start == std::string::npos)
		return false;
	const auto begin = start + sizeof(_("customization/")) - 1;
	const auto slash = path.find('/', begin);
	if (slash == std::string::npos)
		return false;
	folder = path.substr(begin, slash - begin);
	file = path.substr(slash + 1);
	if (const auto dot = file.rfind('.'); dot != std::string::npos) {
		file.erase(dot);
	}
	return !folder.empty() && !file.empty();
}

bool GloveTint::IsReadable(const void* p, std::size_t size) noexcept {
	MEMORY_BASIC_INFORMATION mbi{};
	if (p == nullptr || !VirtualQuery(p, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
		return false;
	const auto begin = reinterpret_cast<std::uintptr_t>(p);
	return begin + size <= reinterpret_cast<std::uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
}

void* GloveTint::KeyValuesSystemOf(void* kv) noexcept {
	if (void* system = At<void*>(kv, KV_SYSTEM))
		return system;
	static auto get = reinterpret_cast<KeyValuesSystemFn>(GetProcAddress(GetModuleHandleA(_("vstdlib.dll")), _("KeyValuesSystem")));
	return get ? get() : nullptr;
}

void* GloveTint::FindChild(void* kv, void* system, const char* name) noexcept {
	auto getSymbol = (*reinterpret_cast<GetSymbolFn**>(system))[KVS_GET_SYMBOL];
	const int symbol = getSymbol(system, name, false);
	if (symbol == -1)
		return nullptr;
	for (void* child = At<void*>(kv, KV_SUB); child != nullptr; child = At<void*>(child, KV_PEER)) {
		if ((At<std::uint32_t>(child, 0) & 0xFFFFFFu) == static_cast<std::uint32_t>(symbol)) {
			return child;
		}
	}
	return nullptr;
}

void GloveTint::HideChild(void* kv, void* system, const char* name) noexcept {
	void* child = FindChild(kv, system, name);
	if (child == nullptr)
		return;
	void** link = &At<void*>(kv, KV_SUB);
	while (*link != nullptr && *link != child) {
		link = &At<void*>(*link, KV_PEER);
	}
	if (*link == child) {
		*link = At<void*>(child, KV_PEER);
	}
}

int GloveTint::IntValue(void* key, int fallback) noexcept {
	if (key == nullptr)
		return fallback;
	switch (At<std::uint8_t>(key, KV_TYPE)) {
	case KV_TYPE_INT:
		return At<int>(key, KV_INT);
	case KV_TYPE_FLOAT:
		return static_cast<int>(At<float>(key, KV_INT));
	default: {
		const char* text = StringValue(key);
		return text ? std::atoi(text) : fallback;
	}
	}
}

void GloveTint::SetString(void* key, const char* text) noexcept {
	if (key == nullptr)
		return;
	char* value = StringValue(key);
	const std::size_t size = std::strlen(text) + 1;
	if (value == nullptr || size > std::strlen(value) + 1) {
		static void* memAlloc = [] {
			auto exportEntry = reinterpret_cast<void**>(GetProcAddress(GetModuleHandleA(_("tier0.dll")), _("g_pMemAlloc")));
			return exportEntry ? *exportEntry : nullptr;
		}();
		if (memAlloc == nullptr)
			return;
		using ReallocFn = void*(__thiscall*)(void*, void*, std::size_t);
		value = static_cast<char*>((*reinterpret_cast<ReallocFn**>(memAlloc))[MEMALLOC_REALLOC](memAlloc, value, size));
		if (value == nullptr)
			return;
		At<char*>(key, KV_VALUE) = value;
		At<std::uint8_t>(key, KV_TYPE) = KV_TYPE_STRING;
	}
	std::memcpy(value, text, size);
}

void* GloveTint::FindOrAddChild(void* kv, const char* name) noexcept {
	const auto client = reinterpret_cast<std::uintptr_t>(GetModuleHandleA(_("client.dll")));
	return client ? reinterpret_cast<FindKeyFn>(client + FIND_KEY_RVA)(kv, name, true) : nullptr;
}

bool GloveTint::WriteVtf(const std::string& path, UINT width, UINT height, const std::vector<std::uint8_t>& bgra) {
	std::uint8_t header[80]{};
	const auto put = [&](std::size_t at, auto value) {
		std::memcpy(header + at, &value, sizeof(value));
	};
	std::memcpy(header, _("VTF"), 4);
	put(4, 7u);
	put(8, 2u);
	put(12, 80u);
	put(16, static_cast<std::uint16_t>(width));
	put(18, static_cast<std::uint16_t>(height));
	put(20, 0x100u | 0x200u);
	put(24, std::uint16_t{ 1 });
	put(48, 1.f);
	put(52, 12u);
	header[56] = 1;
	put(57, 0xFFFFFFFFu);
	put(63, std::uint16_t{ 1 });
	FILE* file = std::fopen(path.c_str(), _("wb"));
	if (file == nullptr)
		return false;
	const bool ok = std::fwrite(header, sizeof(header), 1, file) == 1 && std::fwrite(bgra.data(), bgra.size(), 1, file) == 1;
	std::fclose(file);
	return ok;
}

bool GloveTint::WriteBmp(const std::string& path, UINT size, const std::vector<std::uint8_t>& bgra) {
	BITMAPFILEHEADER fileHeader{ 0x4D42, static_cast<DWORD>(sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER) + bgra.size()), 0, 0,
		sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER) };
	BITMAPINFOHEADER info{ sizeof(BITMAPINFOHEADER), static_cast<LONG>(size), -static_cast<LONG>(size), 1, 32, BI_RGB };
	FILE* file = std::fopen(path.c_str(), _("wb"));
	if (file == nullptr)
		return false;
	const bool ok = std::fwrite(&fileHeader, sizeof(fileHeader), 1, file) == 1 && std::fwrite(&info, sizeof(info), 1, file) == 1 &&
		std::fwrite(bgra.data(), bgra.size(), 1, file) == 1;
	std::fclose(file);
	return ok;
}

std::string GloveTint::GameDirectory() {
	char exe[MAX_PATH]{};
	GetModuleFileNameA(nullptr, exe, MAX_PATH);
	std::string dir(exe);
	dir.erase(dir.find_last_of(_("\\/")) + 1);
	return dir;
}

HRESULT GloveTint::DecodeImage(const char* path, UINT& width, UINT& height, std::vector<std::uint8_t>& bgra) {
	const bool relative = path[0] != '\\' && path[0] != '/' && (path[0] == '\0' || path[1] != ':');
	const std::string full = relative ? GameDirectory() + path : std::string(path);
	wchar_t wide[MAX_PATH]{};
	if (!MultiByteToWideChar(CP_UTF8, 0, full.c_str(), -1, wide, MAX_PATH))
		return E_FAIL;
	const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
	HRESULT hr;
	{
		Microsoft::WRL::ComPtr<IWICImagingFactory> factory;
		Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder;
		Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;
		Microsoft::WRL::ComPtr<IWICBitmapSource> converted;
		hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
		if (SUCCEEDED(hr)) {
			hr = factory->CreateDecoderFromFilename(wide, nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder);
		}
		if (SUCCEEDED(hr)) {
			hr = decoder->GetFrame(0, &frame);
		}
		if (SUCCEEDED(hr)) {
			hr = WICConvertBitmapSource(GUID_WICPixelFormat32bppBGRA, frame.Get(), &converted);
		}
		if (SUCCEEDED(hr)) {
			hr = converted->GetSize(&width, &height);
		}
		if (SUCCEEDED(hr) && (width == 0 || height == 0 || width > 4096 || height > 4096)) {
			hr = E_INVALIDARG;
		}
		if (SUCCEEDED(hr)) {
			bgra.resize(static_cast<std::size_t>(width) * height * 4);
			hr = converted->CopyPixels(nullptr, width * 4, static_cast<UINT>(bgra.size()), bgra.data());
		}
	}
	if (SUCCEEDED(com)) {
		CoUninitialize();
	}
	return hr;
}

std::string GloveTint::OverlayDirectory() {
	std::string dir = GameDirectory() + _("csgo\\materials\\madrillasense\\");
	CreateDirectoryA(dir.c_str(), nullptr);
	return dir;
}

void GloveTint::ApplyPasses(void* kv, const std::string& passes, char pass) noexcept {
	try {
		for (std::size_t at = 0; at < passes.size();) {
			std::size_t end = passes.find('\n', at);
			if (end == std::string::npos) {
				end = passes.size();
			}
			const std::string line = passes.substr(at, end - at);
			const auto tab1 = line.find('\t'), tab2 = line.find('\t', tab1 + 1);
			if (tab1 == 1 && line[0] == pass && tab2 != std::string::npos) {
				SetString(FindOrAddChild(kv, line.substr(2, tab2 - 2).c_str()), line.substr(tab2 + 1).c_str());
			}
			at = end + 1;
		}
	} catch (...) {
	}
}

const GloveTint::ProjectionMap_t& GloveTint::LoadProjectionMap(const std::string& folder) {
	const auto [entry, added] = projectionMaps.try_emplace(folder);
	if (!added)
		return entry->second;
	ProjectionMap_t& map = entry->second;
	FILE* file = std::fopen((OverlayDirectory() + _("glove_whole\\") + folder + _(".proj")).c_str(), _("rb"));
	if (file == nullptr)
		return map;
	char magic[4]{};
	std::uint16_t size[2]{};
	if (std::fread(magic, 4, 1, file) == 1 && std::memcmp(magic, _("GPR2"), 4) == 0 && std::fread(size, sizeof(size), 1, file) == 1) {
		map.st.resize(static_cast<std::size_t>(size[0]) * size[1] * 2);
		if (std::fread(map.st.data(), map.st.size() * sizeof(std::uint16_t), 1, file) == 1) {
			map.width = size[0];
			map.height = size[1];
		} else {
			map.st.clear();
		}
	}
	std::fclose(file);
	return map;
}

std::uint8_t* GloveTint::CompositeFromName(const char* name) noexcept {
	constexpr std::uintptr_t VTABLE_RVA = 0x9F8DCu, NAME_OFFSET = 272;
	static const auto materialsystem = reinterpret_cast<std::uintptr_t>(GetModuleHandleA(_("materialsystem.dll")));
	auto* composite = reinterpret_cast<std::uint8_t*>(const_cast<char*>(name)) - NAME_OFFSET;
	if (!IsReadable(composite, COMPOSITE_SIZE_OFFSET + 4) || At<std::uintptr_t>(composite, 0) != materialsystem + VTABLE_RVA)
		return nullptr;
	return composite;
}

unsigned GloveTint::CompositeSizeFromName(const char* name) noexcept {
	auto* composite = CompositeFromName(name);
	if (composite == nullptr)
		return 1024;
	const int size = At<int>(composite, COMPOSITE_SIZE_OFFSET);
	return size >= 128 && size <= 2048 ? static_cast<unsigned>(size) : 1024;
}

std::vector<std::uint8_t> GloveTint::BakeProjected(const Overlay_t& overlay, const ProjectionMap_t& map, unsigned size) {
	std::vector<std::uint8_t> out(static_cast<std::size_t>(size) * size * 4, 0);
	const double radians = overlay.rotation * 3.14159265358979 / 180.0;
	const double cosR = std::cos(radians), sinR = std::sin(radians);
	const double w = overlay.width, h = overlay.height;
	const double fitX = h < w ? h / w : 1.0, fitY = w < h ? w / h : 1.0;
	for (std::size_t i = 0; i < out.size() / 4; ++i) {
		const std::size_t m = (i / size * map.height / size) * map.width + i % size * map.width / size;
		const std::uint16_t s = map.st[m * 2], t = map.st[m * 2 + 1];
		if (s == 65535)
			continue;
		double x = 3.0 * s / 65534.0 - 1.5, y = 3.0 * t / 65534.0 - 1.5;
		const double rx = x * cosR + y * sinR, ry = -x * sinR + y * cosR;
		x = rx * overlay.scale * fitX + 0.5 + overlay.offsetX;
		y = ry * overlay.scale * fitY + 0.5 + overlay.offsetY;
		x -= std::floor(x);
		y -= std::floor(y);
		const double fx = x * w - 0.5, fy = y * h - 0.5;
		const int x0 = static_cast<int>(std::floor(fx)), y0 = static_cast<int>(std::floor(fy));
		const double ax = fx - x0, ay = fy - y0;
		const auto at = [&](int px, int py) {
			px = ((px % static_cast<int>(w)) + static_cast<int>(w)) % static_cast<int>(w);
			py = ((py % static_cast<int>(h)) + static_cast<int>(h)) % static_cast<int>(h);
			return &overlay.bgra[(static_cast<std::size_t>(py) * overlay.width + px) * 4];
		};
		const std::uint8_t *p00 = at(x0, y0), *p10 = at(x0 + 1, y0), *p01 = at(x0, y0 + 1), *p11 = at(x0 + 1, y0 + 1);
		for (int c = 0; c < 4; ++c) {
			out[i * 4 + c] = static_cast<std::uint8_t>(
				std::lround((p00[c] * (1 - ax) + p10[c] * ax) * (1 - ay) + (p01[c] * (1 - ax) + p11[c] * ax) * ay));
		}
	}
	return out;
}

bool GloveTint::LoadOverlayImages(Overlay_t& overlay) {
	if (!overlay.bgra.empty())
		return true;
	if (overlay.loadFailed)
		return false;
	HRESULT hr = DecodeImage(overlay.path.c_str(), overlay.width, overlay.height, overlay.bgra);
	if (SUCCEEDED(hr) && !overlay.normalPath.empty()) {
		UINT width = 0, height = 0;
		std::vector<std::uint8_t> bgra;
		hr = DecodeImage(overlay.normalPath.c_str(), width, height, bgra);
		char name[48];
		std::snprintf(name, sizeof(name), _("glove_normal_%08X_%u"), SESSION_TAG, overlay.id);
		if (SUCCEEDED(hr) && WriteVtf(OverlayDirectory() + name + _(".vtf"), width, height, bgra)) {
			overlay.normalName = name;
		}
	}
	overlay.loadFailed = FAILED(hr) || overlay.bgra.empty();
	if (overlay.loadFailed) {
		overlay.bgra.clear();
	}
	return !overlay.loadFailed;
}

void GloveTint::ApplyOverlay(void* kv, const Overlay_t& overlay, const std::array<int, 3>& color) {
	const ProjectionMap_t* map = overlay.whole ? &LoadProjectionMap(lastGlove) : nullptr;
	const bool projected = map != nullptr && map->width != 0;
	const unsigned size = projected ? std::min(CompositeSize(), map->width) : 0;
	char params[192];
	std::snprintf(params, sizeof(params), _("%u|%d %d %d|%d %d|%u|%s|%.3f %.1f %.3f %.3f"), overlay.id, color[0], color[1], color[2],
		overlay.opacity, overlay.brightness, size, projected ? lastGlove.c_str() : _(""), overlay.scale, overlay.rotation, overlay.offsetX,
		overlay.offsetY);
	char name[64];
	std::snprintf(name, sizeof(name), _("glove_overlay_%08X_%u_%08X"), SESSION_TAG, overlay.id, Fnv1a(params));
	const std::string file = OverlayDirectory() + name + _(".vtf");
	if (file != overlayFile) {
		std::vector<std::uint8_t> pixels = projected ? BakeProjected(overlay, *map, size) : overlay.bgra;
		for (std::size_t i = 0; i < pixels.size(); i += 4) {
			const int a = (pixels[i + 3] * overlay.opacity + 50) / 100;
			for (int c = 0; c < 3; ++c) {
				const int lit = std::min(255, (pixels[i + c] * overlay.brightness + 50) / 100);
				pixels[i + c] = static_cast<std::uint8_t>((lit * a + color[2 - c] * (255 - a) + 127) / 255);
			}
			pixels[i + 3] = 255;
		}
		if (!WriteVtf(file, projected ? size : overlay.width, projected ? size : overlay.height, pixels))
			return;
		if (!overlayFile.empty()) {
			DeleteFileA(overlayFile.c_str());
		}
		overlayFile = file;
	}

	char region[8];
	std::snprintf(region, sizeof(region), _("%d"), overlay.region);
	if (!overlay.base.empty()) {
		static const char* const SKIN_KEYS[] = { _("$ao"), _("$grunge"), _("$detail"), _("$detailnormal"), _("$detailscale"),
			_("$detailphongboost"), _("$weardetailphongboost"), _("$damagedetailphongboost"), _("$detailenvboost"),
			_("$weardetailenvboost"), _("$damagedetailenvboost"), _("$detailphongalbedotint"), _("$damagedetailsaturation"),
			_("$damagedetailbrightnessadjustment"), _("$detailwarpindex"), _("$detailmetalness"), _("$detailnormaldepth"),
			_("$damagenormaledgedepth"), _("$damageedgephongboost"), _("$damageedgeenvboost"), _("$curvaturewearboost"),
			_("$curvaturewearpower"), _("$grime"), _("$grimesaturation"), _("$grimebrightnessadjustment"), _("$damagegrunge"),
			_("$detailgrunge"), _("$grungemax"), _("$grungetexturetransform"), _("$grungetexturerotation"), _("$patterncolorindices"),
			_("$patterndetailinfluence"), _("$patternphongfactor"), _("$patternpaintthickness"), _("$alloverpaintjob"),
			_("$wearexponent") };
		void* system = KeyValuesSystemOf(kv);
		for (const char* key : SKIN_KEYS) {
			if (overlay.base.find(std::string(key) + '\t') == std::string::npos && system != nullptr) {
				HideChild(kv, system, key);
			}
		}
	}
	for (std::size_t at = 0; at < overlay.base.size();) {
		std::size_t end = overlay.base.find('\n', at);
		if (end == std::string::npos) {
			end = overlay.base.size();
		}
		const std::string line = overlay.base.substr(at, end - at);
		if (const auto tab = line.find('\t'); tab != std::string::npos) {
			SetString(FindOrAddChild(kv, line.substr(0, tab).c_str()), line.substr(tab + 1).c_str());
		}
		at = end + 1;
	}
	void* system = KeyValuesSystemOf(kv);
	const int mode = system ? IntValue(FindChild(kv, system, _("$compositemode")), -1) : -1;
	if (!overlay.normalName.empty() && mode == 2) {
		SetString(FindOrAddChild(kv, _("$bumpmap")), (_("madrillasense/") + overlay.normalName).c_str());
		SetString(FindOrAddChild(kv, _("$detailnormaldepth")), _("[0 0 0 0]"));
		SetString(FindOrAddChild(kv, _("$damagenormaledgedepth")), _("[0 0 0 0]"));
	}
	SetString(FindOrAddChild(kv, _("$pattern")), (std::string(_("madrillasense/")) + name).c_str());
	SetString(FindOrAddChild(kv, _("$custompaintjob")), _("1"));
	SetString(FindOrAddChild(kv, _("$patternreplaceindex")), region);
	if (!overlay.mask.empty()) {
		SetString(FindOrAddChild(kv, _("$materialmask")), overlay.mask.c_str());
	} else if (overlay.whole) {
		SetString(FindOrAddChild(kv, _("$materialmask")),
			(std::string(_("madrillasense/")) + (overlay.keepDetail ? _("glove_detail/") : _("glove_whole/")) + lastGlove + _("/") +
				lastMask)
				.c_str());
	}
	char scale[32], scaleY[32], rotation[32], transform[112];
	std::snprintf(scale, sizeof(scale), _("%.3f"), projected ? 1.0 : overlay.scale);
	std::snprintf(scaleY, sizeof(scaleY), _("%.3f"), projected ? 1.0 : overlay.scaleY > 0 ? overlay.scaleY : overlay.scale);
	std::snprintf(rotation, sizeof(rotation), _("%.1f"), projected ? 0.0 : overlay.rotation);
	SetString(FindOrAddChild(kv, _("$patternscale")), scale);
	SetString(FindOrAddChild(kv, _("$pattern_rotate_start")), rotation);
	SetString(FindOrAddChild(kv, _("$pattern_rotate_end")), rotation);
	char offsetX[32], offsetY[32];
	std::snprintf(offsetX, sizeof(offsetX), _("%.3f"), projected ? 0.0 : overlay.offsetX);
	std::snprintf(offsetY, sizeof(offsetY), _("%.3f"), projected ? 0.0 : overlay.offsetY);
	SetString(FindOrAddChild(kv, _("$pattern_offset_x_start")), offsetX);
	SetString(FindOrAddChild(kv, _("$pattern_offset_x_end")), offsetX);
	SetString(FindOrAddChild(kv, _("$pattern_offset_y_start")), offsetY);
	SetString(FindOrAddChild(kv, _("$pattern_offset_y_end")), offsetY);
	std::snprintf(
		transform, sizeof(transform), _("center .5 .5 scale %s %s rotate %s translate %s %s"), scale, scaleY, rotation, offsetX, offsetY);
	SetString(FindOrAddChild(kv, _("$patterntexturetransform")), transform);
	if (mode == 0 || mode == 2 || mode == 4) {
		ApplyPasses(kv, overlay.passes, static_cast<char>('0' + mode));
	}
}

bool GloveTint::TintComposite(void* kv) noexcept {
	std::lock_guard lock(tintLock);
	if (!IsReadable(kv, 0x2C))
		return false;
	void* system = KeyValuesSystemOf(kv);
	if (system == nullptr)
		return false;

	const char* mask = StringValue(FindChild(kv, system, _("$materialmask")));
	if (mask == nullptr)
		return false;
	try {
		std::string glove, file;
		if (!GloveMask(mask, glove, file))
			return false;

		void* paletteKeys[8]{};
		Colors own{};
		std::string palette;
		for (int i = 0; i < 8; ++i) {
			char name[32];
			std::snprintf(name, sizeof(name), _("$palettecolor%d"), i + 1);
			paletteKeys[i] = FindChild(kv, system, name);
			const char* value = StringValue(paletteKeys[i]);
			float rgb[3]{ -1.f, -1.f, -1.f };
			if (value != nullptr) {
				std::sscanf(value, _(" [ %f %f %f"), &rgb[0], &rgb[1], &rgb[2]);
			}
			for (int c = 0; c < 3; ++c) {
				own[i][c] = std::clamp(static_cast<int>(std::lround(rgb[c])), 0, 255);
			}
			char text[40];
			std::snprintf(
				text, sizeof(text), _("%s%ld %ld %ld"), i ? _("|") : _(""), std::lround(rgb[0]), std::lround(rgb[1]), std::lround(rgb[2]));
			palette += text;
		}
		const char* patternPath = StringValue(FindChild(kv, system, _("$pattern")));
		const char* patternColors = StringValue(FindChild(kv, system, _("$patterncolorindices")));
		char pattern[96]{};
		if (patternPath != nullptr) {
			float c[4]{};
			const int count = patternColors ? std::sscanf(patternColors, _(" [ %f %f %f %f"), &c[0], &c[1], &c[2], &c[3]) : 0;
			std::snprintf(pattern, sizeof(pattern), _("%d|%d %d %d %d|%d"), IntValue(FindChild(kv, system, _("$patternreplaceindex")), 0),
				count > 0 ? static_cast<int>(c[0]) : 0, count > 1 ? static_cast<int>(c[1]) : 0, count > 2 ? static_cast<int>(c[2]) : 0,
				count > 3 ? static_cast<int>(c[3]) : 0, IntValue(FindChild(kv, system, _("$custompaintjob")), 0));
		}

		char key[16];
		std::snprintf(key, sizeof(key), _("#%08X"), Fnv1a(palette + (patternPath ? patternPath : _(""))));
		lastGlove = glove;
		lastGloveSize = compositeSize;
		lastMask = file;
		lastSkin = glove + _("/") + file + key;
		lastPalette = palette;
		lastPattern = pattern;

		if (const auto found = overrides.find(lastSkin); found != overrides.end()) {
			for (int i = 0; i < 8; ++i) {
				const auto& c = found->second[i];
				if (c[0] < 0 || paletteKeys[i] == nullptr)
					continue;
				own[i] = c;
				char text[24];
				std::snprintf(text, sizeof(text), _("[%d %d %d]"), c[0], c[1], c[2]);
				SetString(paletteKeys[i], text);
			}
		}

		if (const auto overlay = overlays.find(lastSkin); overlay != overlays.end() && LoadOverlayImages(overlay->second)) {
			ApplyOverlay(kv, overlay->second, own[overlay->second.region - 1]);
		}

		if (cleanGloves) {
			SetString(FindOrAddChild(kv, _("$wearprogress")), _("0"));
			SetString(FindOrAddChild(kv, _("$wearexponent")), _("1"));
			for (const char* key : { _("$detailgrunge"), _("$grime"), _("$damagegrunge"), _("$grungemax"), _("$curvaturewearboost"),
					 _("$damagenormaledgedepth"), _("$grimesaturation"), _("$grimebrightnessadjustment") }) {
				SetString(FindOrAddChild(kv, key), _("[0 0 0 0]"));
			}
		}
		return true;
	} catch (...) {
		return false;
	}
}

void* __fastcall GloveTint::CreateMaterialHook(void* self, void*, const char* name, void* kv) {
	if (name != nullptr && kv != nullptr && std::strncmp(name, _("compositing_material_"), 21) == 0) {
		{
			std::lock_guard lock(tintLock);
			compositeSize = CompositeSizeFromName(name);
		}
		if (TintComposite(kv)) {
			if (auto* composite = CompositeFromName(name)) {
				std::lock_guard lock(tintLock);
				try {
					gloveComposites[composite] = false;
				} catch (...) {
				}
			}
		}
	} else if (name != nullptr && kv != nullptr && std::strncmp(name, _("cs_custom_material_"), 19) == 0) {
		std::lock_guard lock(tintLock);
		const auto overlay = overlays.find(lastSkin);
		if (overlay != overlays.end() && !overlay->second.passes.empty() && IsReadable(kv, 0x2C)) {
			bool glove = false;
			for (void* child = At<void*>(kv, KV_SUB); child != nullptr && !glove; child = At<void*>(child, KV_PEER)) {
				if (const char* value = StringValue(child)) {
					glove = std::strstr(value, _("glove_")) != nullptr;
				}
			}
			if (glove) {
				ApplyPasses(kv, overlay->second.passes, 'm');
			}
		}
	}
	return originalCreateMaterial(self, name, kv);
}

bool GloveTint::ReadNumber(void* luaState, int index, double& out) noexcept {
	if (reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS)(luaState, index) != LUA_TYPE_NUMBER)
		return false;
	const auto base = *reinterpret_cast<const double* const*>(static_cast<std::uint8_t*>(luaState) + 0x10);
	out = base[index - 1];
	return std::isfinite(out);
}

int __cdecl GloveTint::NativeGloveClean(void* luaState) noexcept {
	double on = 0;
	ReadNumber(luaState, 1, on);
	std::lock_guard lock(tintLock);
	cleanGloves = on != 0;
	return 0;
}

int __cdecl GloveTint::NativeGloveRefresh(void* luaState) noexcept {
	double index = 0;
	if (!ReadNumber(luaState, 1, index) || index < 1)
		return 0;
	using VmFn = void(__thiscall*)(void*);
	static const auto client = GetModuleHandleA(_("client.dll"));
	static const auto removeArms = reinterpret_cast<VmFn>(PatternScan(client, _("51 56 57 8B F9 8B B7 0C 2A 00 00")));
	static const auto updateArms = reinterpret_cast<VmFn>(PatternScan(client, _("55 8B EC 83 E4 F8 83 EC 2C 53 8B D9 56 57 8B 03")));
	static void* entityList = [] {
		auto create = reinterpret_cast<CreateInterfaceFn>(GetProcAddress(client, _("CreateInterface")));
		return create ? create(_("VClientEntityList003"), nullptr) : nullptr;
	}();
	static void* materialSystem = [] {
		auto create = reinterpret_cast<CreateInterfaceFn>(GetProcAddress(GetModuleHandleA(_("materialsystem.dll")), _("CreateInterface")));
		return create ? create(_("VMaterialSystem080"), nullptr) : nullptr;
	}();
	if (!removeArms || !updateArms || !entityList || !materialSystem)
		return 0;

	{
		std::lock_guard lock(tintLock);
		using GetMgrFn = std::uint8_t*(__thiscall*)(void*);
		const auto invalidate = [](std::uint8_t** composites, int count) {
			for (int j = 0; j < count && composites; ++j) {
				if (const auto found = gloveComposites.find(composites[j]); found != gloveComposites.end() && !found->second) {
					composites[j][0x220] ^= 0x02;
					found->second = true;
				}
			}
		};
		std::uint8_t* manager = (*reinterpret_cast<GetMgrFn**>(materialSystem))[152](materialSystem);
		if (manager != nullptr && IsReadable(manager, 0xBC)) {
			auto** materials = At<std::uint8_t**>(manager, 0xAC);
			const int count = At<int>(manager, 0xB8);
			for (int i = 0; i < count && materials; ++i) {
				if (std::uint8_t* material = materials[i]; IsReadable(material, 0x1C)) {
					invalidate(At<std::uint8_t**>(material, 0x0C), At<int>(material, 0x18));
				}
			}
		}
		std::uint8_t* generator = (*reinterpret_cast<GetMgrFn**>(materialSystem))[153](materialSystem);
		if (generator != nullptr && IsReadable(generator, 0x28)) {
			invalidate(At<std::uint8_t**>(generator, 0x04), At<int>(generator, 0x10));
			invalidate(At<std::uint8_t**>(generator, 0x18), At<int>(generator, 0x24));
		}
	}

	using EntityFn = std::uint8_t*(__thiscall*)(void*, int);
	using EntityFromHandleFn = std::uint8_t*(__thiscall*)(void*, std::uint32_t);
	std::uint8_t* player = (*reinterpret_cast<EntityFn**>(entityList))[3](entityList, static_cast<int>(index));
	if (!IsReadable(player, 0x3308 + 4))
		return 0;
	const std::uint32_t handle = At<std::uint32_t>(player, 0x3308);
	if (handle == 0xFFFFFFFFu)
		return 0;
	std::uint8_t* viewmodel = (*reinterpret_cast<EntityFromHandleFn**>(entityList))[4](entityList, handle);
	if (!IsReadable(viewmodel, 0x2A10))
		return 0;
	removeArms(viewmodel);
	updateArms(viewmodel);
	return 0;
}

std::string GloveTint::PacksDir() noexcept {
	char exe[MAX_PATH]{};
	GetModuleFileNameA(nullptr, exe, MAX_PATH);
	std::string dir = exe;
	dir.resize(dir.find_last_of(_("\\/")) + 1);
	return dir + _("madrilla_packs\\");
}

std::string GloveTint::ResolveLocked(std::string gamePath) {
	std::replace(gamePath.begin(), gamePath.end(), '/', '\\');
	for (auto it = mountedPacks.rbegin(); it != mountedPacks.rend(); ++it) {
		if (GetFileAttributesA((*it + _("\\") + gamePath).c_str()) != INVALID_FILE_ATTRIBUTES) {
			return it->substr(it->find_last_of('\\') + 1);
		}
	}
	return {};
}

bool GloveTint::ApplySleeveOverrideLocked() noexcept {
	bool active = !ResolveLocked(FORCED_SLEEVE).empty();
	if (!active) {
		std::string command = GetCommandLineA();
		std::transform(command.begin(), command.end(), command.begin(), [](unsigned char c) {
			return static_cast<char>(std::tolower(c));
		});
		const std::string addon = PacksDir() + _("..\\migi\\csgo\\addons\\p_golex-sleeves-golex\\") + FORCED_SLEEVE;
		active = command.find(_("migi")) != std::string::npos && GetFileAttributesA(addon.c_str()) != INVALID_FILE_ATTRIBUTES;
	}
	if (active == sleevesForced)
		return true;
	if (armConfigs == nullptr) {
		auto* client = reinterpret_cast<std::uint8_t*>(GetModuleHandleA(_("client.dll")));
		if (!client)
			return false;
		static constexpr std::uint8_t LOOKUP[]{ 0x53, 0x8B, 0xD9, 0x56, 0x57, 0x85, 0xDB };
		if (!IsReadable(client + 0x4364D0, sizeof(LOOKUP)) || std::memcmp(client + 0x4364D0, LOOKUP, sizeof(LOOKUP)) != 0)
			return false;
		auto* table = reinterpret_cast<ArmConfig_t*>(client + 0xDB76A0);
		if (!IsReadable(table, sizeof(originalArms)))
			return false;
		for (const auto& row : *reinterpret_cast<std::array<ArmConfig_t, 77>*>(table)) {
			if (!IsReadable(row.agent, 4) || !IsReadable(row.skin, 2) || !IsReadable(row.sleeve, 1) || !IsReadable(row.alternateSleeve, 1))
				return false;
			if (std::strncmp(row.agent, _("tm_"), 3) != 0 && std::strncmp(row.agent, _("ctm_"), 4) != 0 &&
				std::strncmp(row.agent, _("zombie_"), 7) != 0) {
				return false;
			}
		}
		std::memcpy(originalArms.data(), table, sizeof(originalArms));
		armConfigs = table;
	}
	DWORD protection{};
	if (!VirtualProtect(armConfigs, sizeof(originalArms), PAGE_READWRITE, &protection))
		return false;
	for (std::size_t i = 0; i < originalArms.size(); ++i) {
		const auto& saved = originalArms[i];
		armConfigs[i].sleeve = active && !*saved.alternateSleeve ? FORCED_SLEEVE : saved.sleeve;
		armConfigs[i].alternateSleeve = active && *saved.alternateSleeve ? FORCED_SLEEVE : saved.alternateSleeve;
	}
	DWORD ignored{};
	VirtualProtect(armConfigs, sizeof(originalArms), protection, &ignored);
	sleevesForced = active;
	return true;
}

std::string GloveTint::ModelPacksReport(const std::string& gamePath) {
	std::lock_guard lock(packsLock);
	std::string out = _("packs dir: ") + PacksDir() + _("\nmounted (highest priority first):");
	if (mountedPacks.empty()) {
		out += _(" none");
	}
	for (auto it = mountedPacks.rbegin(); it != mountedPacks.rend(); ++it) {
		out += _("\n  ") + it->substr(it->find_last_of('\\') + 1);
	}
	if (!gamePath.empty()) {
		const std::string pack = ResolveLocked(gamePath);
		out += _("\n") + gamePath + _(" -> ") + (pack.empty() ? _("game files (no mounted pack has it)") : _("pack ") + pack);
	}
	return out;
}

int __cdecl GloveTint::NativeModelPacksResolve(void* luaState) noexcept {
	if (reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS)(luaState, 1) != LUA_TYPE_STRING)
		return 0;
	const char* path = reinterpret_cast<ToLStringFn>(LUA_TO_LSTRING_ADDRESS)(luaState, 1, nullptr);
	if (path == nullptr)
		return 0;
	std::lock_guard lock(packsLock);
	const std::string pack = ResolveLocked(path);
	if (pack.empty())
		return 0;
	reinterpret_cast<PushStringFn>(LUA_PUSH_STRING_ADDRESS)(luaState, pack.c_str());
	return 1;
}

int __cdecl GloveTint::NativeModelPacks(void* luaState) noexcept {
	std::string names;
	WIN32_FIND_DATAA found{};
	const HANDLE find = FindFirstFileA((PacksDir() + _("*")).c_str(), &found);
	if (find != INVALID_HANDLE_VALUE) {
		do {
			if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && found.cFileName[0] != '.') {
				names += (names.empty() ? _("") : _("|")) + std::string(found.cFileName);
			}
		} while (FindNextFileA(find, &found));
		FindClose(find);
	}
	reinterpret_cast<PushStringFn>(LUA_PUSH_STRING_ADDRESS)(luaState, names.c_str());
	return 1;
}

int __cdecl GloveTint::NativeModelPacksMount(void* luaState) noexcept {
	using AddSearchPathFn = void(__thiscall*)(void*, const char*, const char*, int);
	using RemoveSearchPathFn = bool(__thiscall*)(void*, const char*, const char*);
	std::lock_guard lock(packsLock);
	auto& mounted = mountedPacks;
	const auto createInterface =
		reinterpret_cast<CreateInterfaceFn>(GetProcAddress(GetModuleHandleA(_("filesystem_stdio.dll")), _("CreateInterface")));
	void* fs = createInterface != nullptr ? createInterface(_("VFileSystem017"), nullptr) : nullptr;
	if (fs == nullptr)
		return 0;
	auto** vt = *static_cast<void***>(fs);
	for (const auto& path : mounted) {
		reinterpret_cast<RemoveSearchPathFn>(vt[12])(fs, path.c_str(), _("GAME"));
	}
	mounted.clear();
	if (reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS)(luaState, 1) != LUA_TYPE_STRING) {
		ApplySleeveOverrideLocked();
		return 0;
	}
	const char* list = reinterpret_cast<ToLStringFn>(LUA_TO_LSTRING_ADDRESS)(luaState, 1, nullptr);
	if (list == nullptr)
		return 0;
	const std::string dir = PacksDir();
	for (const char* p = list; *p != '\0';) {
		const char* end = std::strchr(p, '|');
		const std::string name(p, end ? end : p + std::strlen(p));
		p = end ? end + 1 : p + name.size();
		if (name.empty() || name.find_first_of(_("\\/:")) != std::string::npos || name.find(_("..")) != std::string::npos)
			continue;
		mounted.push_back(dir + name);
		reinterpret_cast<AddSearchPathFn>(vt[11])(fs, mounted.back().c_str(), _("GAME"), 1);
	}
	if (!ApplySleeveOverrideLocked()) {
		reinterpret_cast<PushStringFn>(LUA_PUSH_STRING_ADDRESS)(
			luaState, _("model_packs: unsupported client arm configuration; sleeve override not applied"));
		return 1;
	}
	return 0;
}

int __cdecl GloveTint::NativeGloveHd(void* luaState) noexcept {
	static constexpr std::uint8_t ORIGINAL[7]{ 0x8B, 0xCE, 0xE8, 0, 0, 0, 0 };
	static constexpr std::uint8_t TAIL[13]{ 0x57, 0xFF, 0x75, 0x0C, 0x8B, 0xCE, 0xFF, 0x75, 0x08, 0x83, 0xEC, 0x0C, 0xE8 };
	static std::uint8_t* site = nullptr;
	static std::uint8_t saved[7]{};
	const auto fail = [&](const char* message) {
		reinterpret_cast<PushStringFn>(LUA_PUSH_STRING_ADDRESS)(luaState, message);
		return 1;
	};
	if (site == nullptr) {
		auto* p = reinterpret_cast<std::uint8_t*>(GetModuleHandleA(_("client.dll")));
		if (p == nullptr)
			return fail(_("glove_hd: client.dll not loaded"));
		p += 0x71970C;
		if (!IsReadable(p, 20) || p[0] != ORIGINAL[0] || p[1] != ORIGINAL[1] || p[2] != ORIGINAL[2] ||
			std::memcmp(p + 7, TAIL, sizeof(TAIL)) != 0)
			return fail(_("glove_hd: client.dll is not the build this patch was made for"));
		std::memcpy(saved, p, sizeof(saved));
		site = p;
	}
	double exponent = 0;
	std::uint8_t bytes[7];
	if (ReadNumber(luaState, 1, exponent) && exponent >= 9 && exponent <= 13) {
		const std::uint8_t patch[7]{ 0xBF, static_cast<std::uint8_t>(exponent), 0, 0, 0, 0x8B, 0xCE };
		std::memcpy(bytes, patch, sizeof(bytes));
	} else {
		std::memcpy(bytes, saved, sizeof(bytes));
	}
	DWORD oldProtection{};
	if (!VirtualProtect(site, sizeof(bytes), PAGE_EXECUTE_READWRITE, &oldProtection))
		return fail(_("glove_hd: VirtualProtect failed"));
	std::memcpy(site, bytes, sizeof(bytes));
	DWORD ignored{};
	VirtualProtect(site, sizeof(bytes), oldProtection, &ignored);
	FlushInstructionCache(GetCurrentProcess(), site, sizeof(bytes));
	return 0;
}

void GloveTint::UnlockReloadCommand() noexcept {
	const auto client = reinterpret_cast<std::uintptr_t>(GetModuleHandleA(_("client.dll")));
	if (client == 0)
		return;
	void* command = reinterpret_cast<void*>(client + RELOAD_COMMAND_RVA);
	if (!IsReadable(command, COMMAND_FLAGS + 4))
		return;
	const char* name = At<const char*>(command, COMMAND_NAME);
	if (!IsReadable(name, 34) || std::strcmp(name, _("mat_reloadwearablecustommaterials")) != 0)
		return;
	At<int>(command, COMMAND_FLAGS) &= ~FCVAR_CHEAT_DEVONLY;
}

bool GloveTint::Install() noexcept {
	UnlockReloadCommand();
	{
		std::lock_guard lock(packsLock);
		ApplySleeveOverrideLocked();
	}
	if (originalCreateMaterial != nullptr)
		return true;
	try {
		const std::string dir = OverlayDirectory();
		for (const char* pattern : { _("glove_overlay_*.vtf"), _("glove_normal_*.vtf"), _("glove_cs2_*.bmp") }) {
			WIN32_FIND_DATAA found{};
			const HANDLE search = FindFirstFileA((dir + pattern).c_str(), &found);
			if (search == INVALID_HANDLE_VALUE)
				continue;
			do {
				DeleteFileA((dir + found.cFileName).c_str());
			} while (FindNextFileA(search, &found));
			FindClose(search);
		}
	} catch (...) {
	}
	auto createInterface =
		reinterpret_cast<CreateInterfaceFn>(GetProcAddress(GetModuleHandleA(_("materialsystem.dll")), _("CreateInterface")));
	void* materialSystem = createInterface ? createInterface(_("VMaterialSystem080"), nullptr) : nullptr;
	if (materialSystem == nullptr)
		return false;

	auto** vtable = *reinterpret_cast<void***>(materialSystem);
	DWORD oldProtection{};
	if (!VirtualProtect(vtable + SLOT_CREATE_MATERIAL, sizeof(void*), PAGE_READWRITE, &oldProtection))
		return false;
	originalCreateMaterial = reinterpret_cast<CreateMaterialFn>(vtable[SLOT_CREATE_MATERIAL]);
	vtable[SLOT_CREATE_MATERIAL] = reinterpret_cast<void*>(&CreateMaterialHook);
	DWORD ignored{};
	VirtualProtect(vtable + SLOT_CREATE_MATERIAL, sizeof(void*), oldProtection, &ignored);
	return true;
}

int __cdecl GloveTint::NativeGloveTint(void* luaState) noexcept {
	if (reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS)(luaState, 1) != LUA_TYPE_STRING)
		return 0;
	std::size_t length = 0;
	const char* skin = reinterpret_cast<ToLStringFn>(LUA_TO_LSTRING_ADDRESS)(luaState, 1, &length);
	double index = 0, r = -1, g = -1, b = -1;
	if (skin == nullptr || length == 0 || !ReadNumber(luaState, 2, index) || index < 1 || index > 8)
		return 0;
	const bool clear = !ReadNumber(luaState, 3, r) || !ReadNumber(luaState, 4, g) || !ReadNumber(luaState, 5, b);

	try {
		std::lock_guard lock(tintLock);
		auto [entry, added] = overrides.try_emplace(std::string(skin, length));
		if (added) {
			for (auto& c : entry->second) {
				c = { -1, -1, -1 };
			}
		}
		const auto toByte = [](double v) {
			return static_cast<int>(std::lround(std::clamp(v, 0.0, 255.0)));
		};
		entry->second[static_cast<int>(index) - 1] =
			clear ? std::array<int, 3>{ -1, -1, -1 } : std::array<int, 3>{ toByte(r), toByte(g), toByte(b) };
	} catch (...) {
	}
	return 0;
}

int __cdecl GloveTint::NativeGloveCurrent(void* luaState) noexcept {
	std::string values[6];
	{
		std::lock_guard lock(tintLock);
		if (lastGlove.empty())
			return 0;
		try {
			values[0] = lastGlove;
			values[1] = lastMask;
			values[2] = lastSkin;
			values[3] = lastPalette;
			values[4] = lastPattern;
			values[5] = std::to_string(lastGloveSize);
		} catch (...) {
			return 0;
		}
	}
	const auto pushString = reinterpret_cast<PushStringFn>(LUA_PUSH_STRING_ADDRESS);
	for (const auto& value : values) {
		pushString(luaState, value.c_str());
	}
	return 6;
}

int __cdecl GloveTint::NativeGloveBrowsePng(void*) noexcept {
	if (browsing.exchange(true))
		return 0;
	try {
		std::thread([] {
			CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
			wchar_t file[MAX_PATH]{};
			OPENFILENAMEW dialog{ sizeof(dialog) };
			dialog.lpstrFilter = _(L"Images (*.png, *.jpg, *.bmp)\0*.png;*.jpg;*.jpeg;*.bmp\0");
			dialog.lpstrFile = file;
			dialog.nMaxFile = MAX_PATH;
			dialog.lpstrTitle = _(L"Glove overlay image");
			dialog.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
			if (GetOpenFileNameW(&dialog)) {
				char utf8[MAX_PATH * 3]{};
				if (WideCharToMultiByte(CP_UTF8, 0, file, -1, utf8, sizeof(utf8), nullptr, nullptr)) {
					std::lock_guard lock(tintLock);
					try {
						browsed = utf8;
					} catch (...) {
					}
				}
			}
			CoUninitialize();
			browsing = false;
		}).detach();
	} catch (...) {
		browsing = false;
	}
	return 0;
}

int __cdecl GloveTint::NativeGloveBrowsedPng(void* luaState) noexcept {
	std::string path;
	{
		std::lock_guard lock(tintLock);
		if (browsed.empty())
			return 0;
		path.swap(browsed);
	}
	reinterpret_cast<PushStringFn>(LUA_PUSH_STRING_ADDRESS)(luaState, path.c_str());
	return 1;
}

int __cdecl GloveTint::NativeGloveCs2Pattern(void* luaState) noexcept {
	const auto pushString = reinterpret_cast<PushStringFn>(LUA_PUSH_STRING_ADDRESS);
	const auto fail = [&](const char* message) {
		pushString(luaState, message);
		return 1;
	};
	if (reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS)(luaState, 1) != LUA_TYPE_STRING)
		return fail(_("glove_cs2_pattern: prefix must be a string"));
	const char* prefix = reinterpret_cast<ToLStringFn>(LUA_TO_LSTRING_ADDRESS)(luaState, 1, nullptr);
	double offsetX = 0, offsetY = 0, rotation = 0;
	ReadNumber(luaState, 2, offsetX);
	ReadNumber(luaState, 3, offsetY);
	ReadNumber(luaState, 4, rotation);
	try {
		static std::map<std::string, std::string> lastCached;
		char params[128];
		std::snprintf(params, sizeof(params), _("|%.4f|%.4f|%.4f"), offsetX, offsetY, rotation);
		char cacheName[64];
		std::snprintf(cacheName, sizeof(cacheName), _("glove_cs2c_%08X"), Fnv1a(std::string(prefix) + params));
		const std::string cacheAlbedo = OverlayDirectory() + cacheName + _("_albedo.bmp");
		const std::string cacheNormal = OverlayDirectory() + cacheName + _("_normal.bmp");
		const auto keepNewest = [&] {
			std::string& last = lastCached[prefix];
			if (!last.empty() && last != cacheAlbedo) {
				DeleteFileA(last.c_str());
				DeleteFileA((last.substr(0, last.size() - 10) + _("normal.bmp")).c_str());
			}
			last = cacheAlbedo;
		};
		if (GetFileAttributesA(cacheAlbedo.c_str()) != INVALID_FILE_ATTRIBUTES) {
			keepNewest();
			pushString(luaState, cacheAlbedo.c_str());
			pushString(luaState, GetFileAttributesA(cacheNormal.c_str()) != INVALID_FILE_ATTRIBUTES ? cacheNormal.c_str() : _(""));
			return 2;
		}

		struct Kit_t {
			std::string prefix;
			Cs2Glove::Params_t params;
			UINT size = 0, patternW = 0, patternH = 0;
			std::vector<std::uint8_t> raw, corr, pattern, normal;
		};

		static Kit_t kit;
		if (kit.prefix != prefix) {
			kit = Kit_t{};
			const bool relative = prefix[0] != '\\' && prefix[0] != '/' && (prefix[0] == '\0' || prefix[1] != ':');
			FILE* file = std::fopen(((relative ? GameDirectory() : std::string()) + prefix + _(".txt")).c_str(), _("r"));
			if (file == nullptr)
				return fail(_("glove_cs2_pattern: no CS2 placement data (run tools/port_cs2_gloves.py)"));
			Cs2Glove::Params_t& p = kit.params;
			int paint = 0, respects = 0,
				read = std::fscanf(file, _("%lf %lf %lf %lf %d %d %lf"), &p.sx, &p.sy, &p.cx, &p.cy, &paint, &respects, &p.emboss);
			for (int i = 0; i < 8; ++i) {
				int flag = 0;
				read += std::fscanf(file, _("%lf %lf %lf %lf %d"), &p.color[i][0], &p.color[i][1], &p.color[i][2], &p.color[i][3], &flag);
				p.pattern[i] = flag != 0;
			}
			std::fclose(file);
			if (read != 7 + 8 * 5)
				return fail(_("glove_cs2_pattern: bad placement data"));
			p.paint = paint != 0;
			p.respects = respects != 0;
			UINT w = 0, h = 0, cw = 0, ch = 0;
			const std::string base(prefix);
			if (FAILED(DecodeImage((base + _("raw.png")).c_str(), w, h, kit.raw)) || w != h ||
				FAILED(DecodeImage((base + _("corr.png")).c_str(), cw, ch, kit.corr)) || cw != w || ch != h ||
				FAILED(DecodeImage((base + _("pat.png")).c_str(), kit.patternW, kit.patternH, kit.pattern)))
				return fail(_("glove_cs2_pattern: could not read the kit's textures"));
			if (GetFileAttributesA(((relative ? GameDirectory() : std::string()) + base + _("nrm.png")).c_str()) !=
					INVALID_FILE_ATTRIBUTES &&
				(FAILED(DecodeImage((base + _("nrm.png")).c_str(), cw, ch, kit.normal)) || cw != w || ch != h))
				return fail(_("glove_cs2_pattern: could not read the kit's normal map"));
			kit.size = w;
			kit.prefix = prefix;
		}

		Cs2Glove::Inputs_t in;
		in.size = kit.size;
		in.patternW = kit.patternW;
		in.patternH = kit.patternH;
		in.raw = kit.raw.data();
		in.corr = kit.corr.data();
		in.pattern = kit.pattern.data();
		in.normal = kit.normal.empty() ? nullptr : kit.normal.data();
		std::vector<std::uint8_t> albedo, normal;
		Cs2Glove::Bake(in, kit.params, offsetX, offsetY, rotation, albedo, normal);

		const std::string normalPath = normal.empty() ? std::string() : cacheNormal;
		if ((!normal.empty() && !WriteBmp(normalPath, kit.size, normal)) || !WriteBmp(cacheAlbedo, kit.size, albedo))
			return fail(_("glove_cs2_pattern: could not write the texture"));
		keepNewest();
		pushString(luaState, cacheAlbedo.c_str());
		pushString(luaState, normalPath.c_str());
		return 2;
	} catch (...) {
		return fail(_("glove_cs2_pattern: out of memory"));
	}
}

int __cdecl GloveTint::NativePasteText(void*) noexcept {
	HWND window = GetForegroundWindow();
	DWORD process = 0;
	GetWindowThreadProcessId(window, &process);
	if (window == nullptr || process != GetCurrentProcessId() || !OpenClipboard(window))
		return 0;
	if (HANDLE data = GetClipboardData(CF_UNICODETEXT)) {
		if (const auto* text = static_cast<const wchar_t*>(GlobalLock(data))) {
			for (std::size_t i = 0; text[i] != L'\0' && i < 512; ++i) {
				if (text[i] >= L' ') {
					PostMessageW(window, WM_CHAR, text[i], 1);
				}
			}
			GlobalUnlock(data);
		}
	}
	CloseClipboard();
	return 0;
}

int __cdecl GloveTint::NativeGloveOverlay(void* luaState) noexcept {
	const auto type = reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS);
	const auto toString = reinterpret_cast<ToLStringFn>(LUA_TO_LSTRING_ADDRESS);
	const auto fail = [&](const char* message) {
		reinterpret_cast<PushStringFn>(LUA_PUSH_STRING_ADDRESS)(luaState, message);
		return 1;
	};
	if (type(luaState, 1) != LUA_TYPE_STRING)
		return fail(_("glove_overlay: skin must be a string"));
	std::size_t length = 0;
	const char* skin = toString(luaState, 1, &length);
	if (skin == nullptr || length == 0)
		return fail(_("glove_overlay: skin must be a string"));
	const char* path = type(luaState, 2) == LUA_TYPE_STRING ? toString(luaState, 2, nullptr) : nullptr;
	double region = 0;
	if (path != nullptr && *path != '\0' && (!ReadNumber(luaState, 3, region) || region < 1 || region > 8))
		return fail(_("glove_overlay: region must be 1..8"));

	try {
		if (path == nullptr || *path == '\0') {
			std::lock_guard lock(tintLock);
			overlays.erase(std::string(skin, length));
			return 0;
		}

		double scale = 1, rotation = 0, opacity = 100;
		ReadNumber(luaState, 4, scale);
		ReadNumber(luaState, 5, rotation);
		ReadNumber(luaState, 6, opacity);
		double whole = 0, offsetX = 0, offsetY = 0;
		ReadNumber(luaState, 7, whole);
		ReadNumber(luaState, 8, offsetX);
		ReadNumber(luaState, 9, offsetY);
		double keepDetail = 1;
		ReadNumber(luaState, 10, keepDetail);
		double brightness = 100;
		ReadNumber(luaState, 11, brightness);
		const char* mask = type(luaState, 12) == LUA_TYPE_STRING ? toString(luaState, 12, nullptr) : nullptr;
		double scaleY = 0;
		ReadNumber(luaState, 13, scaleY);
		const char* base = type(luaState, 14) == LUA_TYPE_STRING ? toString(luaState, 14, nullptr) : nullptr;
		const char* normal = type(luaState, 15) == LUA_TYPE_STRING ? toString(luaState, 15, nullptr) : nullptr;
		const char* passes = type(luaState, 16) == LUA_TYPE_STRING ? toString(luaState, 16, nullptr) : nullptr;
		const auto setParams = [&](Overlay_t& overlay) {
			overlay.mask = mask ? mask : _("");
			overlay.base = base ? base : _("");
			overlay.passes = passes ? passes : _("");
			overlay.region = static_cast<int>(region);
			overlay.scale = std::clamp(scale, 0.05, 64.0);
			overlay.scaleY = scaleY > 0 ? std::clamp(scaleY, 0.05, 64.0) : 0.0;
			overlay.rotation = std::fmod(rotation, 360.0);
			overlay.opacity = static_cast<int>(std::clamp(opacity, 0.0, 100.0));
			overlay.whole = whole != 0;
			overlay.offsetX = std::fmod(offsetX, 1.0);
			overlay.offsetY = std::fmod(offsetY, 1.0);
			overlay.keepDetail = keepDetail != 0;
			overlay.brightness = static_cast<int>(std::clamp(brightness, 0.0, 200.0));
			if (overlay.whole) {
				overlay.region = 1;
			}
		};

		{
			std::lock_guard lock(tintLock);
			const auto existing = overlays.find(std::string(skin, length));
			if (existing != overlays.end() && existing->second.path == path && existing->second.normalPath == (normal ? normal : _(""))) {
				setParams(existing->second);
				return 0;
			}
		}

		Overlay_t overlay;
		overlay.path = path;
		setParams(overlay);
		{
			std::lock_guard lock(tintLock);
			overlay.id = ++overlayCount;
		}
		const auto exists = [](const char* file) {
			const bool relative = file[0] != '\\' && file[0] != '/' && (file[0] == '\0' || file[1] != ':');
			return GetFileAttributesA(((relative ? GameDirectory() : std::string()) + file).c_str()) != INVALID_FILE_ATTRIBUTES;
		};
		if (!exists(path))
			return fail(_("glove_overlay: could not read the image"));
		if (normal != nullptr && *normal != '\0') {
			if (!exists(normal))
				return fail(_("glove_overlay: could not read the normal map"));
			overlay.normalPath = normal;
		}

		std::lock_guard lock(tintLock);
		overlays[std::string(skin, length)] = std::move(overlay);
	} catch (...) {
		return fail(_("glove_overlay: out of memory"));
	}
	return 0;
}

int __cdecl GloveTint::NativeWorldColor(void* luaState) noexcept {
	if (reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS)(luaState, 1) != LUA_TYPE_STRING)
		return 0;
	const char* group = reinterpret_cast<ToLStringFn>(LUA_TO_LSTRING_ADDRESS)(luaState, 1, nullptr);
	double r = 1, g = 1, b = 1, a = 1;
	ReadNumber(luaState, 2, r);
	ReadNumber(luaState, 3, g);
	ReadNumber(luaState, 4, b);
	ReadNumber(luaState, 5, a);
	static void* const materialSystem = [] {
		const HMODULE module = GetModuleHandleA(_("materialsystem.dll"));
		auto create = module ? reinterpret_cast<CreateInterfaceFn>(GetProcAddress(module, _("CreateInterface"))) : nullptr;
		return create ? create(_("VMaterialSystem080"), nullptr) : nullptr;
	}();
	if (materialSystem == nullptr || group == nullptr)
		return 0;
	auto** system = *static_cast<void***>(materialSystem);
	using HandleFn = unsigned short(__thiscall*)(void*);
	using NextFn = unsigned short(__thiscall*)(void*, unsigned short);
	using GetFn = void*(__thiscall*)(void*, unsigned short);
	using NameFn = const char*(__thiscall*)(void*);
	const unsigned short invalid = reinterpret_cast<HandleFn>(system[88])(materialSystem);
	const std::size_t groupLength = std::strlen(group);
	int count = 0;
	for (unsigned short h = reinterpret_cast<HandleFn>(system[86])(materialSystem); h != invalid;
		h = reinterpret_cast<NextFn>(system[87])(materialSystem, h)) {
		void* material = reinterpret_cast<GetFn>(system[89])(materialSystem, h);
		if (material == nullptr)
			continue;
		auto** vtable = *static_cast<void***>(material);
		const char* textureGroup = reinterpret_cast<NameFn>(vtable[1])(material);
		if (textureGroup == nullptr || std::strncmp(textureGroup, group, groupLength) != 0)
			continue;
		reinterpret_cast<void(__thiscall*)(void*, float)>(vtable[27])(material, static_cast<float>(a));
		reinterpret_cast<void(__thiscall*)(void*, float, float, float)>(vtable[28])(
			material, static_cast<float>(r), static_cast<float>(g), static_cast<float>(b));
		++count;
	}
	using PushNumberFn = void(__cdecl*)(void*, double);
	reinterpret_cast<PushNumberFn>(0x4343525Fu)(luaState, count);
	return 1;
}
