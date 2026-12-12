-- World: colours (walls / props / sky, prop alpha), bloom and exposure, fog, sunset shadows, shadow removal and skybox.
-- Ported from a C++ world_modulation / post_processing pair; everything is convars, tonemap props and material
-- colour, so it runs from Lua. World colour needs skeetsdk.world_color (madrillasense native).
local ffi = require("ffi")
local sdk = skeetsdk or {}

local TAB, BOX = "VISUALS", "Effects"
local world_on = ui.new_checkbox(TAB, BOX, "World modulation")
local walls_label, walls_color = ui.new_label(TAB, BOX, "Walls"), ui.new_color_picker(TAB, BOX, "Walls color", 100, 100, 110, 255)
local props_label, props_color = ui.new_label(TAB, BOX, "Props"), ui.new_color_picker(TAB, BOX, "Props color", 120, 120, 130, 255)
local sky_label, sky_color = ui.new_label(TAB, BOX, "Sky"), ui.new_color_picker(TAB, BOX, "Sky color", 150, 120, 200, 255)
local prop_alpha = ui.new_slider(TAB, BOX, "Prop transparency", 0, 100, 100, true, "%")

local bloom_on = ui.new_checkbox(TAB, BOX, "Custom bloom")
local bloom_scale = ui.new_slider(TAB, BOX, "Bloom scale", 0, 100, 10, true, "", 0.1)
local exposure_min = ui.new_slider(TAB, BOX, "Exposure min", 0, 100, 10, true, "", 0.1)
local exposure_max = ui.new_slider(TAB, BOX, "Exposure max", 0, 100, 10, true, "", 0.1)

local fog_on, fog_color = ui.new_checkbox(TAB, BOX, "Custom fog"), ui.new_color_picker(TAB, BOX, "Custom fog color", 120, 110, 140, 255)
local fog_start = ui.new_slider(TAB, BOX, "Fog start", 0, 5000, 0)
local fog_end = ui.new_slider(TAB, BOX, "Fog end", 0, 10000, 3000)
local fog_density = ui.new_slider(TAB, BOX, "Fog density", 0, 100, 50, true, "%")

local sunset_on = ui.new_checkbox(TAB, BOX, "Sunset shadows")
local sunset_x = ui.new_slider(TAB, BOX, "Sun pitch", -180, 180, 30, true, "°")
local sunset_y = ui.new_slider(TAB, BOX, "Sun yaw", -180, 180, 0, true, "°")
local no_shadows = ui.new_checkbox(TAB, BOX, "Remove shadows")

local SKIES = { "Default", "cs_tibet", "cs_baggage_skybox_", "italy", "jungle", "office", "sky_cs15_daylight01_hdr",
    "sky_cs15_daylight02_hdr", "vertigoblue_hdr", "vertigo", "sky_day02_05_hdr", "nukeblank", "sky_venice",
    "sky_cs15_daylight03_hdr", "sky_cs15_daylight04_hdr", "sky_csgo_cloudy01", "sky_csgo_night02", "sky_csgo_night02b",
    "sky_csgo_night_flat", "sky_dust", "vietnam", "sky_lunacy", "embassy" }
local skybox = ui.new_combobox(TAB, BOX, "Skybox", SKIES)
local no_3d_sky = ui.new_checkbox(TAB, BOX, "Remove 3D sky")

local function show()
    local w, b, f, s = ui.get(world_on), ui.get(bloom_on), ui.get(fog_on), ui.get(sunset_on)
    for _, r in ipairs({ walls_label, walls_color, props_label, props_color, sky_label, sky_color, prop_alpha }) do ui.set_visible(r, w) end
    for _, r in ipairs({ bloom_scale, exposure_min, exposure_max }) do ui.set_visible(r, b) end
    for _, r in ipairs({ fog_start, fog_end, fog_density }) do ui.set_visible(r, f) end
    for _, r in ipairs({ sunset_x, sunset_y }) do ui.set_visible(r, s) end
end

-- Cheat-flagged convars: the raw setters skip the flag check.
local function set_int(name, v) local c = cvar[name]; if c then pcall(c.set_raw_int, c, v) end end
local function set_float(name, v) local c = cvar[name]; if c then pcall(c.set_raw_float, c, v) end end

-- World colour (materials keep it until they reload, so it is re-applied on every map).
local function apply_world()
    if not sdk.world_color then return end
    local on = ui.get(world_on)
    local function paint(group, ref, alpha)
        local r, g, b = 255, 255, 255
        if on then r, g, b = ui.get(ref) end
        sdk.world_color(group, r / 255, g / 255, b / 255, alpha or 1)
    end
    paint("World textures", walls_color)
    paint("StaticProp textures", props_color, on and ui.get(prop_alpha) / 100 or 1)
    paint("SkyBox textures", sky_color)
end

local function apply_fog()
    local on = ui.get(fog_on)
    set_int("fog_override", on and 1 or 0)
    if not on then return end
    set_int("fog_start", ui.get(fog_start))
    set_int("fog_end", ui.get(fog_end))
    set_float("fog_maxdensity", ui.get(fog_density) / 100)
    local r, g, b = ui.get(fog_color)
    pcall(function() cvar.fog_color:set_string(string.format("%d %d %d", r, g, b)) end)
end

local function apply_shadows()
    local sunset = ui.get(sunset_on)
    set_int("cl_csm_rot_override", sunset and 1 or 0)
    set_float("cl_csm_max_shadow_dist", sunset and 10000 or -1)
    if sunset then
        set_float("cl_csm_rot_x", ui.get(sunset_x))
        set_float("cl_csm_rot_y", ui.get(sunset_y))
    end
    set_int("cl_csm_shadows", ui.get(no_shadows) and not sunset and 0 or 1)
end

-- Skybox: engine's R_LoadNamedSkys (same signature the installed skybox scripts use).
local load_sky do
    local address = client.find_signature("engine.dll", "\x55\x8B\xEC\x81\xEC\xCC\xCC\xCC\xCC\x56\x57\x8B\xF9\xC7\x45")
    load_sky = address and ffi.cast("void(__fastcall*)(const char*)", address)
end
local map_sky
local function apply_sky()
    if not load_sky or not entity.get_local_player() then return end
    map_sky = map_sky or cvar.sv_skyname:get_string()
    local name = ui.get(skybox)
    load_sky(name == "Default" and map_sky or name)
    set_int("r_3dsky", ui.get(no_3d_sky) and 0 or 1)
end

-- Bloom / exposure live on the map's env_tonemap_controller, which the server keeps re-sending: set every update.
local tonemap_touched = false
client.set_event_callback("net_update_end", function()
    local on = ui.get(bloom_on)
    if not on and not tonemap_touched then return end
    for _, e in ipairs(entity.get_all("CEnvTonemapController")) do
        entity.set_prop(e, "m_bUseCustomBloomScale", on and 1 or 0)
        entity.set_prop(e, "m_bUseCustomAutoExposureMin", on and 1 or 0)
        entity.set_prop(e, "m_bUseCustomAutoExposureMax", on and 1 or 0)
        if on then
            entity.set_prop(e, "m_flCustomBloomScale", ui.get(bloom_scale) / 10)
            entity.set_prop(e, "m_flCustomAutoExposureMin", ui.get(exposure_min) / 10)
            entity.set_prop(e, "m_flCustomAutoExposureMax", ui.get(exposure_max) / 10)
        end
    end
    tonemap_touched = on
end)

local function apply_all() apply_world(); apply_fog(); apply_shadows(); apply_sky() end

for _, r in ipairs({ world_on, walls_color, props_color, sky_color, prop_alpha }) do ui.set_callback(r, function() show(); apply_world() end) end
for _, r in ipairs({ fog_on, fog_color, fog_start, fog_end, fog_density }) do ui.set_callback(r, function() show(); apply_fog() end) end
for _, r in ipairs({ sunset_on, sunset_x, sunset_y, no_shadows }) do ui.set_callback(r, function() show(); apply_shadows() end) end
for _, r in ipairs({ skybox, no_3d_sky }) do ui.set_callback(r, apply_sky) end
ui.set_callback(bloom_on, show)

client.set_event_callback("player_connect_full", function(e)
    if client.userid_to_entindex(e.userid) ~= entity.get_local_player() then return end
    map_sky = nil
    client.delay_call(0.5, apply_all) -- materials finish loading just after
end)

-- Unloading puts the map back (without touching the saved settings).
client.set_event_callback("shutdown", function()
    if sdk.world_color then
        for _, group in ipairs({ "World textures", "StaticProp textures", "SkyBox textures" }) do sdk.world_color(group, 1, 1, 1, 1) end
    end
    set_int("fog_override", 0)
    set_int("cl_csm_rot_override", 0)
    set_float("cl_csm_max_shadow_dist", -1)
    set_int("cl_csm_shadows", 1)
    set_int("r_3dsky", 1)
    if load_sky and map_sky then load_sky(map_sky) end
end)

show()
if entity.get_local_player() then apply_all() end
