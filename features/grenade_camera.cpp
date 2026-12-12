#include "grenade_camera.hpp"

void __fastcall GrenadeCamera::RecordHook(void* sim, void*) {
	{
		std::lock_guard guard(landingLock);
		if (sim != buildingSim || buildingDone) {
			building.clear();
			buildingSim = sim;
			buildingDone = false;
		}
		if (building.size() < MAX_PATH_POINTS) {
			building.push_back(*reinterpret_cast<const Rage::Engine::Vec_t*>(static_cast<const std::uint8_t*>(sim) + SIM_POSITION));
		}
	}
	reinterpret_cast<void(__thiscall*)(void*)>(DRAW_RECORD_POINT)(sim);
}

void __fastcall GrenadeCamera::SimRunHook(void* sim, void*) {
	reinterpret_cast<void(__thiscall*)(void*)>(GRENADE_SIM_RUN)(sim);
	const auto* bytes = static_cast<const std::uint8_t*>(sim);
	Landing_t landing;
	std::memcpy(&landing.position, bytes + SIM_POSITION, sizeof(Rage::Engine::Vec_t));
	landing.id = *reinterpret_cast<const short*>(bytes + SIM_WEAPON_ID);
	if (landing.id == HEGRENADE) {
		landing.position.z += 1.f;
	}
	std::lock_guard guard(landingLock);
	lastLanding = landing;
	lastThrower = *reinterpret_cast<void* const*>(bytes + SIM_THROWER);
	lastLandingAt = GetTickCount64();
	if (sim == buildingSim && !buildingDone) {
		building.push_back(landing.position);
		lastPath.swap(building);
		buildingDone = true;
	} else {
		lastPath.assign(1, landing.position);
	}
}

void* GrenadeCamera::Interface(const char* module, const char* name) noexcept {
	using CreateInterfaceFn = void*(__cdecl*)(const char*, int*);
	const HMODULE handle = GetModuleHandleA(module);
	auto create = handle ? reinterpret_cast<CreateInterfaceFn>(GetProcAddress(handle, _("CreateInterface"))) : nullptr;
	return create ? create(name, nullptr) : nullptr;
}

GrenadeCamera::Trace_t GrenadeCamera::TraceHull(Rage::Engine::Vec_t from, Rage::Engine::Vec_t to, float half, void* skip) noexcept {
	Ray_t ray(from, to, half);
	WorldAndPropsFilter_t filter(skip);
	Trace_t tr{};
	Slot<void(__thiscall*)(void*, const Ray_t&, unsigned, void*, Trace_t*)>(engineTrace, TRACE_RAY_SLOT)(
		engineTrace, ray, MASK_SOLID, &filter, &tr);
	return tr;
}

float GrenadeCamera::TraceLine(Rage::Engine::Vec_t from, Rage::Engine::Vec_t to, void* skip) noexcept {
	Ray_t ray(from, to);
	SkipFilter_t filter(skip);
	Trace_t tr{};
	Slot<void(__thiscall*)(void*, const Ray_t&, unsigned, void*, Trace_t*)>(engineTrace, TRACE_RAY_SLOT)(
		engineTrace, ray, MASK_SOLID, &filter, &tr);
	return tr.fraction;
}

bool GrenadeCamera::CameraFor(Rage::Engine::Vec_t& origin, Rage::Engine::Angle_t& angles) noexcept {
	Landing_t landing;
	if (!LandingPoint(landing))
		return false;
	void* local = Rage::Engine::LocalPlayer();
	const Rage::Engine::Vec_t eye = Rage::Engine::Field<Rage::Engine::Vec_t>(local, Rage::Engine::Offsets().origin) +
		Rage::Engine::Field<Rage::Engine::Vec_t>(local, viewOffset);
	Rage::Engine::Vec_t dir = landing.position - eye;
	dir.z = 0.f;
	dir = Rage::Engine::Length(dir) > 1.f ? Rage::Engine::Normalize(dir) : Rage::Engine::AngleForward(Rage::Engine::ViewAngles());
	const Rage::Engine::Vec_t target = landing.position + Rage::Engine::Vec_t{ 0.f, 0.f, 4.f };
	const Rage::Engine::Vec_t wanted = target - dir * CAM_BACK + Rage::Engine::Vec_t{ 0.f, 0.f, CAM_UP };
	const float fraction = TraceLine(target, wanted, local);
	origin = target + (wanted - target) * std::max(fraction * 0.9f, 0.1f);
	angles = Rage::Engine::VectorAngles(target - origin);
	return true;
}

void __fastcall GrenadeCamera::RenderViewHook(void* self, void*, const void* view, const void* hud, int clear, int what) {
	const bool show = depth == 0 && cameraTexture && cameraMaterial && GetTickCount64() - requestedAt.load() < REQUEST_TIMEOUT_MS;
	Rage::Engine::Vec_t origin;
	Rage::Engine::Angle_t angles;
	const bool rendered = show && CameraFor(origin, angles);
	if (rendered) {
		{
			std::lock_guard guard(landingLock);
			shownOrigin = origin, shownAngles = angles, shownValid = true;
		}
		++depth;
		alignas(16) std::uint8_t cam[SETUP_SIZE];
		std::memcpy(cam, view, SETUP_SIZE);
		auto at = [&](std::size_t offset) -> int& {
			return *reinterpret_cast<int*>(cam + offset);
		};
		at(SETUP_X) = at(SETUP_X + 4) = at(SETUP_Y) = at(SETUP_Y + 4) = 0;
		at(SETUP_WIDTH) = at(SETUP_WIDTH + 4) = at(SETUP_HEIGHT) = at(SETUP_HEIGHT + 4) = RT_SIZE;
		*reinterpret_cast<float*>(cam + SETUP_FOV) = CAM_FOV;
		std::memcpy(cam + SETUP_ORIGIN, &origin, sizeof(Rage::Engine::Vec_t));
		std::memcpy(cam + SETUP_ANGLES, &angles, sizeof(Rage::Engine::Angle_t));
		*reinterpret_cast<float*>(cam + SETUP_ASPECT) = 1.f;
		at(SETUP_MOTION_BLUR) = 0;
		cam[SETUP_FLAGS] &= ~(0x02 | 0x04 | 0x08);

		void* ctx = Slot<void*(__thiscall*)(void*)>(materialSystem, MS_RENDER_CONTEXT)(materialSystem);
		Slot<void(__thiscall*)(void*, void*)>(ctx, CTX_PUSH_RT)(ctx, cameraTexture);
		originalRenderView(self, cam, cam, 0x23, 4);
		Slot<void(__thiscall*)(void*)>(ctx, CTX_POP_RT)(ctx);
		Slot<void(__thiscall*)(void*)>(ctx, CTX_RELEASE)(ctx);
		--depth;
	}

	++depth;
	originalRenderView(self, view, hud, clear, what);
	--depth;

	if (rendered) {
		const int size = screenSize.load();
		void* ctx = Slot<void*(__thiscall*)(void*)>(materialSystem, MS_RENDER_CONTEXT)(materialSystem);
		Slot<void(__thiscall*)(void*, void*, int, int, int, int, float, float, float, float, int, int, void*, int, int)>(
			ctx, CTX_DRAW_SCREEN_RECT)(ctx, cameraMaterial, screenX.load(), screenY.load(), size, size, 0.f, 0.f, RT_SIZE - 1.f,
			RT_SIZE - 1.f, RT_SIZE, RT_SIZE, nullptr, 1, 1);
		Slot<void(__thiscall*)(void*)>(ctx, CTX_RELEASE)(ctx);
	}
}

bool GrenadeCamera::WriteMaterial() noexcept {
	char exe[MAX_PATH]{};
	GetModuleFileNameA(nullptr, exe, MAX_PATH);
	std::string dir(exe);
	dir.erase(dir.find_last_of(_("\\/")) + 1);
	dir += _("csgo\\materials\\madrillasense\\");
	CreateDirectoryA(dir.c_str(), nullptr);
	FILE* file = std::fopen((dir + _("nadecam.vmt")).c_str(), _("w"));
	if (!file)
		return false;
	std::fprintf(file,
		_("\"UnlitGeneric\"\n{\n\t\"$basetexture\" \"%s\"\n\t\"$ignorez\" \"1\"\n\t\"$nofog\" \"1\"\n\t\"$model\" \"0\"\n}\n"), RT_NAME);
	std::fclose(file);
	return true;
}

bool GrenadeCamera::SetUp() noexcept {
	if (originalRenderView)
		return true;
	if (!Rage::Engine::Init()) {
		status = _("engine not ready");
		return false;
	}
	viewOffset = Rage::Engine::Netvar(_("DT_CSPlayer"), _("m_vecViewOffset[0]"));
	engineTrace = Interface(_("engine.dll"), _("EngineTraceClient004"));
	materialSystem = Interface(_("materialsystem.dll"), _("VMaterialSystem080"));
	auto* hit = PatternScan(GetModuleHandleA(_("client.dll")), SIG_VIEW_RENDER);
	void* viewRender = hit ? *reinterpret_cast<void**>(hit + 6) : nullptr;
	if (!viewOffset || !engineTrace || !materialSystem) {
		status = _("interface / netvar missing");
		return false;
	}
	if (!viewRender) {
		status = _("signature: view render");
		return false;
	}

	if (!cameraTexture) {
		cameraTexture = Slot<void*(__thiscall*)(void*, const char*, int, int, int, int, int, unsigned, unsigned)>(
			materialSystem, MS_CREATE_NAMED_RT_EX)(materialSystem, RT_NAME, RT_SIZE, RT_SIZE, 0, 12, 1, 0xC, 0);
	}
	if (!cameraTexture) {
		status = _("render target");
		return false;
	}
	if (!WriteMaterial()) {
		status = _("can't write materials/madrillasense/nadecam.vmt");
		return false;
	}
	cameraMaterial = Slot<void*(__thiscall*)(void*, const char*, const char*, bool, const char*)>(materialSystem, MS_FIND_MATERIAL)(
		materialSystem, MATERIAL_NAME, _("Other textures"), true, nullptr);
	if (!cameraMaterial) {
		status = _("material");
		return false;
	}

	void** vtable = *static_cast<void***>(viewRender);
	DWORD protection = 0;
	if (!VirtualProtect(&vtable[VIEW_RENDER_RENDER_VIEW], sizeof(void*), PAGE_READWRITE, &protection)) {
		status = _("VirtualProtect");
		return false;
	}
	originalRenderView = reinterpret_cast<RenderViewFn>(vtable[VIEW_RENDER_RENDER_VIEW]);
	vtable[VIEW_RENDER_RENDER_VIEW] = reinterpret_cast<void*>(&RenderViewHook);
	VirtualProtect(&vtable[VIEW_RENDER_RENDER_VIEW], sizeof(void*), protection, &protection);
	status = _("");
	return true;
}

bool GrenadeCamera::ReadNumber(void* luaState, int index, double& out) noexcept {
	using TypeFn = int(__cdecl*)(void*, int);
	if (reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS)(luaState, index) != LUA_TYPE_NUMBER)
		return false;
	const auto base = *reinterpret_cast<const double* const*>(static_cast<std::uint8_t*>(luaState) + 0x10);
	out = base[index - 1];
	return std::isfinite(out);
}

bool GrenadeCamera::Install() noexcept {
	auto* call = reinterpret_cast<std::uint8_t*>(DRAW_SIM_RUN_CALL);
	if (std::memcmp(call, DRAW_SIM_RUN_BYTES, sizeof(DRAW_SIM_RUN_BYTES)) != 0)
		return false;
	DWORD protection = 0;
	if (!VirtualProtect(call, 5, PAGE_EXECUTE_READWRITE, &protection))
		return false;
	const auto rel = static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(&SimRunHook) - (DRAW_SIM_RUN_CALL + 5));
	std::memcpy(call + 1, &rel, sizeof(rel));
	VirtualProtect(call, 5, protection, &protection);

	auto* slot = reinterpret_cast<std::uintptr_t*>(DRAW_RECORD_SLOT);
	if (*slot != DRAW_RECORD_POINT || !VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &protection))
		return true;
	*slot = reinterpret_cast<std::uintptr_t>(&RecordHook);
	VirtualProtect(slot, sizeof(*slot), protection, &protection);
	return true;
}

bool GrenadeCamera::LandingPoint(Landing_t& out) noexcept {
	void* local = Rage::Engine::LocalPlayer();
	std::lock_guard guard(landingLock);
	if (!local || lastThrower != local || GetTickCount64() - lastLandingAt > LANDING_FRESH_MS)
		return false;
	out = lastLanding;
	return true;
}

int __cdecl GrenadeCamera::NativeGrenadeLanding(void* luaState) noexcept {
	Landing_t landing;
	if (!Rage::Engine::Init() || !LandingPoint(landing))
		return 0;
	PushNumber(luaState, landing.position.x);
	PushNumber(luaState, landing.position.y);
	PushNumber(luaState, landing.position.z);
	PushNumber(luaState, landing.id);
	return 4;
}

int __cdecl GrenadeCamera::NativeGrenadeCamera(void* luaState) noexcept {
	double x = screenX, y = screenY, size = screenSize;
	ReadNumber(luaState, 1, x);
	ReadNumber(luaState, 2, y);
	ReadNumber(luaState, 3, size);
	screenX = static_cast<int>(x);
	screenY = static_cast<int>(y);
	screenSize = std::clamp(static_cast<int>(size), 64, 1024);
	requestedAt = GetTickCount64();
	Landing_t landing;
	const bool hooked = SetUp();
	PushNumber(luaState, hooked && LandingPoint(landing) ? 1 : 0);
	reinterpret_cast<void(__cdecl*)(void*, const char*)>(LUA_PUSH_STRING_ADDRESS)(luaState,
		!hooked                     ? status
			: LandingPoint(landing) ? _("")
									: _("no landing point (hold a grenade, skeet's grenade trajectory on)"));
	return 2;
}

int __cdecl GrenadeCamera::NativeGrenadeCameraPath(void* luaState) noexcept {
	void* local = Rage::Engine::Init() ? Rage::Engine::LocalPlayer() : nullptr;
	std::string out;
	{
		std::lock_guard guard(landingLock);
		if (!local || !shownValid || lastThrower != local || GetTickCount64() - lastLandingAt > LANDING_FRESH_MS)
			return 0;
		Rage::Engine::Vec_t forward, right, up;
		Rage::Engine::AngleVectors(shownAngles, forward, right, up);
		const float halfFov = std::tan(CAM_FOV * 0.5f * Rage::Engine::PI / 180.f);
		char point[48];
		for (const Rage::Engine::Vec_t& p : lastPath) {
			const Rage::Engine::Vec_t d = p - shownOrigin;
			const float z = Rage::Engine::Dot(d, forward);
			if (z < 1.f) {
				out += _("-;");
				continue;
			}
			std::snprintf(point, sizeof(point), _("%.4f %.4f;"), 0.5f + 0.5f * Rage::Engine::Dot(d, right) / (z * halfFov),
				0.5f - 0.5f * Rage::Engine::Dot(d, up) / (z * halfFov));
			out += point;
		}
	}
	reinterpret_cast<void(__cdecl*)(void*, const char*)>(LUA_PUSH_STRING_ADDRESS)(luaState, out.c_str());
	return 1;
}

int __cdecl GrenadeCamera::NativeSnapToCorner(void* luaState) noexcept {
	constexpr float HALF = 2.f, REACH = 96.f;
	double sx = 0, sy = 0, sz = 0;
	const auto fail = [luaState](const char* why) {
		reinterpret_cast<void(__cdecl*)(void*, const char*)>(LUA_PUSH_STRING_ADDRESS)(luaState, why);
		return 1;
	};
	if (!ReadNumber(luaState, 1, sx) || !ReadNumber(luaState, 2, sy) || !ReadNumber(luaState, 3, sz))
		return fail(_("need x, y, z"));
	if (!SetUp() && !engineTrace)
		return fail(status);
	void* local = Rage::Engine::LocalPlayer();
	const Rage::Engine::Vec_t seed{ static_cast<float>(sx), static_cast<float>(sy), static_cast<float>(sz) + 1.f };

	struct Wall_t {
		Rage::Engine::Vec_t at;
		float nx, ny, distance;
	};

	Wall_t walls[36];
	int count = 0;
	for (int i = 0; i < 36; ++i) {
		const float a = i * 10.f * Rage::Engine::PI / 180.f;
		const Trace_t tr = TraceHull(seed, seed + Rage::Engine::Vec_t{ std::cos(a) * REACH, std::sin(a) * REACH, 0.f }, HALF, local);
		if (tr.startSolid || tr.fraction >= 1.f || std::fabs(tr.normal.z) > 0.3f)
			continue;
		const float len = std::sqrt(tr.normal.x * tr.normal.x + tr.normal.y * tr.normal.y);
		walls[count++] = { tr.end, tr.normal.x / len, tr.normal.y / len, tr.fraction * REACH };
	}
	if (count < 2)
		return fail(_("fewer than two walls within 96 u"));
	const Wall_t* first = &walls[0];
	for (int i = 1; i < count; ++i) {
		if (walls[i].distance < first->distance) {
			first = &walls[i];
		}
	}
	const Wall_t* second = nullptr;
	for (int i = 0; i < count; ++i) {
		if (first->nx * walls[i].nx + first->ny * walls[i].ny < std::cos(30.f * Rage::Engine::PI / 180.f) &&
			(!second || walls[i].distance < second->distance)) {
			second = &walls[i];
		}
	}
	if (!second)
		return fail(_("only one wall direction nearby: no corner"));

	const float d1 = first->nx * first->at.x + first->ny * first->at.y, d2 = second->nx * second->at.x + second->ny * second->at.y;
	const float det = first->nx * second->ny - first->ny * second->nx;
	if (std::fabs(det) < 0.2f)
		return fail(_("walls too close to parallel"));
	Rage::Engine::Vec_t corner{ (d1 * second->ny - d2 * first->ny) / det, (first->nx * d2 - second->nx * d1) / det, seed.z };
	corner = corner + Rage::Engine::Vec_t{ (first->nx + second->nx) * 0.05f, (first->ny + second->ny) * 0.05f, 0.f };
	if (Rage::Engine::Length(corner - seed) > REACH)
		return fail(_("corner further than 96 u"));
	const Trace_t floor =
		TraceHull(corner + Rage::Engine::Vec_t{ 0.f, 0.f, 8.f }, corner - Rage::Engine::Vec_t{ 0.f, 0.f, 64.f }, HALF, local);
	if (floor.startSolid)
		return fail(_("the corner point is inside geometry"));
	PushNumber(luaState, corner.x);
	PushNumber(luaState, corner.y);
	PushNumber(luaState, floor.end.z);
	return 3;
}
