#include "debug_server.hpp"
#include "glove_tint.hpp"
#include "rage_aimbot.hpp"
#include "rage_hooks.hpp"

std::string DebugServer::Hex(const std::uint8_t* data, std::size_t size) {
	static const auto& digits = _("0123456789abcdef");
	std::string out;
	out.reserve(size * 2);
	for (std::size_t i = 0; i < size; ++i) {
		out += digits[data[i] >> 4];
		out += digits[data[i] & 15];
	}
	return out;
}

std::string DebugServer::ReadMemory(std::uintptr_t address, std::size_t size) {
	size = std::min<std::size_t>(size, 0x10000);
	std::vector<std::uint8_t> buffer(size);
	SIZE_T got = 0;
	if (!size || !ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(address), buffer.data(), size, &got) || got != size)
		return _("err: unreadable");
	return Hex(buffer.data(), size);
}

std::string DebugServer::WriteMemory(std::uintptr_t address, const std::string& hex) {
	if (hex.empty() || hex.size() % 2)
		return _("err: bad hex");
	std::vector<std::uint8_t> bytes(hex.size() / 2);
	for (std::size_t i = 0; i < bytes.size(); ++i) {
		bytes[i] = static_cast<std::uint8_t>(std::strtoul(hex.substr(i * 2, 2).c_str(), nullptr, 16));
	}
	SIZE_T wrote = 0;
	if (!WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(address), bytes.data(), bytes.size(), &wrote) ||
		wrote != bytes.size())
		return _("err: unwritable");
	return _("ok");
}

std::string DebugServer::ModuleBase(const std::string& name) {
	char line[32];
	std::snprintf(line, sizeof(line), _("0x%08X"), static_cast<unsigned>(reinterpret_cast<std::uintptr_t>(GetModuleHandleA(name.c_str()))));
	return line;
}

std::string DebugServer::WsSnapshot() {
	std::lock_guard<std::mutex> guard(snapshotLock);
	char line[128];
	std::snprintf(line, sizeof(line), _("ws 0x%08X obj 0x%08X cmd %d\n"),
		static_cast<unsigned>(reinterpret_cast<std::uintptr_t>(wsPointer)),
		static_cast<unsigned>(reinterpret_cast<std::uintptr_t>(rageObject)), lastCmd);
	return line + Hex(wsBytes.data(), wsBytes.size());
}

std::string DebugServer::RageStatus() {
	return Rage::Aimbot::LastStatus();
}

std::string DebugServer::LuaExec(const std::string& code) {
	std::unique_lock<std::mutex> lock(luaLock);
	luaPending = code;
	++luaGen;
	luaWaiting = true;
	luaFinished = false;
	if (!luaDone.wait_for(lock, std::chrono::seconds(3), [] {
			return luaFinished;
		})) {
		luaPending.clear();
		luaWaiting = false;
		return _("err: no reply in 3 s (load lua\\madrilla_debug.lua from the LUA tab)");
	}
	luaWaiting = false;
	return luaResult;
}

std::string DebugServer::ConsoleLog(std::size_t lines, const std::string& filter) {
	char exe[MAX_PATH]{};
	GetModuleFileNameA(nullptr, exe, MAX_PATH);
	std::string path = exe;
	path.resize(path.find_last_of(_("\\/")) + 1);
	path += _("csgo\\madrilla_console.log");
	FILE* file = nullptr;
	if (fopen_s(&file, path.c_str(), _("rb")) != 0 || file == nullptr)
		return _("err: no ") + path + _(" (load lua\\madrilla_debug.lua)");
	std::fseek(file, 0, SEEK_END);
	const long size = std::ftell(file);
	const long from = std::max(0L, size - 0x100000L);
	std::fseek(file, from, SEEK_SET);
	std::string data(static_cast<std::size_t>(size - from), '\0');
	data.resize(std::fread(data.data(), 1, data.size(), file));
	std::fclose(file);
	std::vector<std::string> kept;
	for (std::size_t at = 0; at < data.size();) {
		const std::size_t end = std::min(data.find('\n', at), data.size());
		std::string line = data.substr(at, end - at);
		if (!line.empty() && line.back() == '\r') {
			line.pop_back();
		}
		const bool migi = line.find(_("[MIGI]")) != std::string::npos || line.rfind(_("Error Vertex File for '"), 0) == 0;
		if (!migi && (filter.empty() || line.find(filter) != std::string::npos)) {
			kept.push_back(std::move(line));
		}
		at = end + 1;
	}
	std::string out;
	for (std::size_t i = kept.size() > lines ? kept.size() - lines : 0; i < kept.size(); ++i) {
		out += kept[i] + _("\n");
	}
	return out.empty() ? _("(no matching lines)") : out;
}

std::string DebugServer::OnGameThread(std::function<std::string(const Rage::Ws_t*)> fn) {
	std::unique_lock<std::mutex> lock(jobLock);
	job = std::move(fn);
	jobFinished = false;
	if (!jobDone.wait_for(lock, std::chrono::seconds(2), [] {
			return jobFinished;
		})) {
		job = nullptr;
		return _("err: no rage tick within 2 s (not in a match, or dead / no weapon?)");
	}
	return jobResult;
}

std::string DebugServer::Param(const std::string& query, const char* key) {
	const std::string k = std::string(key) + _("=");
	for (std::size_t at = 0; at < query.size();) {
		const std::size_t end = std::min(query.find('&', at), query.size());
		if (query.compare(at, k.size(), k) == 0)
			return query.substr(at + k.size(), end - at - k.size());
		at = end + 1;
	}
	return {};
}

std::string DebugServer::HandleGet(const std::string& path, const std::string& query) {
	if (path == _("/read"))
		return ReadMemory(Number(Param(query, _("a"))), Number(Param(query, _("n")))) + _("\n");
	if (path == _("/write"))
		return WriteMemory(Number(Param(query, _("a"))), Param(query, _("h"))) + _("\n");
	if (path == _("/mod"))
		return ModuleBase(Param(query, _("m"))) + _("\n");
	if (path == _("/ws"))
		return WsSnapshot() + _("\n");
	if (path == _("/status"))
		return RageStatus() + _("\n");
	return _("endpoints: /read?a=&n= /write?a=&h= /mod?m= /ws /status, MCP: POST /mcp\n");
}

DebugServer::json DebugServer::Tool(const char* name, const char* description, json properties, json required) {
	return { { _("name"), name }, { _("description"), description },
		{ _("inputSchema"),
			{ { _("type"), _("object") }, { _("properties"), std::move(properties) }, { _("required"), std::move(required) } } } };
}

const DebugServer::json& DebugServer::Tools() {
	static const json tools = json::array({
		Tool(_("read_memory"), _("Read bytes from csgo.exe memory (32-bit). Returns hex, or err: unreadable."),
			{ { _("address"), { { _("type"), _("string") }, { _("description"), _("address, e.g. 0x43467224") } } },
				{ _("size"), { { _("type"), _("integer") }, { _("description"), _("bytes, max 65536") } } } },
			{ _("address"), _("size") }),
		Tool(_("write_memory"), _("Write hex bytes into csgo.exe memory (not on the game thread: flags / config values only)."),
			{ { _("address"), { { _("type"), _("string") } } },
				{ _("hex"), { { _("type"), _("string") }, { _("description"), _("e.g. 01000000") } } } },
			{ _("address"), _("hex") }),
		Tool(_("module_base"), _("Base address of a loaded module, e.g. client.dll."), { { _("module"), { { _("type"), _("string") } } } },
			{ _("module") }),
		Tool(_("ws_snapshot"), _("Last rage tick: ws pointer, ragebot object, cmd number, then the ws_t bytes (rage_sdk.hpp layout)."),
			json::object(), json::array()),
		Tool(_("rage_status"), _("The C++ ragebot's status line for the last tick."), json::object(), json::array()),
		Tool(_("lag_window"),
			_("Game thread, one tick: ws lag-comp fields (tickbase, server tick, lerp, latency) and the computed "
			  "record window earliest..latest, plus exploit / weapon / spread fields."),
			json::object(), json::array()),
		Tool(_("lag_records"),
			_("Game thread, one tick: a player's skeet lag ring in the order ValidRecords walks it (from head), each "
			  "record's sim tick, flags, resolver side / mode, origin, in-window and VALID marks."),
			{ { _("player"), { { _("type"), _("integer") }, { _("description"), _("entity index 1..64") } } } }, { _("player") }),
		Tool(_("players"),
			_("Game thread, one tick: entities 1..64 with team, hp, life state, dormant, origin, ring size, lagcomp active."),
			json::object(), json::array()),
		Tool(_("set_rage_mode"), _("Switch between our C++ ragebot (true) and skeet's own (false). Returns the new mode."),
			{ { _("on"), { { _("type"), _("boolean") } } } }, { _("on") }),
		Tool(_("lua_exec"),
			_("Run a Lua chunk in skeet's Lua state (needs lua\\madrilla_debug.lua loaded; runs in its paint_ui "
			  "callback, works in menus too). An expression returns its values; print() output is captured; errors come "
			  "back with a traceback. Globals persist between calls (each script has its own environment)."),
			{ { _("code"),
				{ { _("type"), _("string") },
					{ _("description"), _("e.g. entity.get_prop(entity.get_local_player(), \"m_szArmsModel\")") } } } },
			{ _("code") }),
		Tool(_("console_log"),
			_("Tail of the game console (csgo\\madrilla_console.log, written while madrilla_debug.lua is loaded): "
			  "Lua errors, prints, model / material load errors."),
			{ { _("lines"), { { _("type"), _("integer") }, { _("description"), _("default 60") } } },
				{ _("filter"), { { _("type"), _("string") }, { _("description"), _("only lines containing this") } } } },
			json::array()),
		Tool(_("model_packs"),
			_("Mounted model packs (highest priority first) and, with a game path, which pack (or the game) the "
			  "game reads it from."),
			{ { _("path"),
				{ { _("type"), _("string") }, { _("description"), _("e.g. models/weapons/v_models/arms/st6/v_sleeve_st6.mdl") } } } },
			json::array()),
	});
	return tools;
}

std::string DebugServer::CallTool(const std::string& name, const json& args, bool& error) {
	const auto text = [&](const char* key) {
		return args.contains(key) && args[key].is_string() ? args[key].get<std::string>() : std::string{};
	};
	std::string out;
	if (name == _("read_memory")) {
		out = ReadMemory(Number(text(_("address"))), args.value(_("size"), 0u));
	} else if (name == _("write_memory")) {
		out = WriteMemory(Number(text(_("address"))), text(_("hex")));
	} else if (name == _("module_base")) {
		out = ModuleBase(text(_("module")));
	} else if (name == _("ws_snapshot")) {
		out = WsSnapshot();
	} else if (name == _("rage_status")) {
		out = RageStatus();
	} else if (name == _("lag_window")) {
		out = OnGameThread([](const Rage::Ws_t* ws) {
			return Rage::Aimbot::DebugWindow(ws);
		});
	} else if (name == _("lag_records")) {
		const int player = args.value(_("player"), 0);
		out = OnGameThread([player](const Rage::Ws_t* ws) {
			return Rage::Aimbot::DebugRecords(ws, player);
		});
	} else if (name == _("players")) {
		out = OnGameThread([](const Rage::Ws_t* ws) {
			return Rage::Aimbot::DebugPlayers(ws);
		});
	} else if (name == _("set_rage_mode")) {
		Rage::SetOwnRage(args.value(_("on"), false));
		out = Rage::OwnRage() ? _("rage mode: ours (C++)") : _("rage mode: skeet's");
	} else if (name == _("lua_exec")) {
		out = LuaExec(text(_("code")));
	} else if (name == _("console_log")) {
		out = ConsoleLog(args.value(_("lines"), 60u), text(_("filter")));
	} else if (name == _("model_packs")) {
		out = GloveTint::ModelPacksReport(text(_("path")));
	} else {
		out = _("err: unknown tool ") + name;
	}
	error = out.rfind(_("err:"), 0) == 0;
	return out;
}

std::string DebugServer::HandleMcp(const std::string& body) {
	const json request = json::parse(body, nullptr, false);
	if (request.is_discarded() || !request.is_object())
		return json{
			{ _("jsonrpc"), _("2.0") }, { _("id"), nullptr }, { _("error"), { { _("code"), -32700 }, { _("message"), _("parse error") } } }
		}.dump();
	if (!request.contains(_("id")))
		return {};
	const std::string method = request.value(_("method"), _(""));
	const json params = request.value(_("params"), json::object());
	json response{ { _("jsonrpc"), _("2.0") }, { _("id"), request[_("id")] } };
	if (method == _("initialize")) {
		json& result = response[_("result")];
		result[_("protocolVersion")] = params.value(_("protocolVersion"), std::string(_("2025-03-26")));
		result[_("capabilities")][_("tools")] = json::object();
		result[_("serverInfo")][_("name")] = _("madrillasense");
		result[_("serverInfo")][_("version")] = _("1");
	} else if (method == _("tools/list")) {
		response[_("result")] = { { _("tools"), Tools() } };
	} else if (method == _("tools/call")) {
		bool error = false;
		const std::string out = CallTool(params.value(_("name"), _("")), params.value(_("arguments"), json::object()), error);
		response[_("result")] = { { _("content"), json::array({ { { _("type"), _("text") }, { _("text"), out } } }) },
			{ _("isError"), error } };
	} else if (method == _("ping")) {
		response[_("result")] = json::object();
	} else {
		response[_("error")] = { { _("code"), -32601 }, { _("message"), _("method not found: ") + method } };
	}
	return response.dump();
}

bool DebugServer::ReceiveRequest(SOCKET client, std::string& head, std::string& body) {
	std::string data;
	char chunk[4096];
	std::size_t headerEnd = std::string::npos;
	while ((headerEnd = data.find(_("\r\n\r\n"))) == std::string::npos) {
		const int got = recv(client, chunk, sizeof(chunk), 0);
		if (got <= 0 || data.size() > 0x10000)
			return false;
		data.append(chunk, got);
	}
	head = data.substr(0, headerEnd);
	std::string lower = head;
	std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) {
		return static_cast<char>(std::tolower(c));
	});
	const std::size_t lengthAt = lower.find(_("content-length:"));
	const std::size_t length = lengthAt == std::string::npos ? 0 : std::strtoul(head.c_str() + lengthAt + 15, nullptr, 10);
	if (length > 0x100000)
		return false;
	body = data.substr(headerEnd + 4);
	while (body.size() < length) {
		const int got = recv(client, chunk, sizeof(chunk), 0);
		if (got <= 0)
			return false;
		body.append(chunk, got);
	}
	body.resize(length);
	return true;
}

bool DebugServer::FromBrowser(const std::string& head) {
	std::string lower = head;
	std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) {
		return static_cast<char>(std::tolower(c));
	});
	if (lower.find(_("\r\norigin:")) != std::string::npos || lower.find(_("\r\nsec-fetch-site:")) != std::string::npos)
		return true;
	const std::size_t at = lower.find(_("\r\nhost:"));
	if (at == std::string::npos)
		return true;
	std::string host = lower.substr(at + 7, lower.find(_("\r\n"), at + 7) - at - 7);
	host.erase(0, host.find_first_not_of(_(" \t")));
	host.erase(host.find_last_not_of(_(" \t")) + 1);
	const std::string p = _(":") + std::to_string(PORT);
	return host != _("127.0.0.1") + p && host != _("localhost") + p;
}

void DebugServer::Reply(SOCKET client, const char* status, const char* type, const std::string& body) {
	const std::string response = std::string(_("HTTP/1.1 ")) + status + _("\r\nContent-Type: ") + type +
		_("\r\nConnection: close\r\nContent-Length: ") + std::to_string(body.size()) + _("\r\n\r\n") + body;
	send(client, response.data(), static_cast<int>(response.size()), 0);
}

DWORD WINAPI DebugServer::Serve(LPVOID listenerArg) {
	const auto listener = reinterpret_cast<SOCKET>(listenerArg);
	for (;;) {
		const SOCKET client = accept(listener, nullptr, nullptr);
		if (client == INVALID_SOCKET)
			continue;
		const DWORD timeoutMs = 5000;
		setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));
		std::string head, body;
		try {
			const bool received = ReceiveRequest(client, head, body);
			if (received && FromBrowser(head)) {
				Reply(client, _("403 Forbidden"), _("text/plain"), _(""));
			} else if (received) {
				const std::size_t space = head.find(' ');
				const std::string method = head.substr(0, space);
				const std::string target = head.substr(space + 1, head.find_first_of(_(" \r\n"), space + 1) - space - 1);
				const std::size_t q = target.find('?');
				const std::string path = target.substr(0, q);
				if (method == _("POST") && path == _("/mcp")) {
					const std::string out = HandleMcp(body);
					if (out.empty()) {
						Reply(client, _("202 Accepted"), _("application/json"), _(""));
					} else {
						Reply(client, _("200 OK"), _("application/json"), out);
					}
				} else if (path == _("/mcp")) {
					Reply(client, _("405 Method Not Allowed"), _("text/plain"), _(""));
				} else if (method == _("GET")) {
					Reply(client, _("200 OK"), _("text/plain"),
						HandleGet(path, q == std::string::npos ? std::string{} : target.substr(q + 1)));
				} else {
					Reply(client, _("405 Method Not Allowed"), _("text/plain"), _(""));
				}
			}
		} catch (...) {
			Reply(client, _("500 Internal Server Error"), _("text/plain"), _(""));
		}
		closesocket(client);
	}
}

bool DebugServer::Start() noexcept {
	if (!ENABLED)
		return true;
	WSADATA wsa{};
	if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
		return false;
	const SOCKET listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	if (listener == INVALID_SOCKET)
		return false;
	sockaddr_in local{};
	local.sin_family = AF_INET;
	local.sin_port = htons(PORT);
	local.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if (bind(listener, reinterpret_cast<sockaddr*>(&local), sizeof(local)) != 0 || listen(listener, 4) != 0) {
		closesocket(listener);
		return false;
	}
	const HANDLE thread = CreateThread(nullptr, 0, Serve, reinterpret_cast<LPVOID>(listener), 0, nullptr);
	if (!thread)
		return false;
	CloseHandle(thread);
	return true;
}

int __cdecl DebugServer::NativeDebugPoll(void* luaState) noexcept {
	std::lock_guard<std::mutex> guard(luaLock);
	if (!luaWaiting || luaPending.empty())
		return 0;
	reinterpret_cast<PushLStringFn>(LUA_PUSH_STRING_ADDRESS)(luaState, luaPending.c_str());
	luaPending.clear();
	luaPolledGen = luaGen;
	return 1;
}

int __cdecl DebugServer::NativeDebugReply(void* luaState) noexcept {
	const char* text = reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS)(luaState, 1) == LUA_TYPE_STRING
		? reinterpret_cast<ToLStringFn>(LUA_TO_LSTRING_ADDRESS)(luaState, 1, nullptr)
		: nullptr;
	std::lock_guard<std::mutex> guard(luaLock);
	if (!luaWaiting || luaPolledGen != luaGen)
		return 0;
	luaResult = text ? text : _("");
	luaFinished = true;
	luaDone.notify_all();
	return 0;
}

void DebugServer::OnRageTick(const void* ws, std::size_t wsSize, const void* object, int cmdNumber) noexcept {
	if (!ENABLED)
		return;
	{
		std::lock_guard<std::mutex> guard(snapshotLock);
		const auto* bytes = static_cast<const std::uint8_t*>(ws);
		wsBytes.assign(bytes, bytes + wsSize);
		wsPointer = ws;
		rageObject = object;
		lastCmd = cmdNumber;
	}
	std::lock_guard<std::mutex> guard(jobLock);
	if (!job)
		return;
	try {
		jobResult = job(static_cast<const Rage::Ws_t*>(ws));
	} catch (...) {
		jobResult = _("err: job threw");
	}
	job = nullptr;
	jobFinished = true;
	jobDone.notify_all();
}
