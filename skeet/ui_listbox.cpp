#include "ui_listbox.hpp"

bool UiListbox::IsReadable(const void* address, std::size_t size) noexcept {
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

void UiListbox::CallVirtual(void* object, std::size_t slot) noexcept {
	(*reinterpret_cast<VirtualFn**>(object))[slot](object);
}

std::size_t UiListbox::ItemCount(void* listbox) noexcept {
	const std::uint8_t* first = At<std::uint8_t*>(listbox, LISTBOX_ITEMS);
	const std::uint8_t* last = At<std::uint8_t*>(listbox, LISTBOX_ITEMS + sizeof(void*));
	if (first == nullptr || last < first)
		return 0;
	return static_cast<std::size_t>(last - first) / LISTBOX_ITEM_SIZE;
}

void UiListbox::FitRows(void* listbox) noexcept {
	const int row = At<int>(listbox, LISTBOX_ROW_HEIGHT);
	if (row <= 0)
		return;
	const int search = At<std::uint8_t>(listbox, LISTBOX_SEARCH) != 0 ? 1 : 0;
	const int rows = static_cast<int>(std::clamp<std::size_t>(ItemCount(listbox), 1, MAX_FITTED_ROWS));
	At<int>(listbox, CONTROL_SIZE + 4) = (rows + search) * row;
	At<int>(listbox, CONTROL_DEFAULT_SIZE + 4) = (rows + search) * LISTBOX_ROW_PIXELS;
	At<int>(listbox, LISTBOX_ROWS) = rows;
	At<std::uint8_t>(listbox, LISTBOX_SCROLLBAR) = 0;
	At<int>(listbox, LISTBOX_SCROLL) = 0;
}

void __fastcall UiListbox::ApplyScaleFitted(void* listbox, void*) noexcept {
	applyScaleListbox(listbox);
	FitRows(listbox);
}

bool UiListbox::PrepareFittedVtable() noexcept {
	if (fittedVtableReady)
		return true;
	const auto* listbox = reinterpret_cast<void* const*>(LISTBOX_VTABLE);
	if (!IsReadable(listbox - 1, (LISTBOX_VTABLE_SLOTS + 1) * sizeof(void*)))
		return false;
	std::copy(listbox - 1, listbox + LISTBOX_VTABLE_SLOTS, fittedVtableStorage.begin());
	applyScaleListbox = reinterpret_cast<VirtualFn>(listbox[VTABLE_APPLY_SCALE]);
	fittedVtableStorage[1 + VTABLE_APPLY_SCALE] = reinterpret_cast<void*>(&ApplyScaleFitted);
	fittedVtableReady = true;
	return true;
}

void* UiListbox::ControlAt(unsigned reference) noexcept {
	const auto* records = reinterpret_cast<std::uint8_t* const*>(CONTROL_RECORDS);
	if (!IsReadable(records, 2 * sizeof(void*)))
		return nullptr;
	const std::uint8_t* first = records[0];
	const std::uint8_t* last = records[1];
	if (first == nullptr || last < first || reference >= static_cast<std::size_t>(last - first) / CONTROL_RECORD_SIZE)
		return nullptr;
	const std::uint8_t* record = first + reference * CONTROL_RECORD_SIZE;
	if (!IsReadable(record, sizeof(void*)))
		return nullptr;
	void* control = *reinterpret_cast<void* const*>(record);
	return IsReadable(control, LISTBOX_OBJECT_SIZE) ? control : nullptr;
}

UiListbox::STATUS UiListbox::Fit(void* control) noexcept {
	const auto* vtable = VtableOf(control);
	if (At<std::uint8_t>(control, CONTROL_TYPE) != TYPE_LISTBOX ||
		(vtable != reinterpret_cast<void* const*>(LISTBOX_VTABLE) && vtable != FittedVtable()))
		return STATUS::NOT_LISTBOX;
	if (vtable != FittedVtable()) {
		if (!PrepareFittedVtable())
			return STATUS::NO_VTABLE;
		*static_cast<void* const**>(control) = FittedVtable();
	}
	FitRows(control);
	void* container = At<void*>(control, CONTROL_PARENT);
	if (container != nullptr) {
		CallVirtual(container, VTABLE_LAYOUT);
	}
	return STATUS::DONE;
}

const UiListbox::TValue* UiListbox::Argument(void* luaState, int index) noexcept {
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

bool UiListbox::ReadReference(void* luaState, int index, unsigned& value) noexcept {
	const TValue* argument = Argument(luaState, index);
	if (argument == nullptr || GET_TYPE(luaState, index) != LUA_TYPE_NUMBER)
		return false;
	double number = 0.0;
	std::memcpy(&number, argument, sizeof(number));
	if (!std::isfinite(number) || number != std::floor(number) || number < 0.0 ||
		number > static_cast<double>(std::numeric_limits<int>::max()))
		return false;
	value = static_cast<unsigned>(number);
	return true;
}

int UiListbox::ReturnTrue(void* luaState) noexcept {
	auto** top = reinterpret_cast<TValue**>(static_cast<std::uint8_t*>(luaState) + 0x14);
	(*top)->value = 0;
	(*top)->type = ITYPE_TRUE;
	++*top;
	return 1;
}

int __cdecl UiListbox::NativeFitListbox(void* luaState) noexcept {
	unsigned reference = 0;
	void* control = nullptr;
	if (!ReadReference(luaState, 1, reference) || (control = ControlAt(reference)) == nullptr)
		return Fail(luaState, _("bad argument #1 to '_fit_listbox' (listbox reference expected)"));
	switch (Fit(control)) {
	case STATUS::DONE:
		return ReturnTrue(luaState);
	case STATUS::NOT_LISTBOX:
		return Fail(luaState, _("bad argument #1 to '_fit_listbox' (listbox reference expected)"));
	default:
		return Fail(luaState, _("the listbox's vtable is not where it should be"));
	}
}

void UiListbox::InstallUiWrapper(void* luaState) noexcept {
	if (installingWrapper)
		return;
	if (FIND_TABLE(luaState, LUA_REGISTRY_INDEX, _("_LOADED._G.skeetsdk"), 4) != nullptr)
		return;
	GET_FIELD(luaState, -1, _("_listbox_wrapped"));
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

void UiListbox::RegisterLuaApi(void* luaState) noexcept {
	if (FIND_TABLE(luaState, LUA_REGISTRY_INDEX, _("_LOADED._G.skeetsdk"), 4) != nullptr)
		return;
	GET_FIELD(luaState, -1, _("_fit_listbox"));
	const bool registered = GET_TYPE(luaState, -1) == LUA_TYPE_FUNCTION;
	SET_TOP(luaState, -2);
	if (!registered) {
		PUSH_CCLOSURE(luaState, &NativeFitListbox, 0);
		SET_FIELD(luaState, -2, _("_fit_listbox"));
	}
	SET_TOP(luaState, -2);
	InstallUiWrapper(luaState);
}
