#include "rage_hooks.hpp"
#include "rage_engine.hpp"
#include "debug_server.hpp"

void Rage::ApplyMassiveChoke(Ws_t* ws, const void* cmd) noexcept {
	massiveCmd = -1;
	const int side = massiveSide.exchange(0);
	massiveActive = false;
	if (side == 0 || !ws || !ws->sendpacket || !cmd)
		return;
	if (fakewalkChoke.load() != 0)
		return;
	if (ws == heldWs && ws->cmdNumber == heldCmd)
		return;
	if (ws->exploitMode != 0 || Aimbot::ExploitMenuMode() != 0)
		return;
	if (ws->movetype != 2 || ws->chokeLimit < 3)
		return;
	const auto buttons = *reinterpret_cast<const std::uint32_t*>(static_cast<const std::uint8_t*>(cmd) + 0x30);
	if ((ws->flags & 0x1000) || ((buttons & 1u) && (ws->flags & 0x400)))
		return;
	const int serverLimit = *reinterpret_cast<const int*>(0x43469274u) - 1;
	const int limit = (std::min)((std::max)(massiveChoke.load(), 2), (std::max)(serverLimit, 2));
	ws->chokeLimit = limit;
	*ws->sendpacket = ws->choked >= limit;
	if (!*ws->sendpacket) {
		*reinterpret_cast<std::uint32_t*>(G_MOVE_FLAGS) &= ~MOVE_FLAG_SEND;
	}
	massiveCmd = ws->cmdNumber;
	massiveApplied = side;
	massiveActive = true;
}

int Rage::FakewalkLimit(int wanted) noexcept {
	if (Aimbot::ExploitMenuMode() != 0 || holdChoke.load() || heldWs)
		return 0;
	if (*reinterpret_cast<const std::uint32_t*>(G_MOVE_FLAGS) & 0x40u)
		return 0;
	const int serverLimit = *reinterpret_cast<const int*>(0x43469274u) - 1;
	return (std::min)({ (std::max)(wanted, 2), serverLimit, MAX_HELD_CHOKE });
}

void Rage::ApplyFakewalkChoke(Ws_t* ws, const void* cmd) noexcept {
	const int wanted = fakewalkChoke.exchange(0);
	fakewalkActive = false;
	if (wanted == 0 || !ws || !ws->sendpacket || !cmd || ws->cmdNumber == massiveCmd)
		return;
	if (ws == heldWs && ws->cmdNumber == heldCmd)
		return;
	if (ws->exploitMode != 0 || ws->movetype != 2)
		return;
	const auto buttons = *reinterpret_cast<const std::uint32_t*>(static_cast<const std::uint8_t*>(cmd) + 0x30);
	if ((ws->flags & 0x1000) || ((buttons & 1u) && (ws->flags & 0x400)))
		return;
	const int limit = FakewalkLimit(wanted);
	if (limit < 2)
		return;
	ws->chokeLimit = limit;
	*ws->sendpacket = ws->choked >= limit;
	if (!*ws->sendpacket) {
		*reinterpret_cast<std::uint32_t*>(G_MOVE_FLAGS) &= ~MOVE_FLAG_SEND;
	}
	fakewalkActive = true;
}

void __fastcall Rage::AaHook(void* aa, Ws_t* ws, void* local, void* cmd) {
	const bool active = ws && cmd && ws->cmdNumber == massiveCmd;
	static bool wasActive = false;
	if (wasActive && !active) {
		*reinterpret_cast<void**>(static_cast<std::uint8_t*>(aa) - 8 + 0x238) = nullptr;
	}
	wasActive = active;
	auto& bodyYaw = *reinterpret_cast<int*>(BODY_YAW_MODE);
	if (bodySuspended) {
		bodyYaw = bodySaved;
		bodySuspended = false;
	}
	const int saved = bodyYaw;
	if (active) {
		bodyYaw = 0;
	}
	originalAa(aa, ws, local, cmd);
	bodyYaw = saved;
	if (!active || *ws->sendpacket || ws->choked < 2 || (ws->_04[0] & 4u))
		return;
	float& yaw = *reinterpret_cast<float*>(static_cast<std::uint8_t*>(cmd) + 0x10);
	yaw = std::remainder(yaw + static_cast<float>(massiveApplied * massiveOffset.load()), 360.f);
}

void __fastcall Rage::FakelagHook(void* fakelag, Ws_t* ws, void* local, void* cmd) {
	originalFakelag(fakelag, ws, local, cmd);
	ApplyHold(ws);
	ApplyMassiveChoke(ws, cmd);
	ApplyFakewalkChoke(ws, cmd);
	Aimbot::LimitShotShift(ws, cmd);
	Aimbot::KeepDischargeSend(ws, true);
}

void __fastcall Rage::FakelagOnShotHook(void* fakelag, Ws_t* ws, void* local, void* cmd) {
	originalFakelagOnShot(fakelag, ws, local, cmd);
	ApplyHold(ws);
	Aimbot::LimitShotShift(ws, cmd);
	Aimbot::KeepDischargeSend(ws, false);
}

void __fastcall Rage::ExploitExecuteHook(void* e, Ws_t* ws, void* local, void* cmd) {
	auto* eb = static_cast<std::uint8_t*>(e);
	auto* player = static_cast<std::uint8_t*>(local);
	const int charged0 = *reinterpret_cast<int*>(eb + 0x104);
	const std::uint32_t flags0 = *reinterpret_cast<std::uint32_t*>(eb + 0x14);
	const std::uint32_t mf0 = *reinterpret_cast<std::uint32_t*>(G_MOVE_FLAGS);
	const int dtOpts0 = *reinterpret_cast<int*>(0x43468488u);
	const bool send0 = ws && ws->sendpacket && *ws->sendpacket;
	float v0[3]{};
	if (player) {
		std::memcpy(v0, player + 0x114, sizeof(v0));
	}
	const bool discharge = ws && ws->cmdNumber == Aimbot::DischargeCmd();
	const int ring0 = *reinterpret_cast<int*>(eb + 0x1C4);
	const int choked0 = ws ? ws->choked : -1;
	originalExploitExecute(e, ws, local, cmd);
	const int charged1 = *reinterpret_cast<int*>(eb + 0x104);
	const std::uint32_t mf1 = *reinterpret_cast<std::uint32_t*>(G_MOVE_FLAGS);
	Aimbot::EndExploitExecute(ws);
	if ((charged1 >= charged0 && !discharge) || !ws || !player)
		return;
	static FILE* file = nullptr;
	if (!file) {
		char temp[MAX_PATH]{};
		GetTempPathA(MAX_PATH, temp);
		file = std::fopen((std::string(temp) + _("madrillasense_shift.log")).c_str(), _("a"));
		if (!file)
			return;
	}
	if (charged1 >= charged0) {
		SYSTEMTIME t{};
		GetLocalTime(&t);
		std::fprintf(file,
			_("%02d:%02d:%02d.%03d cmd %d DISCHARGE NO SHIFT charged %d/%d max %d E.flags %X (needs 9) send %d choked %d ring %d -> %d mf %08X -> %08X\n"),
			t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, ws->cmdNumber, charged0, *reinterpret_cast<int*>(eb + 0xFC),
			*reinterpret_cast<int*>(eb + 0x100), flags0, send0, choked0, ring0, *reinterpret_cast<int*>(eb + 0x1C4), mf0, mf1);
		std::fflush(file);
		return;
	}
	float v1[3]{};
	std::memcpy(v1, player + 0x114, sizeof(v1));
	SYSTEMTIME t{};
	GetLocalTime(&t);
	const auto* c = static_cast<const std::uint8_t*>(cmd);
	std::fprintf(file,
		_("%02d:%02d:%02d.%03d cmd %d n %d send %d mf %08X stopbit %d E.flags %X dt_opts %d | speed %.0f -> %.0f | real fwd %.0f side %.0f btn %X |"),
		t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, ws->cmdNumber, charged0 - charged1, send0, mf0, (mf0 & 8) != 0, flags0, dtOpts0,
		std::sqrt(v0[0] * v0[0] + v0[1] * v0[1]), std::sqrt(v1[0] * v1[0] + v1[1] * v1[1]), *reinterpret_cast<const float*>(c + 0x24),
		*reinterpret_cast<const float*>(c + 0x28), *reinterpret_cast<const std::uint32_t*>(c + 0x30));
	const auto input = *reinterpret_cast<const std::uint8_t* const*>(0x4346A894u);
	const auto commands = input ? *reinterpret_cast<const std::uint8_t* const*>(input + 0xF0) : nullptr;
	for (int i = 1; commands && i <= charged0 - charged1 && i <= 16; ++i) {
		const auto* x = commands + ((ws->cmdNumber + i) % 150) * 0x64;
		std::fprintf(file, _(" [#%d fwd %.0f side %.0f btn %X]"), *reinterpret_cast<const int*>(x + 4),
			*reinterpret_cast<const float*>(x + 0x24), *reinterpret_cast<const float*>(x + 0x28),
			*reinterpret_cast<const std::uint32_t*>(x + 0x30));
	}
	std::fprintf(file, _(" mf after %08X\n"), *reinterpret_cast<std::uint32_t*>(G_MOVE_FLAGS));
	std::fflush(file);
}

void __fastcall Rage::RageShotHook(void* rage, Ws_t* ws, void* local, void* cmd) {
	originalRageShot(rage, ws, local, cmd);
	if (!ws || ws != heldWs || ws->cmdNumber != heldCmd || !ws->sendpacket || *ws->sendpacket)
		return;
	auto* record = reinterpret_cast<std::int32_t*>(G_SHOT_ANGLES_REC);
	if (record[0] == ws->cmdNumber) {
		record[0] = -1;
	}
}

int Rage::RageTarget(const Target_t* shot) noexcept {
	if (ownRage)
		return Aimbot::LastTarget();
	if (shot)
		return shot->index;
	const int handle = *reinterpret_cast<int*>(Addr::CURRENT_TARGET);
	return handle == -1 ? -1 : (handle & 0xFFF);
}

void Rage::RebuildShootPosition(Ws_t* ws, void* cmd) noexcept {
	auto* player = static_cast<std::uint8_t*>(UpdateAvailable() && Engine::Init() ? Engine::LocalPlayer() : nullptr);
	if (!player)
		return;
	auto* animstate = At<std::uint8_t*>(player, PLAYER_ANIMSTATE);
	auto* layers = At<std::uint8_t*>(player, PLAYER_LAYERS);
	if (!animstate || !layers)
		return;

	std::uint8_t animstateBackup[ANIMSTATE_SIZE], layersBackup[LAYERS_SIZE], posesBackup[POSES_SIZE];
	std::memcpy(animstateBackup, animstate, ANIMSTATE_SIZE);
	std::memcpy(layersBackup, layers, LAYERS_SIZE);
	std::memcpy(posesBackup, player + PLAYER_POSES, POSES_SIZE);

	if (ws->choked == 0 || shadow.player != player || ws->cmdNumber != shadow.nextCmd) {
		std::memcpy(shadow.animstate, animstateBackup, ANIMSTATE_SIZE);
		std::memcpy(shadow.layers, layersBackup, LAYERS_SIZE);
		std::memcpy(shadow.poses, posesBackup, POSES_SIZE);
		shadow.player = player;
	}
	std::memcpy(animstate, shadow.animstate, ANIMSTATE_SIZE);
	std::memcpy(layers, shadow.layers, LAYERS_SIZE);
	std::memcpy(player + PLAYER_POSES, shadow.poses, POSES_SIZE);

	At<float>(animstate, ANIMSTATE_LAST_UPDATE_TIME) = Engine::Curtime() - Engine::IntervalPerTick();
	auto* const invalidateFlag = *reinterpret_cast<std::uint8_t**>(G_PB_ENABLE_INVALIDATE_BONE_CACHE);
	const std::uint8_t invalidateBackup = invalidateFlag ? *invalidateFlag : 0;
	auto* c = static_cast<std::uint8_t*>(cmd);
	reinterpret_cast<UpdateWrapFn>(ANIMSTATE_UPDATE_WRAP)(animstate, nullptr, 0.f, At<float>(c, CMD_PITCH), At<float>(c, CMD_YAW));
	if (invalidateFlag) {
		*invalidateFlag = invalidateBackup;
	}
	auto& aaPitchMode = *reinterpret_cast<std::int32_t*>(AA_PITCH_COMBO);
	const std::int32_t aaPitchBackup = aaPitchMode;
	aaPitchMode = 0;
	reinterpret_cast<ShootPosFn>(SHOOT_POS_ADDRESS)(ws, player, cmd);
	aaPitchMode = aaPitchBackup;

	std::memcpy(shadow.animstate, animstate, ANIMSTATE_SIZE);
	std::memcpy(shadow.layers, layers, LAYERS_SIZE);
	std::memcpy(shadow.poses, player + PLAYER_POSES, POSES_SIZE);
	shadow.nextCmd = ws->cmdNumber + 1;

	std::memcpy(animstate, animstateBackup, ANIMSTATE_SIZE);
	std::memcpy(layers, layersBackup, LAYERS_SIZE);
	std::memcpy(player + PLAYER_POSES, posesBackup, POSES_SIZE);
	At<float>(player, PLAYER_LAST_BONE_SETUP_TIME) = -FLT_MAX;
	At<int>(player, PLAYER_MODEL_BONE_COUNTER) = 0;
}

void Rage::LogStatus(const Ws_t* ws, std::uint8_t* object, const char* line) noexcept {
	if (!line || !*line)
		return;
	static FILE* file = nullptr;
	static std::string path, lastKind;
	static ULONGLONG lastTime = 0;
	const bool shot = std::strncmp(line, _("fired"), 5) == 0;
	const std::string kind(line, std::strcspn(line, _("0123456789")));
	const bool kindChanged = kind != lastKind;
	const ULONGLONG now = GetTickCount64();
	if (!shot && !kindChanged && now - lastTime < 500)
		return;
	lastKind = kind;
	lastTime = now;
	if (!file) {
		char temp[MAX_PATH]{};
		GetTempPathA(MAX_PATH, temp);
		path = std::string(temp) + _("madrillasense_rage.log");
		file = std::fopen(path.c_str(), _("a"));
		if (!file)
			return;
	}
	if (std::ftell(file) > 32 * 1024 * 1024) {
		std::fclose(file);
		file = std::fopen(path.c_str(), _("w"));
		if (!file)
			return;
	}
	SYSTEMTIME t{};
	GetLocalTime(&t);
	std::fprintf(file, _("%02d:%02d:%02d.%03d %s\n"), t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, line);
	try {
		std::fprintf(file, _("  window %s\n"), Aimbot::DebugWindow(ws).c_str());
		if (shot || kindChanged) {
			std::fprintf(file, _("  config %s\n"), Aimbot::DebugConfig(object, ws).c_str());
		}
		if (shot) {
			const int target = RageTarget(nullptr);
			std::fprintf(file, _("  target_records %s\n"), Aimbot::DebugRecords(ws, target).c_str());
			std::fprintf(file, _("  target_resolver %s\n"), Aimbot::DebugResolver(target).c_str());
		} else if (kindChanged) {
			std::fprintf(file, _("  players %s\n"), Aimbot::DebugPlayers(ws).c_str());
		}
	} catch (...) {
		std::fprintf(file, _("  (debug dump failed)\n"));
	}
	std::fflush(file);
}

void Rage::CaptureExploit(const Ws_t* ws) noexcept {
	constexpr std::uint32_t FLAG_SHIFT_WINDOW = 0x40000000, FLAG_SWAPPED_SHOT = 0x20000000, FLAG_RECENT_SHOT = 0x8000000;
	exploit.cmd = ws->cmdNumber;
	exploit.mode = ws->exploitMode;
	exploit.choked = ws->choked;
	exploit.shiftWindow = (ws->flags & FLAG_SHIFT_WINDOW) != 0;
	exploit.swappedShot = (ws->flags & FLAG_SWAPPED_SHOT) != 0;
	exploit.recentShot = (ws->flags & FLAG_RECENT_SHOT) != 0;
	exploit.charged = std::clamp(ws->exploitTick - ws->tickbase - 1, 0, 16);
	const int tickbase = ws->tickbasePre;
	if (tickbase > maxTickbase || maxTickbase - tickbase > 64) {
		maxTickbase = tickbase;
	}
	exploit.defensive = maxTickbase - tickbase;
}

void Rage::NativeTargetUpdate(Ws_t* ws, void* local, void* cmd) noexcept {
	if (!ws->weapon || !*reinterpret_cast<const std::uint8_t*>(Addr::RAGE_ENABLED))
		return;
	using AaUpdateTargetFn = void(__vectorcall*)(void* local, void* cmd, float ws11c, void* cmdCopy);
	reinterpret_cast<AaUpdateTargetFn>(0x4335BA8Eu)(
		local, cmd, *reinterpret_cast<const float*>(reinterpret_cast<std::uint8_t*>(ws) + 0x11C), ws->cmdCopy);
}

bool Rage::HeadshotOnly() noexcept {
	std::uint32_t cv = *reinterpret_cast<const std::uint32_t*>(0x43469028u) ^ 0x0EFD12C6u;
	if (!cv)
		return false;
	for (std::uint32_t parent; (parent = *reinterpret_cast<std::uint32_t*>(cv + 0x1C)) != cv && parent;) {
		cv = parent;
	}
	return *reinterpret_cast<std::uint32_t*>(cv + 0x30) != cv;
}

std::uint32_t Rage::PrologueBits(std::uint8_t* object, const Ws_t* ws) noexcept {
	std::uint32_t bits = (ws->flags & 0x8000000) ? 0x20u : 0u;
	if (ws->flags & 0x4000) {
		bits |= 4;
	} else if ((bits & 0x20) ? *reinterpret_cast<const int*>(Addr::DT_HITCHANCE) > 0 : At<int>(object, Obj::HITCHANCE) > 0) {
		bits |= 0x10;
	}
	if (ws->flags & 8) {
		bits |= 0x200;
	}
	if (HeadshotOnly()) {
		bits |= 0x400;
	}
	return bits;
}

void __fastcall Rage::RageHook(void* rage, Ws_t* ws, void* local, void* cmd) {
	auto* object = static_cast<std::uint8_t*>(rage) - 8;
	rageObject = object;
	DebugServer::OnRageTick(ws, sizeof(Ws_t), object, ws->cmdNumber);

	{
		static int pinOff = 0;
		static int lastPinCmd = 0;
		if (!pinOff && Engine::Init()) {
			pinOff = Engine::Netvar(_("DT_BaseCSGrenade"), _("m_bPinPulled"));
		}
		const bool grenade = ws->itemId >= 43 && ws->itemId <= 48 && ws->weapon != nullptr && pinOff;
		if (grenade && *(static_cast<std::uint8_t*>(ws->weapon) + pinOff)) {
			lastPinCmd = ws->cmdNumber;
		} else if (const int since = ws->cmdNumber - lastPinCmd;
			lastPinCmd && since > 0 && since <= static_cast<int>(0.25f / Engine::IntervalPerTick() + 0.5f)) {
			*reinterpret_cast<std::uint32_t*>(ws->_04) |= 4u;
		}
	}

	const int menuDamage = At<int>(object, Obj::MIN_DAMAGE);
	const int menuHitchance = At<int>(object, Obj::HITCHANCE);
	if (overrides.minDamage >= 0) {
		At<int>(object, Obj::MIN_DAMAGE) = overrides.minDamage;
	}
	if (overrides.hitchance >= 0) {
		At<int>(object, Obj::HITCHANCE) = overrides.hitchance;
	}
	auto& autoFire = *reinterpret_cast<std::uint8_t*>(Addr::AUTOMATIC_FIRE);
	auto& dtHitchance = *reinterpret_cast<int*>(Addr::DT_HITCHANCE);
	const std::uint8_t menuAutoFire = autoFire;
	const int menuDtHitchance = dtHitchance;
	using FirearmFn = bool(__fastcall*)(int);
	manualClick = manualFire && ws->itemId != 31 && reinterpret_cast<FirearmFn>(Addr::ITEM_IS_FIREARM)(ws->itemId) &&
		(((*reinterpret_cast<const int*>(static_cast<std::uint8_t*>(cmd) + 0x30) & 1) && !(ws->flags & 0x100000)) ||
			ws->cmdNumber == manualHeldCmd);
	{
		const float floor = ws->cone - ws->spread, cur = ws->inaccuracy;
		lastAccuracy = floor > 0.f && cur > 0.f ? std::min(1.f, floor / std::max(cur, floor)) : 0.f;
		forceActive = forceHc >= 0 && lastAccuracy >= forceAccuracy;
		if (forceActive) {
			At<int>(object, Obj::HITCHANCE) = forceHc, dtHitchance = std::min(dtHitchance, forceHc.load());
		}
	}
	if (manualClick) {
		autoFire = 1;
		At<int>(object, Obj::MIN_DAMAGE) = 1;
		At<int>(object, Obj::HITCHANCE) = 0;
		dtHitchance = 0;
	}
	const int savedOverrideDamage = overrides.minDamage;
	if (manualClick) {
		overrides.minDamage = 1;
	}

	auto& cmdButtons = *reinterpret_cast<std::uint32_t*>(static_cast<std::uint8_t*>(cmd) + 0x30);
	auto& autoScope = *reinterpret_cast<std::uint8_t*>(Addr::AUTOMATIC_SCOPE);
	const std::uint8_t menuAutoScope = autoScope;
	const bool scopeMode = std::exchange(scopeOnFail, false) && menuAutoScope;
	if (scopeMode && !ownRage) {
		autoScope = 0;
	}
	Aimbot::SetScopeOnFail(scopeMode && ownRage);
	if (cmdShootPos) {
		RebuildShootPosition(ws, cmd);
	}
	lastProbe = standingProbe ? Aimbot::ProbeFrom(object, ws, cmd, STANDING_EYE_HEIGHT) : Aimbot::Probe_t{};
	if (preTick) {
		preTick(object, ws, cmd);
	}
	if (ownRage) {
		At<std::uint32_t>(object, Obj::FLAGS) = PrologueBits(object, ws);
		NativeTargetUpdate(ws, local, cmd);
		Aimbot::Tick(object, ws, cmd);
		LogStatus(ws, object, Aimbot::LastStatus());
		if (reinterpret_cast<FirearmFn>(Addr::ITEM_IS_FIREARM)(ws->itemId)) {
			NativeVisualizeScan(object, ws, local, cmd);
		} else {
			*reinterpret_cast<std::uint32_t*>(G_MOVE_FLAGS) &= ~8u;
		}
	} else {
		originalRage(rage, ws, local, cmd);
	}
	if (postTick) {
		postTick(object, ws, cmd);
	}
	lastRageTarget = RageTarget(nullptr);
	lastRageFlags = At<std::uint32_t>(object, Obj::FLAGS);
	if (scopeMode && !ownRage && !(cmdButtons & 1u) && (lastRageFlags & (RAGE_FLAG_HC_FAILED | 0x100u))) {
		cmdButtons |= 0x800u;
	}
	lastWeaponDamage = *reinterpret_cast<const float*>(ws->winfo + 0x14);
	CaptureExploit(ws);
	if (ws->lerp > 0.f && ws->lerp < 1.f) {
		lastLerp = ws->lerp;
	}
	if (holdChoke.exchange(false)) {
		heldWs = ws;
		heldCmd = ws->cmdNumber;
	} else {
		heldWs = nullptr;
	}
	ApplyHold(ws);

	manualHeldCmd = manualClick && *reinterpret_cast<const int*>(0x434759C8u) == ws->cmdNumber &&
			!(At<std::uint32_t>(object, Obj::FLAGS) & Obj::FLAG_SHOT)
		? ws->cmdNumber + 1
		: 0;
	autoFire = menuAutoFire;
	autoScope = menuAutoScope;
	dtHitchance = menuDtHitchance;
	if (manualClick) {
		overrides.minDamage = savedOverrideDamage;
	}
	manualClick = false;
	At<int>(object, Obj::MIN_DAMAGE) = menuDamage;
	At<int>(object, Obj::HITCHANCE) = menuHitchance;

	if (!(At<std::uint32_t>(object, Obj::FLAGS) & Obj::FLAG_SHOT))
		return;

	const Target_t* shot = nullptr;
	const int count = At<int>(object, Obj::TARGET_COUNT);
	const auto* pool = At<Target_t*>(object, Obj::TARGETS);
	for (int i = 0; pool != nullptr && i < count && i < 80; ++i) {
		const Vec3_t& p = pool[i].best.pos;
		if (p.x == ws->aimedPoint.x && p.y == ws->aimedPoint.y && p.z == ws->aimedPoint.z) {
			shot = &pool[i];
			break;
		}
	}
	const int index = RageTarget(shot);
	lastShot.target = index;
	lastShot.cmd = *reinterpret_cast<int*>(Addr::LAST_SHOT_CMD);
	lastShot.damage = shot ? shot->best.damage : 0;
	lastShot.hitgroup = shot ? shot->best.hitgroup : 0;
	lastShot.hitchance = shot ? shot->best.hitchance : 0.f;
	if (onShot) {
		onShot(index, shot, ws);
	}
}

int __fastcall Rage::ScanHook(void* obj, void* edx, Ws_t* ws, void* unused1, void* player, void* unused2, std::uint32_t restoreFlags,
	Target_t* t, volatile std::uint32_t* doneBits, int tIndex) {
	if (t != nullptr && t->index > 0 && t->index < 65) {
		const int damage = manualClick ? 1 : targetMinDamage[t->index].load(std::memory_order_relaxed);
		if (damage >= 0) {
			t->cfg.minDamage = damage;
		}
	}
	return originalScan(obj, edx, ws, unused1, player, unused2, restoreFlags, t, doneBits, tIndex);
}

bool Rage::InstallScanHook() noexcept {
	for (auto& d : targetMinDamage) {
		d = -1;
	}
	auto* target = reinterpret_cast<std::uint8_t*>(SCAN_RECORD_ADDRESS);
	constexpr std::size_t N = sizeof(SCAN_PROLOGUE);
	if (std::memcmp(target, SCAN_PROLOGUE, N) != 0)
		return false;
	auto* trampoline = static_cast<std::uint8_t*>(VirtualAlloc(nullptr, N + 5, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
	if (trampoline == nullptr)
		return false;
	const auto jump = [](std::uint8_t* from, const void* to) {
		from[0] = 0xE9;
		*reinterpret_cast<std::int32_t*>(from + 1) =
			static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(to) - reinterpret_cast<std::uintptr_t>(from + 5));
	};
	std::memcpy(trampoline, target, N);
	jump(trampoline + N, target + N);
	DWORD oldProtection{};
	if (!VirtualProtect(target, N, PAGE_EXECUTE_READWRITE, &oldProtection)) {
		VirtualFree(trampoline, 0, MEM_RELEASE);
		return false;
	}
	originalScan = reinterpret_cast<ScanFn>(trampoline);
	jump(target, reinterpret_cast<const void*>(&ScanHook));
	std::memset(target + 5, 0x90, N - 5);
	DWORD ignored{};
	VirtualProtect(target, N, oldProtection, &ignored);
	FlushInstructionCache(GetCurrentProcess(), target, N);
	return true;
}

__declspec(naked) void Rage::MissHitStub() noexcept {
	__asm {
		jns hit
		jmp dword ptr [missHitNextPtr]
	hit:
		mov byte ptr [missVerified], 1
		jmp dword ptr [missHitTargetPtr]
	}
}

__declspec(naked) void Rage::MissReasonStub() noexcept {
	__asm {
		mov al, byte ptr [missVerified]
		mov byte ptr [missVerified], 0
		test edi, edi
		jnz skip
		test al, al
		jz skip
		test dword ptr [esi + 0x1DC], 4
		jz skip
		test dword ptr [esi], 0x1E
		jnz skip
		jmp dword ptr [missWritesPtr]
	skip:
		jmp dword ptr [missExitPtr]
	}
}

void __cdecl Rage::OnMiss(const std::uint8_t* shot, int reason, const float* start, const float* dir) noexcept {
	Aimbot::OnShotMissed(shot, reason, start, dir);
}

__declspec(naked) void Rage::MissStub() noexcept {
	__asm {
		push dword ptr [ebp + 0x10]
		push dword ptr [ebp + 0x0C]
		push edi
		push esi
		call OnMiss
		add esp, 16
		test edi, edi
		jnz skip
		jmp dword ptr [missWritesPtr]
	skip:
		jmp dword ptr [missExitPtr]
	}
}

bool Rage::Patch(std::uintptr_t address, const std::uint8_t* expected, const std::uint8_t* bytes, std::size_t n) noexcept {
	auto* target = reinterpret_cast<std::uint8_t*>(address);
	if (std::memcmp(target, expected, n) != 0)
		return false;
	DWORD oldProtection{}, ignored{};
	if (!VirtualProtect(target, n, PAGE_EXECUTE_READWRITE, &oldProtection))
		return false;
	std::memcpy(target, bytes, n);
	VirtualProtect(target, n, oldProtection, &ignored);
	FlushInstructionCache(GetCurrentProcess(), target, n);
	return true;
}

bool Rage::PatchJump(std::uintptr_t address, const std::uint8_t* expected, std::size_t n, const void* to) noexcept {
	std::uint8_t bytes[16];
	bytes[0] = 0xE9;
	*reinterpret_cast<std::int32_t*>(bytes + 1) = static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(to) - (address + 5));
	std::memset(bytes + 5, 0x90, n - 5);
	return Patch(address, expected, bytes, n);
}

bool Rage::InstallResolverFixes() noexcept {
	constexpr std::uint8_t HIT_JNS[6]{ 0x0F, 0x89, 0x9B, 0x00, 0x00, 0x00 };
	constexpr std::uint8_t REASON_TEST[8]{ 0x85, 0xFF, 0x0F, 0x85, 0x5E, 0x01, 0x00, 0x00 };
	constexpr std::uint8_t BOTH_BLOCKED[6]{ 0x0F, 0x85, 0x0F, 0x01, 0x00, 0x00 };
	constexpr std::uint8_t NOT_SELECTED[6]{ 0x0F, 0x85, 0x3A, 0x0F, 0x00, 0x00 };
	constexpr bool MISS_GATE = false;
	const bool miss = !MISS_GATE
		? PatchJump(MISS_REASON_TEST, REASON_TEST, sizeof(REASON_TEST), reinterpret_cast<const void*>(&MissStub))
		: (std::memcmp(reinterpret_cast<const void*>(MISS_HIT_JNS), HIT_JNS, sizeof(HIT_JNS)) == 0 &&
			  PatchJump(MISS_REASON_TEST, REASON_TEST, sizeof(REASON_TEST), reinterpret_cast<const void*>(&MissReasonStub)) &&
			  PatchJump(MISS_HIT_JNS, HIT_JNS, sizeof(HIT_JNS), reinterpret_cast<const void*>(&MissHitStub)));
	constexpr bool PROBE_FIX = false;
	const bool probe = !PROBE_FIX || Patch(PROBE_BOTH_BLOCKED, BOTH_BLOCKED, NOT_SELECTED, sizeof(BOTH_BLOCKED));
	return miss && probe;
}

void __cdecl Rage::SimtimeProxy(const void* data, void* entity, void* out) {
	const double serverTime =
		*reinterpret_cast<const int*>(globals + 0x1C) * static_cast<double>(*reinterpret_cast<const float*>(globals + 0x20));
	const bool tooBig = serverTime > SIMTIME_FIX_LIMIT;
	if (tooBig != simtimefixDisabled) {
		auto** vtable = *static_cast<void***>(simtimefixConvar);
		const int value = reinterpret_cast<int(__thiscall*)(void*)>(vtable[13])(simtimefixConvar);
		if (tooBig && value != 0) {
			reinterpret_cast<void(__thiscall*)(void*, int)>(vtable[16])(simtimefixConvar, 0);
			simtimefixDisabled = true;
		} else if (!tooBig) {
			if (value == 0) {
				reinterpret_cast<void(__thiscall*)(void*, int)>(vtable[16])(simtimefixConvar, 1);
			}
			simtimefixDisabled = false;
		}
	}
	originalSimtimeProxy(data, entity, out);
}

bool Rage::InstallSimtimeFix() noexcept {
	const std::uint8_t* hit =
		PatternScan(GetModuleHandleA(_("client.dll")), _("80 BE F2 02 00 00 00 0F 85 ? ? ? ? A1 ? ? ? ? B9 ? ? ? ? FF 50 34"));
	if (hit == nullptr || hit[0x5B] != 0xA1 || !Engine::Init())
		return false;
	simtimefixConvar = *reinterpret_cast<void* const*>(hit + 19);
	globals = **reinterpret_cast<const std::uint8_t* const* const*>(hit + 0x5C);
	void** proxy = Engine::NetvarProxy(_("DT_BaseEntity"), _("m_flSimulationTime"));
	if (simtimefixConvar == nullptr || globals == nullptr || proxy == nullptr || *proxy == nullptr)
		return false;
	originalSimtimeProxy = reinterpret_cast<ProxyFn>(*proxy);
	*proxy = reinterpret_cast<void*>(&SimtimeProxy);
	return true;
}

int __fastcall Rage::AnimHook(void* object, void* player, int arg) {
	if (preAnim) {
		preAnim(object, player);
	}
	const int result = originalAnim(object, player, arg);
	if (postAnim) {
		postAnim(object, player);
	}
	return result;
}

bool Rage::ReadNumber(void* luaState, int index, double& out) noexcept {
	if (reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS)(luaState, index) != LUA_TYPE_NUMBER)
		return false;
	const auto base = *reinterpret_cast<const double* const*>(static_cast<std::uint8_t*>(luaState) + 0x10);
	out = base[index - 1];
	return std::isfinite(out);
}

bool Rage::Install() noexcept {
	if (originalRage != nullptr)
		return true;
	if (originalScan == nullptr && !InstallScanHook()) {
		OutputDebugStringA(_("[rage] per-target min damage hook failed\n"));
	}
	static bool resolverFixes = false;
	if (!resolverFixes && !(resolverFixes = InstallResolverFixes())) {
		OutputDebugStringA(_("[rage] resolver fix patches failed\n"));
	}
	if (originalSimtimeProxy == nullptr && !InstallSimtimeFix()) {
		OutputDebugStringA(_("[rage] simtime fix hook failed\n"));
	}
	if (!Aimbot::InstallShiftPatches()) {
		OutputDebugStringA(_("[rage] discharge shift clamp patches failed\n"));
	}
	return SwapSlot(Addr::RAGE_VTABLE, RAGE_SLOT, reinterpret_cast<void*>(&RageHook), originalRage) &&
		SwapSlot(Addr::ANIM_VTABLE, ANIM_SLOT, reinterpret_cast<void*>(&AnimHook), originalAnim) &&
		SwapSlot(FAKELAG_VTABLE, FAKELAG_SLOT, reinterpret_cast<void*>(&FakelagHook), originalFakelag) &&
		SwapSlot(FAKELAG_VTABLE, FAKELAG_ON_SHOT_SLOT, reinterpret_cast<void*>(&FakelagOnShotHook), originalFakelagOnShot) &&
		SwapSlot(Addr::RAGE_VTABLE, RAGE_SHOT_SLOT, reinterpret_cast<void*>(&RageShotHook), originalRageShot) &&
		SwapSlot(EXPLOIT_VTABLE, EXPLOIT_EXECUTE_SLOT, reinterpret_cast<void*>(&ExploitExecuteHook), originalExploitExecute) &&
		SwapSlot(AA_VTABLE, AA_SLOT, reinterpret_cast<void*>(&AaHook), originalAa) && InstallFakeLatency();
}

Rage::Overrides_t& Rage::GetOverrides() noexcept {
	return overrides;
}

void Rage::SetPreTick(TickFn fn) noexcept {
	preTick = fn;
}

void Rage::SetPostTick(TickFn fn) noexcept {
	postTick = fn;
}

void Rage::SetOnShot(ShotFn fn) noexcept {
	onShot = fn;
}

void Rage::SetPreAnim(AnimFn fn) noexcept {
	preAnim = fn;
}

void Rage::SetPostAnim(AnimFn fn) noexcept {
	postAnim = fn;
}

std::uint8_t* Rage::Object() noexcept {
	return rageObject;
}

int __cdecl Rage::NativeOverride(void* luaState) noexcept {
	double damage = -1, hitchance = -1;
	overrides.minDamage = ReadNumber(luaState, 1, damage) && damage >= 0 ? static_cast<int>(damage) : -1;
	overrides.hitchance = ReadNumber(luaState, 2, hitchance) && hitchance >= 0 ? static_cast<int>(hitchance) : -1;
	return 0;
}

void Rage::SetOwnRage(bool enabled) noexcept {
	ownRage = enabled;
}

bool Rage::OwnRage() noexcept {
	return ownRage;
}

bool Rage::ReadToggle(void* luaState, bool fallback) noexcept {
	double value = 0;
	if (ReadNumber(luaState, 1, value))
		return value != 0;
	if (reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS)(luaState, 1) != LUA_TYPE_BOOLEAN)
		return fallback;
	const auto* slot = *reinterpret_cast<const std::uint8_t* const*>(static_cast<std::uint8_t*>(luaState) + 0x10);
	return *reinterpret_cast<const std::uint32_t*>(slot + 4) == ~2u;
}

int __cdecl Rage::NativeRageMode(void* luaState) noexcept {
	ownRage = ReadToggle(luaState, ownRage);
	reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS)(luaState, ownRage ? 1 : 0);
	return 1;
}

int __cdecl Rage::NativeForceShot(void* luaState) noexcept {
	double accuracy = 0, hitchance = -1;
	if (ReadNumber(luaState, 1, accuracy) && ReadNumber(luaState, 2, hitchance) && hitchance >= 0) {
		forceAccuracy = static_cast<float>(accuracy), forceHc = static_cast<int>(hitchance);
	} else if (ReadNumber(luaState, 1, accuracy) || reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS)(luaState, 1) != LUA_TYPE_NONE) {
		forceHc = -1;
	}
	reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS)(luaState, lastAccuracy.load());
	reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS)(luaState, forceActive ? 1 : 0);
	return 2;
}

int __cdecl Rage::NativeManualFire(void* luaState) noexcept {
	manualFire = ReadToggle(luaState, manualFire);
	reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS)(luaState, manualFire ? 1 : 0);
	return 1;
}

int __cdecl Rage::NativeDischargeStop(void* luaState) noexcept {
	Aimbot::SetDischargeAllowed(ReadToggle(luaState, Aimbot::DischargeAllowed()));
	return 0;
}

int __cdecl Rage::NativeDtShotTicks(void* luaState) noexcept {
	double value = 0;
	if (ReadNumber(luaState, 1, value) && value >= 0 && value <= 16) {
		Aimbot::SetShotShiftLimit(static_cast<int>(value));
	}
	return 0;
}

int __cdecl Rage::NativeCmdShootPos(void* luaState) noexcept {
	cmdShootPos = ReadToggle(luaState, cmdShootPos);
	const auto push = reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS);
	push(luaState, cmdShootPos ? 1 : 0);
	push(luaState, UpdateAvailable() ? 1 : 0);
	return 2;
}

int __cdecl Rage::NativeScopeOnFail(void*) noexcept {
	scopeOnFail = true;
	return 0;
}

int __cdecl Rage::NativeHcSeeds(void* luaState) noexcept {
	double value = 0;
	if (ReadNumber(luaState, 1, value)) {
		Aimbot::SetHitchanceSeeds(static_cast<int>(value));
	}
	reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS)(luaState, Aimbot::HitchanceSeeds());
	return 1;
}

int __cdecl Rage::NativeHcBench(void* luaState) noexcept {
	double reset = 0;
	ReadNumber(luaState, 1, reset);
	const auto push = reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS);
	for (bool exact : { false, true }) {
		double avg = 0, max = 0;
		int calls = 0;
		Aimbot::HitchanceBench(exact, avg, max, calls, reset != 0);
		push(luaState, avg);
		push(luaState, max);
		push(luaState, calls);
	}
	return 6;
}

int __cdecl Rage::NativeSkeetState(void* luaState) noexcept {
	const auto push = reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS);
	push(luaState, lastRageTarget);
	push(luaState, (lastRageFlags & RAGE_FLAG_HC_FAILED) ? 1 : 0);
	push(luaState, (lastRageFlags & Obj::FLAG_SHOT) ? 1 : 0);
	push(luaState, lastWeaponDamage);
	return 4;
}

int __cdecl Rage::NativeExploitState(void* luaState) noexcept {
	const auto push = reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS);
	push(luaState, exploit.defensive);
	push(luaState, exploit.shiftWindow ? 1 : 0);
	push(luaState, exploit.mode);
	int charged = exploit.charged, needed = 0;
	if (!Aimbot::ExploitCharge(charged, needed)) {
		charged = exploit.charged;
	}
	push(luaState, std::clamp(charged, 0, 64));
	push(luaState, exploit.swappedShot ? 1 : 0);
	push(luaState, exploit.recentShot ? 1 : 0);
	push(luaState, exploit.choked);
	push(luaState, exploit.cmd);
	push(luaState, std::clamp(needed, 0, 64));
	return 9;
}

int __cdecl Rage::NativeResolverInfo(void* luaState) noexcept {
	double index = 0;
	if (!ReadNumber(luaState, 1, index))
		return 0;
	const Aimbot::ResolverInfo_t info = Aimbot::GetResolverInfo(static_cast<int>(index));
	if (!info.ok)
		return 0;
	const auto push = reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS);
	push(luaState, info.misses);
	push(luaState, info.side);
	push(luaState, info.mode);
	push(luaState, info.lock);
	push(luaState, info.lastMiss);
	return 5;
}

int __cdecl Rage::NativeHoldChoke(void* luaState) noexcept {
	holdChoke = ReadToggle(luaState, holdChoke);
	reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS)(luaState, holdChoke ? 1 : 0);
	return 1;
}

int __cdecl Rage::NativeNetInfo(void* luaState) noexcept {
	static void* const engineClient = []() -> void* {
		using CreateInterfaceFn = void*(__cdecl*)(const char*, int*);
		const HMODULE module = GetModuleHandleA(_("engine.dll"));
		auto create = module ? reinterpret_cast<CreateInterfaceFn>(GetProcAddress(module, _("CreateInterface"))) : nullptr;
		return create ? create(_("VEngineClient014"), nullptr) : nullptr;
	}();
	if (engineClient == nullptr)
		return 0;
	auto** engineVtable = *static_cast<void***>(engineClient);
	void* info = reinterpret_cast<void*(__thiscall*)(void*)>(engineVtable[78])(engineClient);
	if (info == nullptr)
		return 0;
	auto** vtable = *static_cast<void***>(info);
	const auto flow = [&](std::size_t slot, int dir) {
		return reinterpret_cast<float(__thiscall*)(void*, int)>(vtable[slot])(info, dir);
	};
	const auto push = reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS);
	push(luaState, flow(9, 0));
	push(luaState, flow(9, 1));
	push(luaState, flow(11, 1));
	push(luaState, flow(12, 0));
	push(luaState, flow(14, 1));
	push(luaState, flow(14, 0));
	push(luaState, flow(13, 1));
	push(luaState, flow(13, 0));
	push(luaState, reinterpret_cast<bool(__thiscall*)(void*)>(vtable[6])(info) ? 1 : 0);
	float frameTime = 0, frameDev = 0, startDev = 0;
	reinterpret_cast<void(__thiscall*)(void*, float*, float*, float*)>(vtable[25])(info, &frameTime, &frameDev, &startDev);
	push(luaState, frameTime);
	push(luaState, frameDev);
	return 11;
}

int __cdecl Rage::NativeMassiveFake(void* luaState) noexcept {
	double side = 0, choke = 0, offset = 0;
	if (ReadNumber(luaState, 2, choke)) {
		massiveChoke = std::clamp(static_cast<int>(choke), 2, 62);
	}
	if (ReadNumber(luaState, 3, offset)) {
		massiveOffset = std::clamp(static_cast<int>(offset), 0, 180);
	}
	massiveSide = ReadNumber(luaState, 1, side) ? (side > 0) - (side < 0) : 0;
	if (massiveSide != 0 && !bodySuspended) {
		auto& bodyYaw = *reinterpret_cast<int*>(BODY_YAW_MODE);
		bodySaved = bodyYaw;
		bodySuspended = true;
		bodyYaw = 0;
	}
	reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS)(luaState, massiveActive ? 1 : 0);
	return 1;
}

int __cdecl Rage::NativeFakewalk(void* luaState) noexcept {
	double choke = 0;
	const int wanted = ReadNumber(luaState, 1, choke) ? std::clamp(static_cast<int>(choke), 0, 62) : 0;
	const int limit = wanted > 0 ? FakewalkLimit(wanted) : 0;
	fakewalkChoke = limit >= 2 ? wanted : 0;
	if (limit >= 2 && !bodySuspended) {
		auto& bodyYaw = *reinterpret_cast<int*>(BODY_YAW_MODE);
		bodySaved = bodyYaw;
		bodySuspended = true;
		bodyYaw = 0;
	}
	const auto push = reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS);
	push(luaState, limit >= 2 ? limit : 0);
	push(luaState, fakewalkActive ? 1 : 0);
	return 2;
}

bool Rage::ChokeHoldRequested() noexcept {
	return holdChoke.load();
}

int Rage::TargetMinDamage(int index) noexcept {
	if (manualClick)
		return 1;
	return index > 0 && index < 65 ? targetMinDamage[index].load(std::memory_order_relaxed) : -1;
}

int __cdecl Rage::NativeTargetDamage(void* luaState) noexcept {
	double index = 0, damage = -1;
	if (!ReadNumber(luaState, 1, index) || index < 1 || index > 64)
		return 0;
	if (!ReadNumber(luaState, 2, damage) || damage < 0) {
		damage = -1;
	}
	targetMinDamage[static_cast<int>(index)] = static_cast<int>(damage);
	reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS)(luaState, originalScan != nullptr ? 1 : 0);
	return 1;
}

int __cdecl Rage::NativeServerHitboxes(void* luaState) noexcept {
	static std::uint8_t* const drawCall =
		PatternScan(GetModuleHandleA(_("server.dll")), _("E8 ? ? ? ? F6 83 ? ? ? ? ? 0F 84 ? ? ? ? 33 FF 39 BB"));
	static void* const draw = drawCall ? drawCall + 5 + *reinterpret_cast<std::int32_t*>(drawCall + 1) : nullptr;
	static void* const playerByIndex =
		PatternScan(GetModuleHandleA(_("server.dll")), _("85 C9 7E 32 A1 ? ? ? ? 3B 48 18 7F 28 81 F9 00 08 00 00"));
	double index = 0, duration = 0, mono = 1;
	if (draw == nullptr || playerByIndex == nullptr || !ReadNumber(luaState, 1, index))
		return 0;
	ReadNumber(luaState, 2, duration);
	ReadNumber(luaState, 3, mono);
	void* player = reinterpret_cast<void*(__fastcall*)(int)>(playerByIndex)(static_cast<int>(index));
	if (player == nullptr)
		return 0;
	float seconds = static_cast<float>(duration);
	int monoColor = mono != 0 ? 1 : 0;
	__asm {
		movss xmm1, seconds
		push monoColor
		mov ecx, player
		call draw
	}
	reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS)(luaState, 1);
	return 1;
}

void* Rage::EngineClient() noexcept {
	static void* const engineClient = []() -> void* {
		using CreateInterfaceFn = void*(__cdecl*)(const char*, int*);
		const HMODULE module = GetModuleHandleA(_("engine.dll"));
		auto create = module ? reinterpret_cast<CreateInterfaceFn>(GetProcAddress(module, _("CreateInterface"))) : nullptr;
		return create ? create(_("VEngineClient014"), nullptr) : nullptr;
	}();
	return engineClient;
}

void* Rage::NetChannel() noexcept {
	void* engine = EngineClient();
	return engine ? reinterpret_cast<void*(__thiscall*)(void*)>((*static_cast<void***>(engine))[78])(engine) : nullptr;
}

bool Rage::InEngine(const void* p) noexcept {
	static std::uintptr_t first = 0, last = 0;
	if (!first) {
		if (const auto base = reinterpret_cast<std::uintptr_t>(GetModuleHandleA(_("engine.dll")))) {
			const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
			first = base;
			last = base + nt->OptionalHeader.SizeOfImage;
		}
	}
	const auto a = reinterpret_cast<std::uintptr_t>(p);
	return a >= first && a < last;
}

void Rage::RecordIncoming(const void* chan, double now) noexcept {
	if (chan != receivedChan) {
		std::memset(received, 0, sizeof(received));
		receivedHead = 0;
		receivedChan = chan;
	}
	const auto* c = static_cast<const std::uint8_t*>(chan);
	const auto sequence = *reinterpret_cast<const std::int32_t*>(c + CHAN_IN_SEQUENCE);
	const InPacket_t& newest = received[(receivedHead - 1) & 255];
	if (receivedHead && newest.sequence == sequence)
		return;
	received[receivedHead++ & 255] = { sequence, *reinterpret_cast<const std::int32_t*>(c + CHAN_IN_RELIABLE), now };
}

float Rage::Latency(void* chan, int flow) noexcept {
	return reinterpret_cast<float(__thiscall*)(void*, int)>((*static_cast<void***>(chan))[9])(chan, flow);
}

int __fastcall Rage::SendDatagramHook(void* chan, void* edx, void* datagram) {
	const int ms = fakeMs;
	if (!platFloatTime || (ms <= 0 && applied <= 0.0) || chan != NetChannel())
		return originalSend(chan, edx, datagram);
	const double now = platFloatTime();
	RecordIncoming(chan, now);

	const double unlag = *reinterpret_cast<const std::int32_t*>(MAX_UNLAG_MS) * 0.001;
	const double room = unlag - Latency(chan, 0) - lastLerp - Engine::IntervalPerTick();
	const double target = std::fmax(0.0, std::fmin(ms * 0.001, room));
	const double dt = std::fmin(now - appliedAt, 0.1);
	applied = target < applied ? target : std::fmin(target, applied + dt * RAMP_RATE);
	appliedAt = now;
	if (applied <= 0.0)
		return originalSend(chan, edx, datagram);

	const InPacket_t* pick = nullptr;
	for (std::uint32_t i = 1; i <= 256 && i <= receivedHead; ++i) {
		const InPacket_t& p = received[(receivedHead - i) & 255];
		if (p.time <= now - applied) {
			pick = &p;
			break;
		}
	}
	if (!pick)
		return originalSend(chan, edx, datagram);

	auto* c = static_cast<std::uint8_t*>(chan);
	auto& sequence = *reinterpret_cast<std::int32_t*>(c + CHAN_IN_SEQUENCE);
	auto& reliable = *reinterpret_cast<std::int32_t*>(c + CHAN_IN_RELIABLE);
	const std::int32_t realSequence = sequence, realReliable = reliable;
	sequence = pick->sequence;
	reliable = pick->reliable;
	const int result = originalSend(chan, edx, datagram);
	sequence = realSequence;
	reliable = realReliable;
	return result;
}

void Rage::PatchNetChannel() noexcept {
	void* chan = NetChannel();
	if (!chan)
		return;
	void** table = *static_cast<void***>(chan);
	if (!InEngine(table[NETCHAN_SEND_DATAGRAM]) && table[NETCHAN_SEND_DATAGRAM] != &SendDatagramHook) {
		table = *reinterpret_cast<void***>(static_cast<std::uint8_t*>(table[-2]) + 8);
	}
	if (!table || table == patchedTable)
		return;
	void* current = table[NETCHAN_SEND_DATAGRAM];
	if (current == &SendDatagramHook) {
		patchedTable = table;
		return;
	}
	if (!InEngine(current))
		return;
	DWORD oldProtection{};
	if (!VirtualProtect(&table[NETCHAN_SEND_DATAGRAM], sizeof(void*), PAGE_READWRITE, &oldProtection))
		return;
	originalSend = reinterpret_cast<SendDatagramFn>(current);
	table[NETCHAN_SEND_DATAGRAM] = reinterpret_cast<void*>(&SendDatagramHook);
	DWORD ignored{};
	VirtualProtect(&table[NETCHAN_SEND_DATAGRAM], sizeof(void*), oldProtection, &ignored);
	patchedTable = table;
}

void __fastcall Rage::FrameStageHook(void* client, void* edx, int stage) {
	originalFrameStage(client, edx, stage);
	if (stage != 4 || !platFloatTime)
		return;
	PatchNetChannel();
	if (void* chan = NetChannel(); chan && originalSend) {
		RecordIncoming(chan, platFloatTime());
	}
}

bool Rage::InstallFakeLatency() noexcept {
	const HMODULE tier0 = GetModuleHandleA(_("tier0.dll"));
	platFloatTime = tier0 ? reinterpret_cast<double (*)()>(GetProcAddress(tier0, _("Plat_FloatTime"))) : nullptr;
	using CreateInterfaceFn = void*(__cdecl*)(const char*, int*);
	const HMODULE clientModule = GetModuleHandleA(_("client.dll"));
	auto create = clientModule ? reinterpret_cast<CreateInterfaceFn>(GetProcAddress(clientModule, _("CreateInterface"))) : nullptr;
	void* client = create ? create(_("VClient018"), nullptr) : nullptr;
	return platFloatTime && client &&
		SwapSlot(reinterpret_cast<std::uintptr_t>(*static_cast<void**>(client)), CLIENT_FRAME_STAGE,
			reinterpret_cast<void*>(&FrameStageHook), originalFrameStage);
}

int __cdecl Rage::NativeFakeLatency(void* luaState) noexcept {
	double ms = 0;
	if (ReadNumber(luaState, 1, ms)) {
		fakeMs = static_cast<int>(std::fmin(std::fmax(ms, 0.0), 1000.0));
	}
	const auto push = reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS);
	push(luaState, fakeMs);
	push(luaState, applied * 1000.0);
	push(luaState, originalSend ? 1 : 0);
	return 3;
}

int __cdecl Rage::NativeStandingProbe(void* luaState) noexcept {
	standingProbe = ReadToggle(luaState, standingProbe);
	const auto push = reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS);
	push(luaState, lastProbe.target);
	push(luaState, lastProbe.damage);
	push(luaState, lastProbe.hitchanceOk ? 1 : 0);
	reinterpret_cast<PushStringFn>(LUA_PUSH_STRING_ADDRESS)(luaState, Aimbot::LastProbeStatus());
	return 4;
}

int __cdecl Rage::NativeRageStatus(void* luaState) noexcept {
	reinterpret_cast<PushStringFn>(LUA_PUSH_STRING_ADDRESS)(luaState, Aimbot::LastStatus());
	return 1;
}

int __cdecl Rage::NativeLastShot(void* luaState) noexcept {
	if (lastShot.target < 0)
		return 0;
	const auto push = reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS);
	push(luaState, lastShot.target);
	push(luaState, lastShot.cmd);
	push(luaState, lastShot.damage);
	push(luaState, lastShot.hitgroup);
	push(luaState, lastShot.hitchance);
	return 5;
}
