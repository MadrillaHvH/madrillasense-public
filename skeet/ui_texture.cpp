#include "ui_texture.hpp"

bool UiTexture::IsReadable(const void* address, std::size_t size) noexcept {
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

void UiTexture::CallVirtual(void* object, std::size_t slot) noexcept {
	(*reinterpret_cast<VirtualFn**>(object))[slot](object);
}

std::vector<UiTexture::TextureControl_t>::iterator UiTexture::FindTexture(void* control) noexcept {
	return std::find_if(textureControls.begin(), textureControls.end(), [&](const TextureControl_t& entry) {
		return entry.control == control;
	});
}

void __fastcall UiTexture::RenderTexture(void* control, void*, void* renderer, const int* origin) noexcept {
	int texture = -1;
	AcquireSRWLockShared(&registryLock);
	const auto it = FindTexture(control);
	if (it != textureControls.end()) {
		texture = it->texture;
	}
	ReleaseSRWLockShared(&registryLock);

	const int width = At<int>(control, CONTROL_SIZE);
	const int height = At<int>(control, CONTROL_SIZE + 4);
	if (texture < 0 || width <= 0 || height <= 0 || renderer == nullptr || origin == nullptr)
		return;
	const std::uint32_t color = At<std::uint8_t>(control, CONTROL_EDITABLE) != 0 ? COLOR_ENABLED : COLOR_DISABLED;
	const auto draw = reinterpret_cast<DrawTextureFn>((*static_cast<void***>(renderer))[RENDERER_TEXTURE_SLOT]);
	draw(renderer, texture, origin[0] + At<int>(control, CONTROL_POS), origin[1] + At<int>(control, CONTROL_POS + 4), color, 0, 0, width,
		height, TEXTURE_MODE_FILL, 1.0f);
}

void* __fastcall UiTexture::DestroyTexture(void* control, void*, int flags) noexcept {
	AcquireSRWLockExclusive(&registryLock);
	const auto it = FindTexture(control);
	if (it != textureControls.end()) {
		textureControls.erase(it);
	}
	ReleaseSRWLockExclusive(&registryLock);
	return destroyLabel(control, flags);
}

bool UiTexture::PrepareTextureVtable() noexcept {
	if (textureVtableReady)
		return true;
	const auto* label = reinterpret_cast<void* const*>(LABEL_VTABLE);
	if (!IsReadable(label - 1, (LABEL_VTABLE_SLOTS + 1) * sizeof(void*)))
		return false;
	std::copy(label - 1, label + LABEL_VTABLE_SLOTS, textureVtableStorage.begin());
	destroyLabel = reinterpret_cast<DestroyFn>(label[VTABLE_DESTROY]);
	textureVtableStorage[1 + VTABLE_DESTROY] = reinterpret_cast<void*>(&DestroyTexture);
	textureVtableStorage[1 + VTABLE_RENDER] = reinterpret_cast<void*>(&RenderTexture);
	textureVtableReady = true;
	return true;
}

void* UiTexture::ControlAt(unsigned reference) noexcept {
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
	return IsReadable(control, LABEL_OBJECT_SIZE) ? control : nullptr;
}

void UiTexture::Resize(void* control, int width, int height) noexcept {
	At<int>(control, LABEL_DEFAULT_SIZE) = width;
	At<int>(control, LABEL_DEFAULT_SIZE + 4) = height;
	CallVirtual(control, VTABLE_APPLY_SCALE);
	void* container = At<void*>(control, CONTROL_PARENT);
	if (container != nullptr) {
		CallVirtual(container, VTABLE_LAYOUT);
	}
}

UiTexture::STATUS UiTexture::MakeTexture(void* control, int texture, int width, int height) noexcept {
	if (VtableOf(control) != reinterpret_cast<void* const*>(LABEL_VTABLE) || At<std::uint8_t>(control, CONTROL_TYPE) != TYPE_LABEL)
		return STATUS::NOT_LABEL;
	STATUS status = STATUS::DONE;
	AcquireSRWLockExclusive(&registryLock);
	if (!PrepareTextureVtable()) {
		status = STATUS::NO_VTABLE;
	} else {
		try {
			const auto it = FindTexture(control);
			if (it != textureControls.end()) {
				it->texture = texture;
			} else {
				textureControls.push_back({ control, texture });
			}
			*static_cast<void* const**>(control) = TextureVtable();
		} catch (...) {
			status = STATUS::NO_MEMORY;
		}
	}
	ReleaseSRWLockExclusive(&registryLock);
	if (status == STATUS::DONE) {
		Resize(control, width, height);
	}
	return status;
}

UiTexture::STATUS UiTexture::SetTexture(void* control, int texture, std::optional<std::array<int, 2>> size) noexcept {
	if (VtableOf(control) != TextureVtable())
		return STATUS::NOT_TEXTURE;
	AcquireSRWLockExclusive(&registryLock);
	const auto it = FindTexture(control);
	const bool found = it != textureControls.end();
	if (found) {
		it->texture = texture;
	}
	ReleaseSRWLockExclusive(&registryLock);
	if (!found)
		return STATUS::NOT_TEXTURE;
	if (size) {
		Resize(control, (*size)[0], (*size)[1]);
	}
	return STATUS::DONE;
}

const UiTexture::TValue* UiTexture::Argument(void* luaState, int index) noexcept {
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

bool UiTexture::ReadWhole(void* luaState, int index, int minimum, int maximum, int& value) noexcept {
	const TValue* argument = Argument(luaState, index);
	if (argument == nullptr || GET_TYPE(luaState, index) != LUA_TYPE_NUMBER)
		return false;
	double number = 0.0;
	std::memcpy(&number, argument, sizeof(number));
	if (!std::isfinite(number) || number != std::floor(number) || number < minimum || number > maximum)
		return false;
	value = static_cast<int>(number);
	return true;
}

int UiTexture::ReturnTrue(void* luaState) noexcept {
	auto** top = reinterpret_cast<TValue**>(static_cast<std::uint8_t*>(luaState) + 0x14);
	(*top)->value = 0;
	(*top)->type = ITYPE_TRUE;
	++*top;
	return 1;
}

int UiTexture::Report(void* luaState, STATUS status) noexcept {
	switch (status) {
	case STATUS::DONE:
		return ReturnTrue(luaState);
	case STATUS::NOT_LABEL:
		return Fail(luaState, _("the reference is not a label made by ui.new_label"));
	case STATUS::NOT_TEXTURE:
		return Fail(luaState, _("bad argument #1 to 'set_texture' (reference from ui.new_texture expected)"));
	case STATUS::NO_VTABLE:
		return Fail(luaState, _("the label's vtable is not where it should be"));
	default:
		return Fail(luaState, _("out of memory"));
	}
}

int __cdecl UiTexture::NativeMakeTexture(void* luaState) noexcept {
	int texture = 0, width = 0, height = 0;
	if (!ReadWhole(luaState, 2, 0, MAX_TEXTURE_ID, texture))
		return Fail(luaState, _("bad argument #3 to 'new_texture' (texture id expected)"));
	if (!ReadWhole(luaState, 3, 1, MAX_TEXTURE_PIXELS, width))
		return Fail(luaState, _("bad argument #4 to 'new_texture' (width from 1 to 4096 expected)"));
	if (!ReadWhole(luaState, 4, 1, MAX_TEXTURE_PIXELS, height))
		return Fail(luaState, _("bad argument #5 to 'new_texture' (height from 1 to 4096 expected)"));
	if (IsAbsent(luaState, 1))
		return ReturnTrue(luaState);
	int reference = 0;
	void* control = nullptr;
	if (!ReadWhole(luaState, 1, 0, MAX_REFERENCE, reference) || (control = ControlAt(static_cast<unsigned>(reference))) == nullptr)
		return Fail(luaState, _("the label made for the texture has no control"));
	return Report(luaState, MakeTexture(control, texture, width, height));
}

int __cdecl UiTexture::NativeSetTexture(void* luaState) noexcept {
	int reference = 0, texture = 0;
	void* control = nullptr;
	if (!ReadWhole(luaState, 1, 0, MAX_REFERENCE, reference) || (control = ControlAt(static_cast<unsigned>(reference))) == nullptr)
		return Report(luaState, STATUS::NOT_TEXTURE);
	if (!ReadWhole(luaState, 2, 0, MAX_TEXTURE_ID, texture))
		return Fail(luaState, _("bad argument #2 to 'set_texture' (texture id expected)"));
	std::optional<std::array<int, 2>> size;
	if (!IsAbsent(luaState, 3) || !IsAbsent(luaState, 4)) {
		std::array<int, 2> pixels{};
		if (!ReadWhole(luaState, 3, 1, MAX_TEXTURE_PIXELS, pixels[0]))
			return Fail(luaState, _("bad argument #3 to 'set_texture' (width from 1 to 4096 expected)"));
		if (!ReadWhole(luaState, 4, 1, MAX_TEXTURE_PIXELS, pixels[1]))
			return Fail(luaState, _("bad argument #4 to 'set_texture' (height from 1 to 4096 expected)"));
		size = pixels;
	}
	return Report(luaState, SetTexture(control, texture, size));
}

void UiTexture::InstallUiWrapper(void* luaState) noexcept {
	if (installingWrapper)
		return;
	if (FIND_TABLE(luaState, LUA_REGISTRY_INDEX, _("_LOADED._G.skeetsdk"), 4) != nullptr)
		return;
	GET_FIELD(luaState, -1, _("_texture_wrapped"));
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

void UiTexture::RegisterLuaApi(void* luaState) noexcept {
	if (FIND_TABLE(luaState, LUA_REGISTRY_INDEX, _("_LOADED._G.skeetsdk"), 4) != nullptr)
		return;
	GET_FIELD(luaState, -1, _("set_texture"));
	const bool registered = GET_TYPE(luaState, -1) == LUA_TYPE_FUNCTION;
	SET_TOP(luaState, -2);
	if (!registered) {
		PUSH_CCLOSURE(luaState, &NativeMakeTexture, 0);
		SET_FIELD(luaState, -2, _("_make_texture"));
		PUSH_CCLOSURE(luaState, &NativeSetTexture, 0);
		SET_FIELD(luaState, -2, _("set_texture"));
	}
	SET_TOP(luaState, -2);
	InstallUiWrapper(luaState);
}
