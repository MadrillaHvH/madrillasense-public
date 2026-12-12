#include "voice_message.hpp"
#include "rage_engine.hpp"
#include "shared_esp.hpp"

void VoiceMessage::Capture(const std::uint8_t* message) noexcept {
	const auto* voiceData = At<const std::uint8_t*>(message, INCOMING_VOICE_DATA);
	const std::uint32_t size = voiceData != nullptr ? At<std::uint32_t>(voiceData, STRING_SIZE) : 0;
	const auto* bytes = size == 0                            ? nullptr
		: At<std::uint32_t>(voiceData, STRING_CAPACITY) < 16 ? voiceData
															 : At<const std::uint8_t*>(voiceData, 0);
	const ULONGLONG now = GetTickCount64();
	AcquireSRWLockExclusive(&queueLock);
	try {
		while (!queue.empty() && (queue.size() >= MAX_QUEUED || now - queue.front().received > MAX_QUEUED_AGE_MS)) {
			queue.pop_front();
		}
		Packet_t& packet = queue.emplace_back();
		packet.id = nextPacketId++;
		packet.received = now;
		packet.client = At<std::int32_t>(message, INCOMING_CLIENT);
		packet.audibleMask = At<std::int32_t>(message, INCOMING_AUDIBLE_MASK);
		packet.xuidLow = At<std::uint32_t>(message, INCOMING_XUID);
		packet.xuidHigh = At<std::uint32_t>(message, INCOMING_XUID + 4);
		packet.proximity = At<std::uint8_t>(message, INCOMING_PROXIMITY) != 0;
		packet.caster = At<std::uint8_t>(message, INCOMING_CASTER) != 0;
		packet.format = At<std::int32_t>(message, INCOMING_FORMAT);
		packet.sequenceBytes = At<std::int32_t>(message, INCOMING_SEQUENCE_BYTES);
		packet.sectionNumber = At<std::uint32_t>(message, INCOMING_SECTION_NUMBER);
		packet.sampleOffset = At<std::uint32_t>(message, INCOMING_SAMPLE_OFFSET);
		packet.hasBits = At<std::uint32_t>(message, INCOMING_HAS_BITS);
		if (bytes != nullptr) {
			packet.data.assign(reinterpret_cast<const char*>(bytes), std::min<std::size_t>(size, MAX_BYTES));
		}
	} catch (...) {
	}
	ReleaseSRWLockExclusive(&queueLock);
}

bool __fastcall VoiceMessage::OnVoiceData(void* clientState, void* edx, const std::uint8_t* message) noexcept {
	if (message != nullptr) {
		Capture(message);
	}
	return originalHandler(clientState, edx, message);
}

void VoiceMessage::WriteJump(std::uint8_t* bytes, const std::uint8_t* at, const void* destination) noexcept {
	bytes[0] = 0xE9;
	*reinterpret_cast<std::uint32_t*>(bytes + 1) =
		static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(destination) - reinterpret_cast<std::uintptr_t>(at + 5));
}

bool VoiceMessage::WriteCode(std::uint8_t* target, const void* bytes, std::size_t size) noexcept {
	DWORD oldProtection{};
	if (!VirtualProtect(target, size, PAGE_EXECUTE_READWRITE, &oldProtection))
		return false;
	std::memcpy(target, bytes, size);
	DWORD ignored{};
	VirtualProtect(target, size, oldProtection, &ignored);
	FlushInstructionCache(GetCurrentProcess(), target, size);
	return true;
}

void VoiceMessage::PushBoolean(void* luaState, bool value) noexcept {
	auto** top = reinterpret_cast<TValue**>(static_cast<std::uint8_t*>(luaState) + 0x14);
	(*top)->value = 0;
	(*top)->type = value ? ITYPE_TRUE : ITYPE_FALSE;
	++*top;
}

bool VoiceMessage::ReadNumber(void* luaState, int index, double& value) noexcept {
	const auto state = static_cast<const std::uint8_t*>(luaState);
	const auto stackBase = *reinterpret_cast<TValue* const*>(state + 0x10);
	const auto stackTop = *reinterpret_cast<TValue* const*>(state + 0x14);
	if (index < 1 || stackBase == nullptr || stackTop - stackBase < index)
		return false;
	if (GET_TYPE(luaState, index) != LUA_TYPE_NUMBER)
		return false;
	std::memcpy(&value, stackBase + (index - 1), sizeof(value));
	return std::isfinite(value);
}

int __cdecl VoiceMessage::NativePoll(void* luaState) noexcept {
	double after = 0.0;
	if (!ReadNumber(luaState, 1, after)) {
		after = 0.0;
	}
	Packet_t packet{};
	bool found = false;
	const ULONGLONG now = GetTickCount64();
	AcquireSRWLockExclusive(&queueLock);
	try {
		for (const Packet_t& queued : queue) {
			if (static_cast<double>(queued.id) <= after || now - queued.received > MAX_QUEUED_AGE_MS)
				continue;
			packet = queued;
			found = true;
			break;
		}
	} catch (...) {
		found = false;
	}
	ReleaseSRWLockExclusive(&queueLock);
	if (!found)
		return 0;
	char xuid[24]{};
	const std::uint64_t fullXuid = (static_cast<std::uint64_t>(packet.xuidHigh) << 32) | packet.xuidLow;
	const int xuidLength = std::snprintf(xuid, sizeof(xuid), _("%llu"), static_cast<unsigned long long>(fullXuid));
	PUSH_NUMBER(luaState, static_cast<double>(packet.id));
	PUSH_LSTRING(luaState, packet.data.data(), packet.data.size());
	PUSH_NUMBER(luaState, packet.client);
	PUSH_NUMBER(luaState, packet.audibleMask);
	PUSH_NUMBER(luaState, packet.xuidLow);
	PUSH_NUMBER(luaState, packet.xuidHigh);
	PUSH_LSTRING(luaState, xuid, xuidLength > 0 ? static_cast<std::size_t>(xuidLength) : 0);
	PushBoolean(luaState, packet.proximity);
	PushBoolean(luaState, packet.caster);
	PUSH_NUMBER(luaState, packet.format);
	PUSH_NUMBER(luaState, packet.sequenceBytes);
	PUSH_NUMBER(luaState, packet.sectionNumber);
	PUSH_NUMBER(luaState, packet.sampleOffset);
	PUSH_NUMBER(luaState, packet.hasBits);
	return 14;
}

int __cdecl VoiceMessage::NativeLatest(void* luaState) noexcept {
	AcquireSRWLockExclusive(&queueLock);
	const std::uint64_t id = nextPacketId - 1;
	ReleaseSRWLockExclusive(&queueLock);
	PUSH_NUMBER(luaState, static_cast<double>(id));
	return 1;
}

int __cdecl VoiceMessage::NativeSend(void* luaState) noexcept {
	if (GET_TYPE(luaState, 1) != LUA_TYPE_STRING)
		return Fail(luaState, _("bad voice data (string expected)"));
	std::size_t size = 0;
	const char* bytes = TO_LSTRING(luaState, 1, &size);
	if (bytes == nullptr || size > MAX_BYTES)
		return Fail(luaState, _("voice data is longer than 4096 bytes"));

	ConstructFn construct = nullptr;
	SetDataFn setData = nullptr;
	void* engineClient = nullptr;
	{
		std::scoped_lock lock(hookState.mutex);
		if (!hookState.installed)
			return Fail(luaState, hookState.error);
		construct = hookState.constructMessage;
		setData = hookState.setData;
		engineClient = hookState.engineClient;
	}
	void* netChannel = Virtual<GetNetChannelFn>(engineClient, ENGINE_GET_NET_CHANNEL_SLOT)(engineClient);
	if (netChannel == nullptr)
		return Fail(luaState, _("not connected to a server"));

	alignas(8) std::array<std::uint8_t, MESSAGE_SIZE> storage{};
	void* message = storage.data();
	construct(message);
	setData(static_cast<std::uint8_t*>(message) + OUTGOING_PROTOBUF, bytes, size);
	Put<std::int32_t>(message, OUTGOING_FORMAT, VOICE_FORMAT_STEAM);
	Put<std::uint32_t>(message, OUTGOING_HAS_BITS, At<std::uint32_t>(message, OUTGOING_HAS_BITS) | OUTGOING_ALL_FIELDS);
	const bool sent = Virtual<SendNetMsgFn>(netChannel, NET_CHANNEL_SEND_SLOT)(netChannel, message, false, false);
	Virtual<DestroyFn>(message, MESSAGE_DESTROY_SLOT)(message, 0);
	if (!sent)
		return Fail(luaState, _("the net channel did not take the message"));
	PushBoolean(luaState, true);
	return 1;
}

int __cdecl VoiceMessage::NativeSharedEspSend(void* luaState) noexcept {
	double values[5]{};
	for (int i = 0; i < 4; ++i) {
		if (!ReadNumber(luaState, i + 1, values[i])) {
			return Fail(luaState, _("usage: shared_esp_send(target, x, y, z [, angle])"));
		}
	}
	std::uint32_t angle = SharedEsp::NO_ANGLE;
	if (ReadNumber(luaState, 5, values[4])) {
		angle = static_cast<std::uint32_t>(std::fmod(std::fmod(values[4], 360.0) + 360.0, 360.0));
	}

	ConstructFn construct = nullptr;
	void* engineClient = nullptr;
	{
		std::scoped_lock lock(hookState.mutex);
		if (!hookState.installed)
			return Fail(luaState, hookState.error);
		construct = hookState.constructMessage;
		engineClient = hookState.engineClient;
	}
	void* netChannel = Virtual<GetNetChannelFn>(engineClient, ENGINE_GET_NET_CHANNEL_SLOT)(engineClient);
	if (netChannel == nullptr)
		return Fail(luaState, _("not connected to a server"));
	const int local = Virtual<int(__thiscall*)(void*)>(engineClient, ENGINE_GET_LOCAL_PLAYER_SLOT)(engineClient);
	alignas(8) std::array<std::uint8_t, PLAYER_INFO_SIZE> info{};
	if (local < 1 ||
		!Virtual<bool(__thiscall*)(void*, int, void*)>(engineClient, ENGINE_GET_PLAYER_INFO_SLOT)(engineClient, local, info.data()))
		return Fail(luaState, _("no local player"));
	const float interval = Rage::Engine::IntervalPerTick();
	if (!(interval > 0.0f))
		return Fail(luaState, _("no tick interval"));
	const float time = Virtual<float(__thiscall*)(void*)>(engineClient, ENGINE_GET_LAST_TIMESTAMP_SLOT)(engineClient);
	const auto tick = static_cast<std::uint32_t>(static_cast<int>(time / interval + 0.5f));

	const SharedEsp::Identity_t identity{ At<std::uint32_t>(info.data(), PLAYER_INFO_XUID_LOW),
		At<std::uint32_t>(info.data(), PLAYER_INFO_USERID), static_cast<std::uint32_t>(local) };
	std::array<std::uint32_t, 5> wire{};
	const auto salt = static_cast<std::uint16_t>(__rdtsc());
	if (!SharedEsp::Build(wire, identity, static_cast<int>(values[0]), static_cast<float>(values[1]), static_cast<float>(values[2]),
			static_cast<float>(values[3]), tick, salt, angle))
		return Fail(luaState, _("target must be 1..64 and x, y, z integers within +-16383"));

	alignas(8) std::array<std::uint8_t, MESSAGE_SIZE> storage{};
	void* message = storage.data();
	construct(message);
	Put<std::uint32_t>(message, OUTGOING_XUID, wire[0]);
	Put<std::uint32_t>(message, OUTGOING_XUID + 4, wire[1]);
	Put<std::uint32_t>(message, OUTGOING_SECTION_NUMBER, wire[2]);
	Put<std::uint32_t>(message, OUTGOING_SEQUENCE_BYTES, wire[3]);
	Put<std::uint32_t>(message, OUTGOING_SAMPLE_OFFSET, wire[4]);
	Put<std::int32_t>(message, OUTGOING_FORMAT, VOICE_FORMAT_STEAM);
	Put<std::uint32_t>(message, OUTGOING_HAS_BITS, At<std::uint32_t>(message, OUTGOING_HAS_BITS) | OUTGOING_SHARED_ESP_FIELDS);
	const bool sent = Virtual<SendNetMsgFn>(netChannel, NET_CHANNEL_SEND_SLOT)(netChannel, message, false, false);
	Virtual<DestroyFn>(message, MESSAGE_DESTROY_SLOT)(message, 0);
	if (!sent)
		return Fail(luaState, _("the net channel did not take the message"));
	PushBoolean(luaState, true);
	return 1;
}

void VoiceMessage::InstallClientWrapper(void* luaState) noexcept {
	if (installingWrapper)
		return;
	if (FIND_TABLE(luaState, LUA_REGISTRY_INDEX, _("_LOADED._G.skeetsdk"), 4) != nullptr)
		return;
	GET_FIELD(luaState, -1, _("voice_message"));
	const bool done = GET_TYPE(luaState, -1) == LUA_TYPE_TABLE;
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

bool VoiceMessage::Install() noexcept {
	std::scoped_lock lock(hookState.mutex);
	if (hookState.installed)
		return true;

	HMODULE engine = GetModuleHandleA(_("engine.dll"));
	if (engine == nullptr) {
		hookState.error = _("engine.dll is not loaded");
		return false;
	}
	const auto createInterface = reinterpret_cast<CreateInterfaceFn>(GetProcAddress(engine, _("CreateInterface")));
	void* engineClient = createInterface != nullptr ? createInterface(_("VEngineClient014"), nullptr) : nullptr;
	std::uint8_t* handler = PatternScan(engine, VOICE_HANDLER_SIGNATURE);
	std::uint8_t* constructor = CallTarget(PatternScan(engine, VOICE_INIT_CALL_SIGNATURE));
	std::uint8_t* setData = CallTarget(PatternScan(engine, VOICE_SET_CALL_SIGNATURE));
	if (engineClient == nullptr || handler == nullptr || constructor == nullptr || setData == nullptr) {
		hookState.error = _("the game's voice code is not where it should be (game update?)");
		return false;
	}

	auto* trampoline =
		static_cast<std::uint8_t*>(VirtualAlloc(nullptr, HANDLER_PROLOGUE.size() + 5, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
	if (trampoline == nullptr) {
		hookState.error = _("out of memory");
		return false;
	}
	std::memcpy(trampoline, handler, HANDLER_PROLOGUE.size());
	WriteJump(trampoline + HANDLER_PROLOGUE.size(), trampoline + HANDLER_PROLOGUE.size(), handler + HANDLER_PROLOGUE.size());
	originalHandler = reinterpret_cast<HandlerFn>(trampoline);

	std::array<std::uint8_t, HANDLER_PROLOGUE.size()> patch{};
	WriteJump(patch.data(), handler, reinterpret_cast<const void*>(&OnVoiceData));
	std::memset(patch.data() + 5, 0x90, patch.size() - 5);
	if (!WriteCode(handler, patch.data(), patch.size())) {
		VirtualFree(trampoline, 0, MEM_RELEASE);
		originalHandler = nullptr;
		hookState.error = _("could not patch the game's voice handler");
		return false;
	}

	hookState.target = handler;
	hookState.trampoline = trampoline;
	hookState.constructMessage = reinterpret_cast<ConstructFn>(constructor);
	hookState.setData = reinterpret_cast<SetDataFn>(setData);
	hookState.engineClient = engineClient;
	hookState.installed = true;
	return true;
}

void VoiceMessage::Remove() noexcept {
	std::scoped_lock lock(hookState.mutex);
	if (!hookState.installed)
		return;
	WriteCode(hookState.target, HANDLER_PROLOGUE.data(), HANDLER_PROLOGUE.size());
	hookState.installed = false;
	hookState.error = _("voice messages are not installed");
}

bool VoiceMessage::IsInstalled() noexcept {
	std::scoped_lock lock(hookState.mutex);
	return hookState.installed;
}

void VoiceMessage::RegisterLuaApi(void* luaState) noexcept {
	if (FIND_TABLE(luaState, LUA_REGISTRY_INDEX, _("_LOADED._G.skeetsdk"), 4) != nullptr)
		return;
	GET_FIELD(luaState, -1, _("_voice_send"));
	const bool registered = GET_TYPE(luaState, -1) == LUA_TYPE_FUNCTION;
	SET_TOP(luaState, -2);
	if (!registered) {
		PUSH_CCLOSURE(luaState, &NativePoll, 0);
		SET_FIELD(luaState, -2, _("_voice_poll"));
		PUSH_CCLOSURE(luaState, &NativeSend, 0);
		SET_FIELD(luaState, -2, _("_voice_send"));
		PUSH_CCLOSURE(luaState, &NativeLatest, 0);
		SET_FIELD(luaState, -2, _("_voice_latest"));
		PUSH_CCLOSURE(luaState, &NativeSharedEspSend, 0);
		SET_FIELD(luaState, -2, _("shared_esp_send"));
	}
	SET_TOP(luaState, -2);
	InstallClientWrapper(luaState);
}
