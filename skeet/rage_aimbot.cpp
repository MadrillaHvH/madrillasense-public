#include "rage_aimbot.hpp"
#include "rage_hooks.hpp"

bool Rage::Aimbot::HotkeyActive(std::uintptr_t item) noexcept {
	const int mode = *reinterpret_cast<int*>(item + 0x14);
	if (mode < 0 || mode > 3)
		return false;
	return reinterpret_cast<const HotkeyTestFn*>(HOTKEY_TEST_TABLE)[mode](reinterpret_cast<void*>(item));
}

float Rage::Aimbot::GroupMultiplier(int group) noexcept {
	return group >= 0 && group < 16 ? reinterpret_cast<const float*>(HITGROUP_DAMAGE_MULT)[group] : 1.f;
}

float Rage::Aimbot::ScaleDamage(void* player, float damage, float armorRatio, int group) noexcept {
	const Engine::Netvars_t& n = Engine::Offsets();
	const bool heavy = Engine::Field<bool>(player, n.heavyArmor);
	switch (group) {
	case Engine::GROUP_HEAD:
		damage *= heavy ? 2.f : 4.f;
		break;
	case Engine::GROUP_STOMACH:
		damage *= 1.25f;
		break;
	case Engine::GROUP_LEFT_LEG:
	case Engine::GROUP_RIGHT_LEG:
		damage *= 0.75f;
		break;
	default:
		break;
	}
	const int armor = Engine::Field<int>(player, n.armor);
	const bool armored = group == Engine::GROUP_HEAD ? Engine::Field<bool>(player, n.helmet)
													 : group == Engine::GROUP_GENERIC || group == Engine::GROUP_CHEST ||
			group == Engine::GROUP_STOMACH || group == Engine::GROUP_LEFT_ARM || group == Engine::GROUP_RIGHT_ARM;
	if (armor > 0 && armored) {
		float bonus = 0.5f, ratio = armorRatio * 0.5f, armorBonus = 1.f;
		if (heavy) {
			bonus = 0.33f;
			ratio *= 0.5f;
			armorBonus = 0.33f;
		}
		float reduced = damage * ratio;
		if (heavy) {
			reduced *= 0.85f;
		}
		if ((damage - damage * ratio) * (armorBonus * bonus) > static_cast<float>(armor)) {
			reduced = damage - static_cast<float>(armor) / bonus;
		}
		damage = reduced;
	}
	return damage;
}

bool Rage::Aimbot::RayHits(const Box_t& box, Engine::Vec_t eye, Engine::Vec_t dir, float range, float& fraction) noexcept {
	const Engine::Vec_t end = eye + dir * range;
	return box.radius > 0.f ? Engine::SegmentHitsCapsule(eye, end, box.a, box.b, box.radius, fraction)
							: Engine::SegmentHitsBox(eye, end, *box.bone, box.mins, box.maxs, fraction);
}

int Rage::Aimbot::ConVarInt(std::uintptr_t global, std::uint32_t key, int fallback) noexcept {
	auto cv = At<std::uintptr_t>(global) ^ key;
	if (!cv)
		return fallback;
	for (std::uintptr_t parent; (parent = *reinterpret_cast<std::uintptr_t*>(cv + 0x1C)) != cv && parent;) {
		cv = parent;
	}
	return static_cast<int>(*reinterpret_cast<std::uint32_t*>(cv + 0x30) ^ static_cast<std::uint32_t>(cv));
}

float Rage::Aimbot::SpreadCurve(int itemId, int mode, float recoilIndex, float r) noexcept {
	if (itemId == 64 && mode == 1)
		return 1.f - r * r;
	if (itemId == 28 && recoilIndex < 3.f) {
		for (int j = 3; static_cast<float>(j) > recoilIndex; --j) {
			r *= r;
		}
		return 1.f - r;
	}
	return r;
}

const std::array<Rage::Aimbot::SeedDraw_t, 256>& Rage::Aimbot::SeedDraws(bool patterns) noexcept {
	static std::array<SeedDraw_t, 256> draws[2];
	static bool made[2]{};
	auto& d = draws[patterns];
	if (!made[patterns]) {
		for (int seed = 0; seed < 256; ++seed) {
			Engine::RandomSeed(seed + 1);
			const float r0 = Engine::RandomFloat(0.f, 1.f), t0 = Engine::RandomFloat(0.f, 2.f * Engine::PI);
			float r1, t1;
			if (patterns) {
				t1 = Engine::RandomFloat(0.f, 2.f * Engine::PI);
				r1 = Engine::RandomFloat(0.f, 1.f);
			} else {
				r1 = Engine::RandomFloat(0.f, 1.f);
				t1 = Engine::RandomFloat(0.f, 2.f * Engine::PI);
			}
			d[seed] = { r0, std::cos(t0), std::sin(t0), r1, std::cos(t1), std::sin(t1) };
		}
		made[patterns] = true;
	}
	return d;
}

void Rage::Aimbot::BuildSpreadSeeds(const Ws_t* ws, float inaccuracy, const std::uint8_t* seeds, int count, Spread_t* out) noexcept {
	const auto& draws = SeedDraws(ConVarInt(0x43468520u, 0x394BFF56u, 1) != 0);
	const float inacc = std::min(1.f, inaccuracy);
	for (int i = 0; i < count; ++i) {
		const SeedDraw_t& d = draws[seeds[i]];
		const float a = SpreadCurve(ws->itemId, ws->weaponMode, ws->recoilIndex, d.r0) * inacc;
		const float b = SpreadCurve(ws->itemId, ws->weaponMode, ws->recoilIndex, d.r1) * ws->spread;
		out[i] = { b * d.c1 + a * d.c0, b * d.s1 + a * d.s0 };
	}
}

const std::uint8_t* Rage::Aimbot::FullSeedOrder() noexcept {
	static const std::array<std::uint8_t, GAME_SEEDS> order = [] {
		std::array<std::uint8_t, GAME_SEEDS> out{};
		bool used[GAME_SEEDS]{};
		const auto* native = reinterpret_cast<const std::uint8_t*>(HITCHANCE_SEED_ORDER);
		int count = 0;
		for (int i = 0; i < SPREAD_ENTRIES; i += 2) {
			out[count++] = native[i];
			used[native[i]] = true;
		}
		for (int seed = 0; seed < GAME_SEEDS; ++seed) {
			if (!used[seed]) {
				out[count++] = static_cast<std::uint8_t>(seed);
			}
		}
		return out;
	}();
	return order.data();
}

int Rage::Aimbot::FirstGroup(
	const std::vector<Box_t>& boxes, Engine::Vec_t eye, Engine::Vec_t dir, float range, float* fractionOut) noexcept {
	float best = FLT_MAX;
	int group = -1;
	for (const Box_t& box : boxes) {
		float fraction = 0.f;
		if (RayHits(box, eye, dir, range, fraction) && fraction < best) {
			best = fraction;
			group = box.group;
		}
	}
	if (fractionOut) {
		*fractionOut = best;
	}
	return group;
}

float Rage::Aimbot::ScanEstimate(const std::vector<Box_t>* sets, int setCount, Engine::Vec_t eye, Engine::Vec_t point, int pointGroup,
	float pointDamage, float minDamage, int bullets, float range) noexcept {
	static constexpr int ORDER[]{ 0, 2, 3, 4, 6, 15, 16, 17, 18, 7, 8, 9, 10, 11, 12 };
	static constexpr int RANK[]{ 5, 0, 2, 1, 4, 4, 6, 6, 3 };
	const auto groupRank = [](int group) {
		return group >= 0 && group < 9 ? RANK[group] : 5;
	};
	const float needMult = pointDamage > 0.f ? minDamage / (pointDamage / GroupMultiplier(pointGroup)) : FLT_MAX;
	const Box_t* byIndex[19]{};
	for (const Box_t& box : sets[0]) {
		if (box.index >= 0 && box.index < 19) {
			byIndex[box.index] = &box;
		}
	}
	Engine::Vec_t fwd, right, up;
	Engine::AngleVectors(Engine::VectorAngles(point - eye), fwd, right, up);
	int hits = 0;
	constexpr int SAMPLES = 32;
	for (int k = 0; k < SAMPLES; ++k) {
		const Spread_t& s = spreadStopped[k * (SPREAD_ENTRIES / SAMPLES)];
		const Engine::Vec_t dir = Engine::Normalize(fwd + right * s.x + up * s.y);
		float best = FLT_MAX;
		int group = -1, limit = 6;
		for (const int index : ORDER) {
			const Box_t* box = byIndex[index];
			if (!box)
				continue;
			if (groupRank(box->group) > limit)
				break;
			float fraction = 0.f;
			if (!RayHits(*box, eye, dir, range, fraction) || fraction >= best)
				continue;
			best = fraction;
			group = box->group;
			if (group != Engine::GROUP_HEAD)
				break;
			limit = 2;
		}
		if (group < 0 || !(bullets > 1 || group == pointGroup || GroupMultiplier(group) >= needMult))
			continue;
		bool all = true;
		for (int v = 1; v < setCount && all; ++v) {
			const int other = FirstGroup(sets[v], eye, dir, range);
			all = other >= 0 && (pointGroup != Engine::GROUP_HEAD || other == Engine::GROUP_HEAD);
		}
		if (all) {
			++hits;
		}
	}
	return static_cast<float>(hits) / SAMPLES;
}

float Rage::Aimbot::LagLatency(const Ws_t* ws) noexcept {
	return std::fmin(ws->lerp + At<float>(Addr::NET_LATENCY), At<int>(Addr::MAX_UNLAG_MS) * 0.001f);
}

bool Rage::Aimbot::InWindow(const Ws_t* ws, int tickbase, int tick) noexcept {
	const float interval = Engine::IntervalPerTick();
	return std::fabs(LagLatency(ws) - (tickbase * interval - tick * interval)) <= 0.2f;
}

bool Rage::Aimbot::LagcompActive(const Ws_t* ws, int index) noexcept {
	auto cv = At<std::uintptr_t>(Addr::CL_LAGCOMPENSATION) ^ 0x3AE06513u;
	if (!cv)
		return true;
	for (std::uintptr_t parent; (parent = *reinterpret_cast<std::uintptr_t*>(cv + 0x1C)) != cv && parent;) {
		cv = parent;
	}
	if ((*reinterpret_cast<std::uint32_t*>(cv + 0x30) ^ static_cast<std::uint32_t>(cv)) == 0)
		return false;
	const std::uint8_t* state = PlayerState(index);
	const auto* mask = reinterpret_cast<const std::uint32_t*>(reinterpret_cast<const std::uint8_t*>(ws) + 0x1EC);
	if (!state || !(mask[(index & 63) >> 5] & (1u << (index & 31))))
		return true;
	const int k = TimeToTicks(*reinterpret_cast<const float*>(state + 0x110), Engine::IntervalPerTick());
	if (k >= *reinterpret_cast<const int*>(state + 0x168) - 1)
		return true;
	if (*reinterpret_cast<const int*>(state + 0x1D4) <= 1)
		return false;
	const auto& ring = *reinterpret_cast<const LagRing_t*>(state + PLAYER_STATE_RING);
	if (ring.count == 0 || !ring.ptr[ring.head & 31])
		return true;
	return k >= ring.ptr[ring.head & 31]->simTick;
}

void Rage::Aimbot::ApplyResolverRetag(const LagRecord_t* record) noexcept {
	auto* r = const_cast<LagRecord_t*>(record);
	if ((r->flags & 0xC0) != 0xC0)
		return;
	r->flags &= ~0x40u;
	using SetModeFn = void(__fastcall*)(LagRecord_t*, int);
	reinterpret_cast<SetModeFn>(Addr::RECORD_SET_RESOLVER_MODE)(r, r->mode + 1);
}

bool Rage::Aimbot::TellsPose(const LagRecord_t* r, std::uint32_t pointFlags) noexcept {
	constexpr std::uint32_t NEED = RecordFlag::MATRICES | RecordFlag::VARIANTS;
	return (r->side == 1 || r->side == 2) && (r->flags & NEED) == NEED && !(pointFlags & 0x38);
}

std::uint8_t Rage::Aimbot::PosesCrossed(void* player, const LagRecord_t* r, Engine::Vec_t from, Engine::Vec_t dir) noexcept {
	static constexpr int VARIANT_OF_MODE[3]{ 1, 2, 0 };
	static thread_local std::vector<Box_t> boxes;
	int count = 0;
	const Engine::StudioBox_t* studio = Engine::Hitboxes(player, count);
	std::uint8_t crossed = 0;
	for (int m = 0; studio && m < 3; ++m) {
		BuildBoxes(studio, count, reinterpret_cast<const Engine::Matrix3x4_t*>(&r->variant[VARIANT_OF_MODE[m]].hbMat), true, boxes);
		if (FirstGroup(boxes, from, dir, MAX_RANGE) >= 0) {
			crossed |= 1 << m;
		}
	}
	return crossed;
}

Rage::Aimbot::ShotMemory_t& Rage::Aimbot::UpdateMemory(int index, const std::uint8_t* state) noexcept {
	ShotMemory_t& memory = shotMemory[index];
	const std::uint8_t count = state[0xA4];
	if (void* player = Engine::Entity(index); memory.player != player) {
		memory = {};
		memory.player = player;
		memory.hitsSeen = count;
	}
	auto& pending = memory.pending;
	for (int hits = count >= memory.hitsSeen ? count - memory.hitsSeen : count; hits > 0 && !pending.empty(); --hits) {
		ShotMemory_t::Entry_t entry = pending.front();
		pending.erase(pending.begin());
		if (!(entry.crossed >> entry.mode & 1))
			continue;
		entry.hit = true;
		entry.wrong = static_cast<std::uint8_t>(7 & ~entry.crossed);
		Learn(memory, entry);
	}
	memory.hitsSeen = count;
	std::erase_if(pending, [](const ShotMemory_t::Entry_t& e) {
		return std::fabs(Engine::Curtime() - e.time) > 1.f;
	});
	return memory;
}

void Rage::Aimbot::SetSituation(ShotMemory_t::Entry_t& e, int index, const LagRecord_t* r, Engine::Vec_t eye) noexcept {
	void* player = Engine::Entity(index);
	const Engine::Vec_t origin{ r->origin.x, r->origin.y, r->origin.z };
	e.yaw = YawDiff(r->variant[1].goalFeetYaw, Engine::VectorAngles(origin - eye).yaw);
	e.air = player && !(Engine::Field<int>(player, Engine::Offsets().flags) & 1);
}

int Rage::Aimbot::RememberedMode(int index, const std::uint8_t* state, const LagRecord_t* r, Engine::Vec_t eye) noexcept {
	const ShotMemory_t& memory = UpdateMemory(index, state);
	if (memory.known.empty())
		return -1;
	ShotMemory_t::Entry_t now{};
	SetSituation(now, index, r, eye);
	unsigned wrong = 0;
	for (auto e = memory.known.rbegin(); e != memory.known.rend(); ++e) {
		if (e->air != now.air || std::fabs(YawDiff(e->yaw, now.yaw)) > 35.f || std::fabs(Engine::Curtime() - e->time) > 120.f)
			continue;
		if (e->hit && !(wrong >> e->mode & 1))
			return e->mode;
		if ((wrong | e->wrong) == 7)
			break;
		wrong |= e->wrong;
	}
	if (wrong == 0)
		return -1;
	const int mode = r->mode % 3;
	for (const int m : { mode ? mode : 1, mode ? 3 - mode : 2 }) {
		if (!(wrong >> m & 1)) {
			return m;
		}
	}
	return 0;
}

void Rage::Aimbot::SkipRuledOutModes(LagRecord_t* r, int index, Engine::Vec_t eye) noexcept {
	if ((r->side != 1 && r->side != 2) || !(r->flags & 0x80))
		return;
	std::uint8_t* state = PlayerState(index);
	if (!state)
		return;
	const std::uint8_t* bucket = state + 0x10 + 0x24 * r->side;
	const auto missTime = [bucket](int m) {
		return *reinterpret_cast<const float*>(bucket + 0xC + 8 * m);
	};
	const auto ruledOut = [&](int m) {
		return missTime(m) != 0.f && std::fabs(Engine::Curtime() - missTime(m)) < 5.f;
	};
	const int mode = r->mode % 3;
	int next = mode;
	if (const int remembered = r->source != 2 ? RememberedMode(index, state, r, eye) : -1; remembered >= 0) {
		next = remembered;
	} else if (mode == 0 && (missTime(1) == 0.f || missTime(2) == 0.f)) {
		next = missTime(1) != 0.f ? 2 : 1;
	} else if (ruledOut(mode) && r->source != 2) {
		const int first = mode ? 3 - mode : 1, second = mode ? 0 : 2;
		next = !ruledOut(first) ? first : !ruledOut(second) ? second : mode;
	}
	if (next == mode)
		return;
	using SetModeFn = void(__fastcall*)(LagRecord_t*, int);
	reinterpret_cast<SetModeFn>(Addr::RECORD_SET_RESOLVER_MODE)(r, r->mode - mode + next);
}

Rage::Aimbot::Window_t Rage::Aimbot::LagWindow(const Ws_t* ws) noexcept {
	const float interval = Engine::IntervalPerTick();
	const float now = Engine::Curtime(), lat = LagLatency(ws), unlag = At<int>(Addr::MAX_UNLAG_MS) * 0.001f;
	const float deadTime = static_cast<float>(static_cast<int>((ws->serverTick + ws->dtSend) * interval - unlag));
	const int dead = TimeToTicks(deadTime, interval);
	const int earliest = std::max(static_cast<int>(std::ceil((now - lat - 0.2f) / interval)) + 1, dead);
	const int latest = std::min(static_cast<int>(std::floor((now - lat + 0.2f) / interval)) - 1, ws->maxCmdTick + ws->dtSend);
	return { earliest, latest, dead, now, lat };
}

bool Rage::Aimbot::MatricesUsable(const LagRecord_t* record) noexcept {
	if (!(record->flags & RecordFlag::MATRICES))
		return false;
	const float* m = &record->hbMat[0][0][0];
	for (int i = 0; i < 19 * 12; ++i) {
		if (!std::isfinite(m[i])) {
			return false;
		}
	}
	return true;
}

int Rage::Aimbot::ValidRecords(int index, const Ws_t* ws, const LagRecord_t* out[32]) noexcept {
	const std::uint8_t* state = PlayerState(index);
	if (!state)
		return 0;
	const auto& ring = *reinterpret_cast<const LagRing_t*>(state + PLAYER_STATE_RING);
	const Window_t window = LagWindow(ws);
	const int earliest = window.earliest, latest = window.latest;
	const std::uint32_t ringCount = std::min<std::uint32_t>(ring.count, 32);
	int count = 0;
	const LagRecord_t* newer = nullptr;
	for (std::uint32_t i = 0; i < ringCount; ++i) {
		const LagRecord_t* record = ring.ptr[(ring.head + i) & 31];
		if (!record)
			break;
		if (newer) {
			const Engine::Vec_t d{ record->origin.x - newer->origin.x, record->origin.y - newer->origin.y,
				record->origin.z - newer->origin.z };
			if (Engine::Dot(d, d) > 4096.f)
				break;
		}
		newer = record;
		if (record->simTick < earliest)
			break;
		if (record->simTick > latest || !MatricesUsable(record))
			continue;
		out[count++] = record;
	}
	return count;
}

bool Rage::Aimbot::FallbackTick(std::uint8_t* obj, int index, const Ws_t* ws, int& tick) noexcept {
	const std::uint8_t* state = PlayerState(index);
	if (!state || (At<std::uint32_t>(obj, Rage::Obj::FLAGS) & 1))
		return false;
	const auto& ring = *reinterpret_cast<const LagRing_t*>(state + PLAYER_STATE_RING);
	const LagRecord_t* newest = ring.count ? ring.ptr[ring.head & 31] : nullptr;
	if (!newest)
		return false;
	const Window_t w = LagWindow(ws);
	const int e = std::max(w.earliest, w.dead);
	tick = w.latest < e ? w.latest : std::clamp(newest->simTick, e, w.latest);
	return true;
}

bool Rage::Aimbot::RestoreRecord(
	std::uint8_t* obj, Ws_t* ws, void* player, int index, int tick, LagRecord_t& out, std::uint32_t& outFlags) noexcept {
	const std::uint32_t objf = At<std::uint32_t>(obj, Rage::Obj::FLAGS);
	const std::uint32_t cur = At<std::uint32_t>(0x4346DB1Cu);
	const bool current = (ws->flags & 0x4000) || (cur != 0xFFFFFFFFu && (cur & 0xFFFF) == static_cast<std::uint32_t>(index));
	const std::uint32_t rflags = (current ? 1u : 0u) | ((objf & 1) ? 0u : 4u) | (objf & 8u);
	using RestoreFn = bool(__fastcall*)(Ws_t*, void*, int, std::uint32_t, LagRecord_t*, std::uint32_t*);
	outFlags = 0;
	return reinterpret_cast<RestoreFn>(0x4336C53Bu)(ws, player, tick, rflags, &out, &outFlags) && MatricesUsable(&out);
}

const Rage::HbMatrices& Rage::Aimbot::PoseMatrices(int index, const LagRecord_t* record) noexcept {
	const Overshoot_t& o = overshoot[index & 63];
	return o.record == record && o.tick == record->simTick ? o.mat : record->hbMat;
}

void Rage::Aimbot::ObserveOvershoot(int index, void* player) noexcept {
	static const int lbyOff = Engine::Netvar(_("DT_CSPlayer"), _("m_flLowerBodyYawTarget"));
	static const int eyeOff = Engine::Netvar(_("DT_CSPlayer"), _("m_angEyeAngles[0]"));
	static const int simOff = Engine::Netvar(_("DT_CSPlayer"), _("m_flSimulationTime"));
	const std::uint8_t* state = PlayerState(index);
	if (!state || !lbyOff || !eyeOff || !simOff)
		return;
	const auto& ring = *reinterpret_cast<const LagRing_t*>(state + PLAYER_STATE_RING);
	if (ring.count < 2)
		return;
	const LagRecord_t* r0 = ring.ptr[ring.head & 31];
	const LagRecord_t* r1 = ring.ptr[(ring.head + 1) & 31];
	if (!r0 || !r1)
		return;
	Overshoot_t& o = overshoot[index & 63];
	const float interval = Engine::IntervalPerTick();
	if (TimeToTicks(Engine::Field<float>(player, simOff), interval) != r0->simTick || o.seenTick == r0->simTick)
		return;
	const bool havePrev = o.seenTick == r1->simTick;
	const float prevLby = o.seenLby;
	const float lby = Engine::Field<float>(player, lbyOff), eye = Engine::Field<float>(player, eyeOff + 4);
	o.seenTick = r0->simTick;
	o.seenLby = lby;

	const int gap = r0->simTick - r1->simTick;
	const bool standing = r0->velocity.x * r0->velocity.x + r0->velocity.y * r0->velocity.y < 1.f &&
		(Engine::Field<int>(player, Engine::Offsets().flags) & 1);
	if (!havePrev || gap <= 16 || !standing || std::fabs(YawDiff(lby, eye)) > 2.f || !(r0->flags & RecordFlag::VARIANTS))
		return;

	const float d = YawDiff(prevLby, eye);
	const LagVariant_t* v = nullptr;
	for (const LagVariant_t& variant : r0->variant) {
		const float side = YawDiff(variant.goalFeetYaw, eye);
		if (side * d > 0.f && (!v || std::fabs(side) > std::fabs(YawDiff(v->goalFeetYaw, eye)))) {
			v = &variant;
		}
	}
	if (!v)
		return;
	const float base = std::fabs(YawDiff(v->goalFeetYaw, eye));
	const float extra = std::min(std::fabs(d), base + 100.f * gap * interval) - base;
	if (extra < 5.f)
		return;

	std::memcpy(o.mat, v->hbMat, sizeof(o.mat));
	const float a = (d > 0.f ? extra : -extra) * Engine::PI / 180.f, c = std::cos(a), s = std::sin(a);
	for (int i = 2; i < 19; ++i) {
		for (int col = 0; col < 4; ++col) {
			float x = o.mat[i][0][col], y = o.mat[i][1][col];
			if (col == 3) {
				x -= r0->origin.x;
				y -= r0->origin.y;
			}
			float nx = c * x - s * y, ny = s * x + c * y;
			if (col == 3) {
				nx += r0->origin.x;
				ny += r0->origin.y;
			}
			o.mat[i][0][col] = nx;
			o.mat[i][1][col] = ny;
		}
	}
	o.record = r0;
	o.tick = r0->simTick;
	o.extra = d > 0.f ? extra : -extra;
}

bool Rage::Aimbot::Extrapolate(Ws_t* ws, void* player, LagRecord_t& out) noexcept {
	using ExtrapolateFn = int(__fastcall*)(Ws_t*, void*, LagRecord_t*, std::uint32_t*);
	std::uint32_t flags = 0;
	reinterpret_cast<ExtrapolateFn>(Addr::EXTRAPOLATE_RECORD)(ws, player, &out, &flags);
	return (flags & 0x20) && MatricesUsable(&out);
}

bool Rage::Aimbot::ExtrapolationPredictable(int index, const LagRecord_t& out) noexcept {
	const std::uint8_t* state = PlayerState(index);
	if (!state)
		return false;
	const auto& ring = *reinterpret_cast<const LagRing_t*>(state + PLAYER_STATE_RING);
	const LagRecord_t* r[4]{};
	const std::uint32_t n = std::min<std::uint32_t>(std::min<std::uint32_t>(ring.count, 32), 4);
	for (std::uint32_t i = 0; i < n; ++i) {
		r[i] = ring.ptr[(ring.head + i) & 31];
	}
	if (n < 3 || !r[0] || !r[1] || !r[2])
		return false;

	const float dt = Engine::IntervalPerTick();
	const int ticks = out.simTick - r[0]->simTick;
	const int gap[3]{ r[0]->simTick - r[1]->simTick, r[1]->simTick - r[2]->simTick, n > 3 && r[3] ? r[2]->simTick - r[3]->simTick : 0 };
	if (gap[0] < 1 || gap[0] > 16 || gap[1] < 1 || gap[1] > 16)
		return false;
	if (ticks < 0 || ticks > 16 || ticks * dt > 0.2f || ticks > (gap[0] + gap[1]) * 2 + 2)
		return false;

	const auto heading = [](const Vec3_t& v) {
		return std::atan2(v.y, v.x);
	};
	const auto speed = [](const Vec3_t& v) {
		return std::sqrt(v.x * v.x + v.y * v.y);
	};
	const auto wrap = [](float a) {
		return std::remainder(a, 6.2831853f);
	};
	const auto turn = [&](const LagRecord_t* newer, const LagRecord_t* older, int g) {
		return std::min(speed(newer->velocity), speed(older->velocity)) > 20.f
			? wrap(heading(newer->velocity) - heading(older->velocity)) / (g * dt)
			: 0.f;
	};
	const float turn1 = turn(r[1], r[2], gap[1]);
	const float turnError = gap[2] >= 1 && gap[2] <= 16 ? std::fabs(turn1 - turn(r[2], r[3], gap[2])) : 1.5708f;

	const float t = gap[0] * dt;
	const float mid = heading(r[1]->velocity) + turn1 * t * 0.5f, end = heading(r[1]->velocity) + turn1 * t;
	const float s1 = speed(r[1]->velocity);
	const float px = r[1]->origin.x + std::cos(mid) * s1 * t - r[0]->origin.x;
	const float py = r[1]->origin.y + std::sin(mid) * s1 * t - r[0]->origin.y;
	const float vx = std::cos(end) * s1 - r[0]->velocity.x, vy = std::sin(end) * s1 - r[0]->velocity.y;
	const float positionError = std::sqrt(px * px + py * py);
	const float velocityError = std::max(std::sqrt(vx * vx + vy * vy), positionError / t);
	if (!(positionError <= 4.f && velocityError <= 40.f))
		return false;

	const float time = ticks * dt;
	const float uncertainty = positionError + (velocityError + 2.f) * time + 0.5f * speed(r[0]->velocity) * turnError * time * time;
	return uncertainty <= 8.f;
}

int Rage::Aimbot::ChooseRecords(std::uint8_t* obj, const LagRecord_t* const valid[32], int count, const LagRecord_t* out[5]) noexcept {
	constexpr int BUDGET_TABLE[5]{ 1, 1, 3, 2, 5 };
	const int boost = At<int>(obj, Rage::Obj::ACCURACY_BOOST);
	const int budget = BUDGET_TABLE[boost >= 0 && boost < 5 ? boost : 1];
	const int order[5]{ 0, count - 1, count / 2, count / 4, 3 * count / 4 };
	int chosen = 0;
	for (int i = 0; i < 5 && chosen < budget; ++i) {
		if (order[i] < 0 || order[i] >= count)
			continue;
		const LagRecord_t* record = valid[order[i]];
		if (std::find(out, out + chosen, record) == out + chosen) {
			out[chosen++] = record;
		}
	}
	return chosen;
}

void Rage::Aimbot::BuildBoxes(
	const Engine::StudioBox_t* studio, int count, const Engine::Matrix3x4_t* matrices, bool perHitbox, std::vector<Box_t>& out) noexcept {
	out.clear();
	for (int i = 0; i < count && i < 19; ++i) {
		const Engine::StudioBox_t& s = studio[i];
		if (!perHitbox && (s.bone < 0 || s.bone >= 128))
			continue;
		const Engine::Matrix3x4_t& bone = matrices[perHitbox ? i : s.bone];
		out.push_back({ i, s.group, Engine::Transform(s.mins, bone), Engine::Transform(s.maxs, bone), s.radius, &bone, s.mins, s.maxs });
	}
}

const Rage::Engine::Matrix3x4_t* Rage::Aimbot::Matrices(const HbMatrices& m) noexcept {
	return reinterpret_cast<const Engine::Matrix3x4_t*>(&m);
}

float Rage::Aimbot::Damage(Ws_t* ws, void* local, void* player, Engine::Vec_t point, int group, float minDamage) noexcept {
	FireBulletData_t data{};
	reinterpret_cast<FbdInitFn>(FBD_INIT_ADDRESS)(&data, ws->weapon, At<std::uint8_t>(CFG_AUTO_PENETRATION));
	AutowallFilter_t filter{ reinterpret_cast<void*>(AUTOWALL_FILTER_VTABLE), {}, 0, 0x0600400B, 0x0600400B,
		minDamage / GroupMultiplier(group) };
	Engine::Vec_t start = Eye(ws);
	const int ret = reinterpret_cast<AutowallFn>(AUTOWALL_ADDRESS)(local, &start, &point, &filter, &data);
	if (!awProbe.set) {
		awProbe = { true, ret, data.damage, data.trace.entity == player, data.trace.entity != nullptr, data.trace.hitgroup,
			data.trace.fraction, data.flags, filter.needDamage };
	}
	if (ret <= 0 && data.damage <= 0.f)
		return 0.f;
	if (data.damage <= 0.f) {
		data.damage = static_cast<float>(ret);
	}
	const int bullets = std::max(1, data.winfo.bullets);
	return bullets * std::floor(ScaleDamage(player, data.damage, data.winfo.armorRatio, group));
}

bool Rage::Aimbot::MultipointPoint(
	std::uint8_t* obj, const Ws_t* ws, Engine::Vec_t center, Engine::Vec_t offset, Engine::Vec_t& out) noexcept {
	const int slider = At<int>(obj, Rage::Obj::MULTIPOINT_SCALE);
	const float cap = slider == 24 ? 1.f : std::min(0.9f, slider * 0.01f - 0.01f);
	if (ws->flags & 0x4000) {
		out = center + offset * cap;
		return true;
	}
	const Engine::Vec_t eye = Eye(ws);
	const float d = Engine::Length(center - eye);
	if (d <= 0.f)
		return false;
	const Engine::Vec_t dir = (center - eye) * (1.f / d);
	const float s = At<int>(obj, Rage::Obj::HITCHANCE) * 0.01f;
	const float thr = ws->cone * d * s * s;
	const Engine::Vec_t p = center + offset;
	const float seg = d + 60.f;
	const float t = std::clamp(Engine::Dot(p - eye, dir), 0.f, seg);
	const float dist = Engine::Length(p - (eye + dir * t));
	if (dist - thr <= 0.f)
		return false;
	const float r = Engine::Length(offset);
	if (r <= 0.f)
		return false;
	const float k = std::sqrt((dist - thr) * (dist - thr) + (t - d) * (t - d)) / r;
	out = center + offset * std::clamp(std::min(k, cap), 0.25f, 0.9f);
	return true;
}

int Rage::Aimbot::AutoMinDamage(const Ws_t* ws, int health, float weaponDamage) noexcept {
	using CycleFn = float(__thiscall*)(void*, int);
	const float cycle = reinterpret_cast<CycleFn>((*static_cast<void***>(ws->weapon))[433])(ws->weapon, 0);
	const float x = cycle * static_cast<float>(std::max(health + 1, 10)) * ((ws->flags & 0x4000) ? 1.f : 1.25f);
	int min = static_cast<int>(std::max(std::min(x, weaponDamage - 1.f), 1.f) + 0.5f);
	const int shots = std::max(1, (health + min - 1) / min);
	if (shots > 1) {
		min = std::min(health / shots * 4 / 3 + 1, min);
	}
	return min;
}

float Rage::Aimbot::RequiredHitchance(std::uint8_t* obj, const Ws_t* ws) noexcept {
	const int dt = At<int>(Addr::DT_HITCHANCE);
	return ((ws->flags & 0x8000000) && dt > 0 ? dt : At<int>(obj, Rage::Obj::HITCHANCE)) * 0.01f;
}

bool Rage::Aimbot::Pick(std::uint8_t* obj, Ws_t* ws, void* cmd, Candidate_t& best, int& bestIndex, int onlyIndex, int maxRecords) noexcept {
	awProbe.set = false;
	bestIndex = -1;
	if (!At<std::uint8_t>(CFG_ENABLED)) {
		std::snprintf(status, sizeof(status), _("off: ragebot Enabled is unchecked"));
		return false;
	}
	if (!Engine::Init()) {
		std::snprintf(status, sizeof(status), _("off: engine init failed (interfaces / netvars)"));
		return false;
	}
	if (ws->weapon == nullptr) {
		std::snprintf(status, sizeof(status), _("off: no weapon in ws"));
		return false;
	}
	using FirearmFn = bool(__fastcall*)(int);
	if (!reinterpret_cast<FirearmFn>(Addr::ITEM_IS_FIREARM)(ws->itemId)) {
		std::snprintf(status, sizeof(status), _("off: not a firearm (item %d)"), ws->itemId);
		return false;
	}
	void* local = Engine::LocalPlayer();
	if (!local) {
		std::snprintf(status, sizeof(status), _("off: no local player"));
		return false;
	}

	const auto scanStart = std::chrono::steady_clock::now();
	const Engine::Netvars_t& n = Engine::Offsets();
	const float requiredHc = RequiredHitchance(obj, ws);
	const int menuDamage = GetOverrides().minDamage < 0 && At<std::uint8_t>(obj, Rage::Obj::MINDMG_OVERRIDE) &&
			HotkeyActive(reinterpret_cast<std::uintptr_t>(obj) + 0x90)
		? At<int>(obj, Rage::Obj::MINDMG_OVERRIDE_VALUE)
		: At<int>(obj, Rage::Obj::MIN_DAMAGE);
	const std::uint32_t hitboxes = At<std::uint32_t>(CFG_TARGET_HITBOXES);
	const std::uint32_t multipoint = HotkeyActive(CFG_MULTIPOINT_KEY) ? At<std::uint32_t>(obj, Rage::Obj::MULTIPOINT_MASK) : 0u;
	const int maxFov = At<int>(obj, 0x40);
	const float weaponDamage = *reinterpret_cast<const float*>(ws->winfo + 0x14);
	const Engine::Angle_t view{ *reinterpret_cast<float*>(static_cast<std::uint8_t*>(cmd) + CMD_VIEWANGLES),
		*reinterpret_cast<float*>(static_cast<std::uint8_t*>(cmd) + CMD_VIEWANGLES + 4), 0.f };
	const Engine::Vec_t viewFwd = Engine::AngleForward(view);

	BuildSpread(ws, ws->inaccuracy, spread);
	BuildSpread(ws, StoppedInaccuracy(ws), spreadStopped);
	if (hcSeeds == GAME_SEEDS) {
		BuildSpreadSeeds(ws, ws->inaccuracy, FullSeedOrder(), GAME_SEEDS, spreadFull.data());
		BuildSpreadSeeds(ws, StoppedInaccuracy(ws), FullSeedOrder(), GAME_SEEDS, spreadStoppedFull.data());
	}
	const float range = WeaponRange(ws);
	const bool forceSafeKey = HotkeyActive(Addr::FORCE_SAFE_KEY);
	const bool preferSafe = At<std::uint8_t>(Addr::PREFER_SAFE) != 0;

	static thread_local std::vector<Box_t> sets[4];
	float bestScore = -1.f;

	struct {
		int entities = 0, alive = 0, enemies = 0, boned = 0, records = 0, unpredictable = 0, points = 0, damaged = 0;
		float maxDamage = 0.f, need = 0.f;
	} diag;

	for (int index = 1; index <= 64; ++index) {
		if (onlyIndex && index != onlyIndex)
			continue;
		void* player = Engine::Entity(index);
		if (!player || player == local || Engine::IsDormant(player))
			continue;
		++diag.entities;
		if (Engine::Field<int>(player, n.health) <= 0 || Engine::Field<std::uint8_t>(player, n.lifeState) != 0)
			continue;
		if (n.immunity && Engine::Field<bool>(player, n.immunity))
			continue;
		++diag.alive;
		if (Engine::Field<int>(player, n.team) == Engine::Field<int>(local, n.team))
			continue;
		if (reinterpret_cast<Plist_t*>(PLAYER_LIST)[index].whitelist)
			continue;
		++diag.enemies;

		const Engine::Vec_t origin = Engine::Field<Engine::Vec_t>(player, n.origin);
		if (maxFov < 180 && Engine::Dot(viewFwd, Engine::Normalize(origin - Eye(ws))) < std::cos(maxFov * Engine::PI / 180.f))
			continue;

		int count = 0;
		const Engine::StudioBox_t* studio = Engine::Hitboxes(player, count);
		if (!studio || count <= 0)
			continue;

		const int health = Engine::Field<int>(player, n.health);
		float minDamage = menuDamage >= 100 ? static_cast<float>(health + menuDamage - 100)
			: menuDamage > 0                ? static_cast<float>(std::min(menuDamage, health + 5))
											: static_cast<float>(AutoMinDamage(ws, health, weaponDamage));
		if (const int targetDamage = TargetMinDamage(index); targetDamage >= 0) {
			minDamage = static_cast<float>(targetDamage);
		}
		if (ws->itemId == 31) {
			minDamage = static_cast<float>(health);
		}
		const int plistBody = reinterpret_cast<Plist_t*>(PLAYER_LIST)[index].preferBody;
		const bool forceBody = plistBody == 3;
		const bool preferBody = plistBody >= 2 || (plistBody == 0 && At<std::uint8_t>(CFG_PREFER_BODY));

		const int plistSafe = reinterpret_cast<Plist_t*>(PLAYER_LIST)[index].safePoint;
		const bool needSafe = plistSafe == 2 || (plistSafe == 0 && forceSafeKey);
		const bool wantSafe = needSafe || (plistSafe == 0 && preferSafe);

		const LagRecord_t* valid[32];
		const LagRecord_t* records[5];
		int ticks[5];
		std::uint32_t pointFlags[5]{};
		bool inAir = false;
		alignas(16) static LagRecord_t restored[2][65][5];
		alignas(16) static LagRecord_t extrapolated[65];
		const bool extrapolating = !LagcompActive(ws, index);
		int recordCount = 0;
		if (!extrapolating) {
			int tickCount = ChooseRecords(obj, valid, ValidRecords(index, ws, valid), records);
			std::uint32_t base = 4;
			for (int k = 0; k < tickCount; ++k) {
				ticks[k] = records[k]->simTick;
			}
			if (tickCount == 0 && FallbackTick(obj, index, ws, ticks[0])) {
				tickCount = 1, base = 0;
			}
			LagRecord_t* bank = restored[maxRecords == 1][index];
			for (int k = 0; k < tickCount && recordCount < maxRecords; ++k) {
				std::uint32_t of = 0;
				LagRecord_t& rec = bank[recordCount];
				if (!RestoreRecord(obj, ws, player, index, ticks[k], rec, of))
					continue;
				SkipRuledOutModes(&rec, index, Eye(ws));
				std::uint32_t pf = base;
				if (of & 0x40) {
					if (k != 0)
						break;
					pf |= 0x20;
					inAir = true;
				}
				if (of & 0x10) {
					pf |= 0x08;
				}
				if (of & 0x20) {
					pf |= 0x10;
				}
				records[recordCount] = &rec;
				ticks[recordCount] = ticks[k];
				pointFlags[recordCount++] = pf;
				if (inAir) {
					break;
				}
			}
		} else if (Extrapolate(ws, player, extrapolated[index])) {
			if (USE_EXTRAPOLATION_FILTER && !ExtrapolationPredictable(index, extrapolated[index])) {
				++diag.unpredictable;
				continue;
			}
			ApplyResolverRetag(&extrapolated[index]);
			SkipRuledOutModes(&extrapolated[index], index, Eye(ws));
			records[recordCount] = &extrapolated[index];
			ticks[recordCount++] = extrapolated[index].simTick;
		}
		if (USE_OVERSHOOT) {
			ObserveOvershoot(index, player);
		}
		diag.records += recordCount;
		if (recordCount == 0)
			continue;
		++diag.boned;

		Candidate_t targetBest;
		float targetScore = -1.f;
		static thread_local std::vector<std::pair<float, Candidate_t>> found;
		for (int pose = 0; pose < std::min(recordCount, maxRecords); ++pose) {
			const LagRecord_t* record = records[pose];
			found.clear();
			bool duplicate = false;
			for (int earlier = 0; earlier < pose && !duplicate; ++earlier) {
				const LagRecord_t* e = records[earlier];
				const Engine::Vec_t d{ record->origin.x - e->origin.x, record->origin.y - e->origin.y, record->origin.z - e->origin.z };
				duplicate = Engine::Dot(d, d) < 0.01f && record->side == e->side && record->mode == e->mode;
			}
			if (duplicate)
				continue;
			std::vector<Box_t>& boxes = sets[0];
			BuildBoxes(studio, count, Matrices(PoseMatrices(index, record)), true, boxes);
			int setCount = 1;
			if (wantSafe && (record->flags & RecordFlag::VARIANTS)) {
				for (const LagVariant_t& variant : record->variant) {
					BuildBoxes(studio, count, Matrices(variant.hbMat), true, sets[setCount++]);
				}
			}
			if (needSafe && setCount == 1)
				continue;
			const int tick = ticks[pose];

			for (const Box_t& box : boxes) {
				const int bit = GroupMaskBit(box.index, box.group);
				if (!(hitboxes & bit) || box.group == Engine::GROUP_GEAR || (forceBody && box.group == Engine::GROUP_HEAD))
					continue;
				const Engine::StudioBox_t& s = studio[box.index];
				const Engine::Vec_t center = Engine::Transform((s.mins + s.maxs) * 0.5f, *box.bone);

				Candidate_t points[4];
				int pointCount = 0;
				points[pointCount++] = { center, box.index, box.group };
				if ((multipoint & bit) && box.radius > 0.f &&
					(box.group == Engine::GROUP_HEAD || box.group == Engine::GROUP_CHEST || box.group == Engine::GROUP_STOMACH)) {
					const Engine::Vec_t dir = Engine::Normalize(center - Eye(ws));
					const Engine::Vec_t right = Engine::Normalize(Engine::Cross(dir, { 0.f, 0.f, 1.f }));
					const Engine::Vec_t up = Engine::Normalize(Engine::Cross(right, dir));
					for (const Engine::Vec_t offset : { up * box.radius, right * box.radius, right * -box.radius }) {
						Engine::Vec_t point;
						if (MultipointPoint(obj, ws, center, offset, point)) {
							points[pointCount++] = { point, box.index, box.group };
						}
					}
				}

				for (int p = 0; p < pointCount; ++p) {
					Candidate_t& c = points[p];
					c.tick = tick;
					c.minDamage = minDamage;
					c.health = health;
					c.record = record;
					c.extrapolated = extrapolating;
					c.pointFlags = pointFlags[pose];
					c.damage = Damage(ws, local, player, c.pos, c.group, minDamage);
					++diag.points;
					diag.maxDamage = std::max(diag.maxDamage, c.damage);
					diag.need = minDamage;
					if (c.damage < minDamage)
						continue;
					++diag.damaged;
					const bool lethal = c.damage >= health;
					const bool body = c.group == Engine::GROUP_CHEST || c.group == Engine::GROUP_STOMACH;
					const float shots = std::ceil(health / std::max(1.f, c.damage));
					const float base = (16.f - std::min(15.f, shots)) * 10000.f +
						(body && (inAir || plistBody == 2 || (lethal && preferBody)) ? 2500.f : 0.f) + c.damage;
					found.push_back({ base, c });
				}
			}

			std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) {
				return a.first > b.first;
			});
			constexpr int MAX_HITCHANCE_POINTS = 4;
			constexpr auto SCAN_BUDGET = std::chrono::milliseconds(2);
			const bool slow = wantSafe && std::chrono::steady_clock::now() - scanStart > SCAN_BUDGET;
			const int maxBody = slow ? 1 : MAX_HITCHANCE_POINTS, maxOther = slow ? MAX_HITCHANCE_POINTS - 1 : MAX_HITCHANCE_POINTS;
			int tried = 0, triedBody = 0;
			for (std::size_t k = 0; k < found.size(); ++k) {
				Candidate_t& c = found[k].second;
				const bool bodyList = wantSafe && (c.group == Engine::GROUP_CHEST || c.group == Engine::GROUP_STOMACH);
				if (bodyList ? triedBody++ >= maxBody : tried++ >= maxOther)
					continue;
				c.needSafe = needSafe;
				const int hcSets = needSafe ? setCount : 1;
				c.hitchance = ScanEstimate(sets, hcSets, Eye(ws), c.pos, c.group, c.damage, minDamage, ws->bullets, range);
				const bool hcOk = c.hitchance >= requiredHc;
				c.hitchanceStopped = c.hitchance;
				c.safe = setCount > 1 && hcOk &&
					(needSafe ||
						ScanEstimate(sets, setCount, Eye(ws), c.pos, c.group, c.damage, minDamage, ws->bullets, range) >= requiredHc);
				const float score = found[k].first + (wantSafe && c.safe ? 200000.f : 0.f) + (hcOk ? 5000.f : 0.f);
				if (score > targetScore) {
					targetScore = score;
					targetBest = c;
				}
				if (hcOk && (!wantSafe || c.safe)) {
					break;
				}
			}
		}

		const float priority = targetScore + (reinterpret_cast<Plist_t*>(PLAYER_LIST)[index].highPriority ? 1e6f : 0.f);
		if (targetBest.hitbox >= 0 && priority > bestScore) {
			bestScore = priority;
			best = targetBest;
			bestIndex = index;
		}
	}

	if (bestIndex < 0) {
		std::snprintf(status, sizeof(status),
			_("no target: ents %d alive %d enemies %d boned %d records %d unpredictable %d points %d ok %d max dmg %.0f/%.0f"
			  " | aw ret %d dmg %.1f hit player %d hit any %d group %d frac %.2f flags %X need %.1f"),
			diag.entities, diag.alive, diag.enemies, diag.boned, diag.records, diag.unpredictable, diag.points, diag.damaged,
			diag.maxDamage, diag.need, awProbe.ret, awProbe.damage, awProbe.hitPlayer, awProbe.hitAny, awProbe.hitgroup, awProbe.fraction,
			awProbe.flags, awProbe.need);
		return false;
	}
	return true;
}

bool Rage::Aimbot::SafeSetHit(
	const std::vector<Box_t>& set, Engine::Vec_t eye, Engine::Vec_t dir, float range, int pointGroup, float minMult) noexcept {
	float fraction = 0.f;
	if (pointGroup == Engine::GROUP_HEAD) {
		float head = FLT_MAX;
		for (const Box_t& box : set) {
			if (box.group == Engine::GROUP_HEAD && box.radius > 0.f && RayHits(box, eye, dir, range, fraction)) {
				head = std::min(head, fraction);
			}
		}
		if (head == FLT_MAX)
			return false;
		for (const Box_t& box : set) {
			if ((box.group == Engine::GROUP_CHEST || box.group == Engine::GROUP_STOMACH) && box.radius > 0.f &&
				RayHits(box, eye, dir, range, fraction) && fraction < head) {
				return false;
			}
		}
		return true;
	}
	for (const Box_t& box : set) {
		if (box.radius > 0.f && GroupMultiplier(box.group) >= minMult && RayHits(box, eye, dir, range, fraction)) {
			return true;
		}
	}
	return false;
}

float Rage::Aimbot::ApproxFinalHitchance(
	std::uint8_t* obj, Ws_t* ws, const Candidate_t& c, int index, float required, bool early) noexcept {
	if (ws->flags & 0x4000)
		return 1.f;
	void* player = Engine::Entity(index);
	void* local = Engine::LocalPlayer();
	int count = 0;
	const Engine::StudioBox_t* studio = player ? Engine::Hitboxes(player, count) : nullptr;
	if (!local || !studio || count <= 0)
		return 0.f;

	static thread_local std::vector<Box_t> pose, variants[3];
	static thread_local Engine::Matrix3x4_t bones[128];
	if (c.record) {
		BuildBoxes(studio, count, Matrices(PoseMatrices(index, c.record)), true, pose);
	} else {
		if (!Engine::SetupBones(player, bones, 128, 0x100, Engine::Curtime()))
			return 0.f;
		BuildBoxes(studio, count, bones, false, pose);
	}
	const bool safe = c.needSafe && c.record && (c.record->flags & RecordFlag::VARIANTS) && c.hitbox >= 0 && c.hitbox < count &&
		studio[c.hitbox].radius > 0.f;
	float minMult = 0.f;
	if (safe) {
		for (int v = 0; v < 3; ++v) {
			BuildBoxes(studio, count, Matrices(c.record->variant[v].hbMat), true, variants[v]);
		}
		if (ws->itemId != 31) {
			const auto shots = [&](float damage) {
				const int d = static_cast<int>(damage);
				return d > 0 ? std::max(1, (c.health - 1 + d) / d) : INT_MAX;
			};
			const float base = c.damage / GroupMultiplier(c.group);
			const int need = shots(c.damage);
			minMult = GroupMultiplier(c.group);
			for (const float m : { 0.75f, 1.f, 1.25f, 4.f }) {
				if (shots(m * base) <= need) {
					minMult = m;
					break;
				}
			}
		}
	}

	const Engine::Vec_t eye = Eye(ws);
	Engine::Vec_t fwd, right, up;
	Engine::AngleVectors(Engine::VectorAngles(c.pos - eye), fwd, right, up);
	const std::uint64_t fastMask = At<std::uint64_t>(obj, 0x1AC);
	const int n = early || ((fastMask >> (index & 63)) & 1) ? 32 : 64;
	const SpreadTable& table = early ? spreadStopped : spread;
	const float range = WeaponRange(ws);
	const int sets = safe ? 3 : 1, total = sets * n;
	const int budget = total - static_cast<int>(std::nearbyint(total * required)) + 2;
	int hits = 0, samples = 0;
	for (int k = 0; k < n; ++k) {
		const Spread_t& s = table[k * (SPREAD_ENTRIES / n)];
		const Engine::Vec_t dir = Engine::Normalize(fwd + right * s.x + up * s.y);
		const float t = Engine::Dot(c.pos - eye, dir);
		const float miss = t < 0.f || t > range + 40.f ? FLT_MAX : Engine::Length(c.pos - (eye + dir * t));
		int h = 0;
		if (miss < 60.f) {
			if (!safe) {
				float fraction = 0.f;
				const int group = FirstGroup(pose, eye, dir, range, &fraction);
				if (group >= 0 && Damage(ws, local, player, eye + dir * (range * fraction + 2.f), group, c.minDamage) >= c.minDamage) {
					h = 1;
				}
			} else {
				for (const auto& set : variants) {
					h += SafeSetHit(set, eye, dir, range, c.group, minMult) ? 1 : 0;
				}
				if (h && Damage(ws, local, player, eye + dir * t, c.group, c.minDamage) < c.minDamage) {
					h = 0;
				}
			}
		}
		hits += h;
		samples += sets;
		if (samples - hits > budget) {
			break;
		}
	}
	return samples - hits >= budget ? 0.f : static_cast<float>(hits) / samples;
}

float Rage::Aimbot::NativeHitchance(std::uint8_t* obj, Ws_t* ws, const Candidate_t& c, int index, float required, bool early,
	const SpreadTable& now, const SpreadTable& stopped) noexcept {
	static_assert(sizeof(SpreadTable) == 0x400);
	std::memcpy(obj + 0xD1C, now.data(), sizeof(SpreadTable));
	std::memcpy(obj + 0x111C, stopped.data(), sizeof(SpreadTable));
	At<int>(obj, 0x1C4) = ws->cmdNumber;
	static Target_t t;
	std::memset(&t, 0, sizeof(t));
	t.index = index;
	t.health = c.health;
	t.best.pos = { c.pos.x, c.pos.y, c.pos.z };
	t.best.damage = static_cast<int>(c.damage);
	t.best.hitbox = c.hitbox;
	t.best.hitgroup = c.group;
	t.best.flags = c.needSafe ? 1u : 0u;
	t.cfg.minDamage = static_cast<int>(c.minDamage);
	t.cfg.hitchance = required;
	std::memcpy(t.record, c.record, sizeof(t.record));
	auto& flags = At<std::uint32_t>(obj, Rage::Obj::FLAGS);
	if (early) {
		flags |= 8u;
	}
	float hc = 0.f;
	using FinalHcFn = bool(__thiscall*)(void*, Ws_t*, Target_t*, float*);
	reinterpret_cast<FinalHcFn>(0x4341B4C2u)(obj, ws, &t, &hc);
	if (early) {
		flags &= ~8u;
	}
	return hc;
}

float Rage::Aimbot::ExactHitchance(std::uint8_t* obj, Ws_t* ws, const Candidate_t& c, int index, float required, bool early) noexcept {
	if (ws->flags & 0x4000)
		return 1.f;
	const bool fast = (At<std::uint64_t>(obj, 0x1AC) >> (index & 63)) & 1;
	const int n = (early || fast) ? 32 : 64, stride = SPREAD_ENTRIES / n, calls = GAME_SEEDS / n;
	const FullSpread& full = early ? spreadStoppedFull : spreadFull;
	SpreadTable table{};
	const float margin = 3.f * std::sqrt(std::max(0.f, required * (1.f - required)) / 64.f * (192.f / 255.f));
	float sum = 0.f;
	for (int k = 0; k < calls; ++k) {
		for (int i = 0; i < n; ++i) {
			table[i * stride] = full[k * n + i];
		}
		sum += NativeHitchance(obj, ws, c, index, 0.f, early, early ? spread : table, early ? table : spreadStopped);
		if (sum >= required * calls)
			return sum / calls;
		if (sum + static_cast<float>(calls - k - 1) < required * calls)
			return sum / calls;
		if ((k + 1) * n == 64 && std::fabs(sum / (k + 1) - required) > margin) {
			return sum / (k + 1);
		}
	}
	return sum / calls;
}

float Rage::Aimbot::FinalHitchance(std::uint8_t* obj, Ws_t* ws, const Candidate_t& c, int index, float required, bool early) noexcept {
	if (!c.record)
		return ApproxFinalHitchance(obj, ws, c, index, required, early);
	LARGE_INTEGER t0, t1, f;
	QueryPerformanceCounter(&t0);
	const bool exact = hcSeeds == GAME_SEEDS;
	const float hc = exact ? ExactHitchance(obj, ws, c, index, required, early)
						   : NativeHitchance(obj, ws, c, index, required, early, spread, spreadStopped);
	QueryPerformanceCounter(&t1);
	QueryPerformanceFrequency(&f);
	const double us = static_cast<double>(t1.QuadPart - t0.QuadPart) * 1e6 / static_cast<double>(f.QuadPart);
	HcBench_t& b = hcBench[exact ? 1 : 0];
	b.totalUs += us;
	b.maxUs = std::max(b.maxUs, us);
	++b.calls;
	return hc;
}

const char* Rage::Aimbot::LastStatus() noexcept {
	return status;
}

int Rage::Aimbot::LastTarget() noexcept {
	return lastTarget;
}

const char* Rage::Aimbot::LastProbeStatus() noexcept {
	return probeStatus;
}

bool Rage::Aimbot::PickQuiet(
	std::uint8_t* obj, Ws_t* ws, void* cmd, Candidate_t& best, int& index, int onlyIndex, char* scanStatus) noexcept {
	char realStatus[sizeof(status)];
	std::memcpy(realStatus, status, sizeof(status));
	status[0] = 0;
	const bool found = Pick(obj, ws, cmd, best, index, onlyIndex, 1);
	if (found) {
		std::snprintf(status, sizeof(status), _("target %d hitbox %d dmg %.0f hc %.2f"), index, best.hitbox, best.damage, best.hitchance);
	}
	if (scanStatus) {
		std::memcpy(scanStatus, status, sizeof(status));
	}
	std::memcpy(status, realStatus, sizeof(status));
	return found;
}

Rage::Aimbot::Probe_t Rage::Aimbot::ProbeFrom(std::uint8_t* obj, const Ws_t* ws, void* cmd, float eyeHeight) noexcept {
	Ws_t copy = *ws;
	copy.eye.z += eyeHeight - copy.eyeHeight;
	copy.eyeHeight = eyeHeight;
	Candidate_t best;
	int index = -1;
	if (!PickQuiet(obj, &copy, cmd, best, index, 0, probeStatus))
		return {};
	return { index, best.damage, best.hitchance, best.hitchance >= RequiredHitchance(obj, &copy) };
}

float Rage::Aimbot::MinInaccuracy(const Ws_t* ws) noexcept {
	using InaccuracyFn = float(__thiscall*)(void*, int);
	const std::size_t slot = (ws->m_fFlags & 2) ? 0x6D0 / 4 : 0x6CC / 4;
	return reinterpret_cast<InaccuracyFn>((*reinterpret_cast<void***>(ws->weapon))[slot])(ws->weapon, ws->weaponMode);
}

float Rage::Aimbot::ScopedHitchance(std::uint8_t* obj, const Ws_t* ws, const Candidate_t& c, int index, float required) noexcept {
	if (!c.record || !ws->weapon)
		return 1.f;
	using DataFn = std::uint8_t*(__thiscall*)(void*);
	using InaccuracyFn = float(__thiscall*)(void*, int);
	void** vtable = *reinterpret_cast<void***>(ws->weapon);
	const std::uint8_t* data = reinterpret_cast<DataFn>(vtable[0x734 / 4])(ws->weapon);
	if (!data)
		return 1.f;
	Ws_t scoped = *ws;
	scoped.weaponMode = 1;
	scoped.spread = reinterpret_cast<const float*>(data + 0x140)[1];
	const std::size_t slot = (ws->m_fFlags & 2) ? 0x6D0 / 4 : 0x6CC / 4;
	const float inaccuracy = reinterpret_cast<InaccuracyFn>(vtable[slot])(ws->weapon, 1);
	const SpreadTable saved = spreadStopped;
	BuildSpread(&scoped, inaccuracy, spreadStopped);
	static FullSpread savedFull;
	if (hcSeeds == GAME_SEEDS) {
		savedFull = spreadStoppedFull;
		BuildSpreadSeeds(&scoped, inaccuracy, FullSeedOrder(), GAME_SEEDS, spreadStoppedFull.data());
	}
	const float hc = FinalHitchance(obj, &scoped, c, index, required, true);
	spreadStopped = saved;
	if (hcSeeds == GAME_SEEDS) {
		spreadStoppedFull = savedFull;
	}
	return hc;
}

__declspec(naked) float __cdecl Rage::Aimbot::AccurateSpeed(void*) {
	__asm {
		mov  ecx, [esp + 4]
		mov  eax, 0x433F0C03
		call eax
		sub  esp, 4
		movss dword ptr [esp], xmm0
		fld  dword ptr [esp]
		add  esp, 4
		ret
	}
}

int Rage::Aimbot::SimulateBrake(Ws_t* ws, std::uint8_t (&state)[0x140]) noexcept {
	void* local = Engine::LocalPlayer();
	if (!local || !ws->weapon) {
		simFail = 1;
		return -1;
	}
	using InitFn = void*(__thiscall*)(void*, void*, float, float, float, float, float, float, int, int);
	using StopFn = void(__fastcall*)(Ws_t*, void*, void*, void*);
	using SimTickFn = void(__thiscall*)(void*, void*, void*);
	const float accurate = AccurateSpeed(ws->weapon);
	simAccurate = accurate;
	if (!(accurate > 0.f && accurate < 300.f)) {
		simFail = 2;
		return -1;
	}
	reinterpret_cast<InitFn>(Addr::SIM_INIT)(state, local, ws->absOrigin.x, ws->absOrigin.y, ws->absOrigin.z, ws->velocity.x,
		ws->velocity.y, ws->velocity.z, ws->m_fFlags, ws->tickbase + 1);
	const Engine::Vec_t& velocity = *reinterpret_cast<const Engine::Vec_t*>(state + 0x10);
	simSpeed0 = std::sqrt(velocity.x * velocity.x + velocity.y * velocity.y);
	int ticks = 0;
	for (; ticks < 14 && velocity.x * velocity.x + velocity.y * velocity.y > accurate * accurate; ++ticks) {
		std::uint8_t simCmd[sizeof(ws->cmdCopy)];
		std::memcpy(simCmd, ws->cmdCopy, sizeof(simCmd));
		reinterpret_cast<StopFn>(Addr::SIM_FULL_STOP)(ws, local, simCmd, state);
		reinterpret_cast<SimTickFn>(Addr::SIM_TICK)(state, local, simCmd);
	}
	return ticks;
}

bool Rage::Aimbot::HittableOnceBraked(std::uint8_t* obj, Ws_t* ws, void* cmd, int target, float requiredHc) noexcept {
	alignas(16) std::uint8_t state[0x140]{};
	const Engine::Vec_t& origin = *reinterpret_cast<const Engine::Vec_t*>(state + 0x04);
	const Engine::Vec_t& velocity = *reinterpret_cast<const Engine::Vec_t*>(state + 0x10);
	const Engine::Vec_t start{ ws->absOrigin.x, ws->absOrigin.y, ws->absOrigin.z };
	const int ticks = SimulateBrake(ws, state);
	if (ticks < 0)
		return false;
	if (ticks == 0 || (origin.x == start.x && origin.y == start.y && origin.z == start.z))
		return false;
	const int simTickbase = *reinterpret_cast<const int*>(state + 0x20);
	const int simFlags = *reinterpret_cast<const int*>(state + 0x1C);
	Ws_t braked = *ws;
	braked.tickbase = simTickbase;
	braked.absOrigin = { origin.x, origin.y, origin.z };
	braked.eye = { origin.x, origin.y, origin.z + *reinterpret_cast<const float*>(state + 0x30) };
	braked.velocity = { velocity.x, velocity.y, velocity.z };
	braked.duckAmount = *reinterpret_cast<const float*>(state + 0x2C);
	braked.m_fFlags = simFlags;
	braked.flags = (braked.flags & ~0x40000u) | ((simFlags & 1) ? 0x40000u : 0u);
	const float savedCurtime = Engine::Curtime();
	Engine::SetCurtime(simTickbase * Engine::IntervalPerTick());
	Candidate_t best;
	int index = -1;
	const bool hittable =
		PickQuiet(obj, &braked, cmd, best, index, target) && FinalHitchance(obj, &braked, best, index, requiredHc, true) >= requiredHc;
	Engine::SetCurtime(savedCurtime);
	return hittable;
}

void Rage::Aimbot::ForceFakeDuck(const Ws_t* ws, int target) noexcept {
	using FirearmFn = bool(__fastcall*)(int);
	using CheckFn = bool(__cdecl*)();
	const auto buttons = *reinterpret_cast<const int*>(ws->cmdCopy + 0x30);
	if (!(At<std::uint32_t>(Addr::QUICK_STOP_OPTS) & 0x20) || ws->itemId == 31 ||
		!reinterpret_cast<FirearmFn>(Addr::ITEM_IS_FIREARM)(ws->itemId) || static_cast<std::uint8_t>(ws->movetype) != 2 ||
		!(ws->flags & 0x40000) || (buttons & 6))
		return;
	void* player = target > 0 ? Engine::Entity(target) : nullptr;
	if (!player || Engine::IsDormant(player) || !reinterpret_cast<CheckFn>(Addr::FAKEDUCK_FORCE_CHECK)())
		return;
	At<std::uint32_t>(Addr::MOVE_FLAGS) |= 0x100;
}

__declspec(naked) void Rage::Aimbot::Slot7Clamp() {
	__asm {
		and  dword ptr [edx + 14h], 0FFFFFFF7h
		mov  exploitObject, edx
		mov  ecx, shiftLimit
		test ecx, ecx
		jle  original
		cmp  eax, ecx
		cmovg eax, ecx
		mov  [esp + 28h], eax
		mov  shiftUsed, eax
		mov  shiftLimit, 0
		mov  dword ptr [edx + 124h], 0
		cmp  extraFullStop, 0
		je   done
		mov  dword ptr [edx + 124h], 3DCCCCCDh
		mov  dword ptr ds:[43468488h], 0
		or   dword ptr ds:[434759C0h], 8
	done:
		ret
	original:
		mov  dword ptr [edx + 124h], 3F000000h
		ret
	}
}

__declspec(naked) void Rage::Aimbot::Slot5Clamp() {
	__asm {
		mov  eax, shiftLimit
		test eax, eax
		jle  no_clamp
		cmp  ecx, eax
		cmovg ecx, eax
	no_clamp:
		mov  eax, [esp + 1Ch]
		inc  eax
		add  eax, ecx
		mov  [esp + 24h], eax
		ret
	}
}

__declspec(naked) void Rage::Aimbot::StopDecisionOr() {
	__asm {
		cmp  extraFullStop, 0
		jne  skip
		or   dword ptr ds:[43468488h], 4
	skip:
		ret
	}
}

__declspec(naked) void Rage::Aimbot::ChargeCompareEax() {
	__asm {
		cmp  extraFullStop, 0
		jne  partial
		cmp  eax, [edi + 0FCh]
		ret
	partial:
		cmp  eax, 1
		ret
	}
}

__declspec(naked) void Rage::Aimbot::ChargeCompareEcx() {
	__asm {
		cmp  extraFullStop, 0
		jne  partial
		cmp  ecx, [edi + 0FCh]
		ret
	partial:
		cmp  ecx, 1
		ret
	}
}

bool Rage::Aimbot::InstallShiftClamp() noexcept {
	if (shiftClampState)
		return shiftClampState > 0;
	static constexpr std::uint8_t SLOT7[] = { 0x83, 0x62, 0x14, 0xF7, 0xC7, 0x82, 0x24, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x3F };
	static constexpr std::uint8_t SLOT5[] = { 0x8B, 0x44, 0x24, 0x18, 0x40, 0x03, 0xC1, 0x89, 0x44, 0x24, 0x20 };
	const bool ok = std::memcmp(reinterpret_cast<void*>(0x43359EFCu), SLOT7, sizeof(SLOT7)) == 0 &&
		std::memcmp(reinterpret_cast<void*>(0x433666ABu), SLOT5, sizeof(SLOT5)) == 0 && PatchCall(0x433666ABu, SLOT5, &Slot5Clamp) &&
		PatchCall(0x43359EFCu, SLOT7, &Slot7Clamp);
	static constexpr std::uint8_t COMPARE_EAX[] = { 0x3B, 0x87, 0xFC, 0x00, 0x00, 0x00 };
	static constexpr std::uint8_t COMPARE_ECX[] = { 0x3B, 0x8F, 0xFC, 0x00, 0x00, 0x00 };
	partialChargePatched = ok && std::memcmp(reinterpret_cast<void*>(0x43366A3Eu), COMPARE_EAX, 6) == 0 &&
		std::memcmp(reinterpret_cast<void*>(0x4336708Cu), COMPARE_ECX, 6) == 0 && PatchCall(0x43366A3Eu, COMPARE_EAX, &ChargeCompareEax) &&
		PatchCall(0x4336708Cu, COMPARE_ECX, &ChargeCompareEcx);
	if (ok && !partialChargePatched) {
		OutputDebugStringA(_("[rage] partial charge discharge patch failed (full charge only)\n"));
	}
	static constexpr std::uint8_t DECISION[] = { 0x83, 0x0D, 0x88, 0x84, 0x46, 0x43, 0x04 };
	static constexpr std::uint8_t AROUND[] = { 0x83, 0xC8, 0x08 };
	if (ok &&
		!(std::memcmp(reinterpret_cast<void*>(0x4335B436u), AROUND, sizeof(AROUND)) == 0 &&
			PatchCall(0x4335B439u, DECISION, &StopDecisionOr))) {
		OutputDebugStringA(_("[rage] discharge stop decision patch failed (extra cmds fall back to the slow path)\n"));
	}
	shiftClampState = ok ? 1 : -1;
	return ok;
}

std::uint8_t* Rage::Aimbot::ExploitObject() noexcept {
	if (!exploitObject) {
		auto** begin = At<void**>(0x434757A0u);
		auto** end = At<void**>(0x434757A4u);
		for (auto** it = begin; begin && it < end; ++it) {
			if (*it && *static_cast<std::uintptr_t*>(*it) == 0x4346EDD4u) {
				exploitObject = *it;
				break;
			}
		}
	}
	return static_cast<std::uint8_t*>(exploitObject);
}

bool Rage::Aimbot::DischargeStop(Ws_t* ws, bool canFireNow, bool onGround) noexcept {
	shiftLimit = 0;
	const auto no = [](const char* why) {
		dischargeWhy = why;
		return false;
	};
	if (!dischargeAllowed)
		return no(_("disabled"));
	std::uint8_t* e = ExploitObject();
	if (!e)
		return no(_("no-E"));
	if (At<int>(e, 0xF4) != 1)
		return no(_("dt-off"));
	if (!onGround)
		return no(_("air"));
	if (canFireNow)
		return no(_("can-fire"));
	if (!(ws->flags & 0x400))
		return no(_("not-ready"));
	if (!ws->sendpacket)
		return no(_("no-sendpacket"));
	if (ChokeHoldRequested())
		return no(_("choke-hold"));
	if (shiftClampState <= 0)
		return no(_("unpatched"));
	const int charged = At<int>(e, 0x104), needed = At<int>(e, 0xFC);
	if (charged < 1 || (charged < needed && !partialChargePatched))
		return no(_("not-full"));
	alignas(16) std::uint8_t state[0x140]{};
	const int brake = SimulateBrake(ws, state);
	dischargeBrake = brake;
	if (brake < DISCHARGE_MIN_BRAKE_TICKS)
		return no(_("short-brake"));
	dischargeWhy = _("ok");
	const int room = std::min(charged, At<int>(e, 0x100) - ws->choked - 1);
	if (room < 1)
		return no(_("choke-full"));
	shiftLimit = std::clamp(brake - 1, 1, room);
	dischargedTicks = shiftLimit;
	dischargeCmd = ws->cmdNumber;
	auto& moveFlags = At<std::uint32_t>(Addr::MOVE_FLAGS);
	moveFlags = (moveFlags & ~0x400u) | 0x100000u | 0x200u;
	*ws->sendpacket = true;
	return true;
}

void Rage::Aimbot::QuickStop(std::uint8_t* obj, Ws_t* ws, void* cmd, const Candidate_t& best, int target, float requiredHc) noexcept {
	if (!At<std::uint8_t>(Addr::QUICK_STOP) || !HotkeyActive(Addr::QUICK_STOP_KEY))
		return;
	if (static_cast<std::uint8_t>(ws->movetype) != 2)
		return;
	const std::uint32_t opts =
		At<std::uint32_t>(Addr::QUICK_STOP_OPTS) | (ws->exploitMode == 1 ? At<std::uint32_t>(Addr::DT_QUICK_STOP_OPTS) : 0u);
	if (ws->itemId == 31 && !(opts & 0x40))
		return;
	const bool onGround = (ws->flags & 0x40000) != 0;
	const bool hittable = (target > 0 && (best.hitchance >= requiredHc || best.hitchanceStopped >= requiredHc)) ||
		((opts & 1) && onGround && HittableOnceBraked(obj, ws, cmd, target, requiredHc));
	if (!hittable)
		return;
	if (opts & 8) {
		const int nextAttack = Engine::Offsets().nextAttack;
		void* local = Engine::LocalPlayer();
		if (!(ws->flags & 0x400) && local && nextAttack && Engine::Field<float>(local, nextAttack) - Engine::Curtime() > 0.4f)
			return;
	}
	auto& moveFlags = At<std::uint32_t>(Addr::MOVE_FLAGS);
	moveFlags |= 8;
	const bool canFireNow = target > 0 && best.hitchance >= requiredHc && (ws->flags & 0x400);
	const bool discharged = DischargeStop(ws, canFireNow, onGround);
	dischargedTick = discharged;
	if (target <= 0)
		return;
	if ((opts & 2) && Engine::LocalPlayer()) {
		Ws_t crouched = *ws;
		crouched.eye = { ws->absOrigin.x, ws->absOrigin.y, ws->absOrigin.z + 46.f };
		void* player = Engine::Entity(target);
		if (player && Damage(&crouched, Engine::LocalPlayer(), player, best.pos, best.group, best.minDamage) >= best.minDamage) {
			moveFlags |= 0x11000;
		}
	}
	if (!discharged && best.hitchance < requiredHc && onGround && ws->weapon && std::fabs(ws->inaccuracy - MinInaccuracy(ws)) < 1e-4f) {
		moveFlags |= 0x10;
	}
}

void Rage::Aimbot::RecordShot(std::uint8_t* obj, Ws_t* ws, const Candidate_t& best, int index) noexcept {
	if (!Engine::Entity(index))
		return;
	static Target_t target;
	std::memset(&target, 0, sizeof(target));
	target.index = index;
	target.health = best.health;
	target.flags = best.extrapolated ? 4u : 0u;
	target.best.pos = { best.pos.x, best.pos.y, best.pos.z };
	target.best.damage = static_cast<int>(best.damage);
	target.best.hitbox = best.hitbox;
	target.best.hitgroup = best.group;
	target.best.flags = (best.safe ? 1u : 0u) | best.pointFlags | (best.extrapolated ? 0x10u : 0u);
	target.best.hitchance = best.hitchance;
	target.tick = best.tick;
	if (best.record) {
		std::memcpy(target.record, best.record, sizeof(target.record));
	}
	int& counter = At<int>(obj, Rage::Obj::SHOT_COUNTER);
	const int slot = counter % 150;
	++counter;
	using AimFireFn = void(__fastcall*)(Ws_t*, Target_t*, int);
	using RecordShotFn = void(__fastcall*)(Ws_t*, int, Target_t*);
	if (target.tick <= 0) {
		target.tick = best.record ? best.record->simTick : TimeToTicks(Engine::Curtime(), Engine::IntervalPerTick());
	}
	reinterpret_cast<AimFireFn>(Addr::AIM_FIRE_EVENT)(ws, &target, slot);
	target.tick = best.tick;
	if (const std::uint8_t* state = PlayerState(index)) {
		ShotMemory_t::Entry_t entry{};
		entry.time = Engine::Curtime();
		if (best.record) {
			entry.simTick = best.record->simTick;
			entry.side = best.record->side;
			entry.mode = best.record->mode % 3;
			if (TellsPose(best.record, target.best.flags)) {
				SetSituation(entry, index, best.record, Eye(ws));
				entry.crossed = PosesCrossed(Engine::Entity(index), best.record, Eye(ws), Engine::Normalize(best.pos - Eye(ws)));
			}
		}
		UpdateMemory(index, state).pending.push_back(entry);
	}
	reinterpret_cast<RecordShotFn>(Addr::RECORD_SHOT)(ws, slot, &target);
}

void Rage::Aimbot::OnShotMissed(const std::uint8_t* shot, int reason, const float* start, const float* dir) noexcept {
	const int index = *reinterpret_cast<const int*>(shot + 0x94);
	std::uint8_t* state = index >= 1 && index <= 64 ? PlayerState(index) : nullptr;
	if (!state)
		return;
	const auto* r = reinterpret_cast<const LagRecord_t*>(shot + 0x180);
	auto& pending = shotMemory[index].pending;
	const auto found = std::find_if(pending.begin(), pending.end(), [r](const ShotMemory_t::Entry_t& e) {
		return e.simTick == r->simTick && e.side == r->side && e.mode == r->mode % 3;
	});
	const bool known = found != pending.end();
	ShotMemory_t::Entry_t entry = known ? *found : ShotMemory_t::Entry_t{};
	if (known) {
		pending.erase(found);
	}
	ShotMemory_t& memory = UpdateMemory(index, state);
	if (reason != 0)
		return;
	memory.hitsSeen = 0;

	void* player = Engine::Entity(index);
	if (!start || !dir || !player || !TellsPose(r, *reinterpret_cast<const std::uint32_t*>(shot + 0xC4)))
		return;
	if (*reinterpret_cast<const std::uint32_t*>(shot) & 0x1E)
		return;
	const int mode = r->mode % 3;
	const std::uint8_t crossed =
		PosesCrossed(player, r, { start[0], start[1], start[2] }, Engine::Normalize(Engine::Vec_t{ dir[0], dir[1], dir[2] }));
	if (!(crossed >> mode & 1))
		return;
	for (int m = 0; m < 3; ++m) {
		if (m != mode && (crossed >> m & 1)) {
			*reinterpret_cast<float*>(state + 0x10 + 0x24 * r->side + 0xC + 8 * m) = Engine::Curtime();
		}
	}
	entry.wrong = crossed;
	if (known) {
		Learn(memory, entry);
	}
}

bool Rage::Aimbot::InstallShiftPatches() noexcept {
	return InstallShiftClamp();
}

void Rage::Aimbot::SetScopeOnFail(bool on) noexcept {
	scopeOnFail = on;
}

void Rage::Aimbot::SetHitchanceSeeds(int seeds) noexcept {
	hcSeeds = seeds == GAME_SEEDS ? GAME_SEEDS : 64;
}

int Rage::Aimbot::HitchanceSeeds() noexcept {
	return hcSeeds;
}

void Rage::Aimbot::HitchanceBench(bool exact, double& avgUs, double& maxUs, int& calls, bool reset) noexcept {
	HcBench_t& b = hcBench[exact ? 1 : 0];
	avgUs = b.calls ? b.totalUs / b.calls : 0;
	maxUs = b.maxUs;
	calls = b.calls;
	if (reset) {
		b = {};
	}
}

void Rage::Aimbot::SetDischargeAllowed(bool on) noexcept {
	dischargeAllowed = on;
}

bool Rage::Aimbot::DischargeAllowed() noexcept {
	return dischargeAllowed;
}

int Rage::Aimbot::DischargeCmd() noexcept {
	return dischargeCmd;
}

void Rage::Aimbot::SetShotShiftLimit(int ticks) noexcept {
	shotShiftLimit = ticks;
}

void Rage::Aimbot::LimitShotShift(Ws_t* ws, const void* cmd) noexcept {
	extraFullStop = false;
	if (!ws || !cmd || ws->cmdNumber == dischargeCmd)
		return;
	const bool attack = (*reinterpret_cast<const std::uint32_t*>(static_cast<const std::uint8_t*>(cmd) + 0x30) & 1) != 0;
	std::uint8_t* e = ExploitObject();
	const bool dtShot = attack && e && At<int>(e, 0xF4) == 1 && ws->exploitMode == 1 && (ws->flags & 0x400) && ws->itemId != 31;
	shiftLimit = dtShot && shotShiftLimit > 0 ? shotShiftLimit : 0;
}

void Rage::Aimbot::KeepDischargeSend(Ws_t* ws, bool request) noexcept {
	if (!ws || !ws->sendpacket || ws->cmdNumber != dischargeCmd || shiftLimit <= 0)
		return;
	*ws->sendpacket = true;
	auto& moveFlags = At<std::uint32_t>(Addr::MOVE_FLAGS);
	moveFlags = (moveFlags & ~0x400u) | 0x200u | (request ? 0x100000u : 0u);
	extraFullStop = true;
}

bool Rage::Aimbot::ExploitCharge(int& charged, int& needed) noexcept {
	std::uint8_t* e = ExploitObject();
	if (!e)
		return false;
	charged = At<int>(e, 0x104);
	needed = At<int>(e, 0xFC);
	return true;
}

int Rage::Aimbot::ExploitMenuMode() noexcept {
	std::uint8_t* e = ExploitObject();
	return e ? At<int>(e, 0xF4) : 0;
}

void Rage::Aimbot::EndExploitExecute(Ws_t* ws) noexcept {
	extraFullStop = false;
	if (ws && ws->cmdNumber == dischargeCmd) {
		At<std::uint32_t>(Addr::MOVE_FLAGS) &= ~0x100000u;
	}
}

void Rage::Aimbot::TraceStop(std::uint8_t* obj, const Ws_t* ws) noexcept {
	static FILE* file = nullptr;
	const bool stopping = (At<std::uint32_t>(Addr::MOVE_FLAGS) & 8) != 0;
	const bool fired = (At<std::uint32_t>(obj, Rage::Obj::FLAGS) & Rage::Obj::FLAG_SHOT) != 0;
	const int shifted = std::exchange(shiftUsed, 0);
	const char* why = std::exchange(dischargeWhy, _("-"));
	const int brake = std::exchange(dischargeBrake, -1);
	if (!stopTrace.left && !(stopping && !fired))
		return;
	if (!file) {
		char temp[MAX_PATH]{};
		GetTempPathA(MAX_PATH, temp);
		file = std::fopen((std::string(temp) + _("madrillasense_stop.log")).c_str(), _("a"));
		if (!file)
			return;
	}
	SYSTEMTIME t{};
	GetLocalTime(&t);
	const float speed = std::sqrt(ws->velocity.x * ws->velocity.x + ws->velocity.y * ws->velocity.y);
	const std::uint8_t* e = static_cast<const std::uint8_t*>(exploitObject);
	std::fprintf(file, _("%02d:%02d:%02d.%03d "), t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
	if (!stopTrace.left) {
		stopTrace.left = 32;
		stopTrace.startCmd = ws->cmdNumber;
		std::fprintf(file, _("start %s"), dischargedTick ? _("discharge") : _("plain"));
		if (dischargedTick) {
			std::fprintf(file, _(" k %d"), dischargedTicks);
		}
		std::fprintf(file, _(" | "));
	}
	std::fprintf(file,
		_("+%d speed %.0f inacc %.4f stop %d choked %d dt %d shift %d charged %d/%d block %.2f discharge %s brake %d acc %.1f sim_v0 %.0f sim_fail %d%s%s\n"),
		ws->cmdNumber - stopTrace.startCmd, speed, ws->inaccuracy, stopping, ws->choked, ws->exploitMode, shifted,
		e ? *reinterpret_cast<const int*>(e + 0x104) : -1, e ? *reinterpret_cast<const int*>(e + 0xFC) : -1,
		e ? *reinterpret_cast<const float*>(e + 0x124) : -1.f, why, brake, std::exchange(simAccurate, -1.f), std::exchange(simSpeed0, -1.f),
		std::exchange(simFail, 0), dischargedTick && stopTrace.startCmd != ws->cmdNumber ? _(" DISCHARGE") : _(""),
		fired ? ((ws->flags & 0x8000000) ? _(" FIRED dt-window") : _(" FIRED")) : _(""));
	std::fflush(file);
	if (fired || --stopTrace.left == 0) {
		stopTrace.left = 0;
	}
}

void Rage::Aimbot::Tick(std::uint8_t* obj, Ws_t* ws, void* cmd) noexcept {
	status[0] = 0;
	dischargedTick = false;
	shiftLimit = 0;
	extraFullStop = false;

	struct Timing_t {
		std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();

		~Timing_t() {
			const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
			const std::size_t used = std::strlen(status);
			std::snprintf(status + used, sizeof(status) - used, _(" | %.2f ms"), ms);
		}
	} timing;

	struct StopTraceAtEnd_t {
		std::uint8_t* obj;
		Ws_t* ws;

		~StopTraceAtEnd_t() {
			TraceStop(obj, ws);
		}
	} stopTraceAtEnd{ obj, ws };

	At<std::uint32_t>(obj, Rage::Obj::FLAGS) &= ~Rage::Obj::FLAG_SHOT;
	auto& moveFlags = At<std::uint32_t>(Addr::MOVE_FLAGS);
	moveFlags = (moveFlags & 0xFFFEAFE7u) | ((moveFlags & 8u) << 11);
	At<std::uint64_t>(obj, 0x1AC) = 0;

	struct SeedsBack_t {
		int seeds;

		~SeedsBack_t() {
			hcSeeds = seeds;
		}
	} seedsBack{ hcSeeds };

	if (!(ws->flags & (0x400u | 0x4000000u))) {
		hcSeeds = 64;
	}
	Candidate_t best;
	int bestIndex = -1;
	lastTarget = -1;
	if (!Pick(obj, ws, cmd, best, bestIndex)) {
		if (std::strncmp(status, _("no target"), 9) == 0 && !(moveFlags & 8)) {
			QuickStop(obj, ws, cmd, Candidate_t{}, 0, RequiredHitchance(obj, ws));
			if (moveFlags & 8) {
				const std::size_t used = std::strlen(status);
				if (dischargedTick) {
					std::snprintf(status + used, sizeof(status) - used, _(" | early stop discharge %d"), dischargedTicks);
				} else {
					std::snprintf(status + used, sizeof(status) - used, _(" | early stop"));
				}
			}
		}
		return;
	}
	const Engine::Netvars_t& n = Engine::Offsets();
	void* local = Engine::LocalPlayer();
	const float requiredHc = RequiredHitchance(obj, ws);
	lastTarget = bestIndex;
	At<int>(AIM_POINT_CMD_GLOBAL) = ws->cmdNumber;
	At<Vec3_t>(AIM_POINT_GLOBAL) = { best.pos.x, best.pos.y, best.pos.z };
	best.hitchance = FinalHitchance(obj, ws, best, bestIndex, requiredHc, false);
	if ((At<std::uint32_t>(obj, Rage::Obj::FLAGS) & 0x10) && best.hitchance < requiredHc) {
		At<std::uint32_t>(obj, Rage::Obj::FLAGS) |= 0x40;
	}
	best.hitchanceStopped = best.hitchance >= requiredHc ? best.hitchance : FinalHitchance(obj, ws, best, bestIndex, requiredHc, true);
	QuickStop(obj, ws, cmd, best, bestIndex, requiredHc);
	ForceFakeDuck(ws, bestIndex);

	auto& buttons = *reinterpret_cast<int*>(static_cast<std::uint8_t*>(cmd) + CMD_BUTTONS);

	void* weaponOwner = local;
	const int item = ws->itemId;
	const bool hasScope = item == 9 || item == 11 || item == 38 || item == 40 || item == 8 || item == 39;
	if (At<std::uint8_t>(CFG_AUTO_SCOPE) && hasScope && n.scoped && !Engine::Field<bool>(weaponOwner, n.scoped) &&
		!(scopeOnFail && (best.hitchance >= requiredHc || ScopedHitchance(obj, ws, best, bestIndex, requiredHc) < requiredHc))) {
		buttons |= IN_ATTACK2;
		std::snprintf(status, sizeof(status), _("scoping for %d"), bestIndex);
		return;
	}

	const float interval = Engine::IntervalPerTick();
	const int savedTickbase = ws->tickbase;
	const std::uint32_t savedCanFire = ws->flags & 0x400;
	const bool nospreadOff = At<std::uint8_t>(Addr::NOSPREAD_OFF) != 0;
	const int* lastOutgoing = At<int*>(Addr::LAST_OUTGOING_CMD);
	const int lastShot = At<int>(LAST_SHOT_CMD_GLOBAL);
	const bool shotUnsent = nospreadOff && ws->choked && lastOutgoing && lastShot > *lastOutgoing && lastShot < ws->cmdNumber;
	if (ws->exploitMode == 2 && !(ws->flags & 0x40000000)) {
		ws->flags &= ~0x400u;
	}
	bool swapped = false;
	if (ws->itemId != 64 && !(ws->flags & 0x400) && (ws->flags & 0x4000000) &&
		(best.tick <= 0 || InWindow(ws, ws->shiftedTickbase, best.tick))) {
		ws->flags |= 0x400;
		swapped = true;
	} else if (ws->itemId != 64 && ws->exploitMode != 0 && ws->tickbase < ws->shiftedTickbase && best.tick > 0 &&
		!InWindow(ws, ws->tickbase, best.tick) && InWindow(ws, ws->shiftedTickbase, best.tick)) {
		swapped = true;
	}
	if (swapped) {
		ws->tickbase = ws->shiftedTickbase;
		Engine::SetCurtime(ws->shiftedTickbase * interval);
	}

	std::snprintf(status, sizeof(status), _("target %d hitbox %d tick %d dmg %.0f hc %.2f/%.2f can fire %d auto fire %d swap %d%s%s%s"),
		bestIndex, best.hitbox, best.tick, best.damage, best.hitchance, requiredHc, (ws->flags & 0x400) != 0,
		At<std::uint8_t>(CFG_AUTO_FIRE) != 0, swapped, best.extrapolated ? _(" extrapolated") : _(""),
		shotUnsent ? _(" last shot unsent") : _(""), dischargedTick ? _(" discharge") : _(""));
	if (dischargedTick) {
		const std::size_t used = std::strlen(status);
		std::snprintf(status + used, sizeof(status) - used, _(" %d"), dischargedTicks);
	}
	if (shotUnsent || best.hitchance < requiredHc || !(ws->flags & 0x400) || !At<std::uint8_t>(CFG_AUTO_FIRE)) {
		ws->flags = (ws->flags & ~0x400u) | savedCanFire;
		if (swapped) {
			ws->tickbase = savedTickbase;
			Engine::SetCurtime(savedTickbase * interval);
		}
		return;
	}

	Engine::Angle_t aim = Engine::VectorAngles(best.pos - Eye(ws));
	aim.pitch = (aim.pitch > 180.f ? aim.pitch - 360.f : aim.pitch) - ws->aimPunch.x;
	aim.yaw = (aim.yaw > 180.f ? aim.yaw - 360.f : aim.yaw) - ws->aimPunch.y;
	aim.pitch = std::clamp(aim.pitch, -89.f, 89.f);
	if (aim.yaw > 180.f) {
		aim.yaw -= 360.f;
	}
	if (aim.yaw < -180.f) {
		aim.yaw += 360.f;
	}
	auto* angles = reinterpret_cast<float*>(static_cast<std::uint8_t*>(cmd) + CMD_VIEWANGLES);
	angles[0] = aim.pitch;
	angles[1] = aim.yaw;
	buttons |= (ws->flags & 0x800) ? IN_ATTACK2 : IN_ATTACK;
	if (best.tick > 0) {
		const int tickCount = best.tick + TimeToTicks(std::fmax(ws->lerp, 0.015625f), interval);
		if (tickCount <= ws->maxCmdTick + ws->dtSend) {
			*reinterpret_cast<int*>(static_cast<std::uint8_t*>(cmd) + CMD_TICK_COUNT) = tickCount;
		}
	}
	ws->flags = (ws->flags & ~0x400u) | savedCanFire;

	if (swapped) {
		ws->flags |= 0x20000000;
	}
	if (best.extrapolated) {
		ws->flags |= 0x2000000;
	}
	ws->flags |= 0x1000;
	ws->aimedPoint = { best.pos.x, best.pos.y, best.pos.z };
	At<std::uint32_t>(obj, Rage::Obj::FLAGS) |= Rage::Obj::FLAG_SHOT;
	At<int>(LAST_SHOT_CMD_GLOBAL) = ws->cmdNumber;
	if (ws->sendpacket && !*ws->sendpacket && nospreadOff) {
		*ws->sendpacket = true;
	}
	moveFlags = (moveFlags & ~0x400u) | 0x200u;
	RecordShot(obj, ws, best, bestIndex);
	std::snprintf(status, sizeof(status),
		_("fired at %d hitbox %d group %d tick %d dmg %.0f/%.0f hp %d hc %.2f/%.2f stopped %.2f"
		  " safe %d extrap %d side %d mode %d overshoot %.0f swap %d pos %.1f %.1f %.1f"),
		bestIndex, best.hitbox, best.group, best.tick, best.damage, best.minDamage, best.health, best.hitchance, requiredHc,
		best.hitchanceStopped, best.safe, best.extrapolated, best.record ? best.record->side : -1, best.record ? best.record->mode : -1,
		best.record && &PoseMatrices(bestIndex, best.record) != &best.record->hbMat ? overshoot[bestIndex & 63].extra : 0.f, swapped,
		best.pos.x, best.pos.y, best.pos.z);
}

std::string Rage::Aimbot::HexFlags(std::uint32_t value) {
	char text[16];
	std::snprintf(text, sizeof(text), _("0x%X"), value);
	return text;
}

std::string Rage::Aimbot::DebugWindow(const Ws_t* ws) {
	const Window_t w = LagWindow(ws);
	return json{
		{ _("tickbase"), ws->tickbase },
		{ _("server_tick"), ws->serverTick },
		{ _("max_cmd_tick"), ws->maxCmdTick },
		{ _("dt_send"), ws->dtSend },
		{ _("choked"), ws->choked },
		{ _("cmd_number"), ws->cmdNumber },
		{ _("lerp"), ws->lerp },
		{ _("net_latency"), At<float>(Addr::NET_LATENCY) },
		{ _("unlag_ms"), At<int>(Addr::MAX_UNLAG_MS) },
		{ _("lat"), w.lat },
		{ _("now"), w.now },
		{ _("now_tick"), TimeToTicks(w.now, Engine::IntervalPerTick()) },
		{ _("window"), { { _("earliest"), w.earliest }, { _("latest"), w.latest }, { _("dead"), w.dead } } },
		{ _("exploit_mode"), ws->exploitMode },
		{ _("shifted_tickbase"), ws->shiftedTickbase },
		{ _("ws_flags"), HexFlags(ws->flags) },
		{ _("item_id"), ws->itemId },
		{ _("inaccuracy"), ws->inaccuracy },
		{ _("spread"), ws->spread },
		{ _("cone"), ws->cone },
		{ _("stopped_inaccuracy"), StoppedInaccuracy(ws) },
		{ _("eye"), Xyz({ ws->eye.x, ws->eye.y, ws->eye.z }) },
	}
		.dump();
}

std::string Rage::Aimbot::DebugRecords(const Ws_t* ws, int index) {
	const std::uint8_t* state = index >= 1 && index <= 64 ? PlayerState(index) : nullptr;
	if (!state)
		return json{
			{ _("error"),
				_("No skeet player state for entity ") + std::to_string(index) +
					_(". Call madrilla_list_players and use an index from it (1..64).") }
		}.dump();
	const auto& ring = *reinterpret_cast<const LagRing_t*>(state + PLAYER_STATE_RING);
	const Window_t w = LagWindow(ws);
	const LagRecord_t* valid[32];
	const int validCount = ValidRecords(index, ws, valid);
	json records = json::array();
	for (std::uint32_t i = 0; i < std::min<std::uint32_t>(ring.count, 32); ++i) {
		const int slot = (ring.head + static_cast<int>(i)) & 31;
		const LagRecord_t* r = ring.ptr[slot];
		if (!r) {
			records.push_back({ { _("order"), i }, { _("slot"), slot }, { _("null"), true } });
			continue;
		}
		records.push_back({ { _("order"), i }, { _("slot"), slot }, { _("sim_tick"), r->simTick }, { _("flags"), HexFlags(r->flags) },
			{ _("side"), r->side }, { _("mode"), r->mode }, { _("origin"), Xyz({ r->origin.x, r->origin.y, r->origin.z }) },
			{ _("in_window"), r->simTick >= w.earliest && r->simTick <= w.latest },
			{ _("valid"), std::find(valid, valid + validCount, r) != valid + validCount } });
	}
	return json{
		{ _("player"), index }, { _("lagcomp_active"), LagcompActive(ws, index) }, { _("ring_head"), ring.head },
		{ _("ring_count"), ring.count }, { _("window"), { { _("earliest"), w.earliest }, { _("latest"), w.latest } } },
		{ _("valid_count"), validCount }, { _("records"), std::move(records) }
	}.dump();
}

std::string Rage::Aimbot::DebugConfig(std::uint8_t* obj, const Ws_t* ws) {
	const bool overrideOn = At<std::uint8_t>(obj, Rage::Obj::MINDMG_OVERRIDE) && HotkeyActive(reinterpret_cast<std::uintptr_t>(obj) + 0x90);
	const int multipointScale = At<int>(obj, Rage::Obj::MULTIPOINT_SCALE);
	json localState = nullptr;
	if (Engine::Init()) {
		if (void* local = Engine::LocalPlayer()) {
			localState = { { _("origin"), Xyz({ ws->absOrigin.x, ws->absOrigin.y, ws->absOrigin.z }) },
				{ _("velocity"), Xyz({ ws->velocity.x, ws->velocity.y, ws->velocity.z }) }, { _("speed"), ws->speed },
				{ _("m_fFlags"), HexFlags(static_cast<std::uint32_t>(ws->m_fFlags)) }, { _("on_ground"), (ws->flags & 0x40000) != 0 },
				{ _("duck_amount"), ws->duckAmount }, { _("movetype"), static_cast<int>(static_cast<std::uint8_t>(ws->movetype)) },
				{ _("eye"), Xyz({ ws->eye.x, ws->eye.y, ws->eye.z }) }, { _("eye_height"), ws->eyeHeight }, { _("choked"), ws->choked },
				{ _("health"), Engine::Field<int>(local, Engine::Offsets().health) },
				{ _("team"), Engine::Field<int>(local, Engine::Offsets().team) } };
		}
	}
	json config = { { _("enabled"), At<std::uint8_t>(CFG_ENABLED) }, { _("hitchance"), At<int>(obj, Rage::Obj::HITCHANCE) },
		{ _("dt_hitchance"), At<int>(Addr::DT_HITCHANCE) }, { _("required_hitchance_now"), RequiredHitchance(obj, ws) },
		{ _("min_damage"), At<int>(obj, Rage::Obj::MIN_DAMAGE) },
		{ _("min_damage_override"), At<int>(obj, Rage::Obj::MINDMG_OVERRIDE_VALUE) }, { _("min_damage_override_active"), overrideOn },
		{ _("target_hitboxes"), HexFlags(At<std::uint32_t>(CFG_TARGET_HITBOXES)) },
		{ _("multipoint_mask"), HexFlags(At<std::uint32_t>(obj, Rage::Obj::MULTIPOINT_MASK)) },
		{ _("multipoint_key_active"), HotkeyActive(CFG_MULTIPOINT_KEY) },
		{ _("multipoint_scale"), multipointScale == 24 ? json(_("auto")) : json(multipointScale) },
		{ _("accuracy_boost"), At<int>(obj, Rage::Obj::ACCURACY_BOOST) }, { _("max_fov"), At<int>(obj, 0x40) },
		{ _("auto_fire"), At<std::uint8_t>(CFG_AUTO_FIRE) }, { _("auto_penetration"), At<std::uint8_t>(CFG_AUTO_PENETRATION) },
		{ _("auto_scope"), At<std::uint8_t>(CFG_AUTO_SCOPE) }, { _("prefer_body"), At<std::uint8_t>(CFG_PREFER_BODY) },
		{ _("prefer_safe"), At<std::uint8_t>(Addr::PREFER_SAFE) }, { _("force_safe_key_active"), HotkeyActive(Addr::FORCE_SAFE_KEY) },
		{ _("quick_stop"), At<std::uint8_t>(Addr::QUICK_STOP) }, { _("quick_stop_key_active"), HotkeyActive(Addr::QUICK_STOP_KEY) },
		{ _("quick_stop_opts"), HexFlags(At<std::uint32_t>(Addr::QUICK_STOP_OPTS)) },
		{ _("dt_quick_stop_opts"), HexFlags(At<std::uint32_t>(Addr::DT_QUICK_STOP_OPTS)) },
		{ _("double_tap"), At<std::uint8_t>(Addr::DOUBLE_TAP) }, { _("move_flags"), HexFlags(At<std::uint32_t>(Addr::MOVE_FLAGS)) } };
	json weapon = { { _("item_id"), ws->itemId }, { _("weapon_mode"), ws->weaponMode }, { _("can_fire"), (ws->flags & 0x400) != 0 },
		{ _("inaccuracy"), ws->inaccuracy }, { _("spread"), ws->spread }, { _("cone"), ws->cone },
		{ _("stopped_inaccuracy"), StoppedInaccuracy(ws) }, { _("recoil_index"), ws->recoilIndex },
		{ _("damage"), *reinterpret_cast<const float*>(ws->winfo + 0x14) }, { _("bullets"), ws->bullets },
		{ _("aim_punch"), Xyz({ ws->aimPunch.x, ws->aimPunch.y, ws->aimPunch.z }) } };
	return json{ { _("config"), std::move(config) }, { _("weapon"), std::move(weapon) }, { _("local"), std::move(localState) } }.dump();
}

Rage::Aimbot::ResolverInfo_t Rage::Aimbot::GetResolverInfo(int index) noexcept {
	ResolverInfo_t info;
	const std::uint8_t* state = index >= 1 && index <= 64 ? PlayerState(index) : nullptr;
	if (!state)
		return info;
	info.ok = true;
	info.misses = *reinterpret_cast<const std::int16_t*>(state + 0xA8);
	info.lock = *reinterpret_cast<const int*>(state + 0xA0);
	info.lastMiss = *reinterpret_cast<const float*>(state + 0x1A0);
	const auto& ring = *reinterpret_cast<const LagRing_t*>(state + PLAYER_STATE_RING);
	if (ring.count > 0) {
		if (const LagRecord_t* newest = ring.ptr[ring.head & 31]) {
			info.side = newest->side;
			info.mode = newest->mode;
		}
	}
	return info;
}

std::string Rage::Aimbot::DebugResolver(int index) {
	const std::uint8_t* state = index >= 1 && index <= 64 ? PlayerState(index) : nullptr;
	if (!state)
		return json{ { _("error"), _("No skeet player state for entity ") + std::to_string(index) } }.dump();
	const Plist_t& plist = PlayerList(index);
	json sideModes = json::array();
	for (int side = 0; side < 4; ++side) {
		sideModes.push_back(state[0x10 + 0x24 * side]);
	}
	return json{
		{ _("player"), index }, { _("correction"), plist.correction }, { _("plist_safe_point"), plist.safePoint },
		{ _("plist_prefer_body"), plist.preferBody }, { _("plist_force_body_yaw"), plist.forceBodyYaw },
		{ _("side_modes"), std::move(sideModes) }, { _("lock"), *reinterpret_cast<const int*>(state + 0xA0) },
		{ _("remembered_shots"), shotMemory[index].known.size() },
		{ _("resolver_misses"), *reinterpret_cast<const std::int16_t*>(state + 0xA8) },
		{ _("last_miss_time"), *reinterpret_cast<const float*>(state + 0x1A0) },
		{ _("prefer_body_countdown"), *reinterpret_cast<const int*>(state + 0xF8) },
		{ _("simtime_last_update"), *reinterpret_cast<const float*>(state + 0x110) },
		{ _("arrival_tick_last_update"), *reinterpret_cast<const int*>(state + 0x168) },
		{ _("consecutive_updates"), *reinterpret_cast<const int*>(state + 0x1D4) }
	}.dump();
}

std::string Rage::Aimbot::DebugPlayers(const Ws_t* ws) {
	if (!Engine::Init())
		return json{ { _("error"), _("Engine interfaces / netvars not ready. Join a match and retry.") } }.dump();
	const Engine::Netvars_t& n = Engine::Offsets();
	void* local = Engine::LocalPlayer();
	json players = json::array();
	for (int index = 1; index <= 64; ++index) {
		void* player = Engine::Entity(index);
		if (!player)
			continue;
		const std::uint8_t* state = PlayerState(index);
		const auto* ring = state ? reinterpret_cast<const LagRing_t*>(state + PLAYER_STATE_RING) : nullptr;
		players.push_back({ { _("index"), index }, { _("local"), player == local }, { _("team"), Engine::Field<int>(player, n.team) },
			{ _("health"), Engine::Field<int>(player, n.health) }, { _("life_state"), Engine::Field<std::uint8_t>(player, n.lifeState) },
			{ _("dormant"), Engine::IsDormant(player) }, { _("origin"), Xyz(Engine::Field<Engine::Vec_t>(player, n.origin)) },
			{ _("ring_count"), ring ? ring->count : 0u }, { _("lagcomp_active"), LagcompActive(ws, index) } });
	}
	return json{ { _("local_team"), local ? Engine::Field<int>(local, n.team) : -1 }, { _("players"), std::move(players) } }.dump();
}
