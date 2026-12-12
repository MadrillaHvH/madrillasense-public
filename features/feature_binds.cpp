#include "feature_binds.hpp"
#include "game_window.hpp"
#include "menu_anim.hpp"
#include "ui_tabs.hpp"

std::wstring FeatureBinds::Name(void* object) {
	wchar_t buffer[NAME_BUFFER_SIZE / sizeof(wchar_t)]{};
	reinterpret_cast<NameToWideFn>(NAME_TO_WIDE_ADDRESS)(
		static_cast<std::uint8_t*>(object) + OBJECT_NAME, reinterpret_cast<char*>(buffer), 64);
	buffer[std::size(buffer) - 1] = L'\0';
	return buffer;
}

std::wstring FeatureBinds::Prefix(void* tab, void* child) {
	return Name(tab) + L'/' + Name(child) + L'/';
}

void* FeatureBinds::CurrentTab(void* menu) noexcept {
	void* found = nullptr;
	const int current = At<int>(menu, MENU_CURRENT_TAB);
	Each(menu, MENU_TABS_BEGIN, MENU_TABS_END, [&](void* tab) {
		if (At<int>(tab, OBJECT_INDEX) == current) {
			found = tab;
		}
	});
	return found;
}

int FeatureBinds::LabelRight(void* menu, void* child, void* element) noexcept {
	const Vec2_t m = At<Vec2_t>(menu, MENU_POS), c = At<Vec2_t>(child, OBJECT_POS), e = At<Vec2_t>(element, OBJECT_POS);
	int right = m.x + c.x + At<Vec2_t>(child, OBJECT_SIZE).x - 2 * At<int>(child, CHILD_PADDING_X);
	Each(child, CHILD_ELEMENTS_BEGIN, CHILD_ELEMENTS_END, [&](void* other) {
		if (other == element || !At<std::uint8_t>(other, OBJECT_VISIBLE))
			return;
		const Vec2_t o = At<Vec2_t>(other, OBJECT_POS);
		if (o.x <= e.x + ROW_NEIGHBOUR_MIN_DX || std::abs(o.y - e.y) > ROW_NEIGHBOUR_DY)
			return;
		const int left = At<std::uint8_t>(other, OBJECT_TYPE) == TYPE_HOTKEY ? o.x - HOTKEY_TEXT_RESERVE : o.x;
		right = std::min(right, m.x + c.x + left - ROW_NEIGHBOUR_GAP);
	});
	return right;
}

bool FeatureBinds::Hovered(void* menu, void* child, void* element, Vec2_t screen) noexcept {
	const Vec2_t m = At<Vec2_t>(menu, MENU_POS), c = At<Vec2_t>(child, OBJECT_POS);
	const Vec2_t local{ screen.x - m.x - c.x, screen.y - m.y - c.y + Scroll(child) };
	return (*reinterpret_cast<IsHoveredFn**>(element))[1](element, &local);
}

void FeatureBinds::SetValue(void* element, int value) noexcept {
	int* slot = At<int*>(element, ELEMENT_VALUE);
	if (slot == nullptr || *slot == value)
		return;
	*slot = value;
	(*reinterpret_cast<OnValueSetFn**>(element))[7](element);
}

std::wstring FeatureBinds::Utf8ToWide(const std::string& text) {
	const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
	std::wstring out(n > 0 ? n : 0, L'\0');
	if (n > 0) {
		MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), n);
	}
	return out;
}

std::string FeatureBinds::WideToUtf8(const std::wstring& text) {
	const int n = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
	std::string out(n > 0 ? n : 0, '\0');
	if (n > 0) {
		WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), n, nullptr, nullptr);
	}
	return out;
}

std::wstring FeatureBinds::DataFile(const wchar_t* name) {
	wchar_t appdata[MAX_PATH]{};
	if (!GetEnvironmentVariableW(_(L"APPDATA"), appdata, MAX_PATH))
		return name;
	const std::wstring dir = std::wstring(appdata) + _(L"\\madrillasense\\");
	CreateDirectoryW(dir.c_str(), nullptr);
	return dir + name;
}

std::wstring FeatureBinds::BindsFile() {
	return DataFile(_(L"binds.json"));
}

void FeatureBinds::Save() {
	nlohmann::json out = nlohmann::json::object();
	for (const auto& [path, bind] : binds) {
		nlohmann::json& entry = out[WideToUtf8(path)];
		entry[_("key")] = bind.key;
		entry[_("mode")] = static_cast<int>(bind.mode);
		entry[_("value")] = bind.value;
		entry[_("show")] = bind.show;
	}
	std::ofstream(BindsFile()) << out.dump(2);
}

void FeatureBinds::Load() {
	std::ifstream file(BindsFile());
	const nlohmann::json in = nlohmann::json::parse(file, nullptr, false);
	if (!in.is_object())
		return;
	for (const auto& [path, bind] : in.items()) {
		Bind_t& out = binds[Utf8ToWide(path)];
		out.key = bind.value(_("key"), 0);
		out.mode = static_cast<MODE>(std::clamp(bind.value(_("mode"), 1), 0, 3));
		out.value = bind.value(_("value"), 0);
		out.show = bind.value(_("show"), true);
	}
}

std::wstring FeatureBinds::KeyName(int key) {
	if (key <= 0 || key == VK_ESCAPE || key > 0xFF)
		return _(L"-");
	const std::uint32_t packed = reinterpret_cast<const std::uint32_t*>(KEY_NAMES_ADDRESS)[key];
	std::wstring out;
	for (int shift = 24; shift >= 0; shift -= 8) {
		if (const auto ch = static_cast<wchar_t>((packed >> shift) & 0xFF)) {
			out.push_back(ch);
		}
	}
	return out.empty() ? _(L"-") : out;
}

void* FeatureBinds::FindElement(void* menu, const std::wstring& path) {
	void* found = nullptr;
	EachElement(menu, [&](const Item_t& item) {
		if (!found && item.path == path) {
			found = item.element;
		}
	});
	return found;
}

void FeatureBinds::Drive(void* element, Bind_t& bind, bool on) noexcept {
	if (Type(element) == TYPE_CHECKBOX) {
		SetChecked(element, on);
	} else if (on && !bind.on) {
		bind.base = ValueOf(element);
		SetValue(element, bind.value);
	} else if (!on && bind.on) {
		SetValue(element, bind.base);
	}
	bind.on = on;
}

void FeatureBinds::OnKey(int key, bool down) {
	if (key == 0)
		return;
	auto it = std::find(held.begin(), held.end(), key);
	if (down == (it != held.end()))
		return;
	if (down) {
		held.push_back(key);
	} else {
		held.erase(it);
	}
	void* menu = Menu();
	if (menu == nullptr)
		return;
	for (auto& [path, bind] : binds) {
		if (bind.key != key || bind.mode == ALWAYS_ON)
			continue;
		void* element = FindElement(menu, path);
		if (element == nullptr)
			continue;
		if (bind.mode == TOGGLE) {
			if (down) {
				Drive(element, bind, !IsOn(element, bind));
			}
		} else {
			Drive(element, bind, (bind.mode == ON_HOTKEY) == down);
		}
	}
}

void FeatureBinds::ApplyIdleAll(void* menu) {
	idleApplied = true;
	for (auto& [path, bind] : binds) {
		if (void* element = FindElement(menu, path)) {
			ApplyIdle(element, bind);
		}
	}
}

FeatureBinds::Bind_t& FeatureBinds::BindFor(const std::wstring& path, void* element) {
	auto [it, created] = binds.try_emplace(path);
	if (created && Type(element) != TYPE_CHECKBOX) {
		it->second.value = ValueOf(element);
	}
	return it->second;
}

void FeatureBinds::OpenPopup(void* element, const std::wstring& path, Vec2_t labelLeftTop) noexcept {
	popupElement = element;
	popupPath = path;
	popupPos = { labelLeftTop.x - PopupWidth() - POPUP_LABEL_GAP, labelLeftTop.y };
	StopListening();
}

std::wstring FeatureBinds::ValueText(void* element, int value) {
	switch (Type(element)) {
	case TYPE_SLIDER:
		return std::to_wstring(value);
	case TYPE_COMBOBOX: {
		auto* item = At<std::uint8_t*>(element, COMBOBOX_ITEMS_BEGIN);
		auto* last = At<std::uint8_t*>(element, COMBOBOX_ITEMS_BEGIN + 4);
		for (; item && item < last && last - item <= 64 * COMBOBOX_ITEM_SIZE; item += COMBOBOX_ITEM_SIZE) {
			if (At<int>(item, 0x10) != value)
				continue;
			const auto* begin = At<const wchar_t*>(item, 0);
			const auto* end = At<const wchar_t*>(item, 4);
			if (begin == nullptr || end <= begin || end - begin > 64)
				break;
			std::wstring name(begin, end);
			name.erase(std::find(name.begin(), name.end(), L'\0'), name.end());
			if (!name.empty())
				return name;
			break;
		}
		return _(L"#") + std::to_wstring(value + 1);
	}
	case TYPE_MULTISELECT:
		return std::to_wstring(std::popcount(static_cast<unsigned>(value))) + _(L" on");
	}
	return {};
}

void FeatureBinds::ClickPopup(int row) {
	Bind_t& bind = BindFor(popupPath, popupElement);
	if (row == ShowRow()) {
		bind.show = !bind.show;
		Save();
		return;
	}
	if (row == VALUE_ROW) {
		bind.value = ValueOf(popupElement);
		if (!bind.on) {
			bind.base = bind.value;
		}
	} else {
		bind.mode = static_cast<MODE>(row);
		ApplyIdle(popupElement, bind);
	}
	Save();
	ClosePopup();
}

void FeatureBinds::SetListenKey(int key) {
	Bind_t& bind = BindFor(listenPath, listenElement);
	if (bind.on && bind.mode != ALWAYS_ON) {
		Drive(listenElement, bind, false);
	}
	bind.key = key == VK_ESCAPE ? 0 : key;
	ApplyIdle(listenElement, bind);
	Save();
	StopListening();
}

void FeatureBinds::UpdateResults(void* menu) {
	results.clear();
	resultHover = 0;
	if (query.empty() || menu == nullptr)
		return;
	const std::wstring needle = Lower(query);
	EachElement(menu, [&](const Item_t& item) {
		const auto type = At<std::uint8_t>(item.element, OBJECT_TYPE);
		const bool feature = type == TYPE_CHECKBOX || type == TYPE_COMBOBOX || type == TYPE_SLIDER || type == TYPE_MULTISELECT ||
			type == TYPE_LISTBOX || type == TYPE_BUTTON || type == TYPE_TEXTBOX;
		if (feature && results.size() < MAX_RESULTS && Lower(item.label).find(needle) != std::wstring::npos) {
			results.push_back(item);
		}
	});
}

void FeatureBinds::Pick(void* menu, int i) {
	if (i < 0 || i >= static_cast<int>(results.size()))
		return;
	const Item_t& item = results[i];
	reinterpret_cast<TabSwitchFn>(TAB_SWITCH_ADDRESS)(menu, static_cast<unsigned>(At<int>(item.tab, OBJECT_INDEX)));
	if (At<bool>(item.child, CHILD_SCROLLABLE)) {
		const int view = At<Vec2_t>(item.child, OBJECT_SIZE).y;
		int bottom = 0;
		Each(item.child, CHILD_ELEMENTS_BEGIN, CHILD_ELEMENTS_END, [&](void* e) {
			if (Visible(e)) {
				bottom = std::max(bottom, At<Vec2_t>(e, OBJECT_POS).y + At<Vec2_t>(e, OBJECT_SIZE).y);
			}
		});
		const int target = At<Vec2_t>(item.element, OBJECT_POS).y - (view - LABEL_ROW_HEIGHT) / 2;
		At<int>(item.child, CHILD_SCROLL) = std::clamp(target, 0, std::max(0, bottom + 10 - view));
	}
	flashElement = item.element;
	flashChild = item.child;
	flashTab = item.tab;
	flashUntil = std::chrono::steady_clock::now() + FLASH_TIME;
	searchFocus = false;
	query.clear();
	results.clear();
}

int FeatureBinds::MouseKey(UINT msg, WPARAM w) noexcept {
	switch (msg) {
	case WM_LBUTTONDOWN:
	case WM_LBUTTONUP:
		return VK_LBUTTON;
	case WM_RBUTTONDOWN:
	case WM_RBUTTONUP:
		return VK_RBUTTON;
	case WM_MBUTTONDOWN:
	case WM_MBUTTONUP:
		return VK_MBUTTON;
	case WM_XBUTTONDOWN:
	case WM_XBUTTONUP:
		return HIWORD(w) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2;
	}
	return 0;
}

FeatureBinds::Item_t FeatureBinds::HoveredBindable(void* menu) {
	Item_t hit{};
	void* tab = CurrentTab(menu);
	if (tab == nullptr)
		return hit;
	Each(tab, TAB_CHILDS_BEGIN, TAB_CHILDS_END, [&](void* child) {
		if (hit.element || !Visible(child))
			return;
		const Vec2_t c = At<Vec2_t>(menu, MENU_POS), p = At<Vec2_t>(child, OBJECT_POS), s = At<Vec2_t>(child, OBJECT_SIZE);
		if (!Rect4_t{ c.x + p.x, c.y + p.y, s.x, s.y }.Contains(cursor))
			return;
		EachInChild(tab, child, Prefix(tab, child), [&](const Item_t& item) {
			if (!hit.element && Visible(item.element) && Bindable(item.element) && Hovered(menu, child, item.element, cursor)) {
				hit = item;
			}
		});
	});
	return hit;
}

bool FeatureBinds::Handle(UINT msg, WPARAM w, LPARAM l) {
	const bool keyDown = msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN;
	const bool keyUp = msg == WM_KEYUP || msg == WM_SYSKEYUP;
	const int mouse = MouseKey(msg, w);
	const bool mouseDown = mouse && (msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN || msg == WM_MBUTTONDOWN || msg == WM_XBUTTONDOWN);
	const bool mouseUp = mouse && !mouseDown;
	const int key = mouse ? mouse : static_cast<int>(w);

	if (msg == WM_MOUSEMOVE || mouse) {
		cursor = { static_cast<short>(LOWORD(l)), static_cast<short>(HIWORD(l)) };
	}
	if (msg == WM_KILLFOCUS || (msg == WM_ACTIVATEAPP && !w)) {
		ReleaseAll();
		searchFocus = false;
		ClosePopup();
		StopListening();
		return false;
	}

	void* menu = Menu();
	const bool open = MenuOpen(menu);
	if (!open) {
		ClosePopup();
		StopListening();
		searchFocus = false;
		keyLabels.clear();
	}
	if (menu != nullptr && !idleApplied) {
		ApplyIdleAll(menu);
	}

	if ((keyUp || mouseUp) && key == swallowUp) {
		swallowUp = 0;
		return true;
	}

	if (open && listenElement != nullptr) {
		if (keyDown || mouseDown) {
			if (mouseDown) {
				swallowUp = key;
			}
			SetListenKey(key);
			return true;
		}
		if (keyUp || msg == WM_CHAR)
			return true;
	}

	if (open && popupElement != nullptr) {
		if (msg == WM_MOUSEMOVE)
			return false;
		if (mouseDown) {
			const int row = PopupRow(cursor);
			if (row >= 0) {
				if (mouse == VK_LBUTTON) {
					ClickPopup(row);
				}
				swallowUp = key;
				return true;
			}
			ClosePopup();
		} else if (keyDown && w == VK_ESCAPE) {
			ClosePopup();
			return true;
		}
	}

	if (open && searchFocus) {
		if (msg == WM_CHAR) {
			if (w >= 0x20 && w != 0x7F && query.size() < 48) {
				query.push_back(static_cast<wchar_t>(w));
				UpdateResults(menu);
			}
			return true;
		}
		if (keyDown) {
			const int n = static_cast<int>(results.size());
			if (w == VK_ESCAPE) {
				searchFocus = false;
				query.clear();
				results.clear();
			} else if (w == VK_RETURN) {
				Pick(menu, resultHover);
			} else if (w == VK_BACK && !query.empty()) {
				query.pop_back();
				UpdateResults(menu);
			} else if (w == VK_DOWN && n) {
				resultHover = (resultHover + 1) % n;
			} else if (w == VK_UP && n) {
				resultHover = (resultHover + n - 1) % n;
			}
			return true;
		}
		if (keyUp)
			return true;
		if (msg == WM_MOUSEMOVE) {
			for (int i = 0; i < static_cast<int>(results.size()); ++i) {
				if (ResultRect(menu, i).Contains(cursor)) {
					resultHover = i;
				}
			}
			return false;
		}
		if (mouseDown) {
			for (int i = 0; i < static_cast<int>(results.size()); ++i) {
				if (ResultRect(menu, i).Contains(cursor)) {
					Pick(menu, i);
					swallowUp = key;
					return true;
				}
			}
			if (SearchRect(menu).Contains(cursor)) {
				swallowUp = key;
				return true;
			}
			searchFocus = false;
		}
	}

	if (open && mouse == VK_LBUTTON && mouseDown && SearchRect(menu).Contains(cursor)) {
		searchFocus = true;
		ClosePopup();
		swallowUp = key;
		return true;
	}
	if (open && keyDown && w == 'F' && (GetKeyState(VK_CONTROL) & 0x8000)) {
		searchFocus = true;
		ClosePopup();
		return true;
	}

	if (open && (msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN)) {
		if (const KeyLabel_t* label = LabelAt(cursor)) {
			if (msg == WM_LBUTTONDOWN) {
				ClosePopup();
				listenElement = label->element;
				listenPath = label->path;
			} else {
				OpenPopup(label->element, label->path, { label->rect.x, label->rect.y });
			}
			swallowUp = key;
			return true;
		}
	}

	if (open && msg == WM_RBUTTONDOWN) {
		const Item_t hit = HoveredBindable(menu);
		if (hit.element != nullptr) {
			const Rect4_t row = RowRect(menu, hit.child, hit.element);
			OpenPopup(hit.element, hit.path, { LabelRight(menu, hit.child, hit.element) - EMPTY_LABEL_WIDTH, row.y });
			swallowUp = VK_RBUTTON;
			return true;
		}
	}

	if (keyDown && !(l & (1 << 30))) {
		OnKey(key, true);
	} else if (mouseDown) {
		OnKey(key, true);
	} else if (keyUp || mouseUp) {
		OnKey(key, false);
	}
	return false;
}

int FeatureBinds::RecordFault(EXCEPTION_POINTERS* info, const char* where) noexcept {
	fault = *info->ExceptionRecord;
	faultContext = *info->ContextRecord;
	faultWhere = where;
	return EXCEPTION_EXECUTE_HANDLER;
}

std::string FeatureBinds::Located(std::uintptr_t address) {
	char text[160];
	HMODULE module = nullptr;
	wchar_t path[MAX_PATH]{};
	if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			reinterpret_cast<LPCWSTR>(address), &module) &&
		GetModuleFileNameW(module, path, MAX_PATH)) {
		const std::wstring file = path;
		std::snprintf(text, sizeof(text), _("0x%08X (%s+0x%X)"), static_cast<unsigned>(address),
			WideToUtf8(file.substr(file.find_last_of(_(L"\\/")) + 1)).c_str(),
			static_cast<unsigned>(address - reinterpret_cast<std::uintptr_t>(module)));
	} else {
		std::snprintf(text, sizeof(text), _("0x%08X (no module)"), static_cast<unsigned>(address));
	}
	return text;
}

void FeatureBinds::ReportFault() {
	disabled = true;
	std::ofstream out(DataFile(_(L"feature_binds_fault.txt")), std::ios::app);
	out << _("fault in ") << faultWhere << _(": code 0x") << std::hex << fault.ExceptionCode << _(" at ")
		<< Located(reinterpret_cast<std::uintptr_t>(fault.ExceptionAddress));
	if (fault.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && fault.NumberParameters >= 2) {
		out << (fault.ExceptionInformation[0] ? _(" writing ") : _(" reading ")) << _("0x") << fault.ExceptionInformation[1];
	}
	out << _("\n  eip ") << Located(faultContext.Eip) << _("\n  eax ") << faultContext.Eax << _(" ecx ") << faultContext.Ecx << _(" edx ")
		<< faultContext.Edx << _(" esi ") << faultContext.Esi << _(" edi ") << faultContext.Edi << _("\n  stack:");
	const auto* stack = reinterpret_cast<const std::uintptr_t*>(faultContext.Esp);
	for (int i = 0, found = 0; i < 256 && found < 12; ++i) {
		std::uintptr_t value = 0;
		if (!ReadProcessMemory(GetCurrentProcess(), stack + i, &value, sizeof(value), nullptr))
			break;
		HMODULE module = nullptr;
		if (value > 0x10000 &&
			GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
				reinterpret_cast<LPCWSTR>(value), &module) &&
			module == GetModuleHandleW(_(L"skeet.dll"))) {
			out << _("\n    ") << Located(value);
			++found;
		} else if (value >= 0x43310000u && value < 0x4360C000u) {
			out << _("\n    skeet.bin 0x") << value;
			++found;
		}
	}
	out << _("\n\n");
}

bool FeatureBinds::GuardedHandle(UINT msg, WPARAM w, LPARAM l) noexcept {
	__try {
		return Handle(msg, w, l);
	} __except (RecordFault(GetExceptionInformation(), _("input"))) {
		return false;
	}
}

LRESULT CALLBACK FeatureBinds::WndProc(HWND hwnd, UINT msg, WPARAM w, LPARAM l) {
	{
		std::lock_guard guard(lock);
		if (!disabled) {
			const bool eaten = GuardedHandle(msg, w, l);
			if (faultWhere != nullptr && !disabled) {
				ReportFault();
			}
			if (eaten)
				return 0;
		}
	}
	return CallWindowProcW(originalProc, hwnd, msg, w, l);
}

void FeatureBinds::Label(IRenderer* r, int x, const Rect4_t& row, const std::wstring& text, std::uint32_t color, int flags) noexcept {
	int size[2]{};
	r->MeasureText(size, text.c_str(), text.size(), flags);
	r->Text(flags, x, row.y + (row.h - size[1]) / 2, static_cast<int>(color), 0, text.c_str(), text.size());
}

int FeatureBinds::TextWidth(IRenderer* r, const std::wstring& text, int flags) noexcept {
	int size[2]{};
	r->MeasureText(size, text.c_str(), text.size(), flags);
	return size[0];
}

int FeatureBinds::KeyTextWidth(IRenderer* r, const std::wstring& text) noexcept {
	int size[2]{};
	r->MeasureText(size, text.c_str(), text.size(), KEY_FONT_FLAGS);
	return size[0];
}

FeatureBinds::Slide_t FeatureBinds::SlideOf(void* tab) noexcept {
	Slide_t slide;
	slide.active = MenuAnim::TabSlide(tab, slide.dy, slide.alpha, slide.clip);
	return slide;
}

std::vector<std::wstring> FeatureBinds::WrapTooltip(IRenderer* r, const std::wstring& text) {
	std::vector<std::wstring> lines;
	std::wstring line, word;
	const auto flush = [&] {
		if (word.empty())
			return;
		const std::wstring candidate = line.empty() ? word : line + L' ' + word;
		if (!line.empty() && TextWidth(r, candidate) > TOOLTIP_MAX_TEXT_WIDTH) {
			lines.push_back(line);
			line = word;
		} else {
			line = candidate;
		}
		word.clear();
	};
	for (const wchar_t c : text) {
		if (c == L'\n') {
			flush();
			lines.push_back(line);
			line.clear();
		} else if (c == L' ') {
			flush();
		} else {
			word += c;
		}
	}
	flush();
	if (!line.empty()) {
		lines.push_back(line);
	}
	return lines;
}

void FeatureBinds::DrawTooltip(void* menu, IRenderer* r) {
	const auto now = std::chrono::steady_clock::now();
	const float dt = tipLastFrame.time_since_epoch().count() ? std::chrono::duration<float>(now - tipLastFrame).count() : 0.f;
	tipLastFrame = now;

	Item_t hit{};
	const std::wstring* text = nullptr;
	void* tab = CurrentTab(menu);
	if (tab != nullptr && popupElement == nullptr && listenElement == nullptr && !(searchFocus && !results.empty()) &&
		!SlideOf(tab).active) {
		Each(tab, TAB_CHILDS_BEGIN, TAB_CHILDS_END, [&](void* child) {
			if (hit.element || !Visible(child))
				return;
			const Vec2_t c = At<Vec2_t>(menu, MENU_POS), p = At<Vec2_t>(child, OBJECT_POS), s = At<Vec2_t>(child, OBJECT_SIZE);
			if (!Rect4_t{ c.x + p.x, c.y + p.y, s.x, s.y }.Contains(cursor))
				return;
			EachInChild(tab, child, Prefix(tab, child), [&](const Item_t& item) {
				if (hit.element || !Visible(item.element) || !Hovered(menu, child, item.element, cursor))
					return;
				if (const std::wstring* t = TooltipFor(item)) {
					hit = item;
					text = t;
				}
			});
		});
	}

	if (hit.element != tipElement || (text ? *text : std::wstring{}) != tipText) {
		tipElement = hit.element;
		tipText = text ? *text : std::wstring{};
		tipLines = text ? WrapTooltip(r, *text) : std::vector<std::wstring>{};
		tipStart = now;
		tipAnim = 0.f;
	}
	if ((GetAsyncKeyState(VK_LBUTTON) | GetAsyncKeyState(VK_RBUTTON)) & 0x8000) {
		tipStart = now;
		tipAnim = 0.f;
	}
	const bool visible = tipElement != nullptr && ((GetAsyncKeyState(VK_SHIFT) & 0x8000) || now - tipStart >= TOOLTIP_DELAY);
	const float step = dt / TOOLTIP_FADE_SECONDS;
	tipAnim = std::clamp(tipAnim + (visible ? step : -step), 0.f, 1.f);
	if (tipLines.empty() || tipAnim <= 0.f)
		return;

	int textWidth = 0;
	for (const auto& line : tipLines) {
		textWidth = std::max(textWidth, TextWidth(r, line));
	}
	const int w = textWidth + 2 * TOOLTIP_PADDING;
	const int h = static_cast<int>(tipLines.size()) * TOOLTIP_LINE_HEIGHT + 2 * TOOLTIP_PADDING - 2;
	RECT screen{ 0, 0, 1920, 1080 };
	if (window != nullptr) {
		GetClientRect(window, &screen);
	}
	int x = cursor.x + TOOLTIP_CURSOR_OFFSET, y = cursor.y + TOOLTIP_CURSOR_OFFSET;
	if (x + w > screen.right) {
		x = cursor.x - w - 4;
	}
	if (y + h > screen.bottom) {
		y = cursor.y - h - 4;
	}
	const float reveal = tipAnim * tipAnim * (3.f - 2.f * tipAnim);
	x = std::max(x, 0);
	y = std::max(y, 0) + static_cast<int>(TOOLTIP_SLIDE * (1.f - reveal) + 0.5f);

	r->Rect(x - 1, y - 1, w + 2, h + 2, static_cast<int>(Faded(COL_BORDER, reveal)));
	r->Rect(x, y, w, h, static_cast<int>(Faded(COL_BACK, reveal)));
	for (std::size_t i = 0; i < tipLines.size(); ++i) {
		Label(r, x + TOOLTIP_PADDING, { x, y + TOOLTIP_PADDING - 1 + static_cast<int>(i) * TOOLTIP_LINE_HEIGHT, w, TOOLTIP_LINE_HEIGHT },
			tipLines[i], Faded(COL_TEXT, reveal));
	}
}

void FeatureBinds::Overlay(void* menu, void* rendererPtr) {
	auto* r = static_cast<IRenderer*>(rendererPtr);
	std::lock_guard guard(lock);
	if (window == nullptr) {
		window = GameWindow::FindCurrentGameWindow();
		if (window != nullptr) {
			originalProc = reinterpret_cast<WNDPROC>(SetWindowLongW(window, GWL_WNDPROC, reinterpret_cast<LONG>(&WndProc)));
		}
	}
	if (window != nullptr) {
		for (auto* w = *reinterpret_cast<std::uint8_t**>(0x4347691Cu); w != nullptr; w = *reinterpret_cast<std::uint8_t**>(w + 0x04)) {
			if (*reinterpret_cast<HWND*>(w + 0x08) != window) {
				*reinterpret_cast<HWND*>(w + 0x08) = window;
			}
		}
	}
	UiTabs::HideOverflowIcons();
	if (disabled || !MenuOpen(menu))
		return;
	const float oldDepth = r->Depth();
	const bool oldClipping = r->Clipping();
	r->SetClipping(false);
	r->SetDepth(OVERLAY_DEPTH);
	GuardedDraw(menu, r);
	r->SetDepth(oldDepth);
	r->SetClipping(oldClipping);
	if (faultWhere != nullptr && !disabled) {
		ReportFault();
	}
}

void FeatureBinds::GuardedDraw(void* menu, IRenderer* r) noexcept {
	__try {
		DrawOverlay(menu, r);
	} __except (RecordFault(GetExceptionInformation(), _("draw"))) {
	}
}

void FeatureBinds::DrawOverlay(void* menu, IRenderer* r) {
	const std::uint32_t accent = *reinterpret_cast<const std::uint32_t*>(ACCENT_COLOR_ADDRESS) | 0xFF000000u;

	keyLabels.clear();
	if (!binds.empty()) {
		Each(menu, MENU_TABS_BEGIN, MENU_TABS_END, [&](void* tab) {
			const Slide_t slide = SlideOf(tab);
			if (!slide.active && tab != CurrentTab(menu))
				return;
			Each(tab, TAB_CHILDS_BEGIN, TAB_CHILDS_END, [&](void* child) {
				if (!Visible(child))
					return;
				EachInChild(tab, child, Prefix(tab, child), [&](const Item_t& item) {
					void* element = item.element;
					if (!Visible(element) || !Bindable(element))
						return;
					const auto it = binds.find(item.path);
					if (it == binds.end())
						return;
					Rect4_t row = RowRect(menu, child, element);
					if (!InView(menu, child, row) || !slide.Place(row))
						return;
					const std::wstring text = _(L"[") + KeyName(it->second.key) + _(L"]");
					const int right = LabelRight(menu, child, element);
					const Rect4_t hit = KeyHitRect(right, row.y, KeyTextWidth(r, text));
					const bool setting = element == listenElement;
					const std::uint32_t color = setting         ? KEY_COL_SETTING
						: hit.Contains(cursor) && !slide.active ? KEY_COL_HOVER
																: KEY_COL_NORMAL;
					DrawKeyText(r, right, row.y, text, Faded(color, slide.alpha));
					if (!slide.active) {
						keyLabels.push_back({ element, item.path, hit });
					}
				});
			});
		});
	}

	if (flashElement != nullptr) {
		const Slide_t slide = SlideOf(flashTab);
		const auto now = std::chrono::steady_clock::now();
		if (slide.active) {
			flashUntil = now + FLASH_TIME;
		}
		const auto left = flashUntil - now;
		if (left.count() > 0) {
			float t = std::chrono::duration<float>(left).count() / std::chrono::duration<float>(FLASH_TIME).count();
			t *= t;
			const auto tint = [&](float alpha) {
				return static_cast<int>(Faded(accent, alpha / 255.f * t * slide.alpha));
			};
			Rect4_t row = RowRect(menu, flashChild, flashElement);
			if (InView(menu, flashChild, row) && slide.Place(row)) {
				r->Rect(row.x - FLASH_BAR_GAP, row.y, FLASH_BAR_WIDTH, row.h, tint(255.f));
				r->Rect(
					row.x - FLASH_BAR_GAP + FLASH_BAR_WIDTH, row.y, row.w + FLASH_BAR_GAP - FLASH_BAR_WIDTH, row.h, tint(FLASH_WASH_ALPHA));
			}
		} else {
			flashElement = nullptr;
		}
	}

	const Rect4_t box = SearchRect(menu);
	Box(r, box, COL_BACK);
	if (searchFocus) {
		r->Rect(box.x, box.y + box.h - 1, box.w, 1, static_cast<int>(accent));
	}
	if (query.empty()) {
		Label(r, box.x + TEXT_PAD, box, searchFocus ? _(L"Type to search...") : _(L"Search (Ctrl+F)"), COL_DIM);
	} else {
		Label(r, box.x + TEXT_PAD, box, query + (searchFocus ? _(L"_") : _(L"")), COL_TEXT);
	}
	if (searchFocus && !results.empty()) {
		std::vector<std::wstring> where(results.size());
		int width = box.w;
		for (std::size_t i = 0; i < results.size(); ++i) {
			const std::wstring& path = results[i].path;
			where[i] = path.substr(0, path.find_last_of(L'/'));
			std::replace(where[i].begin(), where[i].end(), L'/', static_cast<wchar_t>(0x203A));
			width = std::max(width, 2 * TEXT_PAD + COLUMN_GAP + TextWidth(r, results[i].label, FONT_BOLD) + TextWidth(r, where[i]));
		}
		resultsLeft = box.x + box.w - width;
		resultsWidth = width;
		Box(r, { resultsLeft, box.y + box.h, width, static_cast<int>(results.size()) * ITEM_HEIGHT }, COL_BACK);
		for (int i = 0; i < static_cast<int>(results.size()); ++i) {
			const Rect4_t row = ResultRect(menu, i);
			const bool hovered = i == resultHover;
			if (hovered) {
				r->Rect(row.x + 1, row.y + 1, row.w - 2, row.h - 2, static_cast<int>(COL_HOVER));
			}
			Label(r, row.x + TEXT_PAD, row, results[i].label, hovered ? accent : COL_TEXT, hovered ? FONT_BOLD : FONT_NORMAL);
			Label(r, row.x + row.w - TEXT_PAD - TextWidth(r, where[i]), row, where[i], COL_DIM);
		}
	}

	if (popupElement != nullptr) {
		const auto it = binds.find(popupPath);
		const Bind_t bind = it != binds.end() ? it->second : Bind_t{};
		const Rect4_t popup = PopupRect();
		Box(r, popup, COL_BACK);
		const int hover = PopupRow(cursor);
		for (int rowIndex = 0; rowIndex < PopupRows(); ++rowIndex) {
			const Rect4_t row{ popup.x, popup.y + rowIndex * ITEM_HEIGHT, popup.w, ITEM_HEIGHT };
			const int font = rowIndex == hover ? FONT_BOLD : FONT_NORMAL;
			if (rowIndex == hover) {
				r->Rect(row.x + 1, row.y + 1, row.w - 2, row.h - 2, static_cast<int>(COL_HOVER));
			}
			if (rowIndex == ShowRow()) {
				Label(r, row.x + TEXT_PAD, row, _(L"Show in keybinds"), bind.show ? accent : COL_TEXT, font);
			} else if (rowIndex == VALUE_ROW) {
				const int current = ValueOf(popupElement);
				Label(r, row.x + TEXT_PAD, row, _(L"Use current: ") + ValueText(popupElement, current),
					it != binds.end() && bind.value == current ? accent : COL_TEXT, font);
			} else {
				Label(r, row.x + TEXT_PAD, row, MODE_NAMES[rowIndex], it != binds.end() && bind.mode == rowIndex ? accent : COL_TEXT, font);
			}
		}
	}

	DrawTooltip(menu, r);
}

int __cdecl FeatureBinds::NativeSetTooltip(void* luaState) noexcept {
	using TypeFn = int(__cdecl*)(void*, int);
	using ToLStringFn = const char*(__cdecl*)(void*, int, std::size_t*);
	const auto type = reinterpret_cast<TypeFn>(0x4343654Au);
	const auto toString = reinterpret_cast<ToLStringFn>(0x43435597u);
	constexpr int LUA_TYPE_STRING = 4;
	if (type(luaState, 1) != LUA_TYPE_STRING)
		return 0;
	const std::wstring path = Utf8ToWide(toString(luaState, 1, nullptr));
	const char* text = type(luaState, 2) == LUA_TYPE_STRING ? toString(luaState, 2, nullptr) : nullptr;
	std::lock_guard guard(lock);
	if (text == nullptr || *text == '\0') {
		tooltips.erase(path);
	} else {
		tooltips[path] = Utf8ToWide(text);
	}
	return 0;
}

int __cdecl FeatureBinds::NativeBinds(void* luaState) noexcept {
	std::string out;
	{
		std::lock_guard guard(lock);
		if (void* menu = Menu()) {
			for (auto& [path, bind] : binds) {
				if (bind.key == 0 || bind.mode == ALWAYS_ON || !bind.show)
					continue;
				void* element = FindElement(menu, path);
				if (!element || !IsOn(element, bind))
					continue;
				std::wstring name = path.substr(path.find_last_of(L'/') + 1);
				name = name.substr(0, name.find(L'#'));
				while (!name.empty() && name.back() == L' ') {
					name.pop_back();
				}
				out += WideToUtf8(name) + _("|") + std::to_string(static_cast<int>(bind.mode)) + _(";");
			}
		}
	}
	reinterpret_cast<void(__cdecl*)(void*, const char*)>(0x434370E4u)(luaState, out.c_str());
	return 1;
}

bool FeatureBinds::Install() noexcept {
	std::lock_guard guard(lock);
	Load();
	for (const auto& tip : BUILTIN_TOOLTIPS) {
		tooltips.emplace(tip.path, tip.text);
	}
	MenuAnim::SetOverlay(&Overlay);
	return true;
}
