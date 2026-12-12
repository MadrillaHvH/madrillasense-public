#pragma once

#include <Windows.h>
#include <windowsx.h>
#include <algorithm>
#include <regex>
#include <sstream>
#include <string>
#include <vector>
#include "../skeet/skCrypter.h"
#include "steam.hpp"

namespace Launcher {
	inline const auto& WINDOW_CLASS = _(L"madrillasense_launcher");
	constexpr int WIDTH = 400;
	constexpr int HEIGHT = 264;
	constexpr int CHANGELOG_HEIGHT = 520;
	constexpr int CHANGELOG_RESOURCE = 2;
	constexpr int SCROLL_STEP = 48;
	constexpr UINT FRAME_MS = 15;
	constexpr ULONGLONG START_TIMEOUT = 60000;
	constexpr float FADE_SPEED = 0.12f;
	constexpr int PATTERN_SIZE = 4;

	constexpr COLORREF OUTLINE = RGB(12, 12, 12);
	constexpr COLORREF EDGE = RGB(60, 60, 60);
	constexpr COLORREF FRAME = RGB(40, 40, 40);
	constexpr COLORREF PATTERN = RGB(20, 20, 20);
	constexpr COLORREF GROUP = RGB(23, 23, 23);
	constexpr COLORREF TEXT = RGB(205, 205, 205);
	constexpr COLORREF MUTED = RGB(140, 140, 140);
	constexpr COLORREF ACCENT = RGB(154, 197, 39);
	constexpr COLORREF ACCENT_DARK = RGB(118, 151, 30);
	constexpr COLORREF WARNING = RGB(214, 178, 72);
	constexpr COLORREF BAR_LEFT = RGB(0x37, 0xB1, 0xDA);
	constexpr COLORREF BAR_MIDDLE = RGB(0xCC, 0x46, 0xCD);
	constexpr COLORREF BAR_RIGHT = RGB(0xCC, 0xE3, 0x35);

	enum class BUTTON : int {
		NONE,
		LAUNCH,
		MINIMIZE,
		CLOSE,
		HOME_TAB,
		CHANGELOG_TAB,
		SCROLLBAR,
	};

	struct Block_t {
		std::wstring text;
		bool bold = false;
		COLORREF color = TEXT;
		int gap = 0;
		int top = 0;
		int height = 0;
	};

	struct State_t {
		HWND window{};
		HBRUSH pattern{};
		HFONT font{};
		HFONT bold{};
		HFONT logo{};
		UINT dpi = USER_DEFAULT_SCREEN_DPI;
		BUTTON hovered = BUTTON::NONE;
		BUTTON pressed = BUTTON::NONE;
		float hover = 0.f;
		float progress = 0.f;
		ULONGLONG startedAt = 0;
		std::wstring buildDate;
		bool changelogOpen = false;
		std::wstring changelogTitle;
		std::vector<Block_t> changelog;
		int changelogHeight = 0;
		int scroll = 0;
	};

	inline State_t state;

	__forceinline int Scale(int value) {
		return MulDiv(value, state.dpi, USER_DEFAULT_SCREEN_DPI);
	}

	__forceinline RECT Box(int x, int y, int width, int height) {
		return { x, y, x + width, y + height };
	}

	__forceinline int Height() {
		return Scale(state.changelogOpen ? CHANGELOG_HEIGHT : HEIGHT);
	}

	__forceinline RECT ChangelogView() {
		return Box(Scale(40), Scale(110), Scale(WIDTH - 96), Scale(CHANGELOG_HEIGHT - 148));
	}

	__forceinline COLORREF Mix(COLORREF from, COLORREF to, float amount) {
		const auto channel = [amount](int a, int b) {
			return static_cast<int>(a + (b - a) * amount);
		};
		return RGB(
			channel(GetRValue(from), GetRValue(to)), channel(GetGValue(from), GetGValue(to)), channel(GetBValue(from), GetBValue(to)));
	}

	int Run();
	LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wide, LPARAM param);
	std::wstring BuildDate();
	HBRUSH MakePattern();
	HFONT MakeFont(int size, int weight);
	void CreateFonts();
	std::wstring StripMarkdown(const std::wstring& text);
	void AddBlock(const std::wstring& text, bool bold, COLORREF color, int gap);
	void LoadChangelog();
	void LayoutChangelog();
	RECT ScrollThumb();
	void ScrollTo(int position);
	void ScrollToMouse(int y);
	void ShowChangelog(bool open);
	void Key(WPARAM key);
	RECT ButtonRect(BUTTON button);
	BUTTON ButtonAt(POINT point);
	bool Starting();
	bool CanLaunch();
	void Fill(HDC dc, const RECT& rect, COLORREF color);
	void Gradient(HDC dc, const RECT& rect, COLORREF from, COLORREF to, ULONG mode);
	int Text(HDC dc, const std::wstring& text, RECT rect, HFONT font, COLORREF color, UINT format);
	void DrawFrame(HDC dc);
	void DrawLogo(HDC dc);
	void DrawGroup(HDC dc, const RECT& rect, const std::wstring& title);
	void DrawProgress(HDC dc, const RECT& rect);
	void DrawLaunch(HDC dc);
	void DrawTabs(HDC dc);
	void DrawHome(HDC dc);
	void DrawChangelog(HDC dc);
	void Draw(HDC dc);
	void Paint();
	void Animate();
	void Click(BUTTON button);
}
