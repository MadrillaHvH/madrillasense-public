#include "ui_tabs.hpp"
#include "skin_models.hpp"
#include "inventory.hpp"
#include "debug_server.hpp"
#include "menu_anim.hpp"
#include "glove_tint.hpp"
#include "rage_hooks.hpp"
#include "renderer_blur.hpp"
#include "player_preview.hpp"
#include "feature_binds.hpp"
#include "grenade_camera.hpp"
#include "esp_styles.hpp"
#include "chams_extra.hpp"

bool UiTabs::IsReadable(const void* address, std::size_t size) noexcept {
	if (address == nullptr || size == 0)
		return false;
	MEMORY_BASIC_INFORMATION memory{};
	if (VirtualQuery(address, &memory, sizeof(memory)) != sizeof(memory))
		return false;
	if (memory.State != MEM_COMMIT || (memory.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
		return false;
	const auto begin = reinterpret_cast<std::uintptr_t>(address);
	const auto regionBegin = reinterpret_cast<std::uintptr_t>(memory.BaseAddress);
	const auto regionEnd = regionBegin + memory.RegionSize;
	return begin >= regionBegin && begin <= regionEnd && size <= regionEnd - begin;
}

const UiTabs::TValue* UiTabs::Argument(void* luaState, int index) noexcept {
	if (index < 1 || !IsReadable(luaState, 0x18))
		return nullptr;
	const auto state = static_cast<const std::uint8_t*>(luaState);
	const auto stackBase = *reinterpret_cast<TValue* const*>(state + 0x10);
	const auto stackTop = *reinterpret_cast<TValue* const*>(state + 0x14);
	if (stackBase == nullptr || stackTop - stackBase < index)
		return nullptr;
	const TValue* argument = stackBase + (index - 1);
	return IsReadable(argument, sizeof(TValue)) ? argument : nullptr;
}

bool UiTabs::ReadString(void* luaState, int index, std::string& out) {
	if (GET_TYPE(luaState, index) != LUA_TYPE_STRING)
		return false;
	std::size_t length = 0;
	const char* text = TO_LSTRING(luaState, index, &length);
	if (text == nullptr)
		return false;
	out.assign(text, length);
	return true;
}

bool UiTabs::ReadBlocks(void* luaState, int index, int& value) noexcept {
	const TValue* argument = Argument(luaState, index);
	if (argument == nullptr || argument->type == -1)
		return true;
	if (GET_TYPE(luaState, index) != LUA_TYPE_NUMBER)
		return false;
	double number = 0.0;
	std::memcpy(&number, argument, sizeof(number));
	if (!std::isfinite(number) || number < 0.0 || number > TAB_BLOCKS)
		return false;
	value = static_cast<int>(number);
	return true;
}

bool UiTabs::ReadTextureId(void* luaState, int index, std::optional<int>& value) noexcept {
	const TValue* argument = Argument(luaState, index);
	if (argument == nullptr || argument->type == -1)
		return true;
	if (GET_TYPE(luaState, index) != LUA_TYPE_NUMBER)
		return false;
	double number = 0.0;
	std::memcpy(&number, argument, sizeof(number));
	if (!std::isfinite(number) || number < 0.0 || number != std::floor(number) ||
		number > static_cast<double>(std::numeric_limits<int>::max()))
		return false;
	value = static_cast<int>(number);
	return true;
}

bool UiTabs::ReadTabPlace(void* luaState, int index, std::optional<unsigned>& value) noexcept {
	const TValue* argument = Argument(luaState, index);
	if (argument == nullptr || argument->type == -1)
		return true;
	const int type = GET_TYPE(luaState, index);
	if (type == LUA_TYPE_STRING) {
		std::size_t length = 0;
		const char* text = TO_LSTRING(luaState, index, &length);
		if (text == nullptr)
			return false;
		if (length == 5 && std::memcmp(text, _("first"), 5) == 0) {
			value = 1;
			return true;
		}
		return length == 4 && std::memcmp(text, _("last"), 4) == 0;
	}
	if (type != LUA_TYPE_NUMBER)
		return false;
	double number = 0.0;
	std::memcpy(&number, argument, sizeof(number));
	if (!std::isfinite(number) || number < 1.0 || number != std::floor(number) ||
		number > static_cast<double>(std::numeric_limits<int>::max()))
		return false;
	value = static_cast<unsigned>(number);
	return true;
}

void UiTabs::PushBoolean(void* luaState, bool value) noexcept {
	auto** top = reinterpret_cast<TValue**>(static_cast<std::uint8_t*>(luaState) + 0x14);
	(*top)->value = 0;
	(*top)->type = value ? ITYPE_TRUE : ITYPE_FALSE;
	++*top;
}

bool UiTabs::Utf8ToWide(const std::string& text, std::wstring& out) {
	out.clear();
	if (text.empty())
		return false;
	const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0);
	if (length <= 0)
		return false;
	out.assign(static_cast<std::size_t>(length), L'\0');
	return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), out.data(), length) == length;
}

bool UiTabs::ValidName(const std::string& name) noexcept {
	return !name.empty() && name.size() <= MAX_NAME_BYTES && name.find('\0') == std::string::npos;
}

bool UiTabs::HasName(void* object, const std::wstring& name) noexcept {
	wchar_t buffer[NAME_BUFFER_SIZE / sizeof(wchar_t)]{};
	NAME_TO_WIDE(static_cast<std::uint8_t*>(object) + OBJECT_NAME, reinterpret_cast<char*>(buffer), 64);
	buffer[NAME_BUFFER_SIZE / sizeof(wchar_t) - 1] = L'\0';
	return name == buffer;
}

void* UiTabs::FindTab(void* menu, const std::wstring& name) noexcept {
	return FindIn(menu, MENU_TABS_BEGIN, MENU_TABS_END, [&](void* tab) {
		return HasName(tab, name);
	});
}

void* UiTabs::FindContainer(void* tab, const std::wstring& name) noexcept {
	return FindIn(tab, TAB_CHILDS_BEGIN, TAB_CHILDS_END, [&](void* child) {
		return HasName(child, name);
	});
}

void UiTabs::ResetLayout(void* tab) noexcept {
	(*reinterpret_cast<VirtualFn**>(tab))[VTABLE_RESET_LAYOUT](tab);
}

void UiTabs::ApplyScale(void* tab) noexcept {
	(*reinterpret_cast<VirtualFn**>(tab))[VTABLE_APPLY_SCALE](tab);
}

bool UiTabs::ReservePointers(void* owner, std::size_t firstOffset, std::size_t capacity) noexcept {
	auto& first = At<std::uint8_t*>(owner, firstOffset);
	auto& last = At<std::uint8_t*>(owner, firstOffset + sizeof(void*));
	auto& end = At<std::uint8_t*>(owner, firstOffset + 2 * sizeof(void*));
	if (first != nullptr && (last < first || end < last))
		return false;
	const std::size_t size = first != nullptr ? static_cast<std::size_t>(last - first) / sizeof(void*) : 0;
	const std::size_t current = first != nullptr ? static_cast<std::size_t>(end - first) / sizeof(void*) : 0;
	if (current >= capacity)
		return true;
	auto* storage = static_cast<std::uint8_t*>(ALLOC(capacity * sizeof(void*)));
	if (storage == nullptr)
		return false;
	if (size != 0) {
		std::memcpy(storage, first, size * sizeof(void*));
	}
	first = storage;
	last = storage + size * sizeof(void*);
	end = storage + capacity * sizeof(void*);
	return true;
}

void* UiTabs::AddContainer(void* tab, const std::wstring& name, std::uint32_t layout) noexcept {
	void* child = ALLOC(CHILD_OBJECT_SIZE);
	if (child == nullptr)
		return nullptr;
	CHILD_CONSTRUCTOR(child, tab, name.c_str(), layout, 0, 1);
	INSERT_CHILD(tab, child);
	return child;
}

std::vector<UiTabs::HiddenTab_t>::iterator UiTabs::FindHiddenTab(void* tab) noexcept {
	return std::find_if(hiddenTabs.begin(), hiddenTabs.end(), [&](const HiddenTab_t& hidden) {
		return hidden.tab == tab;
	});
}

int UiTabs::MakeRoomInTabBar(void* menu, std::optional<unsigned> place, int step) noexcept {
	int bottom = std::numeric_limits<int>::min();
	std::size_t count = 0;
	ForEachBarTab(menu, [&](void* tab) {
		bottom = std::max(bottom, IconY(tab));
		++count;
	});
	if (!place || *place > count)
		return bottom + step;

	int slot = bottom;
	ForEachBarTab(menu, [&](void* tab) {
		std::size_t above = 0;
		ForEachBarTab(menu, [&](void* other) {
			if (IconY(other) < IconY(tab)) {
				++above;
			}
		});
		if (above == *place - 1) {
			slot = IconY(tab);
		}
	});
	ForEachBarTab(menu, [&](void* tab) {
		if (IconY(tab) >= slot) {
			IconY(tab) += step;
		}
	});
	return slot;
}

bool UiTabs::TakeTabOutOfBar(void* menu, void* tab, std::uint8_t flag) noexcept {
	if (IsHiddenTab(tab))
		return true;
	try {
		hiddenTabs.reserve(hiddenTabs.size() + 1);
	} catch (...) {
		return false;
	}
	const int y = IconY(tab);
	const int step = TabStep(tab);
	unsigned rank = 0;
	ForEachBarTab(menu, [&](void* other) {
		if (other != tab && IconY(other) < y) {
			++rank;
		}
	});
	ForEachBarTab(menu, [&](void* other) {
		if (other != tab && IconY(other) > y) {
			IconY(other) -= step;
		}
	});
	hiddenTabs.push_back({ tab, rank, flag });
	IconY(tab) = HIDDEN_ICON_Y;
	return true;
}

std::optional<std::uint8_t> UiTabs::PutTabBackInBar(void* menu, void* tab) noexcept {
	const auto it = FindHiddenTab(tab);
	if (it == hiddenTabs.end())
		return std::nullopt;
	const unsigned rank = it->rank;
	const std::uint8_t flag = it->flag;
	IconY(tab) = MakeRoomInTabBar(menu, rank + 1, TabStep(tab));
	hiddenTabs.erase(FindHiddenTab(tab));
	return flag;
}

void UiTabs::RemoveTab(void* menu, void* tab) noexcept {
	auto& first = At<std::uint8_t*>(menu, MENU_TABS_BEGIN);
	auto& last = At<std::uint8_t*>(menu, MENU_TABS_END);
	if (first == nullptr || last < first)
		return;
	std::uint8_t* slot = nullptr;
	for (auto* p = first; p + sizeof(void*) <= last; p += sizeof(void*)) {
		if (*reinterpret_cast<void**>(p) == tab) {
			slot = p;
			break;
		}
	}
	if (slot == nullptr)
		return;

	const std::size_t index = static_cast<std::size_t>(slot - first) / sizeof(void*);
	auto& current = At<std::uint32_t>(menu, MENU_CURRENT_TAB);
	if (current == index) {
		TAB_SWITCH(menu, LUA_TAB_INDEX);
	}

	const int removedY = IconY(tab);
	const int step = TabStep(tab);
	const auto hidden = FindHiddenTab(tab);
	const bool wasHidden = hidden != hiddenTabs.end();
	if (wasHidden) {
		hiddenTabs.erase(hidden);
	}
	std::memmove(slot, slot + sizeof(void*), static_cast<std::size_t>(last - (slot + sizeof(void*))));
	last -= sizeof(void*);
	if (current > index) {
		--current;
	}

	for (auto* p = slot; p + sizeof(void*) <= last; p += sizeof(void*)) {
		At<int>(*reinterpret_cast<void**>(p), TAB_INDEX_OFFSET) = static_cast<int>((p - first) / sizeof(void*));
	}
	if (!wasHidden) {
		ForEachBarTab(menu, [&](void* below) {
			if (IconY(below) > removedY) {
				IconY(below) -= step;
			}
		});
	}
}

void* UiTabs::TabAt(void* menu, std::size_t index) noexcept {
	const auto* first = At<std::uint8_t*>(menu, MENU_TABS_BEGIN);
	const auto* last = At<std::uint8_t*>(menu, MENU_TABS_END);
	if (first == nullptr || last < first || index >= static_cast<std::size_t>(last - first) / sizeof(void*))
		return nullptr;
	return *reinterpret_cast<void* const*>(first + index * sizeof(void*));
}

std::size_t UiTabs::TabIndex(void* menu, void* tab) noexcept {
	const auto* first = At<std::uint8_t*>(menu, MENU_TABS_BEGIN);
	const auto* last = At<std::uint8_t*>(menu, MENU_TABS_END);
	if (first == nullptr || last < first)
		return static_cast<std::size_t>(-1);
	for (const auto* slot = first; slot + sizeof(void*) <= last; slot += sizeof(void*)) {
		if (*reinterpret_cast<void* const*>(slot) == tab) {
			return static_cast<std::size_t>(slot - first) / sizeof(void*);
		}
	}
	return static_cast<std::size_t>(-1);
}

bool UiTabs::HideTab(void* menu, void* tab) noexcept {
	if (IsHiddenTab(tab))
		return true;
	if (At<std::uint32_t>(menu, MENU_CURRENT_TAB) == TabIndex(menu, tab)) {
		TAB_SWITCH(menu, LUA_TAB_INDEX);
	}
	const std::uint8_t flag = At<std::uint8_t>(tab, VISIBLE_FLAG_OFFSET);
	if (!TakeTabOutOfBar(menu, tab, flag))
		return false;
	SET_VISIBLE(tab, 0);
	return true;
}

bool UiTabs::SetContainerVisible(void* container, bool visible) noexcept {
	const auto it = std::find_if(hiddenContainers.begin(), hiddenContainers.end(), [&](const HiddenContainer_t& hidden) {
		return hidden.container == container;
	});
	if (!visible) {
		if (it == hiddenContainers.end()) {
			try {
				hiddenContainers.push_back({ container, At<std::uint8_t>(container, VISIBLE_FLAG_OFFSET) });
			} catch (...) {
				return false;
			}
		}
		SET_VISIBLE(container, 0);
	} else {
		if (it != hiddenContainers.end()) {
			hiddenContainers.erase(it);
		}
		SET_VISIBLE(container, 1);
	}
	return true;
}

void UiTabs::RestoreHidden(void* menu, const std::vector<void*>& scriptTabsToRemove) noexcept {
	for (const HiddenContainer_t& hidden : hiddenContainers) {
		SET_VISIBLE(hidden.container, static_cast<char>(hidden.flag));
	}
	hiddenContainers.clear();
	if (menu == nullptr) {
		hiddenTabs.clear();
		return;
	}
	for (std::size_t i = hiddenTabs.size(); i-- > 0;) {
		void* tab = hiddenTabs[i].tab;
		const bool going = std::find(scriptTabsToRemove.begin(), scriptTabsToRemove.end(), tab) != scriptTabsToRemove.end();
		if (!going) {
			ShowTab(menu, tab);
		}
	}
}

void UiTabs::RemoveScriptTabs() noexcept {
	std::vector<void*> tabs;
	tabs.swap(scriptTabs);
	void* menu = LiveMenu();
	RestoreHidden(menu, tabs);
	if (menu == nullptr)
		return;
	for (auto it = tabs.rbegin(); it != tabs.rend(); ++it) {
		RemoveTab(menu, *it);
	}
}

int __cdecl UiTabs::LuaTeardownHook() noexcept {
	const int result = hookState.originalTeardown();
	RemoveScriptTabs();
	return result;
}

void UiTabs::WriteJump(std::uint8_t* source, const void* destination) noexcept {
	const auto sourceAfterJump = reinterpret_cast<std::uintptr_t>(source + 5);
	const auto target = reinterpret_cast<std::uintptr_t>(destination);
	source[0] = 0xE9;
	*reinterpret_cast<std::uint32_t*>(source + 1) = static_cast<std::uint32_t>(target - sourceAfterJump);
}

void UiTabs::RemoveHook(InlineHook_t& hook) noexcept {
	if (hook.target == 0)
		return;
	auto* target = reinterpret_cast<std::uint8_t*>(hook.target);
	DWORD oldProtection{};
	if (VirtualProtect(target, hook.patchSize, PAGE_EXECUTE_READWRITE, &oldProtection)) {
		std::memcpy(target, hook.originalBytes.data(), hook.patchSize);
		DWORD ignored{};
		VirtualProtect(target, hook.patchSize, oldProtection, &ignored);
		FlushInstructionCache(GetCurrentProcess(), target, hook.patchSize);
	}
	if (hook.trampoline != nullptr) {
		VirtualFree(hook.trampoline, 0, MEM_RELEASE);
	}
	hook = {};
}

UiTabs::STATUS UiTabs::CreateTab(const std::string& name, const std::wstring& wideName, const TabOptions_t& options) {
	void* menu = Menu();
	if (menu == nullptr || At<std::uint8_t*>(menu, MENU_TABS_BEGIN) == At<std::uint8_t*>(menu, MENU_TABS_END))
		return STATUS::NO_MENU;
	if (FindTab(menu, wideName) != nullptr)
		return STATUS::EXISTS;
	if (SpareSlots(menu, MENU_TABS_BEGIN) < 1)
		return STATUS::NO_SLOT;

	void* tab = ALLOC(TAB_OBJECT_SIZE);
	if (tab == nullptr)
		return STATUS::NO_MEMORY;

	auto* lastSlot = At<std::uint8_t*>(menu, MENU_TABS_END) - sizeof(void*);
	void* lastTab = *reinterpret_cast<void**>(lastSlot);
	int position[2] = { At<int>(lastTab, TAB_POS), 0 };

	TAB_CONSTRUCTOR(tab, menu, wideName.c_str(), position);
	ApplyScale(tab);
	IconY(tab) = MakeRoomInTabBar(menu, options.place, TabStep(tab));
	ReservePointers(tab, TAB_CHILDS_BEGIN, CONTAINER_SLOTS_RESERVED);
	INSERT_TAB(menu, tab);

	if (options.icon) {
		At<int>(tab, TAB_ICON_TEXTURE_ID) = *options.icon;
		At<int>(tab, TAB_ICON_SOURCE) = 0;
		At<int>(tab, TAB_ICON_SOURCE + 4) = 0;
		At<int>(tab, TAB_ICON_SOURCE + 8) = TAB_ICON_PIXELS;
		At<int>(tab, TAB_ICON_SOURCE + 12) = TAB_ICON_PIXELS;
	}

	if (options.defaultColumns) {
		AddContainer(tab, _(L"A"), Layout(0, 12, 0, TAB_BLOCKS));
		AddContainer(tab, _(L"B"), Layout(12, 12, 0, TAB_BLOCKS));
	}
	ResetLayout(tab);
	SET_VISIBLE(tab, 0);
	scriptTabs.push_back(tab);
	return STATUS::CREATED;
}

int __cdecl UiTabs::NativeNewTab(void* luaState) noexcept {
	try {
		std::string name;
		std::wstring wideName;
		if (!ReadString(luaState, 1, name) || !ValidName(name) || !Utf8ToWide(name, wideName))
			return Fail(luaState, _("bad argument #1 to 'new_tab' (tab name expected)"));
		TabOptions_t options;
		const TValue* columns = Argument(luaState, 3);
		const TValue* second = Argument(luaState, 2);
		if (second != nullptr && (second->type == ITYPE_FALSE || second->type == ITYPE_TRUE)) {
			columns = second;
		} else if (!ReadTextureId(luaState, 2, options.icon)) {
			return Fail(luaState, _("bad argument #2 to 'new_tab' (texture id expected)"));
		}
		options.defaultColumns = columns == nullptr || columns->type != ITYPE_FALSE;
		if (!ReadTabPlace(luaState, 4, options.place))
			return Fail(luaState, _("bad argument #4 to 'new_tab' (position: number from 1, \"first\" or \"last\" expected)"));
		switch (CreateTab(name, wideName, options)) {
		case STATUS::CREATED:
			return ReturnBoolean(luaState, true);
		case STATUS::EXISTS:
			return ReturnBoolean(luaState, false);
		case STATUS::NO_MENU:
			return Fail(luaState, _("the menu is not ready yet"));
		case STATUS::NO_SLOT:
			return Fail(luaState, _("no free tab slot (menu tab storage was not reserved)"));
		default:
			return Fail(luaState, _("out of memory"));
		}
	} catch (...) {
		return Fail(luaState, _("out of memory"));
	}
}

int __cdecl UiTabs::NativeColorPickerOpen(void* luaState) noexcept {
	const TValue* argument = Argument(luaState, 1);
	if (argument == nullptr || GET_TYPE(luaState, 1) != LUA_TYPE_NUMBER)
		return ReturnBoolean(luaState, false);
	double number = 0.0;
	std::memcpy(&number, argument, sizeof(number));
	const auto begin = *reinterpret_cast<const std::uintptr_t*>(0x43479760u);
	const auto end = *reinterpret_cast<const std::uintptr_t*>(0x43479764u);
	if (!std::isfinite(number) || number < 0.0 || begin == 0 || end <= begin || number >= static_cast<double>((end - begin) / 0x1C))
		return ReturnBoolean(luaState, false);
	const auto* picker = *reinterpret_cast<const std::uint8_t* const*>(begin + static_cast<std::uintptr_t>(number) * 0x1C);
	return ReturnBoolean(
		luaState, picker != nullptr && *reinterpret_cast<const std::uintptr_t*>(picker) == 0x43470274u && picker[0xA1] != 0);
}

int __cdecl UiTabs::NativeNewContainer(void* luaState) noexcept {
	try {
		std::string tabName;
		std::wstring wideTabName;
		std::string name;
		std::wstring wideName;
		if (!ReadString(luaState, 1, tabName) || !ValidName(tabName) || !Utf8ToWide(tabName, wideTabName))
			return Fail(luaState, _("bad argument #1 to 'new_container' (tab name expected)"));
		if (!ReadString(luaState, 2, name) || !ValidName(name) || !Utf8ToWide(name, wideName))
			return Fail(luaState, _("bad argument #2 to 'new_container' (container name expected)"));
		int x = 0, width = TAB_BLOCKS, y = 0, height = TAB_BLOCKS;
		if (!ReadBlocks(luaState, 3, x) || !ReadBlocks(luaState, 4, width) || !ReadBlocks(luaState, 5, y) ||
			!ReadBlocks(luaState, 6, height))
			return Fail(luaState, _("bad argument #3-#6 to 'new_container' (number from 0 to 24 expected)"));

		void* menu = Menu();
		if (menu == nullptr)
			return Fail(luaState, _("the menu is not ready yet"));
		void* tab = FindTab(menu, wideTabName);
		if (tab == nullptr)
			return Fail(luaState, _("tab not found"));
		if (FindContainer(tab, wideName) != nullptr)
			return ReturnBoolean(luaState, false);
		if (SpareSlots(tab, TAB_CHILDS_BEGIN) < 1)
			return Fail(luaState, _("no free container slot in this tab (only tabs made by new_tab have spare room)"));
		if (AddContainer(tab, wideName, Layout(x, width, y, height)) == nullptr)
			return Fail(luaState, _("out of memory"));
		ResetLayout(tab);
		return ReturnBoolean(luaState, true);
	} catch (...) {
		return Fail(luaState, _("out of memory"));
	}
}

bool UiTabs::ReadBoolean(void* luaState, int index, bool& value) noexcept {
	const TValue* argument = Argument(luaState, index);
	if (argument == nullptr || (argument->type != ITYPE_FALSE && argument->type != ITYPE_TRUE))
		return false;
	value = argument->type == ITYPE_TRUE;
	return true;
}

int __cdecl UiTabs::NativeCurrentTab(void* luaState) noexcept {
	void* menu = Menu();
	void* tab = menu ? TabAt(menu, At<std::uint32_t>(menu, MENU_CURRENT_TAB)) : nullptr;
	if (tab == nullptr) {
		PUSH_STRING(luaState, nullptr);
		return 1;
	}
	wchar_t buffer[NAME_BUFFER_SIZE / sizeof(wchar_t)]{};
	NAME_TO_WIDE(static_cast<std::uint8_t*>(tab) + OBJECT_NAME, reinterpret_cast<char*>(buffer), 64);
	buffer[NAME_BUFFER_SIZE / sizeof(wchar_t) - 1] = L'\0';
	char utf8[256]{};
	WideCharToMultiByte(CP_UTF8, 0, buffer, -1, utf8, sizeof(utf8) - 1, nullptr, nullptr);
	PUSH_STRING(luaState, utf8);
	return 1;
}

int __cdecl UiTabs::NativeSetTabVisible(void* luaState) noexcept {
	try {
		std::string name;
		std::wstring wideName;
		if (!ReadString(luaState, 1, name) || !ValidName(name) || !Utf8ToWide(name, wideName))
			return Fail(luaState, _("bad argument #1 to 'set_tab_visible' (tab name expected)"));
		bool visible = true;
		if (!ReadBoolean(luaState, 2, visible))
			return Fail(luaState, _("bad argument #2 to 'set_tab_visible' (boolean expected)"));
		void* menu = Menu();
		if (menu == nullptr)
			return Fail(luaState, _("the menu is not ready yet"));
		void* tab = FindTab(menu, wideName);
		if (tab == nullptr)
			return Fail(luaState, _("tab not found"));
		if (!visible && tab == TabAt(menu, LUA_TAB_INDEX))
			return Fail(luaState, _("the LUA tab cannot be hidden (it is where scripts are managed)"));
		if (!(visible ? ShowTab(menu, tab) : HideTab(menu, tab)))
			return Fail(luaState, _("out of memory"));
		return ReturnBoolean(luaState, true);
	} catch (...) {
		return Fail(luaState, _("out of memory"));
	}
}

int __cdecl UiTabs::NativeSetContainerVisible(void* luaState) noexcept {
	try {
		std::string tabName;
		std::wstring wideTabName;
		std::string name;
		std::wstring wideName;
		if (!ReadString(luaState, 1, tabName) || !ValidName(tabName) || !Utf8ToWide(tabName, wideTabName))
			return Fail(luaState, _("bad argument #1 to 'set_container_visible' (tab name expected)"));
		if (!ReadString(luaState, 2, name) || !ValidName(name) || !Utf8ToWide(name, wideName))
			return Fail(luaState, _("bad argument #2 to 'set_container_visible' (container name expected)"));
		bool visible = true;
		if (!ReadBoolean(luaState, 3, visible))
			return Fail(luaState, _("bad argument #3 to 'set_container_visible' (boolean expected)"));
		void* menu = Menu();
		if (menu == nullptr)
			return Fail(luaState, _("the menu is not ready yet"));
		void* tab = FindTab(menu, wideTabName);
		if (tab == nullptr)
			return Fail(luaState, _("tab not found"));
		void* container = FindContainer(tab, wideName);
		if (container == nullptr)
			return Fail(luaState, _("container not found"));
		if (!SetContainerVisible(container, visible))
			return Fail(luaState, _("out of memory"));
		return ReturnBoolean(luaState, true);
	} catch (...) {
		return Fail(luaState, _("out of memory"));
	}
}

void UiTabs::InstallUiWrapper(void* luaState) noexcept {
	if (installingWrapper)
		return;
	if (FIND_TABLE(luaState, LUA_REGISTRY_INDEX, _("_LOADED._G.skeetsdk"), 4) != nullptr)
		return;
	GET_FIELD(luaState, -1, _("_ui_wrapped"));
	const bool done = GET_TYPE(luaState, -1) == LUA_TYPE_BOOLEAN;
	SET_TOP(luaState, -3);
	if (done)
		return;
	installingWrapper = true;
	if (LOAD_BUFFER(luaState, UI_WRAPPER_SOURCE, sizeof(UI_WRAPPER_SOURCE) - 1, _("=skeetsdk")) == 0) {
		if (CALL_PROTECTED(luaState, 0, 0, 0) != 0) {
			SET_TOP(luaState, -2);
		}
	} else {
		SET_TOP(luaState, -2);
	}
	installingWrapper = false;
}

bool UiTabs::Install() noexcept {
	std::scoped_lock lock(hookState.mutex);
	if (hookState.installed)
		return true;
	if (!HasBytes(TAB_SWITCH_ADDRESS, TAB_SWITCH_PROLOGUE.data(), TAB_SWITCH_PROLOGUE.size()))
		return false;
	if (!InstallHook(hookState.teardownHook, LUA_TEARDOWN_ADDRESS, LUA_TEARDOWN_PROLOGUE, reinterpret_cast<const void*>(&LuaTeardownHook),
			hookState.originalTeardown))
		return false;
	hookState.installed = true;
	return true;
}

void UiTabs::Remove() noexcept {
	std::scoped_lock lock(hookState.mutex);
	if (!hookState.installed)
		return;
	RemoveHook(hookState.teardownHook);
	hookState.originalTeardown = nullptr;
	hookState.installed = false;
}

bool UiTabs::IsInstalled() noexcept {
	std::scoped_lock lock(hookState.mutex);
	return hookState.installed;
}

void UiTabs::HideOverflowIcons() noexcept {
	struct Blanked_t {
		void* tab;
		int icon[5];
	};

	static std::vector<Blanked_t> blanked;
	constexpr int FRAME_BOTTOM = 6;
	auto* menu = *reinterpret_cast<std::uint8_t**>(0x4347691Cu);
	if (menu == nullptr)
		return;
	const int height = At<int>(menu, 0x14 + 4);
	auto icon = [](void* tab) {
		return &At<int>(tab, TAB_ICON_TEXTURE_ID);
	};
	auto isBlank = [&](void* tab) {
		const int* i = icon(tab);
		return i[0] == 0 && i[3] == 0 && i[4] == 0;
	};

	blanked.erase(std::remove_if(blanked.begin(), blanked.end(),
					  [&](const Blanked_t& b) {
						  bool present = false;
						  ForEachTab(menu, [&](void* tab) {
							  present |= tab == b.tab;
						  });
						  return !present || !isBlank(b.tab);
					  }),
		blanked.end());
	ForEachTab(menu, [&](void* tab) {
		const auto it = std::find_if(blanked.begin(), blanked.end(), [&](const Blanked_t& b) {
			return b.tab == tab;
		});
		const bool overflows = !IsHiddenTab(tab) && IconY(tab) + TabStep(tab) > height - FRAME_BOTTOM;
		if (overflows && it == blanked.end() && !isBlank(tab)) {
			try {
				blanked.push_back({ tab, {} });
			} catch (...) {
				return;
			}
			std::memcpy(blanked.back().icon, icon(tab), sizeof(Blanked_t::icon));
			std::memset(icon(tab), 0, sizeof(Blanked_t::icon));
		} else if (!overflows && it != blanked.end()) {
			std::memcpy(icon(tab), it->icon, sizeof(Blanked_t::icon));
			blanked.erase(it);
		}
	});
}

bool UiTabs::AddSkinsPreview(void* menu) noexcept {
	if (previewContainer != nullptr)
		return true;
	if (menu == nullptr || !IsReadable(menu, MENU_SKINS_TAB + sizeof(void*)))
		return false;
	void* skins = At<void*>(menu, MENU_SKINS_TAB);
	if (skins == nullptr || !IsReadable(skins, TAB_CHILDS_END + 2 * sizeof(void*)))
		return false;
	const std::wstring name = _(L"Weapon preview");
	if ((previewContainer = FindContainer(skins, name)) != nullptr)
		return true;

	void* left = nullptr;
	auto* first = At<std::uint8_t*>(skins, TAB_CHILDS_BEGIN);
	auto* last = At<std::uint8_t*>(skins, TAB_CHILDS_END);
	if (first == nullptr || last <= first)
		return false;
	for (auto* slot = first; slot < last; slot += sizeof(void*)) {
		void* child = *reinterpret_cast<void**>(slot);
		if (child != nullptr &&
			(left == nullptr || (At<std::uint32_t>(child, CHILD_LAYOUT) & 0xFF) < (At<std::uint32_t>(left, CHILD_LAYOUT) & 0xFF))) {
			left = child;
		}
	}
	if (left == nullptr)
		return false;

	const std::uint32_t layout = At<std::uint32_t>(left, CHILD_LAYOUT);
	const int x = layout & 0xFF, width = (layout >> 8) & 0xFF, y = (layout >> 16) & 0xFF, height = layout >> 24;
	if (height < 12)
		return false;
	const int top = height * 5 / 8;
	const std::size_t children = static_cast<std::size_t>(last - first) / sizeof(void*);
	if (!ReservePointers(skins, TAB_CHILDS_BEGIN, children + CONTAINER_SLOTS_RESERVED))
		return false;
	At<std::uint32_t>(left, CHILD_LAYOUT) = Layout(x, width, y, top);
	previewContainer = AddContainer(skins, name, Layout(x, width, y + top, height - top));
	ResetLayout(skins);
	return previewContainer != nullptr;
}

void* UiTabs::PreviewContainer() noexcept {
	return previewContainer;
}

bool UiTabs::ReserveTabSlots(void* menu) noexcept {
	if (menu == nullptr || !IsReadable(menu, MENU_TABS_END + sizeof(void*) + sizeof(void*)))
		return false;
	const auto* first = At<std::uint8_t*>(menu, MENU_TABS_BEGIN);
	const auto* last = At<std::uint8_t*>(menu, MENU_TABS_END);
	if (first == nullptr || last <= first || static_cast<std::size_t>(last - first) / sizeof(void*) > 64)
		return false;
	if (!ReservePointers(menu, MENU_TABS_BEGIN, TAB_SLOTS_RESERVED))
		return false;
	knownMenu = menu;
	return true;
}

void UiTabs::RegisterLuaApi(void* luaState) noexcept {
	if (FIND_TABLE(luaState, LUA_REGISTRY_INDEX, _("_LOADED._G.skeetsdk"), 4) != nullptr)
		return;
	{
		const auto* image = reinterpret_cast<const std::uint8_t*>(&__ImageBase);
		const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(image + __ImageBase.e_lfanew);
		const std::time_t linked = nt->FileHeader.TimeDateStamp;
		std::tm local{};
		char stamp[32]{};
		if (localtime_s(&local, &linked) == 0) {
			std::strftime(stamp, sizeof(stamp), _("%Y-%m-%d %H:%M:%S"), &local);
		} else {
			strcpy_s(stamp, _("?"));
		}
		PUSH_STRING(luaState, stamp);
		SET_FIELD(luaState, -2, _("build"));
	}
	GET_FIELD(luaState, -1, _("resolver_info"));
	const bool registered = GET_TYPE(luaState, -1) == LUA_TYPE_FUNCTION;
	SET_TOP(luaState, -2);
	if (registered) {
		SET_TOP(luaState, -2);
		InstallUiWrapper(luaState);
		return;
	}
	PUSH_CCLOSURE(luaState, &NativeNewTab, 0);
	SET_FIELD(luaState, -2, _("new_tab"));
	PUSH_CCLOSURE(luaState, &NativeNewContainer, 0);
	SET_FIELD(luaState, -2, _("new_container"));
	PUSH_CCLOSURE(luaState, &MenuAnim::NativePreviewRect, 0);
	SET_FIELD(luaState, -2, _("preview_rect"));
	PUSH_CCLOSURE(luaState, &GloveTint::NativeGloveTint, 0);
	SET_FIELD(luaState, -2, _("glove_tint"));
	PUSH_CCLOSURE(luaState, &GloveTint::NativeGloveCurrent, 0);
	SET_FIELD(luaState, -2, _("glove_current"));
	PUSH_CCLOSURE(luaState, &GloveTint::NativeGloveOverlay, 0);
	SET_FIELD(luaState, -2, _("glove_overlay"));
	PUSH_CCLOSURE(luaState, &GloveTint::NativeGloveBrowsePng, 0);
	SET_FIELD(luaState, -2, _("glove_browse_png"));
	PUSH_CCLOSURE(luaState, &GloveTint::NativeGloveBrowsedPng, 0);
	SET_FIELD(luaState, -2, _("glove_browsed_png"));
	PUSH_CCLOSURE(luaState, &GloveTint::NativePasteText, 0);
	SET_FIELD(luaState, -2, _("paste_text"));
	PUSH_CCLOSURE(luaState, &GloveTint::NativeGloveHd, 0);
	SET_FIELD(luaState, -2, _("glove_hd"));
	PUSH_CCLOSURE(luaState, &GloveTint::NativeGloveClean, 0);
	SET_FIELD(luaState, -2, _("glove_clean"));
	PUSH_CCLOSURE(luaState, &GloveTint::NativeGloveRefresh, 0);
	SET_FIELD(luaState, -2, _("glove_refresh"));
	PUSH_CCLOSURE(luaState, &GloveTint::NativeGloveCs2Pattern, 0);
	SET_FIELD(luaState, -2, _("glove_cs2_pattern"));
	PUSH_CCLOSURE(luaState, &NativeColorPickerOpen, 0);
	SET_FIELD(luaState, -2, _("color_picker_open"));
	PUSH_CCLOSURE(luaState, &Rage::NativeOverride, 0);
	SET_FIELD(luaState, -2, _("rage_override"));
	PUSH_CCLOSURE(luaState, &Rage::NativeLastShot, 0);
	SET_FIELD(luaState, -2, _("rage_last_shot"));
	PUSH_CCLOSURE(luaState, &Rage::NativeRageMode, 0);
	SET_FIELD(luaState, -2, _("rage_mode"));
	PUSH_CCLOSURE(luaState, &Rage::NativeManualFire, 0);
	SET_FIELD(luaState, -2, _("rage_manual_fire"));
	PUSH_CCLOSURE(luaState, &Rage::NativeForceShot, 0);
	SET_FIELD(luaState, -2, _("rage_force_shot"));
	PUSH_CCLOSURE(luaState, &Rage::NativeRageStatus, 0);
	SET_FIELD(luaState, -2, _("rage_status"));
	PUSH_CCLOSURE(luaState, &Rage::NativeCmdShootPos, 0);
	SET_FIELD(luaState, -2, _("rage_cmd_shoot_pos"));
	PUSH_CCLOSURE(luaState, &Rage::NativeStandingProbe, 0);
	SET_FIELD(luaState, -2, _("rage_standing_probe"));
	PUSH_CCLOSURE(luaState, &Rage::NativeHoldChoke, 0);
	SET_FIELD(luaState, -2, _("rage_hold_choke"));
	PUSH_CCLOSURE(luaState, &Rage::NativeMassiveFake, 0);
	SET_FIELD(luaState, -2, _("massive_fake"));
	PUSH_CCLOSURE(luaState, &Rage::NativeFakewalk, 0);
	SET_FIELD(luaState, -2, _("fakewalk"));
	PUSH_CCLOSURE(luaState, &Rage::NativeSkeetState, 0);
	SET_FIELD(luaState, -2, _("rage_skeet_state"));
	PUSH_CCLOSURE(luaState, &Rage::NativeScopeOnFail, 0);
	SET_FIELD(luaState, -2, _("rage_scope_on_fail"));
	PUSH_CCLOSURE(luaState, &Rage::NativeHcSeeds, 0);
	SET_FIELD(luaState, -2, _("rage_hc_seeds"));
	PUSH_CCLOSURE(luaState, &Rage::NativeHcBench, 0);
	SET_FIELD(luaState, -2, _("rage_hc_bench"));
	PUSH_CCLOSURE(luaState, &Rage::NativeExploitState, 0);
	SET_FIELD(luaState, -2, _("exploit_state"));
	PUSH_CCLOSURE(luaState, &PlayerPreview::NativePlayerPreview, 0);
	SET_FIELD(luaState, -2, _("player_preview"));
	PUSH_CCLOSURE(luaState, &PlayerPreview::NativePlayerPreviewSize, 0);
	SET_FIELD(luaState, -2, _("player_preview_size"));
	PUSH_CCLOSURE(luaState, &FeatureBinds::NativeBinds, 0);
	SET_FIELD(luaState, -2, _("binds"));
	PUSH_CCLOSURE(luaState, &FeatureBinds::NativeSetTooltip, 0);
	SET_FIELD(luaState, -2, _("set_tooltip"));
	PUSH_CCLOSURE(luaState, &GrenadeCamera::NativeGrenadeLanding, 0);
	SET_FIELD(luaState, -2, _("grenade_landing"));
	PUSH_CCLOSURE(luaState, &GrenadeCamera::NativeGrenadeCamera, 0);
	SET_FIELD(luaState, -2, _("grenade_camera"));
	PUSH_CCLOSURE(luaState, &GrenadeCamera::NativeGrenadeCameraPath, 0);
	SET_FIELD(luaState, -2, _("grenade_camera_path"));
	PUSH_CCLOSURE(luaState, &GrenadeCamera::NativeSnapToCorner, 0);
	SET_FIELD(luaState, -2, _("snap_to_corner"));
	PUSH_CCLOSURE(luaState, &GloveTint::NativeModelPacks, 0);
	SET_FIELD(luaState, -2, _("model_packs"));
	PUSH_CCLOSURE(luaState, &GloveTint::NativeModelPacksMount, 0);
	SET_FIELD(luaState, -2, _("model_packs_mount"));
	PUSH_CCLOSURE(luaState, &GloveTint::NativeModelPacksResolve, 0);
	SET_FIELD(luaState, -2, _("model_packs_resolve"));
	PUSH_CCLOSURE(luaState, &DebugServer::NativeDebugPoll, 0);
	SET_FIELD(luaState, -2, _("debug_poll"));
	PUSH_CCLOSURE(luaState, &DebugServer::NativeDebugReply, 0);
	SET_FIELD(luaState, -2, _("debug_reply"));
	PUSH_CCLOSURE(luaState, &NativeSetTabVisible, 0);
	SET_FIELD(luaState, -2, _("set_tab_visible"));
	PUSH_CCLOSURE(luaState, &NativeCurrentTab, 0);
	SET_FIELD(luaState, -2, _("current_tab"));
	PUSH_CCLOSURE(luaState, &NativeSetContainerVisible, 0);
	SET_FIELD(luaState, -2, _("set_container_visible"));
	PUSH_CCLOSURE(luaState, &Inventory::NativeReady, 0);
	SET_FIELD(luaState, -2, _("inventory_ready"));
	PUSH_CCLOSURE(luaState, &Inventory::NativeAdd, 0);
	SET_FIELD(luaState, -2, _("inventory_add"));
	PUSH_CCLOSURE(luaState, &Inventory::NativeRemove, 0);
	SET_FIELD(luaState, -2, _("inventory_remove"));
	PUSH_CCLOSURE(luaState, &Inventory::NativeEquip, 0);
	SET_FIELD(luaState, -2, _("inventory_equip"));
	PUSH_CCLOSURE(luaState, &Inventory::NativeItems, 0);
	SET_FIELD(luaState, -2, _("inventory_items"));
	PUSH_CCLOSURE(luaState, &Rage::NativeNetInfo, 0);
	SET_FIELD(luaState, -2, _("net_info"));
	PUSH_CCLOSURE(luaState, &RendererBlur::NativeGlass, 0);
	SET_FIELD(luaState, -2, _("glass"));
	PUSH_CCLOSURE(luaState, &RendererBlur::NativeGlyph, 0);
	SET_FIELD(luaState, -2, _("glyph"));
	PUSH_CCLOSURE(luaState, &RendererBlur::NativeSnow, 0);
	SET_FIELD(luaState, -2, _("snow"));
	PUSH_CCLOSURE(luaState, &RendererBlur::NativeCursor, 0);
	SET_FIELD(luaState, -2, _("cursor"));
	PUSH_CCLOSURE(luaState, &RendererBlur::NativeProcAddress, 0);
	SET_FIELD(luaState, -2, _("proc_address"));
	PUSH_CCLOSURE(luaState, &Rage::NativeTargetDamage, 0);
	SET_FIELD(luaState, -2, _("rage_target_damage"));
	PUSH_CCLOSURE(luaState, &Rage::NativeServerHitboxes, 0);
	SET_FIELD(luaState, -2, _("server_hitboxes"));
	PUSH_CCLOSURE(luaState, &GloveTint::NativeWorldColor, 0);
	SET_FIELD(luaState, -2, _("world_color"));
	PUSH_CCLOSURE(luaState, &Inventory::NativeAgentSet, 0);
	SET_FIELD(luaState, -2, _("agent_set"));
	PUSH_CCLOSURE(luaState, &Rage::NativeFakeLatency, 0);
	SET_FIELD(luaState, -2, _("fake_latency"));
	PUSH_CCLOSURE(luaState, &EspStyles::NativeEspStyle, 0);
	SET_FIELD(luaState, -2, _("esp_style"));
	PUSH_CCLOSURE(luaState, &EspStyles::NativeEspFlagMask, 0);
	SET_FIELD(luaState, -2, _("esp_flag_mask"));
	PUSH_CCLOSURE(luaState, &Rage::NativeDtShotTicks, 0);
	SET_FIELD(luaState, -2, _("dt_shot_ticks"));
	PUSH_CCLOSURE(luaState, &Rage::NativeDischargeStop, 0);
	SET_FIELD(luaState, -2, _("discharge_stop"));
	PUSH_CCLOSURE(luaState, &EspStyles::NativeListFiles, 0);
	SET_FIELD(luaState, -2, _("list_files"));
	PUSH_CCLOSURE(luaState, &EspStyles::NativeOpenPath, 0);
	SET_FIELD(luaState, -2, _("open_path"));
	PUSH_CCLOSURE(luaState, &EspStyles::NativeSteamAvatar, 0);
	SET_FIELD(luaState, -2, _("steam_avatar"));
	PUSH_CCLOSURE(luaState, &EspStyles::NativeUiMove, 0);
	SET_FIELD(luaState, -2, _("ui_move"));
	PUSH_CCLOSURE(luaState, &EspStyles::NativeGlowVisible, 0);
	SET_FIELD(luaState, -2, _("glow_visible"));
	PUSH_CCLOSURE(luaState, &EspStyles::NativeGlowStyle, 0);
	SET_FIELD(luaState, -2, _("glow_style"));
	PUSH_CCLOSURE(luaState, &EspStyles::NativeHitSoundMute, 0);
	SET_FIELD(luaState, -2, _("hit_sound_mute"));
	PUSH_CCLOSURE(luaState, &ChamsExtra::NativeChamsMaterial, 0);
	SET_FIELD(luaState, -2, _("chams_material"));
	PUSH_CCLOSURE(luaState, &ChamsExtra::NativeChamsExtend, 0);
	SET_FIELD(luaState, -2, _("chams_extend"));
	PUSH_CCLOSURE(luaState, &Inventory::NativeAgentDef, 0);
	SET_FIELD(luaState, -2, _("agent_def"));
	PUSH_CCLOSURE(luaState, &SkinModels::NativeRows, 0);
	SET_FIELD(luaState, -2, _("skin_model_rows"));
	PUSH_CCLOSURE(luaState, &SkinModels::NativeChoice, 0);
	SET_FIELD(luaState, -2, _("skin_model"));
	PUSH_CCLOSURE(luaState, &Rage::NativeResolverInfo, 0);
	SET_FIELD(luaState, -2, _("resolver_info"));
	if (FIND_TABLE(luaState, LUA_REGISTRY_INDEX, _("_LOADED"), 16) == nullptr) {
		PUSH_VALUE(luaState, -2);
		SET_FIELD(luaState, -2, _("skeetsdk"));
		SET_TOP(luaState, -2);
	}
	SET_TOP(luaState, -2);
	InstallUiWrapper(luaState);
}
