-- From the community skeet build, the options our skeet lacks that Lua can do on its own:
--   Glow style (Default / Rim glow 3D / Edge highlight / Edge highlight pulse / Full bloom) for skeet's player glow,
--   a custom hit marker (size, gap), custom hit sounds (built-ins + csgo\sound\hitsounds\*.wav/mp3),
-- Each goes right under the built-in option it belongs to (skeetsdk.ui_move).
-- Picking a custom hit marker turns skeet's own one off; a custom hit sound mutes skeet's (skeetsdk.hit_sound_mute)
-- while skeet's "Hit marker sound" stays the on/off switch, so exactly one sound plays.
local ffi = require "ffi"

local sdk = skeetsdk or {} -- list_files / open_path: skeet's Lua sandbox has no file listing or shell

-- Glow -------------------------------------------------------------------------------------------------------------
local glow_ref = ui.reference("VISUALS", "Player ESP", "Glow")
local glow_style = ui.new_combobox("VISUALS", "Player ESP", "Glow style", "Default", "Rim glow 3D", "Edge highlight",
    "Edge highlight pulse", "Full bloom")
-- on: players you can see glow in this colour, the ones behind walls in skeet's Glow colour
local visible_glow = ui.new_checkbox("VISUALS", "Player ESP", "Visible glow color")
local visible_color = ui.new_color_picker("VISUALS", "Player ESP", "Visible glow color picker", 120, 255, 120, 255)
-- m_nGlowStyle, render when unoccluded, full bloom (the community build's update_glow)
local GLOW = { Default = { 0, 0, 0 }, ["Rim glow 3D"] = { 1, 1, 0 }, ["Edge highlight"] = { 2, 1, 0 },
    ["Edge highlight pulse"] = { 3, 1, 0 }, ["Full bloom"] = { 0, 0, 1 } }

local glow_manager
do
    local sig = client.find_signature("client.dll", "\x0F\x11\x05\xCC\xCC\xCC\xCC\x83\xC8\x01")
    if sig then glow_manager = ffi.cast("uint8_t**", ffi.cast("uint8_t*", sig) + 3)[0] end
end
local entity_list = ffi.cast("void***", client.create_interface("client.dll", "VClientEntityList003"))
local get_client_entity = ffi.cast("void*(__thiscall*)(void*, int)", entity_list[0][3])

local GLOW_INDEX = { Default = 0, ["Rim glow 3D"] = 1, ["Edge highlight"] = 2, ["Edge highlight pulse"] = 3, ["Full bloom"] = 4 }
local function apply_glow()
    -- madrillasense applies it right after skeet's own glow write (a paint-time write here flickered)
    if sdk.glow_style then return sdk.glow_style(GLOW_INDEX[ui.get(glow_style)] or 0) end
    if not glow_manager or not ui.get(glow_ref) then return end
    local style = GLOW[ui.get(glow_style)]
    local players = {}
    for _, p in ipairs(entity.get_players()) do
        players[tonumber(ffi.cast("uint32_t", get_client_entity(entity_list, p)))] = true
    end
    local objects = ffi.cast("uint8_t**", glow_manager)[0]
    local count = ffi.cast("int*", glow_manager)[3]
    for i = 0, count - 1 do
        local o = objects + i * 0x38 -- GlowObjectDefinition_t
        local ent = ffi.cast("uint32_t*", o + 4)[0]
        -- skeet's glow: render when occluded (or our full bloom variant of it)
        if ent ~= 0 and players[tonumber(ent)] and (o[0x28] == 1 or o[0x2A] == 1) then
            o[0x28] = 1
            o[0x29] = style[2]
            o[0x2A] = style[3]
            ffi.cast("int*", o + 0x2C)[0] = 0
            ffi.cast("int*", o + 0x30)[0] = style[1]
        end
    end
end

-- head, chest, pelvis, calves, hands: one in sight is enough
local VISIBLE_HITBOXES = { 0, 5, 2, 9, 10, 13, 14 }
local function in_sight(viewer, x, y, z, player)
    for _, hitbox in ipairs(VISIBLE_HITBOXES) do
        local hx, hy, hz = entity.hitbox_position(player, hitbox)
        if hx then
            local fraction, hit = client.trace_line(viewer, x, y, z, hx, hy, hz)
            if hit == player or fraction > 0.99 then return true end
        end
    end
    return false
end
local function apply_visible_glow()
    if not sdk.glow_visible then return end
    local masks = { 0, 0 }
    local me = entity.get_local_player()
    if me and ui.get(glow_ref) and ui.get(visible_glow) then
        local alive = entity.is_alive(me)
        local viewer = alive and me or entity.get_prop(me, "m_hObserverTarget") or me
        local x, y, z
        if alive then x, y, z = client.eye_position() else x, y, z = client.camera_position() end
        for _, p in ipairs(x and entity.get_players() or {}) do
            if p ~= me and p <= 64 and in_sight(viewer, x, y, z, p) then
                local word = p <= 32 and 1 or 2
                masks[word] = masks[word] + 2 ^ ((p - 1) % 32)
            end
        end
    end
    sdk.glow_visible(masks[1], masks[2], ui.get(visible_color))
end
client.set_event_callback("shutdown", function() if sdk.glow_visible then sdk.glow_visible(0, 0, 0, 0, 0, 0) end end)

-- Hit marker -------------------------------------------------------------------------------------------------------
local marker_ref = ui.reference("VISUALS", "Player ESP", "Hit marker")
local sound_ref = ui.reference("VISUALS", "Player ESP", "Hit marker sound")
local marker_style = ui.new_combobox("VISUALS", "Player ESP", "Hit marker style", "Skeet", "Custom")
local marker_color = ui.new_color_picker("VISUALS", "Player ESP", "Hit marker color", 255, 255, 255, 255)
local marker_size = ui.new_slider("VISUALS", "Player ESP", "Hit marker size", 4, 20, 10, true, "px")
local marker_gap = ui.new_slider("VISUALS", "Player ESP", "Hit marker gap", 0, 10, 5, true, "px")

local BUILTIN_SOUNDS = {
    { "Metal", "physics/metal/metal_solid_impact_bullet2.wav" }, { "Bell", "training/bell_normal.wav" },
    { "Wood", "physics/wood/wood_solid_impact_bullet3.wav" }, { "Glass", "physics/glass/glass_impact_bullet1.wav" },
    { "Bleep", "buttons/blip1.wav" }, { "Flick", "ui/csgo_ui_crate_item_scroll.wav" }, { "Bubble", "buttons/button9.wav" },
}

local engine = ffi.cast("void***", client.create_interface("engine.dll", "VEngineClient014"))
local game_directory = ffi.string(ffi.cast("const char*(__thiscall*)(void*)", engine[0][36])(engine))
local hitsounds_folder = game_directory .. "\\sound\\hitsounds\\"

-- names shown in the combo -> path relative to sound/; files in sound\hitsounds\ after the built-ins
local function list_sounds()
    local names, paths = { "Skeet" }, { false }
    for _, s in ipairs(BUILTIN_SOUNDS) do names[#names + 1], paths[#paths + 1] = s[1], s[2] end
    local files = {}
    if sdk.list_files then
        sdk.list_files(game_directory .. "\\sound", "") -- makes sound\ if missing, so hitsounds\ can be made
        for name in (sdk.list_files(hitsounds_folder, ".wav .mp3") or ""):gmatch("[^\n]+") do files[#files + 1] = name end
    end
    table.sort(files)
    for _, f in ipairs(files) do names[#names + 1], paths[#paths + 1] = f, "hitsounds/" .. f end
    return names, paths
end
-- ponytail: the combo's choices are fixed once made; new files show after reloading the script
local sound_names, sound_paths = list_sounds()
local hit_sound = ui.new_combobox("VISUALS", "Player ESP", "Hit sound", unpack(sound_names))
local sound_volume = ui.new_slider("VISUALS", "Player ESP", "Hit sound volume", 0, 100, 100, true, "%")
local open_folder = sdk.open_path and
    ui.new_button("VISUALS", "Player ESP", "Open hit sounds folder", function() sdk.open_path(hitsounds_folder) end)

local function sound_path()
    local name = ui.get(hit_sound)
    for i, n in ipairs(sound_names) do if n == name then return sound_paths[i] end end
    return false
end

-- under the built-in rows they belong to
if sdk.ui_move then
    local function chain(anchor, items)
        for i, item in ipairs(items) do sdk.ui_move(item, i == 1 and anchor or items[i - 1], i == 1 and 1 or nil) end
    end
    chain(glow_ref, { glow_style, visible_glow, visible_color })
    chain(marker_ref, { marker_style, marker_color, marker_size, marker_gap })
    chain(sound_ref, { hit_sound, sound_volume, open_folder })
end

local function show()
    ui.set_visible(glow_style, ui.get(glow_ref))
    ui.set_visible(visible_glow, ui.get(glow_ref))
    ui.set_visible(visible_color, ui.get(glow_ref))
    local custom = ui.get(marker_style) == "Custom"
    ui.set_visible(marker_color, custom)
    ui.set_visible(marker_size, custom)
    ui.set_visible(marker_gap, custom)
    ui.set_visible(hit_sound, ui.get(sound_ref))
    ui.set_visible(sound_volume, ui.get(sound_ref) and sound_path() ~= false)
    -- ours replaces skeet's
    if custom then ui.set(marker_ref, false) end
    -- skeet's "Hit marker sound" stays the on/off switch; a custom pick only mutes skeet's own sound
    if sdk.hit_sound_mute then sdk.hit_sound_mute(sound_path() and 1 or 0) end
end
ui.set_callback(sound_ref, show)
ui.set_callback(marker_style, show)
ui.set_callback(hit_sound, show)
ui.set_callback(glow_ref, show)
show()

local MARKER_TIME = 0.4
local marker_until = 0
client.set_event_callback("player_hurt", function(e)
    local me = entity.get_local_player()
    if client.userid_to_entindex(e.attacker) ~= me then return end
    local victim = client.userid_to_entindex(e.userid)
    if victim == me or not entity.is_enemy(victim) then return end
    marker_until = globals.realtime() + MARKER_TIME
    local path = sound_path()
    if path and ui.get(sound_ref) then client.exec(string.format("playvol \"%s\" %.2f", path, ui.get(sound_volume) / 100)) end
end)

local function draw_marker()
    if ui.get(marker_style) ~= "Custom" then return end
    local left = marker_until - globals.realtime()
    if left <= 0 then return end
    local alpha = math.min(math.max(left / MARKER_TIME, 0), 0.9)
    local r, g, b, a = ui.get(marker_color)
    a = math.floor(a * alpha)
    local w, h = client.screen_size()
    local cx, cy = math.floor(w / 2), math.floor(h / 2)
    local size = math.max(math.floor(ui.get(marker_size) * 0.5), 2)
    local gap = ui.get(marker_gap)
    local o = size + gap
    for pass = 1, 2 do
        local d = pass == 1 and 1 or 0
        local lr, lg, lb, la = 0, 0, 0, math.floor(a / 2)
        if pass == 2 then lr, lg, lb, la = r, g, b, a end
        for _, s in ipairs({ { -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 } }) do
            renderer.line(cx + s[1] * o + d, cy + s[2] * o + d, cx + s[1] * gap + d, cy + s[2] * gap + d, lr, lg, lb, la)
        end
    end
end

client.set_event_callback("paint", function()
    apply_glow()
    apply_visible_glow()
    draw_marker()
end)
