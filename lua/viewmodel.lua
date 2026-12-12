-- Viewmodel override: FOV and X/Y/Z offset past the game's cvar limits (set_raw_float skips the min/max clamp).
-- Settings save with the skeet config. Copy into the CS:GO folder and load it from the LUA tab.

local fov, ox, oy, oz = cvar.viewmodel_fov, cvar.viewmodel_offset_x, cvar.viewmodel_offset_y, cvar.viewmodel_offset_z
local original = { fov:get_float(), ox:get_float(), oy:get_float(), oz:get_float() }

local enabled = ui.new_checkbox("VISUALS", "Effects", "Override viewmodel")
local s_fov = ui.new_slider("VISUALS", "Effects", "Viewmodel FOV", 40, 130, math.floor(original[1] + 0.5), true, "°")
-- offsets in tenths of a unit
local function offset(name, v) return ui.new_slider("VISUALS", "Effects", name, -150, 150, math.floor(v * 10 + 0.5), true, "", 0.1) end
local s_x, s_y, s_z = offset("Viewmodel X", original[2]), offset("Viewmodel Y", original[3]), offset("Viewmodel Z", original[4])

local function restore()
    fov:set_raw_float(original[1]); ox:set_raw_float(original[2]); oy:set_raw_float(original[3]); oz:set_raw_float(original[4])
end

local function show()
    local on = ui.get(enabled)
    for _, s in ipairs({ s_fov, s_x, s_y, s_z }) do ui.set_visible(s, on) end
    if not on then restore() end
end
ui.set_callback(enabled, show)
show()

-- every frame: the game or a config exec can rewrite the cvars at any time
client.set_event_callback("paint", function()
    if not ui.get(enabled) then return end
    fov:set_raw_float(ui.get(s_fov))
    ox:set_raw_float(ui.get(s_x) / 10); oy:set_raw_float(ui.get(s_y) / 10); oz:set_raw_float(ui.get(s_z) / 10)
end)

client.set_event_callback("shutdown", restore)
