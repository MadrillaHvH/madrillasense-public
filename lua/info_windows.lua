-- Info windows: keybind list (neverlose style: active binds with [holding] / [toggled]), spectator list and
-- watermark. Ported in behaviour from the community skeet build's hud::draw_info_windows. Drag the lists
-- while the menu is open; positions are kept in skeet's database.

local KEYBINDS = { -- name shown, reference path; the list shows each whose hotkey is active
    { "Ragebot", "RAGE", "Aimbot", "Enabled" },
    { "Force safe point", "RAGE", "Aimbot", "Force safe point" },
    { "Force body aim", "RAGE", "Aimbot", "Force body aim" },
    { "Quick stop", "RAGE", "Aimbot", "Quick stop" },
    { "Double tap", "RAGE", "Aimbot", "Double tap" },
    { "Damage override", "RAGE", "Aimbot", "Minimum damage override" },
    { "Quick peek", "RAGE", "Other", "Quick peek assist" },
    { "Duck peek", "RAGE", "Other", "Duck peek assist" },
    { "Delay shot", "RAGE", "Other", "Delay shot" },
    { "Slow motion", "AA", "Other", "Slow motion" },
    { "Hide shots", "AA", "Other", "On shot anti-aim" },
    { "Fake lag", "AA", "Fake lag", "Enabled" },
    { "Freestanding", "AA", "Anti-aimbot angles", "Freestanding" },
    { "Third person", "VISUALS", "Effects", "Force third person (alive)" },
    { "Ping spike", "MISC", "Miscellaneous", "Ping spike" },
    { "Free look", "MISC", "Miscellaneous", "Free look" },
    { "Last second defuse", "MISC", "Miscellaneous", "Last second defuse" },
    { "Blockbot", "MISC", "Movement", "Blockbot" },
    { "Jump at edge", "MISC", "Movement", "Jump at edge" },
    { "Z-Hop", "MISC", "Movement", "Z-Hop" },
    { "Legit aimbot", "LEGIT", "Aimbot", "Enabled" },
    { "Triggerbot", "LEGIT", "Triggerbot", "Enabled" },
}
local MODES = { [1] = "holding", [2] = "toggled", [3] = "off hold" }

local windows = ui.new_multiselect("VISUALS", "Other ESP", "Info windows", "Keybinds", "Spectators", "Watermark")
local accent = ui.new_color_picker("VISUALS", "Other ESP", "Info windows color", 150, 200, 60, 255)

-- resolve the references once: { name, checkbox or nil, hotkey }
local binds = {}
for _, b in ipairs(KEYBINDS) do
    local ok, r1, r2, r3 = pcall(ui.reference, b[2], b[3], b[4])
    if ok then
        local checkbox, hotkey
        for _, r in ipairs({ r1, r2, r3 }) do
            local t = ui.type(r)
            if t == "hotkey" then hotkey = r elseif t == "checkbox" and not checkbox then checkbox = r end
        end
        if hotkey then binds[#binds + 1] = { b[1], checkbox, hotkey } end
    end
end

local function shown(name)
    for _, v in ipairs(ui.get(windows)) do if v == name then return true end end
    return false
end

-- draggable positions, saved between sessions
local DB = "madrilla_info_windows"
local positions = database.read(DB) or { keybinds = { 10, 400 }, spectators = { 10, 560 } }
local dragging, drag_dx, drag_dy, was_down
client.set_event_callback("shutdown", function() database.write(DB, positions) end)

local W, ROW, HEADER = 170, 15, 20
local function window(key, title, rows)
    local pos = positions[key]
    local x, y = pos[1], pos[2]
    local h = HEADER + #rows * ROW + (#rows > 0 and 4 or 0)
    -- drag by the header while the menu is open
    if ui.is_menu_open() then
        local mx, my = ui.mouse_position()
        local down = client.key_state(0x01)
        if down and not was_down and not dragging and mx >= x and mx <= x + W and my >= y and my <= y + HEADER then
            dragging, drag_dx, drag_dy = key, mx - x, my - y
        end
        if dragging == key then
            if down then pos[1], pos[2] = mx - drag_dx, my - drag_dy; x, y = pos[1], pos[2] else dragging = nil end
        end
    end
    local r, g, b = ui.get(accent)
    renderer.rectangle(x, y, W, h, 17, 17, 17, 200)
    renderer.gradient(x, y, W, 2, r, g, b, 255, r, g, b, 60, true)
    renderer.text(x + W / 2, y + HEADER / 2 + 1, 255, 255, 255, 255, "cb", 0, title)
    for i, row in ipairs(rows) do
        local ry = y + HEADER + (i - 1) * ROW + 2
        renderer.text(x + 6, ry, 220, 220, 220, 255, "", W - 70, row[1])
        if row[2] then renderer.text(x + W - 6, ry, r, g, b, 255, "r", 0, "[" .. row[2] .. "]") end
    end
end

local function keybind_rows()
    local rows = {}
    for _, b in ipairs(binds) do
        local active, mode = ui.get(b[3])
        if active and mode ~= 0 and (b[2] == nil or ui.get(b[2])) then rows[#rows + 1] = { b[1], MODES[mode] } end
    end
    -- madrillasense's right-click binds (feature_binds.cpp), on a build that has skeetsdk.binds
    if skeetsdk and skeetsdk.binds then
        for name, mode in skeetsdk.binds():gmatch("([^|;]+)|(%d);") do rows[#rows + 1] = { name, MODES[tonumber(mode)] } end
    end
    return rows
end

local function spectator_rows()
    local me = entity.get_local_player()
    if me == nil then return {} end
    local target = entity.is_alive(me) and me or entity.get_prop(me, "m_hObserverTarget")
    local rows = {}
    for _, p in ipairs(entity.get_all("CCSPlayer")) do
        if p ~= me and not entity.is_alive(p) and entity.get_prop(p, "m_hObserverTarget") == target then
            rows[#rows + 1] = { entity.get_player_name(p) }
        end
    end
    return rows
end

local function watermark()
    local r, g, b = ui.get(accent)
    local me = entity.get_local_player()
    local h, m = client.system_time()
    local text = string.format("madrillasense | %s | %dms | %02d:%02d",
        me and entity.get_player_name(me) or "menu", math.floor(client.latency() * 1000), h, m)
    local tw = renderer.measure_text("", text) + 12
    local sw = client.screen_size()
    local x, y = sw - tw - 10, 10
    renderer.rectangle(x, y, tw, 20, 17, 17, 17, 200)
    renderer.gradient(x, y, tw, 2, r, g, b, 255, r, g, b, 60, true)
    renderer.text(x + 6, y + 4, 255, 255, 255, 255, "", 0, text)
end

client.set_event_callback("paint_ui", function()
    local menu = ui.is_menu_open()
    if shown("Keybinds") then
        local rows = keybind_rows()
        if #rows > 0 or menu then window("keybinds", "keybinds", rows) end
    end
    if shown("Spectators") then
        local rows = spectator_rows()
        if #rows > 0 or menu then window("spectators", "spectators", rows) end
    end
    if shown("Watermark") then watermark() end
    was_down = client.key_state(0x01)
end)
