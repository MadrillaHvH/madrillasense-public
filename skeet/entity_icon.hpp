#pragma once

#include <Windows.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <string>
#include <string_view>
#include "skCrypter.h"

namespace EntityIcon {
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
	constexpr int LUA_TYPE_NUMBER = 3;
	constexpr int LUA_TYPE_STRING = 4;
	constexpr int LUA_TYPE_FUNCTION = 6;
	constexpr std::size_t MAX_BYTES = 16u * 1024u * 1024u;
	constexpr int MAX_SIDE = 4096;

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
	const TValue* Argument(void* luaState, int index) noexcept;
	bool ReadWhole(void* luaState, int index, int low, int high, int& value) noexcept;
	std::string_view ReadString(void* luaState, int index) noexcept;

	__forceinline int Fail(void* luaState, const char* message) noexcept {
		PUSH_STRING(luaState, nullptr);
		PUSH_STRING(luaState, message);
		return 2;
	}

	std::uint32_t Crc32(const std::uint8_t* data, std::size_t size, std::uint32_t crc = 0) noexcept;
	void PutBig(std::string& out, std::uint32_t value);
	void Chunk(std::string& out, const char* type, const std::string& data);
	std::string EncodePng(std::string_view rgba, int width, int height);
	std::wstring IconDirectory();

	__forceinline std::uint64_t Fnv1a(std::string_view bytes) noexcept {
		std::uint64_t hash = 0xCBF29CE484222325ull;
		for (const char c : bytes) {
			hash = (hash ^ static_cast<std::uint8_t>(c)) * 0x100000001B3ull;
		}
		return hash;
	}

	int __cdecl NativeWrite(void* luaState) noexcept;
	int __cdecl NativePng(void* luaState) noexcept;

	inline const auto& CLIENT_WRAPPER_SOURCE = _(R"LUA(
local sdk = skeetsdk
if type(sdk.set_icon) == "function" then return end
if type(entity) ~= "table" or type(renderer) ~= "table" or type(panorama) ~= "table" or type(panorama.loadstring) ~= "function" then return end
if type(client) ~= "table" or type(client.set_event_callback) ~= "function" then return end
local write_icon, png_from_rgba = sdk._icon_write, sdk._icon_png
local type, error, tostring, floor = type, error, tostring, math.floor

-- texture id -> what it was made from, then the panorama image path once it was written
local sources = {}

local function wrap(name, kind)
    local original = renderer[name]
    if type(original) ~= "function" then return end
    renderer[name] = function(contents, width, height, ...)
        local id = original(contents, width, height, ...)
        if id ~= nil and type(contents) == "string" then
            sources[id] = { kind = kind, contents = contents, width = width, height = height }
        end
        return id
    end
end
wrap("load_png", "png")
wrap("load_jpg", "jpg")
wrap("load_svg", "svg")
wrap("load_rgba", "rgba")

local function image_path(source)
    if source.path == nil then
        local bytes, kind, message = source.contents, source.kind
        if kind == "rgba" then
            bytes, message = png_from_rgba(bytes, source.width, source.height)
            if bytes == nil then return nil, message end
            kind = "png"
        end
        local path
        path, message = write_icon(bytes, kind)
        if path == nil then return nil, message end
        source.path, source.contents = path, nil
    end
    return source.path
end

local scoreboard

local function get_scoreboard()
    if scoreboard ~= nil then return scoreboard end
    scoreboard = panorama.loadstring([==[
let entity_panels = {}
let entity_data = {}
let event_callbacks = {}
let SLOT_LAYOUT = `
    <root>
        <Panel style="min-width: 3px; padding-top: 2px; padding-left: 0px;" scaling='stretch-to-fit-y-preserve-aspect'>
            <Image id="smaller" textureheight="15" style="horizontal-align: center; opacity: 0.01; transition: opacity 0.1s ease-in-out 0.0s, img-shadow 0.12s ease-in-out 0.0s; overflow: noclip; padding: 3px 5px; margin: -3px -5px;" />
            <Image id="small" textureheight="17" style="horizontal-align: center; opacity: 0.01; transition: opacity 0.1s ease-in-out 0.0s, img-shadow 0.12s ease-in-out 0.0s; overflow: noclip; padding: 3px 5px; margin: -3px -5px;" />
            <Image id="image" textureheight="21" style="opacity: 0.01; transition: opacity 0.1s ease-in-out 0.0s, img-shadow 0.12s ease-in-out 0.0s; padding: 3px 5px; margin: -3px -5px; margin-top: -5px;" />
        </Panel>
    </root>
`
let _DestroyEntityPanel = function (key) {
    let panel = entity_panels[key]
    if(panel != null && panel.IsValid()) {
        let parent = panel.GetParent()
        let rank = parent.GetChild(0)
        if(rank != null)
            rank.visible = true
        if(parent.FindChildTraverse("id-sb-skillgroup-image") != null) {
            parent.FindChildTraverse("id-sb-skillgroup-image").style.margin = "0px 0px 0px 0px"
        }
        panel.DeleteAsync(0.0)
    }
    delete entity_panels[key]
}
let _DestroyEntityPanels = function() {
    for(let key in entity_panels){
        _DestroyEntityPanel(key)
    }
}
let _FindScoreboard = function() {
    let context = $.GetContextPanel()
    let container = context.FindChildTraverse("ScoreboardContainer")
    let scoreboard = container != null ? container.FindChildTraverse("Scoreboard") : null
    if(scoreboard == null) {
        container = context.FindChildTraverse("id-eom-scoreboard-container")
        scoreboard = container != null ? container.FindChildTraverse("Scoreboard") : null
    }
    return scoreboard
}
let _GetOrCreateCustomPanel = function(xuid) {
    if(entity_panels[xuid] == null || !entity_panels[xuid].IsValid()){
        entity_panels[xuid] = null
        let scoreboard_context_panel = _FindScoreboard()
        if(scoreboard_context_panel == null){
            _DestroyEntityPanels()
            return
        }
        scoreboard_context_panel.FindChildrenWithClassTraverse("sb-row").forEach(function(el){
            let scoreboard_el
            if(el.m_xuid == xuid) {
                el.Children().forEach(function(child_frame){
                    let stat = child_frame.GetAttributeString("data-stat", "")
                    if(stat == "rank")
                        scoreboard_el = child_frame.GetChild(0)
                })
                if(scoreboard_el) {
                    let scoreboard_el_parent = scoreboard_el.GetParent()
                    let custom_icons = $.CreatePanel("Panel", scoreboard_el_parent, "skeetsdk-icon", {})
                    if(scoreboard_el_parent.FindChildTraverse("id-sb-skillgroup-image") != null) {
                        scoreboard_el_parent.FindChildTraverse("id-sb-skillgroup-image").style.margin = "0px 0px 0px 0px"
                    }
                    scoreboard_el_parent.MoveChildAfter(custom_icons, scoreboard_el_parent.GetChild(1))
                    let prev_panel = scoreboard_el_parent.GetChild(0)
                    prev_panel.visible = false
                    let panel_slot_parent = $.CreatePanel("Panel", custom_icons, `icon`)
                    panel_slot_parent.visible = false
                    panel_slot_parent.BLoadLayoutFromString(SLOT_LAYOUT, false, false)
                    entity_panels[xuid] = custom_icons
                }
            }
        })
    }
    return entity_panels[xuid]
}
let _ApplyPlayer = function(entindex) {
    let xuid = GameStateAPI.GetPlayerXuidStringFromEntIndex(entindex)
    let panel = _GetOrCreateCustomPanel(xuid)
    if(panel == null)
        return false
    let panel_slot_parent = panel.FindChild(`icon`)
    panel_slot_parent.visible = true
    let panel_slot = panel_slot_parent.FindChild("image")
    panel_slot.visible = true
    panel_slot.style.opacity = "1"
    panel_slot.SetImage(entity_data[entindex].image_path)
    return true
}
let _ApplyData = function() {
    for(let key in entity_data) {
        let entindex = parseInt(key)
        let xuid = GameStateAPI.GetPlayerXuidStringFromEntIndex(entindex)
        if(!entity_data[entindex].applied || entity_panels[xuid] == null || !entity_panels[xuid].IsValid()) {
            if(_ApplyPlayer(entindex)) {
                entity_data[entindex].applied = true
            }
        }
    }
}
let _UpdatePlayer = function(entindex, path_to_image) {
    if(entindex == null || entindex == 0)
        return
    entity_data[entindex] = {
        applied: false,
        image_path: path_to_image
    }
    _ApplyData()
}
let _RemovePlayer = function(entindex) {
    if(entity_data[entindex] == null)
        return
    delete entity_data[entindex]
    _DestroyEntityPanel(GameStateAPI.GetPlayerXuidStringFromEntIndex(entindex))
}
let _Create = function() {
    event_callbacks["OnOpenScoreboard"] = $.RegisterForUnhandledEvent("OnOpenScoreboard", _ApplyData)
    event_callbacks["Scoreboard_UpdateEverything"] = $.RegisterForUnhandledEvent("Scoreboard_UpdateEverything", _ApplyData)
    event_callbacks["Scoreboard_UpdateJob"] = $.RegisterForUnhandledEvent("Scoreboard_UpdateJob", _ApplyData)
}
let _Clear = function() {
    entity_data = {}
    _DestroyEntityPanels()
}
let _Destroy = function() {
    _Clear()
    for(let event in event_callbacks){
        $.UnregisterForUnhandledEvent(event, event_callbacks[event])
        delete event_callbacks[event]
    }
}
return {
    create: _Create,
    destroy: _Destroy,
    clear: _Clear,
    update: _UpdatePlayer,
    remove: _RemovePlayer
}
]==], "CSGOHud")()
    scoreboard.create()
    client.set_event_callback("shutdown", function() scoreboard.destroy() end)
    -- A new server: other players. Someone else in a slot: not the player the icon was for.
    client.set_event_callback("player_connect_full", function(e)
        local player = client.userid_to_entindex(e.userid)
        if player == entity.get_local_player() then
            scoreboard.clear()
        elseif player ~= nil and player ~= 0 then
            scoreboard.remove(player)
        end
    end)
    return scoreboard
end

local function set_icon(player, icon)
    if type(player) ~= "number" or player ~= floor(player) or player < 1 or player > 64 then
        return nil, "bad argument #1 to 'set_icon' (player entity index expected)"
    end
    if icon == nil then
        if scoreboard ~= nil then scoreboard.remove(player) end
        return true
    end
    local path, message = icon, nil
    if type(icon) == "number" then
        local source = sources[icon]
        if source == nil then
            return nil, "bad argument #2 to 'set_icon' (texture id from renderer.load_png / load_jpg / load_svg / load_rgba expected)"
        end
        path, message = image_path(source)
        if path == nil then return nil, "set_icon: " .. tostring(message) end
    elseif type(icon) ~= "string" then
        return nil, "bad argument #2 to 'set_icon' (texture id expected)"
    end
    get_scoreboard().update(player, path)
    return true
end

sdk.set_icon = set_icon
entity.set_icon = function(player, icon)
    local ok, message = set_icon(player, icon)
    if not ok then error(message, 2) end
    return true
end
)LUA");

	inline bool installingWrapper = false;
	void InstallClientWrapper(void* luaState) noexcept;

}
