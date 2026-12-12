-- Player ESP styles from the community skeet build: box type / fill / outline / corner length, health bar style /
-- position / number. skeet still draws the ESP: madrillasense (skeet/esp_styles.cpp) swaps its box and health bar
-- drawing for these styles, so dormant fade and grayscale stay skeet's. lua/player_preview.lua reads these same
-- items to draw the menu preview.
local sdk = skeetsdk
if not (sdk and sdk.esp_style) then return error("esp_styles.lua needs madrillasense's skeetsdk.esp_style") end

local TAB, BOX = "VISUALS", "Player ESP"
local box_type = ui.new_combobox(TAB, BOX, "Box type", "Default", "Corner")
local corner_length = ui.new_slider(TAB, BOX, "Corner length", 10, 50, 25, true, "%")
local outline = ui.new_checkbox(TAB, BOX, "Box outline")
local fill = ui.new_checkbox(TAB, BOX, "Fill box") -- in the box colour
local fill_opacity = ui.new_slider(TAB, BOX, "Fill opacity", 5, 80, 25, true, "%")
local fill_gradient = ui.new_checkbox(TAB, BOX, "Fill gradient")
local fill_color = ui.new_color_picker(TAB, BOX, "Fill gradient top", 255, 255, 255, 255)
local fill_color2 = ui.new_color_picker(TAB, BOX, "Fill gradient bottom", 40, 40, 40, 255)
local health_style = ui.new_combobox(TAB, BOX, "Health bar style", "Solid", "Health gradient")
local health_color = ui.new_color_picker(TAB, BOX, "Health gradient full", 120, 225, 80, 255)
local health_color2 = ui.new_color_picker(TAB, BOX, "Health gradient empty", 232, 32, 40, 255)
local health_position = ui.new_combobox(TAB, BOX, "Health bar position", "Left", "Bottom", "Right")
local health_number = ui.new_combobox(TAB, BOX, "Health number", "Threshold", "Always", "Never")
local ammo_style = ui.new_combobox(TAB, BOX, "Ammo bar style", "Solid", "Gradient")
local ammo_color = ui.new_color_picker(TAB, BOX, "Ammo gradient left", 80, 140, 200, 230)
local ammo_color2 = ui.new_color_picker(TAB, BOX, "Ammo gradient right", 100, 200, 255, 230)
local ammo_count = ui.new_combobox(TAB, BOX, "Ammo count", "Low (<25%)", "Always", "Never")
local name_uppercase = ui.new_checkbox(TAB, BOX, "Name uppercase")
local weapon_case = ui.new_combobox(TAB, BOX, "Weapon text case", "Uppercase", "Normal", "Lowercase")
local distance_unit = ui.new_combobox(TAB, BOX, "Distance unit", "Feet (FT)", "Meters (M)")
local arrow_style = ui.new_combobox(TAB, BOX, "Out of FOV arrow style", "Filled", "Outline")
local skeleton_outline = ui.new_checkbox(TAB, BOX, "Skeleton outline")
local head_circle = ui.new_checkbox(TAB, BOX, "Skeleton head circle")
local avatar = ui.new_checkbox(TAB, BOX, "Steam avatar")
local avatar_position = ui.new_combobox(TAB, BOX, "Avatar position", "Left", "Above", "Right")
local avatar_size = ui.new_slider(TAB, BOX, "Avatar size", 10, 24, 14, true, "px")
local lethal = ui.new_checkbox(TAB, BOX, "Lethal flag")
ui.set(outline, true)
local flags_ref = ui.reference(TAB, BOX, "Flags")

local skeleton_ref, skeleton_color = ui.reference(TAB, BOX, "Skeleton")
local teammates_ref = ui.reference(TAB, BOX, "Teammates")
local name_ref, name_color = ui.reference(TAB, BOX, "Name")

-- each option right under the built-in one it styles (skeetsdk.ui_move), shown while that one is on
local PARENTS = {
    { ui.reference(TAB, BOX, "Bounding box"), { box_type, corner_length, outline, fill, fill_opacity, fill_gradient, fill_color, fill_color2 } },
    { ui.reference(TAB, BOX, "Health bar"), { health_style, health_color, health_color2, health_position, health_number } },
    { name_ref, { name_uppercase, avatar, avatar_position, avatar_size } },
    { ui.reference(TAB, BOX, "Weapon text"), { weapon_case } },
    { ui.reference(TAB, BOX, "Ammo"), { ammo_style, ammo_color, ammo_color2, ammo_count } },
    { ui.reference(TAB, BOX, "Distance"), { distance_unit } },
    { skeleton_ref, { skeleton_outline, head_circle } },
    { ui.reference(TAB, BOX, "Out of FOV arrow"), { arrow_style } },
    { flags_ref, { lethal } },
}
local parent_of = {}
for _, group in ipairs(PARENTS) do
    for i, item in ipairs(group[2]) do
        parent_of[item] = group[1]
        if sdk.ui_move then sdk.ui_move(item, i == 1 and group[1] or group[2][i - 1], i == 1 and 1 or nil) end
    end
end

-- Steam avatars (skeetsdk.steam_avatar), one texture per account; asked again every 0.6 s, 12 times at most
local avatars = {}
local function avatar_texture(account)
    local entry = avatars[account]
    if entry == nil then entry = { tries = 0, next = 0 } avatars[account] = entry end
    if entry.texture or entry.tries >= 12 or globals.realtime() < entry.next then return entry.texture end
    entry.tries, entry.next = entry.tries + 1, globals.realtime() + 0.6
    local rgba, w, h = sdk.steam_avatar and sdk.steam_avatar(account)
    if rgba and w then entry.texture = renderer.load_rgba(rgba, w, h) end
    return entry.texture
end

local function draw_avatars()
    if not (ui.get(avatar) and ui.get(name_ref)) then return end
    local s = ui.get(avatar_size)
    local position = ui.get(avatar_position)
    local _, _, _, ca = ui.get(name_color)
    for _, player in ipairs(entity.get_players(not (teammates_ref and ui.get(teammates_ref)))) do
        local account = entity.get_steam64(player)
        local x1, y1, x2, _, alpha = entity.get_bounding_box(player)
        local texture = account and account > 0 and x1 and alpha and alpha > 0 and avatar_texture(account)
        if texture then
            -- skeet's name is centred above the box at y1 - (font height + 2) / 2
            local name = entity.get_player_name(player)
            if ui.get(name_uppercase) then name = name:upper() end
            local tw, th = renderer.measure_text("", name)
            local cx, ty = math.floor((x1 + x2) / 2), math.floor(y1 - (th + 2) / 2)
            local ax, ay
            if position == "Above" then ax, ay = cx - math.floor(s / 2), y1 - (th + s) - 4
            elseif position == "Right" then ax, ay = cx + math.floor(tw / 2) + 3, ty - math.floor(s / 2)
            else ax, ay = cx - math.floor(tw / 2) - 3 - s, ty - math.floor(s / 2) end
            local a = math.floor(ca * alpha)
            renderer.rectangle(ax - 1, ay - 1, s + 2, s + 2, 0, 0, 0, math.floor(a * 180 / 255))
            renderer.texture(texture, ax, ay, s, s, 255, 255, 255, a, "f")
        end
    end
end

-- Lethal flag: one body shot from the local weapon kills. item definition index -> { base damage, armor ratio }
-- ponytail: no range falloff, no shotguns/knife; good enough for "one tap away"
local WEAPONS = {
    [1] = { 63, 1.864 }, [2] = { 38, 1.15 }, [3] = { 32, 1.823 }, [4] = { 30, 0.94 }, [7] = { 36, 1.55 },
    [8] = { 28, 1.8 }, [9] = { 115, 1.95 }, [10] = { 30, 1.4 }, [11] = { 80, 1.65 }, [13] = { 30, 1.55 },
    [14] = { 32, 1.6 }, [16] = { 33, 1.4 }, [17] = { 29, 1.15 }, [19] = { 26, 1.38 }, [23] = { 27, 1.25 },
    [24] = { 35, 1.3 }, [26] = { 27, 1.15 }, [28] = { 35, 1.42 }, [30] = { 33, 1.812 }, [31] = { 500, 2 },
    [32] = { 35, 1.01 }, [33] = { 29, 1.25 }, [34] = { 26, 1.2 }, [36] = { 38, 1.64 }, [38] = { 80, 1.65 },
    [39] = { 30, 2.0 }, [40] = { 88, 1.7 }, [60] = { 38, 1.4 }, [61] = { 35, 1.01 }, [63] = { 31, 1.552 },
    [64] = { 86, 1.864 },
}
-- drawn in skeet's own flags column, like lua/resolver_flags.lua
client.register_esp_flag("LETHAL", 255, 60, 60, function(player)
    if not (ui.get(lethal) and entity.is_enemy(player)) then return false end
    local me = entity.get_local_player()
    local weapon = me and entity.get_player_weapon(me)
    local stats = weapon and WEAPONS[bit.band(entity.get_prop(weapon, "m_iItemDefinitionIndex") or 0, 0xFFFF)]
    if not stats then return false end
    local armor = entity.get_prop(player, "m_ArmorValue") or 0
    local damage = stats[1] * (armor > 0 and math.min(stats[2] * 0.5, 1) or 1)
    return (entity.get_prop(player, "m_iHealth") or 100) <= damage
end)

local function index(ref, names)
    local value = ui.get(ref)
    for i, name in ipairs(names) do if name == value then return i - 1 end end
    return 0
end

local function visible(item, on) ui.set_visible(item, on and (parent_of[item] == nil or ui.get(parent_of[item]))) end
local function show()
    local f = ui.get(fill)
    for item, parent in pairs(parent_of) do ui.set_visible(item, ui.get(parent)) end
    visible(fill_opacity, f)
    visible(fill_gradient, f)
    visible(fill_color, f and ui.get(fill_gradient))
    visible(fill_color2, f and ui.get(fill_gradient))
    visible(corner_length, ui.get(box_type) == "Corner")
    local gradient = ui.get(health_style) == "Health gradient"
    visible(health_color, gradient)
    visible(health_color2, gradient)
    local ammo_gradient = ui.get(ammo_style) == "Gradient"
    visible(ammo_color, ammo_gradient)
    visible(ammo_color2, ammo_gradient)
    visible(avatar_position, ui.get(avatar))
    visible(avatar_size, ui.get(avatar))
end
for _, ref in ipairs({ box_type, fill, fill_gradient, health_style, ammo_style, avatar }) do ui.set_callback(ref, show) end
for _, group in ipairs(PARENTS) do ui.set_callback(group[1], show) end
show()

-- The slots skeet/esp_styles.cpp reads (keep in sync with its Slot enum), sent every frame: cheap, and a config load
-- never leaves them stale.
client.set_event_callback("paint", function()
    local values = {
        index(box_type, { "Default", "Corner" }), ui.get(fill) and 1 or 0, ui.get(fill_gradient) and 1 or 0,
    }
    local function add(...) for _, v in ipairs({ ... }) do values[#values + 1] = v end end
    add(ui.get(fill_color))
    add(ui.get(fill_color2))
    add(ui.get(fill_opacity), ui.get(outline) and 1 or 0, ui.get(corner_length))
    add(index(health_style, { "Solid", "Health gradient" }), index(health_position, { "Left", "Bottom", "Right" }),
        index(health_number, { "Threshold", "Always", "Never" }))
    add(ui.get(health_color))
    add(ui.get(health_color2))
    add(index(ammo_style, { "Solid", "Gradient" }), index(ammo_count, { "Low (<25%)", "Always", "Never" }))
    add(ui.get(ammo_color))
    add(ui.get(ammo_color2))
    add(ui.get(name_uppercase) and 1 or 0, index(weapon_case, { "Uppercase", "Normal", "Lowercase" }),
        index(distance_unit, { "Feet (FT)", "Meters (M)" }), index(arrow_style, { "Filled", "Outline" }),
        ui.get(skeleton_outline) and 1 or 0)
    for i, v in ipairs(values) do sdk.esp_style(i, v) end
    draw_avatars()

    -- head circle (the community build's skeleton option): around the head hitbox, radius from the box height
    if ui.get(head_circle) and skeleton_ref and ui.get(skeleton_ref) then
        local r, g, b, a = ui.get(skeleton_color)
        for _, player in ipairs(entity.get_players(not (teammates_ref and ui.get(teammates_ref)))) do
            local x1, y1, x2, y2, alpha = entity.get_bounding_box(player)
            local hx, hy, hz = entity.hitbox_position(player, 0)
            local sx, sy
            if hx then sx, sy = renderer.world_to_screen(hx, hy, hz) end
            if x1 and alpha and alpha > 0 and sx and not entity.is_dormant(player) then
                local radius = math.min(math.max(math.max(y2 - y1, 12) * 0.085, 3), 18)
                local ca = math.floor(a * alpha)
                if ui.get(skeleton_outline) then
                    renderer.circle_outline(sx + 1, sy + 1, 0, 0, 0, math.floor(160 * alpha), radius + 1, 0, 1, 2)
                end
                renderer.circle_outline(sx, sy, r, g, b, ca, radius, 0, 1, 1)
            end
        end
    end
end)
client.set_event_callback("shutdown", function() sdk.esp_style(0, 0) end) -- 0: back to skeet's own drawing
