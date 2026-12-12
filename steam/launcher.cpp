#include "launcher.hpp"

std::wstring Launcher::BuildDate() {
	FILETIME local{};
	SYSTEMTIME time{};
	WIN32_FILE_ATTRIBUTE_DATA data{};
	if (!GetFileAttributesExW(Injector::DllBesideLauncher().c_str(), GetFileExInfoStandard, &data) ||
		!FileTimeToLocalFileTime(&data.ftLastWriteTime, &local) || !FileTimeToSystemTime(&local, &time))
		return _(L"Built-in");
	wchar_t date[32]{};
	GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &time, _(L"d MMM yyyy"), date, static_cast<int>(std::size(date)), nullptr);
	return date;
}

HBRUSH Launcher::MakePattern() {
	constexpr int ROWS[PATTERN_SIZE][PATTERN_SIZE] = { { 1, 1, 0, 1 }, { 0, 1, 0, 1 }, { 0, 1, 1, 1 }, { 0, 1, 0, 1 } };
	const HDC screen = GetDC(nullptr);
	const HDC dc = CreateCompatibleDC(screen);
	const HBITMAP bitmap = CreateCompatibleBitmap(screen, PATTERN_SIZE, PATTERN_SIZE);
	const HGDIOBJ previous = SelectObject(dc, bitmap);
	for (int y = 0; y < PATTERN_SIZE; ++y) {
		for (int x = 0; x < PATTERN_SIZE; ++x) {
			SetPixelV(dc, x, y, ROWS[y][x] ? PATTERN : OUTLINE);
		}
	}
	SelectObject(dc, previous);
	const HBRUSH brush = CreatePatternBrush(bitmap);
	DeleteObject(bitmap);
	DeleteDC(dc);
	ReleaseDC(nullptr, screen);
	return brush;
}

HFONT Launcher::MakeFont(int size, int weight) {
	return CreateFontW(-Scale(size), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
		ANTIALIASED_QUALITY, DEFAULT_PITCH, _(L"Verdana"));
}

void Launcher::CreateFonts() {
	for (HFONT font : { state.font, state.bold, state.logo }) {
		if (font != nullptr) {
			DeleteObject(font);
		}
	}
	state.font = MakeFont(12, FW_NORMAL);
	state.bold = MakeFont(12, FW_BOLD);
	state.logo = MakeFont(18, FW_BOLD);
	LayoutChangelog();
}

std::wstring Launcher::StripMarkdown(const std::wstring& text) {
	const std::wstring plain = std::regex_replace(text, std::wregex(_(L"\\[([^\\]]*)\\]\\([^)]*\\)")), std::wstring(_(L"$1")));
	return std::regex_replace(plain, std::wregex(_(L"\\*\\*|`")), std::wstring());
}

void Launcher::AddBlock(const std::wstring& text, bool bold, COLORREF color, int gap) {
	if (!text.empty()) {
		state.changelog.push_back({ StripMarkdown(text), bold, color, gap });
	}
}

void Launcher::LoadChangelog() {
	const HRSRC resource = FindResourceW(nullptr, MAKEINTRESOURCEW(CHANGELOG_RESOURCE), MAKEINTRESOURCEW(10));
	const HGLOBAL data = resource ? LoadResource(nullptr, resource) : nullptr;
	if (data == nullptr)
		return;

	const auto* bytes = static_cast<const char*>(LockResource(data));
	const int size = static_cast<int>(SizeofResource(nullptr, resource));
	std::wstring text(MultiByteToWideChar(CP_UTF8, 0, bytes, size, nullptr, 0), {});
	MultiByteToWideChar(CP_UTF8, 0, bytes, size, text.data(), static_cast<int>(text.size()));

	const std::wregex entry(_(L"- \\*\\*(.+?)\\*\\*( \\[[^\\]]*\\])?[:.]? ?(.*)"));
	std::wistringstream lines(text);
	for (std::wstring line; std::getline(lines, line);) {
		if (line.ends_with(_(L"\r"))) {
			line.pop_back();
		}
		std::wsmatch match;
		if (line.starts_with(_(L"# "))) {
			state.changelogTitle = line.substr(2);
		} else if (line.starts_with(_(L"## "))) {
			AddBlock(line.substr(3), true, ACCENT, 18);
		} else if (line.starts_with(_(L"### "))) {
			AddBlock(line.substr(4), true, WARNING, 14);
		} else if (std::regex_match(line, match, entry)) {
			AddBlock(match[1].str() + match[2].str(), true, TEXT, 9);
			AddBlock(match[3].str(), false, MUTED, 2);
		} else {
			AddBlock(line, false, TEXT, 9);
		}
	}
}

void Launcher::LayoutChangelog() {
	const HDC dc = CreateCompatibleDC(nullptr);
	const int saved = SaveDC(dc);
	const RECT view = ChangelogView();
	int top = 0;
	for (Block_t& block : state.changelog) {
		SelectObject(dc, block.bold ? state.bold : state.font);
		RECT rect{ 0, 0, view.right - view.left, 0 };
		DrawTextW(dc, block.text.c_str(), -1, &rect, DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT);
		block.top = top == 0 ? 0 : top + Scale(block.gap);
		block.height = rect.bottom;
		top = block.top + block.height;
	}
	state.changelogHeight = top;
	RestoreDC(dc, saved);
	DeleteDC(dc);
	ScrollTo(state.scroll);
}

RECT Launcher::ScrollThumb() {
	const RECT track = ButtonRect(BUTTON::SCROLLBAR);
	const RECT view = ChangelogView();
	const int length = track.bottom - track.top;
	const int visible = view.bottom - view.top;
	const int range = state.changelogHeight - visible;
	if (range <= 0)
		return track;
	const int size = std::max(Scale(24), MulDiv(length, visible, state.changelogHeight));
	const int top = track.top + MulDiv(length - size, state.scroll, range);
	return { track.left, top, track.right, top + size };
}

void Launcher::ScrollTo(int position) {
	const RECT view = ChangelogView();
	state.scroll = std::clamp(position, 0, std::max(0, state.changelogHeight - static_cast<int>(view.bottom - view.top)));
}

void Launcher::ScrollToMouse(int y) {
	const RECT track = ButtonRect(BUTTON::SCROLLBAR);
	const RECT view = ChangelogView();
	const RECT thumb = ScrollThumb();
	const int size = thumb.bottom - thumb.top;
	const int travel = track.bottom - track.top - size;
	if (travel > 0) {
		ScrollTo(MulDiv(y - track.top - size / 2, state.changelogHeight - (view.bottom - view.top), travel));
	}
}

void Launcher::ShowChangelog(bool open) {
	state.changelogOpen = open;
	SetWindowPos(state.window, nullptr, 0, 0, Scale(WIDTH), Height(), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void Launcher::Key(WPARAM key) {
	if (!state.changelogOpen) {
		if (key == VK_RETURN || key == VK_SPACE) {
			Click(BUTTON::LAUNCH);
		}
		return;
	}
	const RECT view = ChangelogView();
	const int page = view.bottom - view.top;
	switch (key) {
	case VK_UP:
		ScrollTo(state.scroll - Scale(SCROLL_STEP));
		break;
	case VK_DOWN:
		ScrollTo(state.scroll + Scale(SCROLL_STEP));
		break;
	case VK_PRIOR:
		ScrollTo(state.scroll - page);
		break;
	case VK_NEXT:
		ScrollTo(state.scroll + page);
		break;
	case VK_HOME:
		ScrollTo(0);
		break;
	case VK_END:
		ScrollTo(state.changelogHeight);
		break;
	}
}

RECT Launcher::ButtonRect(BUTTON button) {
	switch (button) {
	case BUTTON::LAUNCH:
		return Box(Scale(40), Scale(190), Scale(WIDTH - 80), Scale(32));
	case BUTTON::MINIMIZE:
		return Box(Scale(WIDTH - 62), Scale(14), Scale(24), Scale(24));
	case BUTTON::CLOSE:
		return Box(Scale(WIDTH - 38), Scale(14), Scale(24), Scale(24));
	case BUTTON::HOME_TAB:
		return Box(Scale(24), Scale(52), Scale(64), Scale(24));
	case BUTTON::CHANGELOG_TAB:
		return Box(Scale(96), Scale(52), Scale(96), Scale(24));
	case BUTTON::SCROLLBAR:
		return Box(Scale(WIDTH - 42), Scale(106), Scale(10), Scale(CHANGELOG_HEIGHT - 140));
	default:
		return {};
	}
}

Launcher::BUTTON Launcher::ButtonAt(POINT point) {
	const BUTTON content = state.changelogOpen ? BUTTON::SCROLLBAR : BUTTON::LAUNCH;
	for (const BUTTON button : { content, BUTTON::MINIMIZE, BUTTON::CLOSE, BUTTON::HOME_TAB, BUTTON::CHANGELOG_TAB }) {
		const RECT rect = ButtonRect(button);
		if (PtInRect(&rect, point)) {
			return button;
		}
	}
	return BUTTON::NONE;
}

bool Launcher::Starting() {
	return Injector::status == Injector::STATUS::IDLE && state.startedAt != 0 && GetTickCount64() - state.startedAt < START_TIMEOUT;
}

bool Launcher::CanLaunch() {
	return Injector::status == Injector::STATUS::IDLE && !Starting();
}

void Launcher::Fill(HDC dc, const RECT& rect, COLORREF color) {
	SetDCBrushColor(dc, color);
	FillRect(dc, &rect, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

void Launcher::Gradient(HDC dc, const RECT& rect, COLORREF from, COLORREF to, ULONG mode) {
	const auto vertex = [](LONG x, LONG y, COLORREF color) {
		return TRIVERTEX{ x, y, static_cast<COLOR16>(GetRValue(color) << 8), static_cast<COLOR16>(GetGValue(color) << 8),
			static_cast<COLOR16>(GetBValue(color) << 8), 0 };
	};
	TRIVERTEX corners[] = { vertex(rect.left, rect.top, from), vertex(rect.right, rect.bottom, to) };
	GRADIENT_RECT area{ 0, 1 };
	GradientFill(dc, corners, 2, &area, 1, mode);
}

int Launcher::Text(HDC dc, const std::wstring& text, RECT rect, HFONT font, COLORREF color, UINT format) {
	SelectObject(dc, font);
	SetBkMode(dc, TRANSPARENT);
	const UINT flags = format | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS;
	RECT shadow = rect;
	OffsetRect(&shadow, 1, 1);
	SetTextColor(dc, OUTLINE);
	DrawTextW(dc, text.c_str(), -1, &shadow, flags);
	SetTextColor(dc, color);
	DrawTextW(dc, text.c_str(), -1, &rect, flags);
	SIZE size{};
	GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &size);
	return size.cx;
}

void Launcher::DrawFrame(HDC dc) {
	RECT rect = Box(0, 0, Scale(WIDTH), Height());
	for (const COLORREF color : { OUTLINE, EDGE, FRAME, FRAME, FRAME, EDGE }) {
		Fill(dc, rect, color);
		InflateRect(&rect, -1, -1);
	}
	Fill(dc, rect, OUTLINE);
	RECT inside = rect;
	inside.top += 4;
	InflateRect(&inside, -1, 0);
	inside.bottom -= 1;
	FillRect(dc, &inside, state.pattern);

	const int left = rect.left + 1;
	const int right = rect.right - 1;
	const int middle = (left + right) / 2;
	for (int row = 0; row < 2; ++row) {
		const float shade = row == 0 ? 0.f : 0.5f;
		const int y = rect.top + 1 + row;
		Gradient(
			dc, { left, y, middle, y + 1 }, Mix(BAR_LEFT, RGB(0, 0, 0), shade), Mix(BAR_MIDDLE, RGB(0, 0, 0), shade), GRADIENT_FILL_RECT_H);
		Gradient(dc, { middle, y, right, y + 1 }, Mix(BAR_MIDDLE, RGB(0, 0, 0), shade), Mix(BAR_RIGHT, RGB(0, 0, 0), shade),
			GRADIENT_FILL_RECT_H);
	}
}

void Launcher::DrawLogo(HDC dc) {
	const std::wstring first = _(L"madrilla");
	const std::wstring second = _(L"sense");
	const RECT area = Box(Scale(24), Scale(18), Scale(WIDTH - 100), Scale(30));
	const int width = Text(dc, first, area, state.logo, TEXT, DT_LEFT);
	Text(dc, second, { area.left + width, area.top, area.right, area.bottom }, state.logo, ACCENT, DT_LEFT);
	for (const BUTTON button : { BUTTON::MINIMIZE, BUTTON::CLOSE }) {
		Text(dc, button == BUTTON::CLOSE ? std::wstring(_(L"\x00D7")) : std::wstring(_(L"\x2013")), ButtonRect(button), state.bold,
			state.hovered == button ? TEXT : MUTED, DT_CENTER);
	}
}

void Launcher::DrawGroup(HDC dc, const RECT& rect, const std::wstring& title) {
	RECT inner = rect;
	for (const COLORREF color : { OUTLINE, FRAME, GROUP }) {
		Fill(dc, inner, color);
		InflateRect(&inner, -1, -1);
	}
	SelectObject(dc, state.bold);
	SIZE size{};
	GetTextExtentPoint32W(dc, title.c_str(), static_cast<int>(title.size()), &size);
	const int left = rect.left + Scale(14);
	Fill(dc, { left - Scale(4), rect.top, left + size.cx + Scale(4), rect.top + 2 }, GROUP);
	Text(dc, title, { left, rect.top - size.cy / 2 - 1, rect.right, rect.top + size.cy / 2 + 1 }, state.bold, TEXT, DT_LEFT);
}

void Launcher::DrawProgress(HDC dc, const RECT& rect) {
	Fill(dc, rect, OUTLINE);
	RECT track = rect;
	InflateRect(&track, -1, -1);
	Gradient(dc, track, RGB(52, 52, 52), RGB(68, 68, 68), GRADIENT_FILL_RECT_V);
	RECT filled = track;
	const int width = track.right - track.left;
	if (Starting() || Injector::status == Injector::STATUS::INJECTING) {
		const int length = width / 4;
		const int at = static_cast<int>(GetTickCount64() % 1400 * (width + length) / 1400) - length;
		filled.left = std::max(track.left, track.left + at);
		filled.right = std::min(track.right, track.left + at + length);
	} else {
		filled.right = track.left + static_cast<int>(width * state.progress);
	}
	if (filled.right > filled.left) {
		Gradient(dc, filled, ACCENT, ACCENT_DARK, GRADIENT_FILL_RECT_V);
	}
}

void Launcher::DrawLaunch(HDC dc) {
	RECT rect = ButtonRect(BUTTON::LAUNCH);
	const bool ready = CanLaunch();
	const bool held = ready && state.pressed == BUTTON::LAUNCH && state.hovered == BUTTON::LAUNCH;
	Fill(dc, rect, OUTLINE);
	InflateRect(&rect, -1, -1);
	Fill(dc, rect, Mix(RGB(50, 50, 50), RGB(64, 64, 64), state.hover));
	InflateRect(&rect, -1, -1);
	const COLORREF top = Mix(RGB(34, 34, 34), RGB(42, 42, 42), state.hover);
	const COLORREF bottom = Mix(RGB(27, 27, 27), RGB(34, 34, 34), state.hover);
	Gradient(dc, rect, held ? bottom : top, held ? top : bottom, GRADIENT_FILL_RECT_V);
	std::wstring label = _(L"Launch CS:GO");
	if (Starting()) {
		label = _(L"Starting CS:GO...");
	} else if (!ready) {
		label = _(L"CS:GO is open");
	}
	Text(dc, label, rect, state.bold, ready ? Mix(TEXT, RGB(255, 255, 255), state.hover) : RGB(110, 110, 110), DT_CENTER);
}

void Launcher::DrawTabs(HDC dc) {
	for (const BUTTON button : { BUTTON::HOME_TAB, BUTTON::CHANGELOG_TAB }) {
		const bool active = state.changelogOpen == (button == BUTTON::CHANGELOG_TAB);
		const RECT rect = ButtonRect(button);
		const std::wstring label = button == BUTTON::HOME_TAB ? std::wstring(_(L"Launch")) : std::wstring(_(L"Changelogs"));
		Text(dc, label, rect, state.bold, active || state.hovered == button ? TEXT : MUTED, DT_CENTER);
		if (active) {
			Fill(dc, { rect.left, rect.bottom - Scale(2), rect.right, rect.bottom }, ACCENT);
		}
	}
}

void Launcher::DrawChangelog(HDC dc) {
	const RECT group = Box(Scale(24), Scale(94), Scale(WIDTH - 48), Scale(CHANGELOG_HEIGHT - 118));
	DrawGroup(dc, group, state.changelogTitle);

	const RECT view = ChangelogView();
	const int saved = SaveDC(dc);
	IntersectClipRect(dc, view.left, view.top, view.right, view.bottom);
	SetBkMode(dc, TRANSPARENT);
	for (const Block_t& block : state.changelog) {
		const int top = view.top + block.top - state.scroll;
		if (top + block.height < view.top)
			continue;
		if (top > view.bottom)
			break;
		SelectObject(dc, block.bold ? state.bold : state.font);
		SetTextColor(dc, block.color);
		RECT rect{ view.left, top, view.right, top + block.height };
		DrawTextW(dc, block.text.c_str(), -1, &rect, DT_WORDBREAK | DT_NOPREFIX);
	}
	RestoreDC(dc, saved);

	Fill(dc, ButtonRect(BUTTON::SCROLLBAR), OUTLINE);
	RECT thumb = ScrollThumb();
	InflateRect(&thumb, -1, -1);
	Fill(dc, thumb, state.pressed == BUTTON::SCROLLBAR || state.hovered == BUTTON::SCROLLBAR ? RGB(90, 90, 90) : RGB(65, 65, 65));
}

void Launcher::Draw(HDC dc) {
	DrawFrame(dc);
	DrawLogo(dc);
	DrawTabs(dc);
	if (state.changelogOpen) {
		DrawChangelog(dc);
	} else {
		DrawHome(dc);
	}
}

void Launcher::DrawHome(HDC dc) {
	const RECT group = Box(Scale(24), Scale(94), Scale(WIDTH - 48), Scale(HEIGHT - 118));
	DrawGroup(dc, group, _(L"Counter-Strike: Global Offensive"));

	std::wstring label = _(L"Not running");
	COLORREF color = MUTED;
	const Injector::STATUS status = Injector::status;
	if (Starting()) {
		label = _(L"Waiting for CS:GO");
		color = WARNING;
	} else if (status == Injector::STATUS::INJECTING) {
		label = _(L"Injecting");
		color = WARNING;
	} else if (status == Injector::STATUS::INJECTED) {
		label = _(L"Injected");
		color = ACCENT;
	} else if (status == Injector::STATUS::FAILED) {
		label = Injector::Message();
		color = WARNING;
	}

	const RECT first = Box(Scale(40), Scale(112), Scale(WIDTH - 80), Scale(20));
	const RECT second = Box(Scale(40), Scale(134), Scale(WIDTH - 80), Scale(20));
	const int width = Text(dc, _(L"Status"), first, state.font, TEXT, DT_LEFT);
	Text(dc, label, { first.left + width + Scale(12), first.top, first.right, first.bottom }, state.font, color, DT_RIGHT);
	Text(dc, _(L"Build"), second, state.font, TEXT, DT_LEFT);
	Text(dc, state.buildDate, second, state.font, MUTED, DT_RIGHT);
	DrawProgress(dc, Box(Scale(40), Scale(166), Scale(WIDTH - 80), Scale(8)));
	DrawLaunch(dc);
}

void Launcher::Paint() {
	PAINTSTRUCT paint{};
	const HDC target = BeginPaint(state.window, &paint);
	const HDC dc = CreateCompatibleDC(target);
	const HBITMAP bitmap = CreateCompatibleBitmap(target, Scale(WIDTH), Height());
	const int saved = SaveDC(dc);
	SelectObject(dc, bitmap);
	Draw(dc);
	BitBlt(target, 0, 0, Scale(WIDTH), Height(), dc, 0, 0, SRCCOPY);
	RestoreDC(dc, saved);
	DeleteObject(bitmap);
	DeleteDC(dc);
	EndPaint(state.window, &paint);
}

void Launcher::Animate() {
	if (Injector::status != Injector::STATUS::IDLE) {
		state.startedAt = 0;
	}
	const auto approach = [](float value, bool on) {
		return std::clamp(value + (on ? FADE_SPEED : -FADE_SPEED), 0.f, 1.f);
	};
	state.hover = approach(state.hover, state.hovered == BUTTON::LAUNCH && CanLaunch());
	state.progress = approach(state.progress, Injector::status == Injector::STATUS::INJECTED);
	InvalidateRect(state.window, nullptr, FALSE);
}

void Launcher::Click(BUTTON button) {
	if (button == BUTTON::CLOSE) {
		DestroyWindow(state.window);
	} else if (button == BUTTON::MINIMIZE) {
		ShowWindow(state.window, SW_MINIMIZE);
	} else if (button == BUTTON::HOME_TAB || button == BUTTON::CHANGELOG_TAB) {
		ShowChangelog(button == BUTTON::CHANGELOG_TAB);
	} else if (button == BUTTON::LAUNCH && CanLaunch()) {
		state.startedAt = GetTickCount64();
		Injector::StartGame();
	}
}

LRESULT CALLBACK Launcher::WindowProc(HWND window, UINT message, WPARAM wide, LPARAM param) {
	const POINT point{ GET_X_LPARAM(param), GET_Y_LPARAM(param) };
	switch (message) {
	case WM_PAINT:
		Paint();
		return 0;
	case WM_ERASEBKGND:
		return 1;
	case WM_TIMER:
		if (!IsIconic(window)) {
			Animate();
		}
		return 0;
	case WM_ACTIVATE:
		state.buildDate = BuildDate();
		return 0;
	case WM_DPICHANGED: {
		const auto* area = reinterpret_cast<const RECT*>(param);
		state.dpi = HIWORD(wide);
		CreateFonts();
		SetWindowPos(window, nullptr, area->left, area->top, Scale(WIDTH), Height(), SWP_NOZORDER | SWP_NOACTIVATE);
		return 0;
	}
	case WM_MOUSEMOVE: {
		state.hovered = ButtonAt(point);
		if (state.pressed == BUTTON::SCROLLBAR) {
			ScrollToMouse(point.y);
		}
		TRACKMOUSEEVENT track{ sizeof(track), TME_LEAVE, window, 0 };
		TrackMouseEvent(&track);
		return 0;
	}
	case WM_MOUSELEAVE:
		state.hovered = BUTTON::NONE;
		return 0;
	case WM_LBUTTONDOWN:
		state.pressed = ButtonAt(point);
		if (state.pressed == BUTTON::NONE) {
			ReleaseCapture();
			SendMessageW(window, WM_NCLBUTTONDOWN, HTCAPTION, 0);
		} else {
			SetCapture(window);
		}
		if (state.pressed == BUTTON::SCROLLBAR) {
			ScrollToMouse(point.y);
		}
		return 0;
	case WM_LBUTTONUP: {
		const BUTTON pressed = state.pressed;
		state.pressed = BUTTON::NONE;
		ReleaseCapture();
		if (pressed == ButtonAt(point)) {
			Click(pressed);
		}
		return 0;
	}
	case WM_KEYDOWN:
		Key(wide);
		return 0;
	case WM_MOUSEWHEEL:
		if (state.changelogOpen) {
			ScrollTo(state.scroll - MulDiv(GET_WHEEL_DELTA_WPARAM(wide), Scale(SCROLL_STEP), WHEEL_DELTA));
		}
		return 0;
	case WM_DESTROY:
		PostQuitMessage(0);
		return 0;
	default:
		return DefWindowProcW(window, message, wide, param);
	}
}

int Launcher::Run() {
	SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	state.dpi = GetDpiForSystem();
	state.pattern = MakePattern();
	state.buildDate = BuildDate();
	LoadChangelog();
	CreateFonts();

	WNDCLASSEXW windowClass{ sizeof(windowClass) };
	windowClass.style = CS_DROPSHADOW;
	windowClass.lpfnWndProc = WindowProc;
	windowClass.hInstance = GetModuleHandleW(nullptr);
	windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
	windowClass.lpszClassName = WINDOW_CLASS;
	RegisterClassExW(&windowClass);

	const int x = (GetSystemMetrics(SM_CXSCREEN) - Scale(WIDTH)) / 2;
	const int y = (GetSystemMetrics(SM_CYSCREEN) - Scale(HEIGHT)) / 2;
	state.window = CreateWindowExW(WS_EX_APPWINDOW, WINDOW_CLASS, _(L"madrillasense"), WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU, x, y,
		Scale(WIDTH), Scale(HEIGHT), nullptr, nullptr, windowClass.hInstance, nullptr);
	if (state.window == nullptr)
		return 1;

	if (HANDLE thread = CreateThread(nullptr, 0, Injector::Run, nullptr, 0, nullptr)) {
		CloseHandle(thread);
	}
	SetTimer(state.window, 1, FRAME_MS, nullptr);
	ShowWindow(state.window, SW_SHOWNORMAL);

	MSG message{};
	while (GetMessageW(&message, nullptr, 0, 0) > 0) {
		TranslateMessage(&message);
		DispatchMessageW(&message);
	}
	return 0;
}
