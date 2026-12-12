#pragma once

#include <Windows.h>
#include <intrin.h>
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include "pattern_scan.hpp"
#include "skCrypter.h"

namespace VoiceMessage {
	bool Install() noexcept;
	void Remove() noexcept;
	bool IsInstalled() noexcept;

	void RegisterLuaApi(void* luaState) noexcept;

	constexpr std::uintptr_t LUA_PUSH_CCLOSURE_ADDRESS = 0x43432F73u;
	constexpr std::uintptr_t LUA_SET_FIELD_ADDRESS = 0x43435B37u;
	constexpr std::uintptr_t LUA_PUSH_STRING_ADDRESS = 0x434370E4u;
	constexpr std::uintptr_t LUA_PUSH_LSTRING_ADDRESS = 0x43426891u;
	constexpr std::uintptr_t LUA_PUSH_NUMBER_ADDRESS = 0x4343525Fu;
	constexpr std::uintptr_t LUA_TO_LSTRING_ADDRESS = 0x43435597u;
	constexpr std::uintptr_t LUA_SET_TOP_ADDRESS = 0x43426BDFu;
	constexpr std::uintptr_t LUA_FIND_TABLE_ADDRESS = 0x43426632u;
	constexpr std::uintptr_t LUA_TYPE_ADDRESS = 0x4343654Au;
	constexpr std::uintptr_t LUA_GET_FIELD_ADDRESS = 0x4342EBA2u;
	constexpr std::uintptr_t LUA_LOAD_BUFFER_ADDRESS = 0x43426D2Fu;
	constexpr std::uintptr_t LUA_PCALL_ADDRESS = 0x4342D9B9u;
	constexpr int LUA_REGISTRY_INDEX = -10000;
	constexpr int LUA_TYPE_NUMBER = 3;
	constexpr int LUA_TYPE_STRING = 4;
	constexpr int LUA_TYPE_TABLE = 5;
	constexpr int LUA_TYPE_FUNCTION = 6;
	constexpr std::int32_t ITYPE_FALSE = -2;
	constexpr std::int32_t ITYPE_TRUE = -3;
	inline const auto& VOICE_HANDLER_SIGNATURE = _("55 8B EC 83 E4 F8 A1 ? ? ? ? 81 EC 84 01 00 00");
	inline const auto& VOICE_INIT_CALL_SIGNATURE = _("E8 ? ? ? ? 56 8D 84 24 ? ? ? ? 50 8D 4C 24 28");
	inline const auto& VOICE_SET_CALL_SIGNATURE = _("E8 ? ? ? ? 83 4C 24 ? ? 83 7C 24");
	constexpr std::array<std::uint8_t, 6> HANDLER_PROLOGUE{ 0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8 };
	constexpr std::size_t ENGINE_GET_NET_CHANNEL_SLOT = 78;
	constexpr std::size_t NET_CHANNEL_SEND_SLOT = 40;
	constexpr std::size_t MESSAGE_DESTROY_SLOT = 0;
	constexpr std::size_t MESSAGE_SIZE = 0x58;
	constexpr std::size_t ENGINE_GET_PLAYER_INFO_SLOT = 8;
	constexpr std::size_t ENGINE_GET_LOCAL_PLAYER_SLOT = 12;
	constexpr std::size_t ENGINE_GET_LAST_TIMESTAMP_SLOT = 14;
	constexpr std::size_t OUTGOING_XUID = 0x18;
	constexpr std::size_t OUTGOING_SEQUENCE_BYTES = 0x24;
	constexpr std::size_t OUTGOING_SECTION_NUMBER = 0x28;
	constexpr std::size_t OUTGOING_SAMPLE_OFFSET = 0x2C;
	constexpr std::uint32_t OUTGOING_SHARED_ESP_FIELDS = 0x3E;
	constexpr std::size_t PLAYER_INFO_SIZE = 0x200;
	constexpr std::size_t PLAYER_INFO_XUID_LOW = 0x08;
	constexpr std::size_t PLAYER_INFO_USERID = 0x90;
	constexpr std::size_t OUTGOING_PROTOBUF = 8;
	constexpr std::size_t OUTGOING_FORMAT = 8 + 0x18;
	constexpr std::size_t OUTGOING_HAS_BITS = 8 + 0x2C;
	constexpr std::uint32_t OUTGOING_ALL_FIELDS = 63;
	constexpr std::int32_t VOICE_FORMAT_STEAM = 0;
	constexpr std::size_t INCOMING_CLIENT = 0x08;
	constexpr std::size_t INCOMING_AUDIBLE_MASK = 0x0C;
	constexpr std::size_t INCOMING_XUID = 0x10;
	constexpr std::size_t INCOMING_VOICE_DATA = 0x18;
	constexpr std::size_t INCOMING_PROXIMITY = 0x1C;
	constexpr std::size_t INCOMING_CASTER = 0x1D;
	constexpr std::size_t INCOMING_FORMAT = 0x20;
	constexpr std::size_t INCOMING_SEQUENCE_BYTES = 0x24;
	constexpr std::size_t INCOMING_SECTION_NUMBER = 0x28;
	constexpr std::size_t INCOMING_SAMPLE_OFFSET = 0x2C;
	constexpr std::size_t INCOMING_HAS_BITS = 0x34;
	constexpr std::size_t STRING_SIZE = 0x10;
	constexpr std::size_t STRING_CAPACITY = 0x14;
	constexpr std::size_t MAX_BYTES = 4096;
	constexpr std::size_t MAX_QUEUED = 512;
	constexpr ULONGLONG MAX_QUEUED_AGE_MS = 1000;

	struct TValue {
		std::uint32_t value;
		std::int32_t type;
	};

	using LuaCFunction = int(__cdecl*)(void*);
	using PushCClosureFn = void(__cdecl*)(void*, LuaCFunction, int);
	using SetFieldFn = void(__cdecl*)(void*, int, const char*);
	using PushStringFn = void(__cdecl*)(void*, const char*);
	using PushLStringFn = void(__cdecl*)(void*, const char*, std::size_t);
	using PushNumberFn = void(__cdecl*)(void*, double);
	using ToLStringFn = const char*(__cdecl*)(void*, int, std::size_t*);
	using SetTopFn = void(__cdecl*)(void*, int);
	using FindTableFn = const char*(__cdecl*)(void*, int, const char*, int);
	using TypeFn = int(__cdecl*)(void*, int);
	using GetFieldFn = void(__cdecl*)(void*, int, const char*);
	using LoadBufferFn = int(__cdecl*)(void*, const char*, std::size_t, const char*);
	using PCallFn = int(__cdecl*)(void*, int, int, int);
	inline const auto PUSH_CCLOSURE = reinterpret_cast<PushCClosureFn>(LUA_PUSH_CCLOSURE_ADDRESS);
	inline const auto SET_FIELD = reinterpret_cast<SetFieldFn>(LUA_SET_FIELD_ADDRESS);
	inline const auto PUSH_STRING = reinterpret_cast<PushStringFn>(LUA_PUSH_STRING_ADDRESS);
	inline const auto PUSH_LSTRING = reinterpret_cast<PushLStringFn>(LUA_PUSH_LSTRING_ADDRESS);
	inline const auto PUSH_NUMBER = reinterpret_cast<PushNumberFn>(LUA_PUSH_NUMBER_ADDRESS);
	inline const auto TO_LSTRING = reinterpret_cast<ToLStringFn>(LUA_TO_LSTRING_ADDRESS);
	inline const auto SET_TOP = reinterpret_cast<SetTopFn>(LUA_SET_TOP_ADDRESS);
	inline const auto FIND_TABLE = reinterpret_cast<FindTableFn>(LUA_FIND_TABLE_ADDRESS);
	inline const auto GET_TYPE = reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS);
	inline const auto GET_FIELD = reinterpret_cast<GetFieldFn>(LUA_GET_FIELD_ADDRESS);
	inline const auto LOAD_BUFFER = reinterpret_cast<LoadBufferFn>(LUA_LOAD_BUFFER_ADDRESS);
	inline const auto CALL_PROTECTED = reinterpret_cast<PCallFn>(LUA_PCALL_ADDRESS);
	using HandlerFn = bool(__fastcall*)(void*, void*, const std::uint8_t*);
	using CreateInterfaceFn = void*(__cdecl*)(const char*, int*);
	using ConstructFn = void*(__thiscall*)(void*);
	using SetDataFn = void(__thiscall*)(void*, const void*, std::size_t);
	using DestroyFn = void*(__thiscall*)(void*, int);
	using GetNetChannelFn = void*(__thiscall*)(void*);
	using SendNetMsgFn = bool(__thiscall*)(void*, void*, bool, bool);

	template <typename T>
	T At(const void* base, std::size_t offset) noexcept {
		T value;
		std::memcpy(&value, static_cast<const std::uint8_t*>(base) + offset, sizeof(T));
		return value;
	}

	template <typename T>
	void Put(void* base, std::size_t offset, T value) noexcept {
		std::memcpy(static_cast<std::uint8_t*>(base) + offset, &value, sizeof(T));
	}

	template <typename Fn>
	Fn Virtual(void* object, std::size_t slot) noexcept {
		return reinterpret_cast<Fn>((*static_cast<void***>(object))[slot]);
	}

	__forceinline std::uint8_t* CallTarget(std::uint8_t* call) noexcept {
		return call == nullptr ? nullptr : call + 5 + At<std::int32_t>(call, 1);
	}

	struct Packet_t {
		std::uint64_t id;
		ULONGLONG received;
		std::int32_t client;
		std::int32_t audibleMask;
		std::uint32_t xuidLow;
		std::uint32_t xuidHigh;
		bool proximity;
		bool caster;
		std::int32_t format;
		std::int32_t sequenceBytes;
		std::uint32_t sectionNumber;
		std::uint32_t sampleOffset;
		std::uint32_t hasBits;
		std::string data;
	};

	struct HookState_t {
		std::mutex mutex;
		bool installed = false;
		std::uint8_t* target = nullptr;
		std::uint8_t* trampoline = nullptr;
		ConstructFn constructMessage = nullptr;
		SetDataFn setData = nullptr;
		void* engineClient = nullptr;
		const char* error = _("voice messages are not installed");
	};

	inline HookState_t hookState;
	inline HandlerFn originalHandler = nullptr;
	inline SRWLOCK queueLock = SRWLOCK_INIT;
	inline std::deque<Packet_t> queue;
	inline std::uint64_t nextPacketId = 1;
	void Capture(const std::uint8_t* message) noexcept;
	bool __fastcall OnVoiceData(void* clientState, void* edx, const std::uint8_t* message) noexcept;
	void WriteJump(std::uint8_t* bytes, const std::uint8_t* at, const void* destination) noexcept;
	bool WriteCode(std::uint8_t* target, const void* bytes, std::size_t size) noexcept;
	void PushBoolean(void* luaState, bool value) noexcept;

	__forceinline int Fail(void* luaState, const char* message) noexcept {
		PushBoolean(luaState, false);
		PUSH_STRING(luaState, message);
		return 2;
	}

	bool ReadNumber(void* luaState, int index, double& value) noexcept;
	int __cdecl NativePoll(void* luaState) noexcept;
	int __cdecl NativeLatest(void* luaState) noexcept;
	int __cdecl NativeSend(void* luaState) noexcept;
	int __cdecl NativeSharedEspSend(void* luaState) noexcept;

	inline const auto& CLIENT_WRAPPER_SOURCE = _(R"LUA(
local sdk = skeetsdk
if type(sdk.voice_message) == "table" then return end
if type(client) ~= "table" or type(client.set_event_callback) ~= "function" or type(client.unset_event_callback) ~= "function" then return end
if type(bit) ~= "table" then return end
local poll, send, latest = sdk._voice_poll, sdk._voice_send, sdk._voice_latest
local set_callback, unset_callback = client.set_event_callback, client.unset_event_callback
local error_log = type(client.error_log) == "function" and client.error_log or print
local band, bor, bxor, lshift, rshift = bit.band, bit.bor, bit.bxor, bit.lshift, bit.rshift
local floor, abs, type, tostring, error, pcall, setmetatable = math.floor, math.abs, type, tostring, error, pcall, setmetatable
local byte, char, concat, insert, remove, unpack = string.byte, string.char, table.concat, table.insert, table.remove, unpack

local max_bytes = 4096
local coord_integer_bits = 14
local coord_fractional_bits = 5
local coord_denominator = lshift(1, coord_fractional_bits)
local coord_resolution = 1.0 / coord_denominator

-- _data holds the bytes by index from 0; a byte that is not there is 0.
local net_buffer = {}
net_buffer.__index = net_buffer

function net_buffer.new()
    return setmetatable({ _data = {}, _cur_bit = 0, _read_bit = 0, _data_bits = 0, _overflow = false }, net_buffer)
end

function net_buffer.from_data(str)
    local data, size = {}, #str
    if size > max_bytes then size = max_bytes end
    for i = 1, size do data[i - 1] = byte(str, i) end
    return setmetatable({ _data = data, _cur_bit = 0, _read_bit = 0, _data_bits = size * 8, _overflow = false }, net_buffer)
end

function net_buffer:write_bits(val, num_bits)
    val = band(val, 0xFFFFFFFF)
    local data = self._data
    for i = 0, num_bits - 1 do
        if self._cur_bit >= max_bytes * 8 then self._overflow = true; return self end
        local byte_idx = rshift(self._cur_bit, 3)
        local bit_idx = band(self._cur_bit, 7)
        if band(rshift(val, i), 1) ~= 0 then
            data[byte_idx] = bor(data[byte_idx] or 0, lshift(1, bit_idx))
        end
        self._cur_bit = self._cur_bit + 1
    end
    return self
end

function net_buffer:write_coord(f_val)
    local abs_val = abs(f_val)
    local int_val = floor(abs_val)
    local fract_val = band(floor(abs_val * coord_denominator), coord_denominator - 1)

    self:write_bits(int_val ~= 0 and 1 or 0, 1)
    self:write_bits(fract_val ~= 0 and 1 or 0, 1)

    if int_val ~= 0 or fract_val ~= 0 then
        self:write_bits(f_val < 0 and 1 or 0, 1)
        if int_val ~= 0 then self:write_bits(int_val - 1, coord_integer_bits) end
        if fract_val ~= 0 then self:write_bits(fract_val, coord_fractional_bits) end
    end

    return self
end

function net_buffer:write_string(str)
    if type(str) ~= "string" then
        str = tostring(str or "")
    end

    for i = 1, #str do
        self:write_bits(byte(str, i), 8)
    end

    self:write_bits(0, 8)

    return self
end

function net_buffer:read_bits(num_bits)
    local result, data = 0, self._data
    for i = 0, num_bits - 1 do
        if self._read_bit >= self._data_bits then self._overflow = true; return result end
        local byte_idx = rshift(self._read_bit, 3)
        local bit_idx = band(self._read_bit, 7)
        result = bor(result, lshift(band(rshift(data[byte_idx] or 0, bit_idx), 1), i))
        self._read_bit = self._read_bit + 1
    end
    return result
end

function net_buffer:read_coord()
    local int_flag = self:read_bits(1)
    local fract_flag = self:read_bits(1)

    if int_flag == 0 and fract_flag == 0 then return 0.0 end

    local sign_bit = self:read_bits(1)
    local int_val = int_flag ~= 0 and self:read_bits(coord_integer_bits) + 1 or 0
    local fract_val = fract_flag ~= 0 and self:read_bits(coord_fractional_bits) or 0
    local value = int_val + fract_val * coord_resolution

    return sign_bit ~= 0 and -value or value
end

function net_buffer:read_string()
    local chars = {}

    while not self:is_overflow() do
        local char_byte = self:read_bits(8)

        if char_byte == 0 or self:is_overflow() then
            break
        end

        chars[#chars + 1] = char(char_byte)
    end

    return concat(chars)
end

function net_buffer:crypt(key)
    if not key or key == "" then return self end
    local key_len = #key
    local size = (self._cur_bit > 0) and rshift(self._cur_bit + 7, 3) or rshift(self._data_bits + 7, 3)
    local data = self._data

    for i = 0, size - 1 do
        local key_byte = byte(key, (i % key_len) + 1)
        data[i] = bxor(data[i] or 0, key_byte)
    end

    return self
end

function net_buffer:reset()
    self._read_bit = 0
    if self._cur_bit > 0 then self._data_bits = self._cur_bit end
    return self
end

function net_buffer:bytes_written() return rshift(self._cur_bit + 7, 3) end
function net_buffer:is_overflow() return self._overflow end

local function to_bytes(buf)
    local count, data, out = buf:bytes_written(), buf._data, {}
    for i = 0, count - 1 do out[i + 1] = data[i] or 0 end
    return count > 0 and char(unpack(out, 1, count)) or ""
end

local receive_callbacks, listening = {}, false
local receive_cursor = 0

local function dispatch()
    while true do
        local id, data, client_index, audible_mask, xuid_low, xuid_high, xuid, proximity, caster, format, sequence_bytes, section_number, sample_offset = poll(receive_cursor)
        if id == nil then return end
        receive_cursor = id
        if #data > 0 then
            local msg = {
                client = client_index, entity = client_index + 1, audible_mask = audible_mask,
                xuid = xuid, xuid_low = xuid_low, xuid_high = xuid_high, proximity = proximity, caster = caster,
                format = format, sequence_bytes = sequence_bytes, section_number = section_number,
                uncompressed_sample_offset = sample_offset, voice_data = data,
            }
            local buf = net_buffer.from_data(data)
            local current = {}
            for i = 1, #receive_callbacks do current[i] = receive_callbacks[i] end
            for i = 1, #current do
                buf:reset()
                local ok, message = pcall(current[i], buf, msg)
                if not ok then error_log("voice_message: " .. tostring(message)) end
            end
        end
    end
end

local function update_listening()
    if #receive_callbacks > 0 and not listening then
        receive_cursor = latest()
        set_callback("net_update_end", dispatch)
        listening = true
    elseif #receive_callbacks == 0 and listening then
        unset_callback("net_update_end", dispatch)
        listening = false
    end
end

local voice_message = {}
local registered_events = {}

local function send_raw(buf)
    if buf:is_overflow() then
        return false, "the buffer overflowed (more than 4096 bytes)"
    end
    return send(to_bytes(buf))
end

function voice_message.send(event_or_callback, callback)
    if type(event_or_callback) == "function" then
        local buf = net_buffer.new()
        event_or_callback(buf)
        return send_raw(buf)
    end

    local event = event_or_callback
    if registered_events[event] then
        unset_callback(event, registered_events[event])
    end

    registered_events[event] = function(...)
        local buf = net_buffer.new()
        callback(buf, ...)
        send_raw(buf)
    end

    set_callback(event, registered_events[event])

    return function()
        if registered_events[event] then
            unset_callback(event, registered_events[event])
            registered_events[event] = nil
        end
    end
end

function voice_message.buffer()
    return net_buffer.new()
end

function voice_message.stop(event)
    if registered_events[event] then
        unset_callback(event, registered_events[event])
        registered_events[event] = nil
    end
end

setmetatable(voice_message, {
    __call = function(self, callback)
        if type(callback) ~= "function" then error("bad argument #1 to 'voice_message' (function expected)", 2) end
        insert(receive_callbacks, callback)
        update_listening()
        return function()
            for i, cb in ipairs(receive_callbacks) do
                if cb == callback then
                    remove(receive_callbacks, i)
                    break
                end
            end
            update_listening()
        end
    end
})

sdk.voice_message = voice_message

-- client.set_event_callback("voice_packet", f): every relayed voice packet, with or without audio, every field.
-- Any other event name goes to the game's functions unchanged (as a tail call, so they see the script as caller).
local packet_callbacks, packet_listening, packet_cursor = {}, false, 0

local function dispatch_packets()
    while true do
        local id, data, client_index, audible_mask, xuid_low, xuid_high, xuid, proximity, caster, format, sequence_bytes, section_number, sample_offset, has_bits = poll(packet_cursor)
        if id == nil then return end
        packet_cursor = id
        local event = {
            entity = client_index + 1, client = client_index, xuid = xuid, xuid_low = xuid_low, xuid_high = xuid_high,
            audible_mask = audible_mask, proximity = proximity, caster = caster, format = format,
            sequence_bytes = sequence_bytes, section_number = section_number,
            uncompressed_sample_offset = sample_offset, has_bits = has_bits, voice_data = data,
        }
        local current = {}
        for i = 1, #packet_callbacks do current[i] = packet_callbacks[i] end
        for i = 1, #current do
            local ok, message = pcall(current[i], event)
            if not ok then error_log("voice_packet: " .. tostring(message)) end
        end
    end
end

client.set_event_callback = function(name, callback, ...)
    if name ~= "voice_packet" then return set_callback(name, callback, ...) end
    if type(callback) ~= "function" then error("bad argument #2 to 'set_event_callback' (function expected)", 2) end
    for i = 1, #packet_callbacks do
        if packet_callbacks[i] == callback then return end
    end
    packet_callbacks[#packet_callbacks + 1] = callback
    if not packet_listening then
        packet_cursor = latest()
        set_callback("net_update_end", dispatch_packets)
        packet_listening = true
    end
end

client.unset_event_callback = function(name, callback, ...)
    if name ~= "voice_packet" then return unset_callback(name, callback, ...) end
    for i = #packet_callbacks, 1, -1 do
        if packet_callbacks[i] == callback then remove(packet_callbacks, i) end
    end
    if packet_listening and #packet_callbacks == 0 then
        unset_callback("net_update_end", dispatch_packets)
        packet_listening = false
    end
end
if type(package) == "table" and type(package.loaded) == "table" and package.loaded.voice_message == nil then
    package.loaded.voice_message = voice_message
end
)LUA");

	inline bool installingWrapper = false;
	void InstallClientWrapper(void* luaState) noexcept;

}
