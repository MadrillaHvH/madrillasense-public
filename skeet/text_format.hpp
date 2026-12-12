#pragma once

#include <format>
#include <string>

namespace TextFormat {
	template <typename... Args>
	std::string Format(const char* format, Args&&... args) {
		return std::vformat(format, std::make_format_args(args...));
	}

	template <typename... Args>
	std::wstring Format(const wchar_t* format, Args&&... args) {
		return std::vformat(format, std::make_wformat_args(args...));
	}
}
