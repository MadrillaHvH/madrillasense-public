#include "pch.h"
#include "saver.hpp"
#include "SkeetSDK/skeetsdk.h"
#include "ui_tabs.hpp"

void Saver::LoadSettings() {
	SkeetSDK::InitAndWaitForSkeet();
	// the only safe moment to grow the tab list: the menu is built and idle
	UiTabs::ReserveTabSlots(SkeetSDK::Menu);
	UiTabs::AddSkinsPreview(SkeetSDK::Menu);

	HKEY regkey;
	if (RegOpenKeyW(HKEY_CURRENT_USER, _(L"SOFTWARE"), &regkey) != ERROR_SUCCESS)
		return;

	static void(__thiscall * setpossize)(SkeetSDK::CMenu*, uint32_t&) =
		reinterpret_cast<decltype(setpossize)>(SkeetSDK::Memory::CheatChunk.find(_("56 57 8B 7C 24 ?? 8B F1 ?? ?? ?? 0F 85")));
	static void(__thiscall * applyDpi)(bool) =
		reinterpret_cast<decltype(applyDpi)>(SkeetSDK::Memory::CheatChunk.find(_("55 8B EC 83 E4 ?? A1 ?? ?? ?? ?? 53")));

	DWORD size = 0x400;
	uint8_t* data = SkeetSDK::Memory::bytealloc.allocate(size);

	DWORD keytype;
	if (RegQueryValueExW(regkey, SkeetSDK::Menu->RegValueName, 0, &keytype, data, &size) == ERROR_SUCCESS) {
		if (keytype != REG_BINARY) {
			RegDeleteValueW(regkey, SkeetSDK::Menu->RegValueName);
			goto end;
		}

		SkeetSDK::ConfigHead* header = reinterpret_cast<SkeetSDK::ConfigHead*>(data);

		if (size > sizeof(SkeetSDK::ConfigHead) && header->sig == SKEET_HEAD_SIGNATURE) {
			for (DWORD off = sizeof(SkeetSDK::ConfigHead); off + sizeof(SkeetSDK::ConfigDataUnit) <= size;) {
				SkeetSDK::ConfigDataUnit* cfgUnit = reinterpret_cast<SkeetSDK::ConfigDataUnit*>(data + off);
				if (off + sizeof(SkeetSDK::ConfigDataUnit) + cfgUnit->data_size > size)
					break;
				switch (cfgUnit->data_type) {
				case SkeetSDK::LCOLOR:
					*reinterpret_cast<uint32_t*>(0x43468FB0) = cfgUnit->get_ref<uint32_t>();
					SkeetSDK::Menu->Tabs[SkeetSDK::MISC]->Childs[2]->Elements[3]->GetAs<SkeetSDK::CPicker>()->OnConfigLoad();
					break;
				case SkeetSDK::LPOSSIZE:
					setpossize(SkeetSDK::Menu, cfgUnit->get_ref<uint32_t>());
					break;
				case SkeetSDK::LBOOL:
					*reinterpret_cast<bool*>(0x43475798) = cfgUnit->get_ref<bool>();
					break;
				case SkeetSDK::LHOTKEY:
					*reinterpret_cast<uint32_t*>(0x43478DC8) = cfgUnit->get_ref<uint32_t>();
					break;
				case SkeetSDK::LARRAY:
					memcpy(SkeetSDK::Menu->OnStartupHash, cfgUnit->data,
						std::min<size_t>(cfgUnit->data_size, sizeof(SkeetSDK::Menu->OnStartupHash)));
					break;
				case SkeetSDK::LINTEGER:
					switch (cfgUnit->hash) {
					case 0x1F495BA0:
						SkeetSDK::Menu->Size.x = cfgUnit->get_ref<int>();
						break;
					case 0xEAA92CD1:
						SkeetSDK::Menu->Size.y = cfgUnit->get_ref<int>();
						break;
					case 0x27BA18FA:
						*reinterpret_cast<uint32_t*>(0x43475A94) = cfgUnit->get_ref<uint32_t>();
						applyDpi(true);
						break;
					case 0xD3F1456E:
						*reinterpret_cast<bool*>(0x43467E4B) = cfgUnit->get_ref<bool>();
						break;
					default:
						break;
					}
					break;
				default:
					break;
				}

				off += sizeof(SkeetSDK::ConfigDataUnit) + cfgUnit->data_size;
			}
		}
	}
end:
	RegCloseKey(regkey);
	SkeetSDK::Memory::bytealloc.deallocate(data, 0);
}

__declspec(naked) __declspec(noreturn) void Saver::LoadStub() {
	__asm {
		mov eax, fn
		call eax
		mov eax, 0x434938FF
		jmp eax
	}
}
