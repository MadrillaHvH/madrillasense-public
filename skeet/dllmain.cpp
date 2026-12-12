#include "pch.h"
#include "loader.hpp"
#include "skCrypter.h"
#include "lua_loadstring_guard.hpp"
#include "config_scripts.hpp"
#include "ui_tabs.hpp"
#include "ui_children.hpp"
#include "renderer_blur.hpp"
#include "fontawesome.hpp"
#include "voice_message.hpp"
#include "esp_dpi.hpp"
#include "esp_styles.hpp"
#include "chams_extra.hpp"
#include "menu_anim.hpp"
#include "grenade_camera.hpp"
#include "feature_binds.hpp"
#include "glove_tint.hpp"
#include "rage_hooks.hpp"
#include "debug_server.hpp"
#include "hang_watch.hpp"
#include "skin_models.hpp"
#include "inventory.hpp"
#include "security_patches.hpp"
#include <cstdio>
#include <cstring>

void Loader::Trace(const char* step, int ok) {
	char p[MAX_PATH]{};
	if (!GetTempPathA(MAX_PATH, p) || strcat_s(p, _("madrillasense_protect.log")))
		return;
	if (FILE* f = nullptr; !fopen_s(&f, p, _("a")) && f) {
		SYSTEMTIME t;
		GetLocalTime(&t);
		if (ok < 0) {
			fprintf(f, _("%02u:%02u:%02u  [init] %s\n"), t.wHour, t.wMinute, t.wSecond, step);
		} else {
			fprintf(f, _("%02u:%02u:%02u  [init] %s: %s\n"), t.wHour, t.wMinute, t.wSecond, step, ok ? _("ok") : _("FAILED"));
		}
		fclose(f);
	}
}

DWORD WINAPI Loader::Thread(LPVOID param) {
	HangWatch::Start();
	Trace(_("hang_watch"));
	if (!DebugServer::Start()) {
		std::cout << _("[INFO] failed to start debug server\n");
	}
	Trace(_("debug_server"));
	Skeet* skeet = Skeet::GetInstance(static_cast<HMODULE>(param));
	if (!skeet->Map()) {
		Trace(_("map"), 0);
		std::cout << _("[INFO] failed to allocate memory, reboot PC\n");
		return 0;
	}
	Trace(_("map"), 1);
	while (GetModuleHandleA(_("serverbrowser.dll")) == 0) {
		Sleep(10);
	}
	SecurityPatches::Apply();
	Trace(_("security_patches"));
	if (!skeet->FixImports()) {
		Trace(_("fix_imports"), 0);
		std::cout << _("[INFO] failed to resolve imports\n");
		return 0;
	}
	Trace(_("fix_imports"), 1);
	std::cout << _("[INFO] fixed!\n");
	// every install from here to skeet->Extra() patches code that Extra() checksums
	Trace(_("config_scripts"), ConfigScripts::Install());
	Trace(_("ui_tabs"), UiTabs::Install());
	Trace(_("ui_children"), UiChildren::Install());
	Trace(_("renderer_blur"), RendererBlur::Install());
	Trace(_("esp_dpi"), EspDpi::Install());
	Trace(_("esp_styles"), EspStyles::Install());
	Trace(_("chams_extra"), ChamsExtra::Install());
	Trace(_("fontawesome"), Fontawesome::Install());
	Trace(_("grenade_camera"), GrenadeCamera::Install());
	Trace(_("menu_anim"), MenuAnim::Install());
	Trace(_("feature_binds"), FeatureBinds::Install());
	Trace(_("glove_tint"), GloveTint::Install());
	Trace(_("rage"), Rage::Install());
	Trace(_("skin_models"), SkinModels::Install());
	if (!skeet->Extra()) {
		Trace(_("extra"), 0);
		std::cout << _("[INFO] setup failed (overlay pattern)\n");
		return 0;
	}
	Trace(_("extra"), 1);
	Trace(_("lua_guard"), LuaGuard::Install());
	Trace(_("voice_message"), VoiceMessage::Install());
	Trace(_("inventory"), Inventory::Install());
	Trace(_("entry"), skeet->Entry());
	return 0;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ulReasonForCall, LPVOID lpReserved) {
	switch (ulReasonForCall) {
	case DLL_PROCESS_ATTACH:
		DisableThreadLibraryCalls(hModule);
		CloseHandle(CreateThread(0, 0, Loader::Thread, hModule, 0, 0));
		break;
	}
	return TRUE;
}
