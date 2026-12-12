#pragma once

#include <WinSock2.h>
#include <Windows.h>
#include <cstddef>
#include <cstdint>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <mutex>
#include <string>
#include <vector>
#include "Json/json.hpp"
#include "rage_sdk.hpp"
#include "skCrypter.h"

#pragma comment(lib, "ws2_32.lib")

namespace DebugServer {
	inline constexpr bool ENABLED = true;
	inline constexpr unsigned short PORT = 27100;

	bool Start() noexcept;
	void OnRageTick(const void* ws, std::size_t wsSize, const void* object, int cmdNumber) noexcept;

	int __cdecl NativeDebugPoll(void* luaState) noexcept;
	int __cdecl NativeDebugReply(void* luaState) noexcept;

	using json = nlohmann::json;
	inline std::mutex snapshotLock;
	inline std::vector<std::uint8_t> wsBytes;
	inline const void* wsPointer = nullptr;
	inline const void* rageObject = nullptr;
	inline int lastCmd = 0;
	std::string Hex(const std::uint8_t* data, std::size_t size);

	__forceinline std::uintptr_t Number(const std::string& text) {
		return static_cast<std::uintptr_t>(std::strtoul(text.c_str(), nullptr, 0));
	}

	std::string ReadMemory(std::uintptr_t address, std::size_t size);
	std::string WriteMemory(std::uintptr_t address, const std::string& hex);
	std::string ModuleBase(const std::string& name);
	std::string WsSnapshot();
	std::string RageStatus();
	inline std::mutex luaLock;
	inline std::condition_variable luaDone;
	inline std::string luaPending, luaResult;
	inline bool luaWaiting = false, luaFinished = false;
	inline unsigned luaGen = 0, luaPolledGen = 0;
	std::string LuaExec(const std::string& code);
	std::string ConsoleLog(std::size_t lines, const std::string& filter);
	inline std::mutex jobLock;
	inline std::condition_variable jobDone;
	inline std::function<std::string(const Rage::Ws_t*)> job;
	inline std::string jobResult;
	inline bool jobFinished = false;
	std::string OnGameThread(std::function<std::string(const Rage::Ws_t*)> fn);
	std::string Param(const std::string& query, const char* key);
	std::string HandleGet(const std::string& path, const std::string& query);
	json Tool(const char* name, const char* description, json properties, json required);
	const json& Tools();
	std::string CallTool(const std::string& name, const json& args, bool& error);
	std::string HandleMcp(const std::string& body);
	bool ReceiveRequest(SOCKET client, std::string& head, std::string& body);
	bool FromBrowser(const std::string& head);
	void Reply(SOCKET client, const char* status, const char* type, const std::string& body);
	DWORD WINAPI Serve(LPVOID listenerArg);
	using TypeFn = int(__cdecl*)(void*, int);
	using ToLStringFn = const char*(__cdecl*)(void*, int, std::size_t*);
	using PushLStringFn = void(__cdecl*)(void*, const char*);
	constexpr std::uintptr_t LUA_TYPE_ADDRESS = 0x4343654Au;
	constexpr std::uintptr_t LUA_TO_LSTRING_ADDRESS = 0x43435597u;
	constexpr std::uintptr_t LUA_PUSH_STRING_ADDRESS = 0x434370E4u;
	constexpr int LUA_TYPE_STRING = 4;

}
