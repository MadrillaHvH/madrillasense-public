#include "ui_children.hpp"

void UiChildren::Fill(void* container, ChildList_t* out, bool visibleOnly, Overflow_t& overflow, std::uintptr_t comparator) noexcept {
	auto** const first = At<void**>(container, CONTAINER_CHILDREN_BEGIN);
	auto** const last = At<void**>(container, CONTAINER_CHILDREN_END);

	std::size_t count = 0;
	for (auto** child = first; child != last; ++child) {
		if (!visibleOnly || At<std::uint8_t>(*child, VISIBLE_FLAG_OFFSET) != 0) {
			++count;
		}
	}

	void** slots = out->slots;
	std::size_t capacity = STACK_SLOTS;
	if (count > STACK_SLOTS) {
		auto& buffer = overflow.buffers[overflow.next];
		overflow.next = (overflow.next + 1) % BUFFERS_PER_FILLER;
		try {
			if (buffer.size() < count) {
				buffer.resize(count);
			}
			slots = buffer.data();
			capacity = count;
		} catch (...) {
			count = STACK_SLOTS;
		}
	}

	void** end = slots;
	for (auto** child = first; child != last && static_cast<std::size_t>(end - slots) < count; ++child) {
		if (!visibleOnly || At<std::uint8_t>(*child, VISIBLE_FLAG_OFFSET) != 0) {
			*end++ = *child;
		}
	}

	out->begin = slots;
	out->end = end;
	out->capacity = slots + capacity;
	SORT(out->begin, out->end, comparator);
}

UiChildren::ChildList_t* __fastcall UiChildren::FillForInput(void* container, void*, ChildList_t* out) noexcept {
	Fill(container, out, false, inputOverflow, INPUT_COMPARATOR_ADDRESS);
	return out;
}

UiChildren::ChildList_t* __fastcall UiChildren::FillForRender(void* container, void*, ChildList_t* out) noexcept {
	Fill(container, out, true, renderOverflow, RENDER_COMPARATOR_ADDRESS);
	return out;
}

bool UiChildren::IsReadable(const void* address, std::size_t size) noexcept {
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

bool UiChildren::WriteCode(std::uintptr_t address, const std::uint8_t* bytes, std::size_t size) noexcept {
	auto* target = reinterpret_cast<std::uint8_t*>(address);
	DWORD oldProtection{};
	if (!VirtualProtect(target, size, PAGE_EXECUTE_READWRITE, &oldProtection))
		return false;
	std::memcpy(target, bytes, size);
	DWORD ignored{};
	VirtualProtect(target, size, oldProtection, &ignored);
	FlushInstructionCache(GetCurrentProcess(), target, size);
	return true;
}

bool UiChildren::WriteJump(std::uintptr_t address, const void* destination, std::array<std::uint8_t, JUMP_SIZE>& original) noexcept {
	std::array<std::uint8_t, JUMP_SIZE> jump{ 0xE9 };
	const auto relative = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(destination) - (address + JUMP_SIZE));
	std::memcpy(jump.data() + 1, &relative, sizeof(relative));
	std::memcpy(original.data(), reinterpret_cast<const void*>(address), JUMP_SIZE);
	return WriteCode(address, jump.data(), JUMP_SIZE);
}

bool UiChildren::Install() noexcept {
	std::scoped_lock lock(patchState.mutex);
	if (patchState.installed)
		return true;
	if (!HasBytes(INPUT_FILLER_ADDRESS, INPUT_FILLER_PROLOGUE) || !HasBytes(RENDER_FILLER_ADDRESS, RENDER_FILLER_PROLOGUE))
		return false;
	if (!WriteJump(INPUT_FILLER_ADDRESS, reinterpret_cast<const void*>(&FillForInput), patchState.inputOriginal))
		return false;
	if (!WriteJump(RENDER_FILLER_ADDRESS, reinterpret_cast<const void*>(&FillForRender), patchState.renderOriginal)) {
		WriteCode(INPUT_FILLER_ADDRESS, patchState.inputOriginal.data(), JUMP_SIZE);
		return false;
	}
	patchState.installed = true;
	return true;
}

void UiChildren::Remove() noexcept {
	std::scoped_lock lock(patchState.mutex);
	if (!patchState.installed)
		return;
	WriteCode(INPUT_FILLER_ADDRESS, patchState.inputOriginal.data(), JUMP_SIZE);
	WriteCode(RENDER_FILLER_ADDRESS, patchState.renderOriginal.data(), JUMP_SIZE);
	patchState.installed = false;
}

bool UiChildren::IsInstalled() noexcept {
	std::scoped_lock lock(patchState.mutex);
	return patchState.installed;
}
