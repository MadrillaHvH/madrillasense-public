#pragma once

#include <Windows.h>
#include <algorithm>
#include <bit>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cwctype>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <vector>
#include "Json/json.hpp"
#include "skCrypter.h"

namespace FeatureBinds {
	bool Install() noexcept;

	int __cdecl NativeBinds(void* luaState) noexcept;

	int __cdecl NativeSetTooltip(void* luaState) noexcept;

	constexpr std::uintptr_t MENU_POINTER_ADDRESS = 0x43476924u;
	constexpr std::uintptr_t NAME_TO_WIDE_ADDRESS = 0x433FAB07u;
	constexpr std::uintptr_t TAB_SWITCH_ADDRESS = 0x433B75D3u;
	constexpr std::uintptr_t ACCENT_COLOR_ADDRESS = 0x43468FB0u;
	constexpr std::uintptr_t CHECKBOX_SET_VALUE_ADDRESS = 0x433AD3C8u;
	constexpr std::size_t MENU_POS = 0x0C, MENU_SIZE = 0x14, MENU_STATUS = 0x34;
	constexpr std::size_t MENU_TABS_BEGIN = 0x54, MENU_TABS_END = 0x58, MENU_CURRENT_TAB = 0x64;
	constexpr std::size_t OBJECT_INDEX = 0x0C, OBJECT_VISIBLE = 0x15, OBJECT_TYPE = 0x19;
	constexpr std::size_t OBJECT_POS = 0x20, OBJECT_SIZE = 0x28, OBJECT_NAME = 0x38;
	constexpr std::size_t TAB_CHILDS_BEGIN = 0x70, TAB_CHILDS_END = 0x74;
	constexpr std::size_t CHILD_ELEMENTS_BEGIN = 0x80, CHILD_ELEMENTS_END = 0x84;
	constexpr std::size_t CHILD_SCROLLABLE = 0x94, CHILD_SCROLL = 0xA8;
	constexpr std::size_t ELEMENT_VALUE = 0x5C;
	constexpr std::size_t COMBOBOX_ITEMS_BEGIN = 0x7C, COMBOBOX_ITEM_SIZE = 20;
	constexpr int LABEL_ROW_HEIGHT = 14;
	constexpr int ROW_RIGHT_MARGIN = 10;
	constexpr std::uintptr_t KEY_NAMES_ADDRESS = 0x43472DE0u;
	constexpr int KEY_FONT_FLAGS = 0x84;
	constexpr std::uint32_t KEY_COL_NORMAL = 0x64FFFFFF, KEY_COL_HOVER = 0x82FFFFFF, KEY_COL_SETTING = 0xFF0000FF;
	constexpr std::size_t CHILD_PADDING_X = 0x68;
	constexpr int KEY_LABEL_DY = 2;
	constexpr int KEY_HIT_MIN_WIDTH = 34, KEY_HIT_RIGHT = 8, KEY_HIT_TOP = 1, KEY_HIT_HEIGHT = 11;
	constexpr int ROW_NEIGHBOUR_DY = 4, ROW_NEIGHBOUR_MIN_DX = 40, ROW_NEIGHBOUR_GAP = 6;
	constexpr int HOTKEY_TEXT_RESERVE = 16;
	constexpr int EMPTY_LABEL_WIDTH = 14;
	constexpr int POPUP_LABEL_GAP = 4;
	constexpr std::size_t NAME_BUFFER_SIZE = 128;

	enum : std::uint8_t {
		TYPE_BUTTON = 2,
		TYPE_CHECKBOX,
		TYPE_COMBOBOX,
		TYPE_SLIDER,
		TYPE_LISTBOX,
		TYPE_HOTKEY = 9,
		TYPE_TEXTBOX = 10,
		TYPE_MULTISELECT = 13
	};

	enum MODE : int {
		ALWAYS_ON,
		ON_HOTKEY,
		TOGGLE,
		OFF_HOTKEY
	};

	constexpr int ITEM_HEIGHT = 20, POPUP_WIDTH = 125, VALUE_POPUP_WIDTH = 150, TEXT_PAD = 10, COLUMN_GAP = 16;
	constexpr int SEARCH_WIDTH = 200, SEARCH_HEIGHT = 20, SEARCH_GAP = 6, MAX_RESULTS = 12;

	constexpr std::uint32_t COL_BACK = 0xFF232323, COL_BORDER = 0xFF0C0C0C, COL_HOVER = 0xFF191919, COL_TEXT = 0xC8FFFFFF,
							COL_DIM = 0x78FFFFFF;

	constexpr int FONT_NORMAL = 0, FONT_BOLD = 1;
	constexpr float OVERLAY_DEPTH = 0.1f;
	constexpr auto FLASH_TIME = std::chrono::milliseconds(1200);
	constexpr int FLASH_BAR_WIDTH = 2, FLASH_BAR_GAP = 6;
	constexpr float FLASH_WASH_ALPHA = 22.f;

	class __declspec(novtable) IRenderer {
		virtual void f0() = 0;
		virtual void f1() = 0;
		virtual void f2() = 0;
		virtual void f3() = 0;

	public:
		virtual void Rect(int x, int y, int w, int h, int color) = 0;

	private:
		virtual void f5() = 0;
		virtual void f6() = 0;
		virtual void f7() = 0;
		virtual void f8() = 0;
		virtual void f9() = 0;
		virtual void f10() = 0;
		virtual void f11() = 0;
		virtual void f12() = 0;
		virtual void f13() = 0;
		virtual void f14() = 0;

	public:
		virtual void __fastcall Text(int flags, int x, int y, int color, std::size_t maxlen, const wchar_t* text, std::size_t len) = 0;

	private:
		virtual void f16() = 0;

	public:
		virtual void __fastcall MeasureText(int* out, const wchar_t* text, std::size_t len, int flags) = 0;

	private:
		virtual void f18() = 0;
		virtual void f19() = 0;
		virtual void f20() = 0;
		virtual void f21() = 0;
		virtual void f22() = 0;
		virtual void f23() = 0;
		virtual void f24() = 0;
		virtual void f25() = 0;

	public:
		virtual void __fastcall SetClipping(bool on) = 0;
		virtual bool Clipping() = 0;

	private:
		virtual void f28() = 0;

	public:
		virtual void __vectorcall SetDepth(float z) = 0;
		virtual float __vectorcall Depth() = 0;
	};

	struct Vec2_t {
		int x, y;
	};

	struct Rect4_t {
		int x, y, w, h;

		bool Contains(Vec2_t p) const noexcept {
			return p.x >= x && p.x < x + w && p.y >= y && p.y < y + h;
		}
	};

	using NameToWideFn = int(__thiscall*)(const void*, char*, int);
	using TabSwitchFn = void(__thiscall*)(void*, unsigned);
	using SetValueFn = void(__thiscall*)(void*, bool);
	using IsHoveredFn = bool(__thiscall*)(void*, const Vec2_t*);
	using OnValueSetFn = void(__thiscall*)(void*);

	template <typename T>
	T& At(void* base, std::size_t offset) noexcept {
		return *reinterpret_cast<T*>(static_cast<std::uint8_t*>(base) + offset);
	}

	__forceinline void* Menu() noexcept {
		return *reinterpret_cast<void**>(MENU_POINTER_ADDRESS);
	}

	__forceinline bool MenuOpen(void* menu) noexcept {
		return menu != nullptr && (At<std::uint32_t>(menu, MENU_STATUS) & 1u);
	}

	std::wstring Name(void* object);

	template <typename F>
	void Each(void* owner, std::size_t begin, std::size_t end, F f) {
		auto** first = At<void**>(owner, begin);
		auto** last = At<void**>(owner, end);
		if (first == nullptr || last - first <= 0 || last - first > 512)
			return;
		for (auto** item = first; item != last; ++item) {
			if (*item != nullptr) {
				f(*item);
			}
		}
	}

	struct Item_t {
		void* tab;
		void* child;
		void* element;
		std::wstring path, label;
	};

	__forceinline std::uint8_t Type(void* element) noexcept {
		return At<std::uint8_t>(element, OBJECT_TYPE);
	}

	__forceinline bool Bindable(void* element) noexcept {
		const auto type = Type(element);
		return type == TYPE_CHECKBOX || type == TYPE_SLIDER || type == TYPE_COMBOBOX || type == TYPE_MULTISELECT;
	}

	template <typename F>
	void EachInChild(void* tab, void* child, const std::wstring& prefix, F f) {
		std::map<std::wstring, int> seen;
		Each(child, CHILD_ELEMENTS_BEGIN, CHILD_ELEMENTS_END, [&](void* element) {
			std::wstring name = Name(element);
			if (name.empty())
				return;
			const int n = Bindable(element) ? ++seen[name] : 1;
			f(Item_t{ tab, child, element, n == 1 ? prefix + name : prefix + name + L'#' + std::to_wstring(n),
				name.substr(0, name.find(L'\n')) });
		});
	}

	std::wstring Prefix(void* tab, void* child);

	template <typename F>
	void EachElement(void* menu, F f) {
		Each(menu, MENU_TABS_BEGIN, MENU_TABS_END, [&](void* tab) {
			Each(tab, TAB_CHILDS_BEGIN, TAB_CHILDS_END, [&](void* child) {
				EachInChild(tab, child, Prefix(tab, child), f);
			});
		});
	}

	void* CurrentTab(void* menu) noexcept;

	__forceinline int Scroll(void* child) noexcept {
		return At<bool>(child, CHILD_SCROLLABLE) ? At<int>(child, CHILD_SCROLL) : 0;
	}

	__forceinline Rect4_t RowRect(void* menu, void* child, void* element) noexcept {
		const Vec2_t m = At<Vec2_t>(menu, MENU_POS), c = At<Vec2_t>(child, OBJECT_POS), e = At<Vec2_t>(element, OBJECT_POS);
		const int x = m.x + c.x + e.x;
		return { x, m.y + c.y + e.y - Scroll(child), m.x + c.x + At<Vec2_t>(child, OBJECT_SIZE).x - ROW_RIGHT_MARGIN - x,
			LABEL_ROW_HEIGHT };
	}

	int LabelRight(void* menu, void* child, void* element) noexcept;
	bool Hovered(void* menu, void* child, void* element, Vec2_t screen) noexcept;

	__forceinline bool InView(void* menu, void* child, const Rect4_t& r) noexcept {
		const int top = At<Vec2_t>(menu, MENU_POS).y + At<Vec2_t>(child, OBJECT_POS).y;
		return r.y >= top && r.y + r.h <= top + At<Vec2_t>(child, OBJECT_SIZE).y;
	}

	__forceinline bool Visible(void* object) noexcept {
		return At<std::uint8_t>(object, OBJECT_VISIBLE) != 0;
	}

	__forceinline void SetChecked(void* element, bool on) noexcept {
		reinterpret_cast<SetValueFn>(CHECKBOX_SET_VALUE_ADDRESS)(element, on);
	}

	__forceinline bool Checked(void* element) noexcept {
		const bool* value = At<bool*>(element, ELEMENT_VALUE);
		return value != nullptr && *value;
	}

	__forceinline int ValueOf(void* element) noexcept {
		const int* value = At<int*>(element, ELEMENT_VALUE);
		return value != nullptr ? *value : 0;
	}

	void SetValue(void* element, int value) noexcept;

	struct Bind_t {
		int key = 0;
		MODE mode = ON_HOTKEY;
		int value = 0;
		bool on = false;
		int base = 0;
		bool show = true;
	};

	inline std::recursive_mutex lock;
	inline std::map<std::wstring, Bind_t> binds;
	inline HWND window = nullptr;
	inline WNDPROC originalProc = nullptr;
	inline Vec2_t cursor{};
	inline std::vector<int> held;
	inline int swallowUp = 0;
	std::wstring Utf8ToWide(const std::string& text);
	std::string WideToUtf8(const std::wstring& text);
	std::wstring DataFile(const wchar_t* name);
	std::wstring BindsFile();
	void Save();
	void Load();
	std::wstring KeyName(int key);
	void* FindElement(void* menu, const std::wstring& path);
	void Drive(void* element, Bind_t& bind, bool on) noexcept;

	__forceinline bool IsOn(void* element, const Bind_t& bind) noexcept {
		return Type(element) == TYPE_CHECKBOX ? Checked(element) : bind.on;
	}

	void OnKey(int key, bool down);

	__forceinline void ReleaseAll() {
		const std::vector<int> keys = held;
		for (int key : keys) {
			OnKey(key, false);
		}
	}

	__forceinline void ApplyIdle(void* element, Bind_t& bind) noexcept {
		if (bind.mode == TOGGLE)
			return;
		Drive(element, bind, bind.mode != ON_HOTKEY);
	}

	inline bool idleApplied = false;
	void ApplyIdleAll(void* menu);
	Bind_t& BindFor(const std::wstring& path, void* element);
	inline const wchar_t* const MODE_NAMES[4] = { _(L"Always on"), _(L"On hotkey"), _(L"Toggle"), _(L"Off hotkey") };
	constexpr int VALUE_ROW = 4;
	inline void* popupElement = nullptr;
	inline std::wstring popupPath;
	inline Vec2_t popupPos{};
	inline void* listenElement = nullptr;
	inline std::wstring listenPath;

	struct KeyLabel_t {
		void* element;
		std::wstring path;
		Rect4_t rect;
	};

	inline std::vector<KeyLabel_t> keyLabels;

	__forceinline const KeyLabel_t* LabelAt(Vec2_t p) noexcept {
		for (const auto& label : keyLabels) {
			if (label.rect.Contains(p)) {
				return &label;
			}
		}
		return nullptr;
	}

	__forceinline bool HasValueRow() noexcept {
		return popupElement != nullptr && Type(popupElement) != TYPE_CHECKBOX;
	}

	__forceinline int PopupRows() noexcept {
		return HasValueRow() ? 6 : 5;
	}

	__forceinline int ShowRow() noexcept {
		return PopupRows() - 1;
	}

	__forceinline int PopupWidth() noexcept {
		return HasValueRow() ? VALUE_POPUP_WIDTH : POPUP_WIDTH;
	}

	__forceinline Rect4_t PopupRect() noexcept {
		return { popupPos.x, popupPos.y, PopupWidth(), ITEM_HEIGHT * PopupRows() };
	}

	__forceinline int PopupRow(Vec2_t p) noexcept {
		const Rect4_t r = PopupRect();
		return r.Contains(p) ? (p.y - r.y) / ITEM_HEIGHT : -1;
	}

	__forceinline void ClosePopup() noexcept {
		popupElement = nullptr;
	}

	__forceinline void StopListening() noexcept {
		listenElement = nullptr;
	}

	void OpenPopup(void* element, const std::wstring& path, Vec2_t labelLeftTop) noexcept;
	std::wstring ValueText(void* element, int value);
	void ClickPopup(int row);
	void SetListenKey(int key);
	inline bool searchFocus = false;
	inline std::wstring query;
	inline std::vector<Item_t> results;
	inline int resultHover = -1;
	inline void* flashElement = nullptr;
	inline void* flashChild = nullptr;
	inline void* flashTab = nullptr;
	inline std::chrono::steady_clock::time_point flashUntil{};

	__forceinline Rect4_t SearchRect(void* menu) noexcept {
		const Vec2_t m = At<Vec2_t>(menu, MENU_POS), s = At<Vec2_t>(menu, MENU_SIZE);
		return { m.x + s.x - SEARCH_WIDTH, std::max(2, m.y - SEARCH_HEIGHT - SEARCH_GAP), SEARCH_WIDTH, SEARCH_HEIGHT };
	}

	inline int resultsLeft = 0, resultsWidth = 0;

	__forceinline Rect4_t ResultRect(void* menu, int i) noexcept {
		const Rect4_t box = SearchRect(menu);
		if (resultsWidth < box.w) {
			resultsLeft = box.x;
			resultsWidth = box.w;
		}
		return { resultsLeft, box.y + box.h + i * ITEM_HEIGHT, resultsWidth, ITEM_HEIGHT };
	}

	__forceinline std::wstring Lower(std::wstring text) {
		for (auto& ch : text) {
			ch = static_cast<wchar_t>(std::towlower(ch));
		}
		return text;
	}

	void UpdateResults(void* menu);
	void Pick(void* menu, int i);
	int MouseKey(UINT msg, WPARAM w) noexcept;
	Item_t HoveredBindable(void* menu);
	bool Handle(UINT msg, WPARAM w, LPARAM l);
	inline bool disabled = false;
	inline EXCEPTION_RECORD fault{};
	inline CONTEXT faultContext{};
	inline const char* faultWhere = nullptr;
	int RecordFault(EXCEPTION_POINTERS* info, const char* where) noexcept;
	std::string Located(std::uintptr_t address);
	void ReportFault();
	bool GuardedHandle(UINT msg, WPARAM w, LPARAM l) noexcept;
	void GuardedDraw(void* menu, IRenderer* r) noexcept;
	LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM w, LPARAM l);

	__forceinline void Box(IRenderer* r, const Rect4_t& b, std::uint32_t fill) noexcept {
		r->Rect(b.x - 1, b.y - 1, b.w + 2, b.h + 2, static_cast<int>(COL_BORDER));
		r->Rect(b.x, b.y, b.w, b.h, static_cast<int>(fill));
	}

	void Label(IRenderer* r, int x, const Rect4_t& row, const std::wstring& text, std::uint32_t color, int flags = FONT_NORMAL) noexcept;

	int TextWidth(IRenderer* r, const std::wstring& text, int flags = FONT_NORMAL) noexcept;
	int KeyTextWidth(IRenderer* r, const std::wstring& text) noexcept;

	__forceinline void DrawKeyText(IRenderer* r, int right, int rowY, const std::wstring& text, std::uint32_t color) noexcept {
		r->Text(KEY_FONT_FLAGS, right, rowY + KEY_LABEL_DY, static_cast<int>(color), 0, text.c_str(), text.size());
	}

	__forceinline Rect4_t KeyHitRect(int right, int rowY, int textWidth) noexcept {
		const int left = right - std::max(textWidth, KEY_HIT_MIN_WIDTH);
		return { left, rowY + KEY_HIT_TOP, right + KEY_HIT_RIGHT - left, KEY_HIT_HEIGHT };
	}

	struct Slide_t {
		bool active = false;
		int dy = 0;
		float alpha = 1.f;
		int clip[4]{};

		bool Place(Rect4_t& row) const noexcept {
			if (!active)
				return true;
			row.y += dy;
			const int top = std::max(row.y, clip[1]), bottom = std::min(row.y + row.h, clip[1] + clip[3]);
			if (bottom <= top)
				return false;
			row.y = top;
			row.h = bottom - top;
			return true;
		}
	};

	Slide_t SlideOf(void* tab) noexcept;

	__forceinline std::uint32_t Faded(std::uint32_t color, float alpha) noexcept {
		const float a = static_cast<float>(color >> 24) * std::clamp(alpha, 0.f, 1.f);
		return (color & 0x00FFFFFFu) | (static_cast<std::uint32_t>(a) << 24);
	}

	void DrawOverlay(void* menu, IRenderer* r);
	constexpr auto TOOLTIP_DELAY = std::chrono::milliseconds(1000);
	constexpr float TOOLTIP_FADE_SECONDS = 0.15f;

	constexpr int TOOLTIP_MAX_TEXT_WIDTH = 260, TOOLTIP_PADDING = 8, TOOLTIP_LINE_HEIGHT = 14, TOOLTIP_CURSOR_OFFSET = 14,
				  TOOLTIP_SLIDE = 3;

	struct BuiltinTooltip_t {
		const wchar_t* path;
		const wchar_t* text;
	};

	inline const BuiltinTooltip_t BUILTIN_TOOLTIPS[]{
		{ _(L"RAGE/Aimbot/Enabled"), _(L"Turns the ragebot on.") },
		{ _(L"RAGE/Aimbot/Target selection"), _(L"Which enemy is picked first when several can be hit.") },
		{ _(L"RAGE/Aimbot/Target hitbox"), _(L"Body parts the ragebot is allowed to aim at.") },
		{ _(L"RAGE/Aimbot/Multi-point"), _(L"Adds aim points near the edges of these parts, to shoot around cover.") },
		{ _(L"RAGE/Aimbot/Prefer safe point"), _(L"Prefers points that hit whichever way the enemy's desync really faces.") },
		{ _(L"RAGE/Aimbot/Force safe point"), _(L"Only shoots points that hit whichever way the enemy's desync really faces.") },
		{ _(L"RAGE/Aimbot/Automatic fire"), _(L"Shoots by itself when a target passes hit chance and damage.") },
		{ _(L"RAGE/Aimbot/Automatic penetration"), _(L"Also shoots through walls when the bullet still does the minimum damage.") },
		{ _(L"RAGE/Aimbot/Silent aim"), _(L"Aims without moving your screen.") },
		{ _(L"RAGE/Aimbot/Minimum hit chance"), _(L"Share of spread seeds that must hit before a shot is taken.") },
		{ _(L"RAGE/Aimbot/Minimum damage"),
			_(L"Least damage a shot must do. Above 100 means the target's health plus the amount over 100.") },
		{ _(L"RAGE/Aimbot/Automatic scope"), _(L"Scopes in by itself before a shot that needs it.") },
		{ _(L"RAGE/Other/Accuracy boost"),
			_(L"How many backtrack records are scanned per enemy. Higher finds more shots and costs performance.") },
		{ _(L"RAGE/Other/Quick stop"), _(L"Brakes when a shot is coming so you shoot at standing accuracy.") },
		{ _(L"RAGE/Other/Quick peek assist"), _(L"Hold to peek: after the shot you are walked back to where you started.") },
		{ _(L"RAGE/Other/Prefer body aim"), _(L"Aims at the body when it is lethal or the head is unsure.") },
		{ _(L"RAGE/Other/Force body aim"), _(L"Only aims at the body while held.") },
		{ _(L"RAGE/Other/Duck peek assist"), _(L"Fake duck: you stay crouched on the server and peek standing only on the shot.") },
		{ _(L"RAGE/Other/Double tap"), _(L"Charges ticks and fires a second shot right after the first by shifting your tickbase.") },
		{ _(L"AA/Anti-aimbot angles/Enabled"), _(L"Turns anti-aim on.") },
		{ _(L"AA/Anti-aimbot angles/Pitch"),
			_(L"Where your head looks up or down on the server. The real pitch is networked, so this only picks a pose.") },
		{ _(L"AA/Anti-aimbot angles/Yaw base"), _(L"Local view turns from your camera, at targets from the closest enemy.") },
		{ _(L"AA/Anti-aimbot angles/Yaw"), _(L"Your real yaw, added on top of the yaw base.") },
		{ _(L"AA/Anti-aimbot angles/Yaw jitter"), _(L"Swings the yaw between two angles every tick.") },
		{ _(L"AA/Anti-aimbot angles/Body yaw"),
			_(L"Desync: choked commands drag your feet up to 58 degrees from your head on the server.") },
		{ _(L"AA/Anti-aimbot angles/Freestanding body yaw"), _(L"Puts the desync on the side that hides your head from the enemy.") },
		{ _(L"AA/Anti-aimbot angles/Edge yaw"), _(L"Faces your head into a wall when you stand next to one.") },
		{ _(L"AA/Anti-aimbot angles/Freestanding"), _(L"Turns your head to the side the enemy can't see.") },
		{ _(L"AA/Anti-aimbot angles/Roll"), _(L"Tilts your view. Roll is not networked, so it only changes your own model.") },
		{ _(L"AA/Fake lag/Enabled"), _(L"Holds back commands and sends them together, so enemies see you jump between positions.") },
		{ _(L"AA/Fake lag/Amount"),
			_(L"Maximum always chokes to the limit; dynamic and fluctuate choke only when something triggers it.") },
		{ _(L"AA/Fake lag/Limit"), _(L"Most commands held back before a packet goes out.") },
		{ _(L"AA/Other/Slow motion"), _(L"Walks slowly and quietly while held.") },
		{ _(L"AA/Other/Leg movement"), _(L"Whether your legs slide or not when you move.") },
		{ _(L"AA/Other/On shot anti-aim"), _(L"Hide shots: your shot goes out without showing your shooting angle.") },
		{ _(L"AA/Other/Fake peek"), _(L"Peeks with the shot angle hidden until you stop.") },
		{ _(L"Massive fake"),
			_(L"Chokes to the limit and turns the choked commands by the offset, so enemies see your body and LBY on the fake side. Off while double tap or hide shots is on.") },
		{ _(L"Massive fake: invert side"), _(L"Hold to put the fake on the other side.") },
		{ _(L"Massive fake: choke"), _(L"Most commands held per packet. Capped at what the server allows (15 on default servers).") },
		{ _(L"Massive fake: offset"),
			_(L"How far the choked commands are turned. 120 or more keeps your LBY on the fake side; 90 lets it snap back half the time.") },
		{ _(L"Massive fake: indicator"), _(L"Shows FAKE on screen, green while it is working.") },
	};

	inline std::map<std::wstring, std::wstring> tooltips;
	inline void* tipElement = nullptr;
	inline std::wstring tipText;
	inline std::vector<std::wstring> tipLines;
	inline std::chrono::steady_clock::time_point tipStart{}, tipLastFrame{};
	inline float tipAnim = 0.f;

	__forceinline const std::wstring* TooltipFor(const Item_t& item) {
		auto it = tooltips.find(item.path);
		if (it == tooltips.end()) {
			it = tooltips.find(item.label);
		}
		return it != tooltips.end() && !it->second.empty() ? &it->second : nullptr;
	}

	std::vector<std::wstring> WrapTooltip(IRenderer* r, const std::wstring& text);
	void DrawTooltip(void* menu, IRenderer* r);
	void Overlay(void* menu, void* rendererPtr);
	void GuardedDraw(void* menu, IRenderer* r) noexcept;
	void DrawOverlay(void* menu, IRenderer* r);

}
