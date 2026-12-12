#pragma once

#include "skCrypter.h"

namespace Saver {
	void LoadSettings();
	inline decltype(LoadSettings)* fn = &LoadSettings;
	__declspec(noreturn) void LoadStub();
}
