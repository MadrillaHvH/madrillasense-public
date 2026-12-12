#include "rage_engine.hpp"

void* Rage::Engine::Interface(const char* module, const char* name) noexcept {
	using CreateInterfaceFn = void*(__cdecl*)(const char*, int*);
	const HMODULE handle = GetModuleHandleA(module);
	auto create = handle ? reinterpret_cast<CreateInterfaceFn>(GetProcAddress(handle, _("CreateInterface"))) : nullptr;
	return create ? create(name, nullptr) : nullptr;
}

int Rage::Engine::FindProp(RecvTable* table, const char* name, int base) noexcept {
	for (int i = 0; table && i < table->count; ++i) {
		const RecvProp& p = table->props[i];
		if (p.name && std::strcmp(p.name, name) == 0)
			return base + p.offset;
		if (p.type == 6 && p.table) {
			if (const int found = FindProp(p.table, name, base + p.offset))
				return found;
		}
	}
	return 0;
}

bool Rage::Engine::WalkNetvars() noexcept {
	auto* cls = Virtual<ClientClass*(__thiscall*)(void*)>(client, CLIENT_GET_ALL_CLASSES)(client);
	for (; cls; cls = cls->next) {
		if (!cls->table || !cls->table->name || std::strcmp(cls->table->name, _("DT_CSPlayer")) != 0)
			continue;
		RecvTable* t = cls->table;
		netvars.health = FindProp(t, _("m_iHealth"));
		netvars.team = FindProp(t, _("m_iTeamNum"));
		netvars.lifeState = FindProp(t, _("m_lifeState"));
		netvars.immunity = FindProp(t, _("m_bGunGameImmunity"));
		netvars.armor = FindProp(t, _("m_ArmorValue"));
		netvars.helmet = FindProp(t, _("m_bHasHelmet"));
		netvars.heavyArmor = FindProp(t, _("m_bHasHeavyArmor"));
		netvars.origin = FindProp(t, _("m_vecOrigin"));
		netvars.scoped = FindProp(t, _("m_bIsScoped"));
		netvars.flags = FindProp(t, _("m_fFlags"));
		netvars.nextAttack = FindProp(t, _("m_flNextAttack"));
		return netvars.health && netvars.team && netvars.lifeState && netvars.armor;
	}
	return false;
}

bool Rage::Engine::Init() noexcept {
	if (ready)
		return true;
	client = Interface(_("client.dll"), _("VClient018"));
	entityList = Interface(_("client.dll"), _("VClientEntityList003"));
	engineClient = Interface(_("engine.dll"), _("VEngineClient014"));
	modelInfo = Interface(_("engine.dll"), _("VModelInfoClient004"));
	const HMODULE vstdlib = GetModuleHandleA(_("vstdlib.dll"));
	randomSeed = vstdlib ? reinterpret_cast<RandomSeedFn>(GetProcAddress(vstdlib, _("RandomSeed"))) : nullptr;
	randomFloat = vstdlib ? reinterpret_cast<RandomFloatFn>(GetProcAddress(vstdlib, _("RandomFloat"))) : nullptr;
	ready = client && entityList && engineClient && modelInfo && randomSeed && randomFloat && WalkNetvars();
	return ready;
}

const Rage::Engine::Netvars_t& Rage::Engine::Offsets() noexcept {
	return netvars;
}

int Rage::Engine::Netvar(const char* table, const char* prop) noexcept {
	if (!client)
		return 0;
	auto* cls = Virtual<ClientClass*(__thiscall*)(void*)>(client, CLIENT_GET_ALL_CLASSES)(client);
	for (; cls; cls = cls->next) {
		if (cls->table && cls->table->name && std::strcmp(cls->table->name, table) == 0) {
			return FindProp(cls->table, prop);
		}
	}
	return 0;
}

void** Rage::Engine::NetvarProxy(const char* table, const char* prop) noexcept {
	if (!client)
		return nullptr;
	auto* cls = Virtual<ClientClass*(__thiscall*)(void*)>(client, CLIENT_GET_ALL_CLASSES)(client);
	for (; cls; cls = cls->next) {
		if (!cls->table || !cls->table->name || std::strcmp(cls->table->name, table) != 0)
			continue;
		for (int i = 0; i < cls->table->count; ++i) {
			if (cls->table->props[i].name && std::strcmp(cls->table->props[i].name, prop) == 0) {
				return reinterpret_cast<void**>(cls->table->props[i]._08 + 0x18);
			}
		}
		return nullptr;
	}
	return nullptr;
}

void* Rage::Engine::Entity(int index) noexcept {
	return Virtual<void*(__thiscall*)(void*, int)>(entityList, ENTLIST_GET_ENTITY)(entityList, index);
}

void* Rage::Engine::EntityFromHandle(unsigned handle) noexcept {
	return Virtual<void*(__thiscall*)(void*, unsigned)>(entityList, ENTLIST_GET_FROM_HANDLE)(entityList, handle);
}

Rage::Engine::Angle_t Rage::Engine::ViewAngles() noexcept {
	Angle_t angles;
	Virtual<void(__thiscall*)(void*, Angle_t&)>(engineClient, ENGINE_GET_VIEW_ANGLES)(engineClient, angles);
	return angles;
}

void* Rage::Engine::LocalPlayer() noexcept {
	return Entity(Virtual<int(__thiscall*)(void*)>(engineClient, ENGINE_GET_LOCAL_PLAYER)(engineClient));
}

bool Rage::Engine::IsDormant(void* entity) noexcept {
	void* networkable = static_cast<std::uint8_t*>(entity) + 8;
	return Virtual<bool(__thiscall*)(void*)>(networkable, NETWORKABLE_IS_DORMANT)(networkable);
}

bool Rage::Engine::SetupBones(void* entity, Matrix3x4_t* out, int maxBones, int mask, float time) noexcept {
	void* renderable = static_cast<std::uint8_t*>(entity) + 4;
	return Virtual<bool(__thiscall*)(void*, Matrix3x4_t*, int, int, float)>(renderable, RENDERABLE_SETUP_BONES)(
		renderable, out, maxBones, mask, time);
}

const Rage::Engine::StudioBox_t* Rage::Engine::Hitboxes(void* entity, int& count) noexcept {
	count = 0;
	void* renderable = static_cast<std::uint8_t*>(entity) + 4;
	const void* model = Virtual<const void*(__thiscall*)(void*)>(renderable, RENDERABLE_GET_MODEL)(renderable);
	if (!model)
		return nullptr;
	auto* hdr = Virtual<const std::uint8_t*(__thiscall*)(void*, const void*)>(modelInfo, MODELINFO_GET_STUDIO_MODEL)(modelInfo, model);
	if (!hdr)
		return nullptr;
	const int setIndex = *reinterpret_cast<const int*>(hdr + 0xB0);
	const auto* set = reinterpret_cast<const int*>(hdr + setIndex);
	count = set[1];
	return reinterpret_cast<const StudioBox_t*>(reinterpret_cast<const std::uint8_t*>(set) + set[2]);
}

float Rage::Engine::Curtime() noexcept {
	return **reinterpret_cast<float**>(CURTIME_POINTER);
}

float Rage::Engine::IntervalPerTick() noexcept {
	return (*reinterpret_cast<float**>(CURTIME_POINTER))[4];
}

void Rage::Engine::SetCurtime(float time) noexcept {
	**reinterpret_cast<float**>(CURTIME_POINTER) = time;
}

void Rage::Engine::RandomSeed(int seed) noexcept {
	randomSeed(seed);
}

float Rage::Engine::RandomFloat(float min, float max) noexcept {
	return randomFloat(min, max);
}

Rage::Engine::Angle_t Rage::Engine::VectorAngles(Vec_t f) {
	Angle_t a;
	if (f.x == 0.f && f.y == 0.f) {
		a.pitch = f.z > 0.f ? 270.f : 90.f;
		return a;
	}
	a.yaw = std::atan2(f.y, f.x) * 180.f / PI;
	if (a.yaw < 0.f) {
		a.yaw += 360.f;
	}
	a.pitch = std::atan2(-f.z, std::sqrt(f.x * f.x + f.y * f.y)) * 180.f / PI;
	if (a.pitch < 0.f) {
		a.pitch += 360.f;
	}
	return a;
}

void Rage::Engine::AngleVectors(Angle_t a, Vec_t& forward, Vec_t& right, Vec_t& up) {
	const float sp = std::sin(a.pitch * PI / 180.f), cp = std::cos(a.pitch * PI / 180.f);
	const float sy = std::sin(a.yaw * PI / 180.f), cy = std::cos(a.yaw * PI / 180.f);
	const float sr = std::sin(a.roll * PI / 180.f), cr = std::cos(a.roll * PI / 180.f);
	forward = { cp * cy, cp * sy, -sp };
	right = { -sr * sp * cy + cr * sy, -sr * sp * sy - cr * cy, -sr * cp };
	up = { cr * sp * cy + sr * sy, cr * sp * sy - sr * cy, cr * cp };
}

Rage::Engine::Vec_t Rage::Engine::AngleForward(Angle_t a) {
	Vec_t f, r, u;
	AngleVectors(a, f, r, u);
	return f;
}
