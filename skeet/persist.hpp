#pragma once

#include <Windows.h>
#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include "skCrypter.h"

namespace Persist {
	void RegisterLuaApi(void* luaState) noexcept;

	constexpr std::uintptr_t LUA_PUSH_CCLOSURE_ADDRESS = 0x43432F73u;
	constexpr std::uintptr_t LUA_SET_FIELD_ADDRESS = 0x43435B37u;
	constexpr std::uintptr_t LUA_PUSH_STRING_ADDRESS = 0x434370E4u;
	constexpr std::uintptr_t LUA_PUSH_LSTRING_ADDRESS = 0x43426891u;
	constexpr std::uintptr_t LUA_TO_LSTRING_ADDRESS = 0x43435597u;
	constexpr std::uintptr_t LUA_SET_TOP_ADDRESS = 0x43426BDFu;
	constexpr std::uintptr_t LUA_FIND_TABLE_ADDRESS = 0x43426632u;
	constexpr std::uintptr_t LUA_TYPE_ADDRESS = 0x4343654Au;
	constexpr std::uintptr_t LUA_GET_FIELD_ADDRESS = 0x4342EBA2u;
	constexpr std::uintptr_t LUA_LOAD_BUFFER_ADDRESS = 0x43426D2Fu;
	constexpr std::uintptr_t LUA_PCALL_ADDRESS = 0x4342D9B9u;
	constexpr int LUA_REGISTRY_INDEX = -10000;
	constexpr int LUA_TYPE_NONE = -1;
	constexpr int LUA_TYPE_NIL = 0;
	constexpr int LUA_TYPE_STRING = 4;
	constexpr int LUA_TYPE_TABLE = 5;
	constexpr int LUA_TYPE_FUNCTION = 6;
	constexpr std::int32_t ITYPE_TRUE = -3;
	constexpr std::size_t MAX_TOTAL_BYTES = 64u * 1024u * 1024u;
	constexpr std::size_t MAX_NAME_BYTES = 256;

	struct TValue {
		std::uint32_t value;
		std::int32_t type;
	};

	using LuaCFunction = int(__cdecl*)(void*);
	using PushCClosureFn = void(__cdecl*)(void*, LuaCFunction, int);
	using SetFieldFn = void(__cdecl*)(void*, int, const char*);
	using PushStringFn = void(__cdecl*)(void*, const char*);
	using PushLStringFn = void(__cdecl*)(void*, const char*, std::size_t);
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
	inline const auto TO_LSTRING = reinterpret_cast<ToLStringFn>(LUA_TO_LSTRING_ADDRESS);
	inline const auto SET_TOP = reinterpret_cast<SetTopFn>(LUA_SET_TOP_ADDRESS);
	inline const auto FIND_TABLE = reinterpret_cast<FindTableFn>(LUA_FIND_TABLE_ADDRESS);
	inline const auto GET_TYPE = reinterpret_cast<TypeFn>(LUA_TYPE_ADDRESS);
	inline const auto GET_FIELD = reinterpret_cast<GetFieldFn>(LUA_GET_FIELD_ADDRESS);
	inline const auto LOAD_BUFFER = reinterpret_cast<LoadBufferFn>(LUA_LOAD_BUFFER_ADDRESS);
	inline const auto CALL_PROTECTED = reinterpret_cast<PCallFn>(LUA_PCALL_ADDRESS);
	inline std::mutex storeMutex;
	inline std::map<std::string, std::map<std::string, std::string, std::less<>>, std::less<>> store;
	inline std::size_t totalBytes = 0;
	bool ReadString(void* luaState, int index, std::string_view& value) noexcept;

	__forceinline bool ReadName(void* luaState, int index, std::string_view& value) noexcept {
		return ReadString(luaState, index, value) && !value.empty() && value.size() <= MAX_NAME_BYTES;
	}

	int ReturnTrue(void* luaState) noexcept;

	__forceinline int Fail(void* luaState, const char* message) noexcept {
		PUSH_STRING(luaState, nullptr);
		PUSH_STRING(luaState, message);
		return 2;
	}

	__forceinline std::size_t EntryBytes(std::string_view key, std::string_view value) noexcept {
		return key.size() + value.size();
	}

	int __cdecl NativeGet(void* luaState) noexcept;
	int __cdecl NativeSet(void* luaState) noexcept;
	int __cdecl NativeKeys(void* luaState) noexcept;
	int __cdecl NativeClear(void* luaState) noexcept;

	inline const auto& WRAPPER_SOURCE = _(R"LUA(
local sdk = skeetsdk
if type(sdk.persist) == "table" then return end
local get, set, list, clear = sdk._persist_get, sdk._persist_set, sdk._persist_keys, sdk._persist_clear
local type, error, pcall, next, tostring, tonumber, setmetatable = type, error, pcall, next, tostring, tonumber, setmetatable
local format, sub, find, concat, sort = string.format, string.sub, string.find, table.concat, table.sort
local huge = math.huge
local max_depth = 64

local function encode(value, out, depth, seen)
    local kind = type(value)
    if kind == "boolean" then
        out[#out + 1] = value and "t" or "f"
    elseif kind == "number" then
        if value ~= value then
            out[#out + 1] = "N"
        elseif value == huge then
            out[#out + 1] = "I"
        elseif value == -huge then
            out[#out + 1] = "J"
        else
            local text = format("%.17g", value)
            out[#out + 1] = "d" .. #text .. ":" .. text
        end
    elseif kind == "string" then
        out[#out + 1] = "s" .. #value .. ":"
        out[#out + 1] = value
    elseif kind == "table" then
        if seen[value] then error("a table that contains itself cannot be stored", 0) end
        if depth >= max_depth then error("tables nested more than " .. max_depth .. " levels deep cannot be stored", 0) end
        seen[value] = true
        local parts, count = {}, 0
        for key, item in next, value do
            local key_kind = type(key)
            if key_kind ~= "string" and key_kind ~= "number" and key_kind ~= "boolean" then
                error("a table key of type " .. key_kind .. " cannot be stored", 0)
            end
            count = count + 1
            encode(key, parts, depth + 1, seen)
            encode(item, parts, depth + 1, seen)
        end
        seen[value] = nil
        out[#out + 1] = "T" .. count .. ":"
        out[#out + 1] = concat(parts)
    else
        error("a " .. kind .. " cannot be stored", 0)
    end
end

local function decode(data, position)
    local tag = sub(data, position, position)
    if tag == "t" then return true, position + 1 end
    if tag == "f" then return false, position + 1 end
    if tag == "N" then return 0 / 0, position + 1 end
    if tag == "I" then return huge, position + 1 end
    if tag == "J" then return -huge, position + 1 end
    local colon = find(data, ":", position + 1, true)
    local length = colon and tonumber(sub(data, position + 1, colon - 1))
    if length == nil then error("skeetsdk.persist: damaged value", 0) end
    if tag == "d" then return tonumber(sub(data, colon + 1, colon + length)), colon + length + 1 end
    if tag == "s" then return sub(data, colon + 1, colon + length), colon + length + 1 end
    if tag == "T" then
        local result, at = {}, colon + 1
        for _ = 1, length do
            local key, item
            key, at = decode(data, at)
            item, at = decode(data, at)
            result[key] = item
        end
        return result, at
    end
    error("skeetsdk.persist: damaged value", 0)
end

local function check_name(name, what, level)
    if type(name) ~= "string" or name == "" or #name > 256 then
        error("bad " .. what .. " (non-empty string of at most 256 bytes expected)", level + 1)
    end
end

local stores = {}

local function open(namespace)
    check_name(namespace, "argument #1 to 'persist'", 2)
    local store = stores[namespace]
    if store ~= nil then return store end
    store = setmetatable({}, {
        __index = function(_, key)
            check_name(key, "persist key", 2)
            local data = get(namespace, key)
            if data == nil then return nil end
            return (decode(data, 1))
        end,
        __newindex = function(_, key, value)
            check_name(key, "persist key", 2)
            local data
            if value ~= nil then
                local out = {}
                local ok, message = pcall(encode, value, out, 0, {})
                if not ok then error("persist: " .. tostring(message), 2) end
                data = concat(out)
            end
            local done, message = set(namespace, key, data)
            if not done then error("persist: " .. tostring(message), 2) end
        end,
        __tostring = function() return "persist(" .. namespace .. ")" end,
        __metatable = false
    })
    stores[namespace] = store
    return store
end

local function keys(namespace)
    check_name(namespace, "argument #1 to 'keys'", 2)
    local joined = list(namespace) or ""
    local result = {}
    local start = 1
    while start <= #joined do
        local stop = find(joined, "\0", start, true)
        result[#result + 1] = sub(joined, start, (stop or #joined + 1) - 1)
        start = (stop or #joined) + 1
    end
    sort(result)
    return result
end

local function clear_namespace(namespace)
    check_name(namespace, "argument #1 to 'clear'", 2)
    clear(namespace)
end

sdk.persist = setmetatable({ keys = keys, clear = clear_namespace }, {
    __call = function(_, namespace) return open(namespace) end,
    __metatable = false
})
)LUA");

	inline bool installingWrapper = false;
	void InstallWrapper(void* luaState) noexcept;

}
