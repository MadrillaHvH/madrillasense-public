-- Player preview: a T agent beside the menu with your enemy chams (VISUALS > Colored models), drawn by
-- madrillasense (skeet/player_preview.cpp) into a texture this script shows. Drag it to turn the model.
-- Styled like skeet's window and scaled with the menu (its height, and the DPI scale setting).
-- Needs a madrillasense build with skeetsdk.player_preview.

local sdk = skeetsdk
if not (sdk and sdk.player_preview) then return error("player_preview.lua needs madrillasense's skeetsdk.player_preview") end

local WIDTH = 0.40      -- panel width, as a share of the menu's height
local GAP = 6           -- distance from the menu's right edge (scaled)
local DRAG_SPEED = 0.5  -- degrees per pixel
local PANIC_KEY = 0x23  -- End: turns the preview off without the menu (in case it breaks skeet's drawing)
local DEBUG = false     -- status lines at the bottom of the model

local enabled = ui.new_checkbox("VISUALS", "Colored models", "Player preview")
local dpi_ref = select(2, pcall(ui.reference, "MISC", "Settings", "DPI scale"))

-- skeet's window frame, outside in (sampled from the menu): dark, light, 3 mid, light, then the background
local FRAME = { 12, 60, 40, 40, 40, 60 }
local BACKGROUND = 12
-- the gradient bar under the top frame
local BAR = { { 59, 175, 222 }, { 202, 70, 205 }, { 201, 227, 58 } }

-- The camera of skeet/player_preview.cpp (keep in sync): the player stands at the origin, 72 units tall,
-- the camera 65 units in front at height 37 with this vertical fov. Used to put the ESP box on the model.
local CAMERA_DISTANCE, CAMERA_Z, VERTICAL_FOV = 65, 37, 80
-- The engine draws the model ~12% bigger than that camera predicts (measured on a screenshot: 72 units came out
-- 635 px where the math gave 567). Calibration knob: raise it if the ESP sits inside the model, lower if outside.
local PROJECTION_SCALE = 1.12
-- 75, not the 72 unit hull: the agent's head reaches ~2.6 units above it (measured), and the name went on the head
local PLAYER_HEIGHT, PLAYER_HALF_WIDTH = 75, 16

-- skeet's Player ESP settings (VISUALS > Player ESP); each reference is checkbox [, color picker]
local function esp_ref(name)
    local ok, checkbox, color = pcall(ui.reference, "VISUALS", "Player ESP", name)
    return ok and { checkbox = checkbox, color = color } or nil
end
local esp = {
    box = esp_ref("Bounding box"), health = esp_ref("Health bar"), name = esp_ref("Name"), flags = esp_ref("Flags"),
    weapon_text = esp_ref("Weapon text"), ammo = esp_ref("Ammo"), distance = esp_ref("Distance"),
    weapon_icon = esp_ref("Weapon icon"), money = esp_ref("Money"), line_of_sight = esp_ref("Line of sight"),
    skeleton = esp_ref("Skeleton"),
    glow = esp_ref("Glow"),
}

-- The community build's preview skeleton (EspPreview::draw): a fixed stick figure, in its units: x across
-- (+ = right as seen from the front), y down from the top of the head, 220 = the feet. Drawn turned with yaw.
local SKELETON_HEAD = { 0, 8, 7 } -- centre x, y, radius
local SKELETON = {
    { 0, 16, 0, 40 }, { 0, 40, 0, 115 }, { -24, 43, 24, 43 },
    { -24, 43, -32, 76 }, { -32, 76, -32, 108 }, { 24, 43, 32, 76 }, { 32, 76, 32, 108 },
    { 0, 115, -9, 168 }, { -9, 168, -9, 220 }, { 0, 115, 9, 168 }, { 9, 168, 9, 220 },
}
-- lua/esp_styles.lua's items (nil without that script: skeet's default look)
local function style_ref(name)
    local ok, a, b = pcall(ui.reference, "VISUALS", "Player ESP", name)
    return ok and a or nil, ok and b or nil
end
local style = {}
local function load_styles()
    style.box_type = style_ref("Box type")
    style.fill = style_ref("Fill box")
    style.fill_gradient = style_ref("Fill gradient")
    style.fill_color = style_ref("Fill gradient top")
    style.fill_color2 = style_ref("Fill gradient bottom")
    style.health_color = style_ref("Health gradient full")
    style.health_color2 = style_ref("Health gradient empty")
    style.fill_opacity = style_ref("Fill opacity")
    style.outline = style_ref("Box outline")
    style.corner_length = style_ref("Corner length")
    style.health_style = style_ref("Health bar style")
    style.health_position = style_ref("Health bar position")
    style.health_number = style_ref("Health number")
    style.name_uppercase = style_ref("Name uppercase")
    style.avatar = style_ref("Steam avatar")
    style.avatar_position = style_ref("Avatar position")
    style.avatar_size = style_ref("Avatar size")
    style.ammo_style = style_ref("Ammo bar style")
    style.ammo_color = style_ref("Ammo gradient left")
    style.ammo_color2 = style_ref("Ammo gradient right")
    style.ammo_count = style_ref("Ammo count")
    style.weapon_case = style_ref("Weapon text case")
    style.distance_unit = style_ref("Distance unit")
    style.skeleton_outline = style_ref("Skeleton outline")
    style.head_circle = style_ref("Skeleton head circle")
end
local PREVIEW_CLIP = 22 -- dual berettas, of 30
local function sget(ref, default)
    if ref == nil then return default end
    return ui.get(ref)
end
local function weapon_label()
    local case = sget(style.weapon_case, "Uppercase")
    return case == "Normal" and "Dual Berettas" or case == "Lowercase" and "dual berettas" or "DUAL BERETTAS"
end
-- skeet's health colour (red-pink at <= 25 hp, green at >= 75), as skeet/esp_styles.cpp
local function health_color(hp)
    local t = (math.min(math.max(hp, 25), 75) - 25) / 50
    return math.floor(255 - 135 * t), math.floor(50 + 175 * t), 80
end
-- your own Steam avatar for the preview's name (skeetsdk.steam_avatar), asked once a second until Steam has it
local avatar_texture, avatar_next = nil, 0
local function preview_avatar()
    if avatar_texture or not (sdk.steam_avatar and globals.realtime() >= avatar_next) then return avatar_texture end
    avatar_next = globals.realtime() + 1
    local me = entity.get_local_player()
    local account = me and entity.get_steam64(me)
    local rgba, w, h
    if account and account > 0 then rgba, w, h = sdk.steam_avatar(account) end
    if rgba and w then avatar_texture = renderer.load_rgba(rgba, w, h) end
    return avatar_texture
end
local PREVIEW_HEALTH = 64 -- below the default threshold, so the number shows like in game
local MONEY_COLOR = { 150, 200, 60 }
local ZOOM_COLOR = { 60, 180, 225 } -- the build's ZOOM flag (ABGR d2e1b43c)
local function on(ref) return ref ~= nil and ui.get(ref.checkbox) end
local function color(ref, a)
    local r, g, b, ca = 255, 255, 255, 255
    if ref and ref.color then r, g, b, ca = ui.get(ref.color) end
    return r, g, b, math.floor(ca * a / 255)
end

-- The model's weapon icon (dual berettas), the game's own panorama SVG read through its filesystem, as
-- skeet's ESP shows it. nil when it can't be read (then the icon is skipped).
local ICON_HEIGHT = 12
local weapon_icon, weapon_icon_w = nil, 0
do
    local ok = pcall(function()
        local ffi = require "ffi"
        local fs = ffi.cast("void***", client.create_interface("filesystem_stdio.dll", "VBaseFileSystem011"))
        local vt = fs[0] -- IBaseFileSystem: 0 Read, 2 Open, 3 Close, 7 Size
        local open = ffi.cast("void*(__thiscall*)(void*, const char*, const char*, const char*)", vt[2])
        local handle = open(fs, "materials/panorama/images/icons/equipment/elite.svg", "rb", "GAME")
        if handle == nil then return end
        local size = ffi.cast("unsigned int(__thiscall*)(void*, void*)", vt[7])(fs, handle)
        local buffer = ffi.new("char[?]", size)
        ffi.cast("int(__thiscall*)(void*, void*, int, void*)", vt[0])(fs, buffer, size, handle)
        ffi.cast("void(__thiscall*)(void*, void*)", vt[3])(fs, handle)
        local svg = ffi.string(buffer, size)
        local vw, vh = svg:match('viewBox="[%d%.%-]+ [%d%.%-]+ ([%d%.]+) ([%d%.]+)"')
        weapon_icon_w = math.floor(ICON_HEIGHT * ((tonumber(vw) or 2) / (tonumber(vh) or 1)) + 0.5)
        weapon_icon = renderer.load_svg(svg, weapon_icon_w, ICON_HEIGHT)
    end)
    if not ok then weapon_icon = nil end
end

-- The ESP drawn for an enemy, on the preview model: box from the projected collision bounds.
local options -- the cogwheel's choices, filled in below (draw_esp reads them)
local function draw_esp(ix, iy, iw, ih, a, yaw)
    local focal = PROJECTION_SCALE * (ih / 2) / math.tan(math.rad(VERTICAL_FOV / 2))
    local pixels_per_unit = focal / CAMERA_DISTANCE
    local cx, cy = ix + iw / 2, iy + ih / 2
    -- A world point (player at the origin, camera at -CAMERA_DISTANCE on x looking +x, +y is screen left)
    local function project(px, py, pz)
        local depth = px + CAMERA_DISTANCE
        return cx - py * focal / depth, cy - (pz - CAMERA_Z) * focal / depth
    end
    local top = math.floor(cy - (PLAYER_HEIGHT - CAMERA_Z) * pixels_per_unit)
    local bottom = math.floor(cy + CAMERA_Z * pixels_per_unit)
    local half = math.floor(PLAYER_HALF_WIDTH * pixels_per_unit)
    local x, y, w, h = math.floor(cx) - half, top, half * 2, bottom - top
    local outline = math.floor(a * 0.6)

    if style.box_type == nil then load_styles() end -- esp_styles.lua may load after this script
    if on(esp.box) then -- as skeet/esp_styles.cpp DrawBox
        local r, g, b, ba = color(esp.box, a)
        local outlined = sget(style.outline, true)
        if sget(style.fill, false) then
            local opacity = sget(style.fill_opacity, 25) / 100
            if sget(style.fill_gradient, false) then
                local r1, g1, b1, a1 = ui.get(style.fill_color)
                local r2, g2, b2, a2 = ui.get(style.fill_color2)
                renderer.gradient(x + 1, y + 1, w - 2, h - 2, r1, g1, b1, math.floor(a1 * opacity * a / 255),
                    r2, g2, b2, math.floor(a2 * opacity * a / 255), false)
            else
                renderer.rectangle(x + 1, y + 1, w - 2, h - 2, r, g, b, math.floor(ba * opacity))
            end
        end
        local function frame_rect(fx, fy, fw, fh, cr, cg, cb, ca)
            renderer.rectangle(fx, fy, fw, 1, cr, cg, cb, ca)
            renderer.rectangle(fx, fy + fh - 1, fw, 1, cr, cg, cb, ca)
            renderer.rectangle(fx, fy + 1, 1, fh - 2, cr, cg, cb, ca)
            renderer.rectangle(fx + fw - 1, fy + 1, 1, fh - 2, cr, cg, cb, ca)
        end
        if sget(style.box_type, "Default") == "Corner" then
            local share = sget(style.corner_length, 25)
            local lw, lh = math.floor(share * w / 100), math.floor(share * h / 100)
            if lw < 4 then lw = 3 end
            if lh < 4 then lh = 3 end
            local rx, by = x + w - 1, y + h - 1
            local function corners(grow, cr, cg, cb, ca)
                local t = 1 + 2 * grow
                renderer.rectangle(x - grow, y - grow, lw + 2 * grow, t, cr, cg, cb, ca)
                renderer.rectangle(x - grow, y - grow, t, lh + 2 * grow, cr, cg, cb, ca)
                renderer.rectangle(rx - lw + 1 - grow, y - grow, lw + 2 * grow, t, cr, cg, cb, ca)
                renderer.rectangle(rx - grow, y - grow, t, lh + 2 * grow, cr, cg, cb, ca)
                renderer.rectangle(x - grow, by - grow, lw + 2 * grow, t, cr, cg, cb, ca)
                renderer.rectangle(x - grow, by - lh + 1 - grow, t, lh + 2 * grow, cr, cg, cb, ca)
                renderer.rectangle(rx - lw + 1 - grow, by - grow, lw + 2 * grow, t, cr, cg, cb, ca)
                renderer.rectangle(rx - grow, by - lh + 1 - grow, t, lh + 2 * grow, cr, cg, cb, ca)
            end
            if outlined then corners(1, 0, 0, 0, outline) end
            corners(0, r, g, b, ba)
        else
            if outlined then
                frame_rect(x - 1, y - 1, w + 2, h + 2, 0, 0, 0, outline)
                frame_rect(x + 1, y + 1, w - 2, h - 2, 0, 0, 0, outline)
            end
            frame_rect(x, y, w, h, r, g, b, ba)
        end
    end
    local health_position = sget(style.health_position, "Left")
    local below_extra, right_extra = 0, 0
    if on(esp.health) then -- as skeet/esp_styles.cpp DrawHealth, at PREVIEW_HEALTH
        local hp, back = PREVIEW_HEALTH, math.floor(a * 160 / 255)
        local gradient = sget(style.health_style, "Solid") == "Health gradient"
        local tr, tg, tb = health_color(hp)
        local er, eg, eb, ea = 232, 32, 40, 255
        if gradient then -- from the empty colour up to the colour of this hp, as esp_styles.cpp
            local fr, fg, fb, fa = ui.get(style.health_color)
            er, eg, eb, ea = ui.get(style.health_color2)
            local t = hp / 100
            tr, tg, tb = math.floor(er + (fr - er) * t), math.floor(eg + (fg - eg) * t), math.floor(eb + (fb - eb) * t)
        end
        local tx, ty
        if health_position == "Bottom" then
            local by, fill = y + h, math.floor(w * hp / 100)
            renderer.rectangle(x - 1, by + 2, w + 2, 4, 0, 0, 0, back)
            if gradient then
                renderer.gradient(x, by + 3, fill, 2, er, eg, eb, math.floor(ea * a / 255), tr, tg, tb, a, true)
            else
                renderer.rectangle(x, by + 3, fill, 2, tr, tg, tb, a)
            end
            tx, ty, below_extra = x + fill, by + 5, 5
        else
            local bx, fill = health_position == "Right" and x + w + 2 or x - 6, math.floor(h * hp / 100)
            renderer.rectangle(bx, y - 1, 4, h + 2, 0, 0, 0, back)
            if gradient then
                renderer.gradient(bx + 1, y + h - fill, 2, fill, tr, tg, tb, a, er, eg, eb, math.floor(ea * a / 255), false)
            else
                renderer.rectangle(bx + 1, y + h - fill, 2, fill, tr, tg, tb, a)
            end
            tx, ty = health_position == "Right" and bx + 5 or bx - 1, y + h - fill + 1
            if health_position == "Right" then right_extra = 6 end
        end
        local mode = sget(style.health_number, "Threshold")
        if mode == "Always" or (mode == "Threshold" and hp <= 92) then
            renderer.text(tx, ty, 255, 255, 255, math.floor(a * 240 / 255), "c-", 0, tostring(hp))
        end
    end
    if on(esp.name) then -- with esp_styles.lua's uppercase and Steam avatar (yours), as in game
        local r, g, b, na = color(esp.name, a)
        local name = sget(style.name_uppercase, false) and "PLAYER" or "Player"
        local ny = y - 8
        renderer.text(math.floor(cx), ny, r, g, b, na, "c", 0, name)
        local texture = sget(style.avatar, false) and preview_avatar()
        if texture then
            local s, tw = sget(style.avatar_size, 14), renderer.measure_text("", name)
            local position = sget(style.avatar_position, "Left")
            local ax, ay
            if position == "Above" then ax, ay = math.floor(cx - s / 2), ny - 6 - s - 2
            elseif position == "Right" then ax, ay = math.floor(cx + tw / 2) + 3, ny - math.floor(s / 2)
            else ax, ay = math.floor(cx - tw / 2) - 3 - s, ny - math.floor(s / 2) end
            renderer.rectangle(ax - 1, ay - 1, s + 2, s + 2, 0, 0, 0, math.floor(na * 180 / 255))
            renderer.texture(texture, ax, ay, s, s, 255, 255, 255, na, "f")
        end
    end
    local below = y + h + 3 + below_extra
    if on(esp.ammo) then -- as skeet/esp_styles.cpp DrawAmmo, at PREVIEW_CLIP of 30
        local r, g, b, aa = color(esp.ammo, a)
        local fw = math.floor(w * PREVIEW_CLIP / 30)
        renderer.rectangle(x - 1, below - 1, w + 2, 4, 0, 0, 0, math.floor(aa * 160 / 255))
        if sget(style.ammo_style, "Solid") == "Gradient" then
            local r1, g1, b1, a1 = ui.get(style.ammo_color)
            local r2, g2, b2, a2 = ui.get(style.ammo_color2)
            renderer.gradient(x, below, fw, 2, r1, g1, b1, math.floor(a1 * aa / 255), r2, g2, b2, math.floor(a2 * aa / 255), true)
        else
            renderer.rectangle(x, below, fw, 2, r, g, b, aa)
        end
        local count = sget(style.ammo_count, "Low (<25%)")
        if count == "Always" or (count == "Low (<25%)" and PREVIEW_CLIP / 30 < 0.25) then
            renderer.text(x + fw, below + 2, 255, 255, 255, math.floor(aa * 200 / 255), "c-", 0, tostring(PREVIEW_CLIP))
        end
        below = below + 5
    end
    if on(esp.weapon_text) then
        local r, g, b, wa = color(esp.weapon_text, a)
        renderer.text(math.floor(cx), below + 4, r, g, b, wa, "c-", 0, weapon_label())
        below = below + 10
    end
    if on(esp.distance) then
        renderer.text(math.floor(cx), below + 4, 255, 255, 255, a, "c-", 0,
            sget(style.distance_unit, "Feet (FT)") == "Meters (M)" and "2 M" or "5 FT")
    end
    if on(esp.weapon_icon) and weapon_icon then
        local r, g, b, ia = color(esp.weapon_icon, a)
        renderer.texture(weapon_icon, math.floor(cx - weapon_icon_w / 2), below + 2, weapon_icon_w, ICON_HEIGHT, r, g, b, ia, "f")
        below = below + ICON_HEIGHT + 3
    end
    -- flags right of the box from its top, as the build lays them out: money first, then the flag list
    -- kept inside the model area: the box is about as wide as the area, so the flags would hang outside it
    local flag_w = renderer.measure_text("-", "$16000")
    local flag_x, flag_y = math.min(x + w + 2 + right_extra, ix + iw - flag_w - 3), y - 1
    if on(esp.money) and options.flags then
        renderer.text(flag_x, flag_y, MONEY_COLOR[1], MONEY_COLOR[2], MONEY_COLOR[3], a, "-", 0, "$16000")
        flag_y = flag_y + 9
    end
    if on(esp.flags) and options.flags then
        renderer.text(flag_x, flag_y, 255, 255, 255, math.floor(a * 200 / 255), "-", 0, "HK")
        flag_y = flag_y + 9
        renderer.text(flag_x, flag_y, ZOOM_COLOR[1], ZOOM_COLOR[2], ZOOM_COLOR[3], math.floor(a * 210 / 255), "-", 0, "ZOOM")
    end

    -- The model turns with yaw (player_preview.cpp draws it with YawMatrix(-180 + yaw)): its forward is
    -- -cos/-sin of yaw, so the skeleton and line of sight follow the drag.
    local fx, fy = -math.cos(math.rad(yaw)), -math.sin(math.rad(yaw))
    if on(esp.skeleton) and options.skeleton then
        -- the figure's x runs along the model's right (fy, -fx), its y down from the head top (220 = feet)
        local unit = PLAYER_HEIGHT / 220
        local function joint(jx, jy)
            local side = jx * unit
            return project(side * -fy, side * fx, PLAYER_HEIGHT - jy * unit)
        end
        local r, g, b, sa = color(esp.skeleton, a)
        local outlined_bones = sget(style.skeleton_outline, true)
        for pass = outlined_bones and 1 or 2, 2 do -- black outline under, then the colour
            local o = pass == 1 and 1 or 0
            local lr, lg, lb, la = 0, 0, 0, math.floor(sa * 160 / 255)
            if pass == 2 then lr, lg, lb, la = r, g, b, sa end
            for _, bone in ipairs(SKELETON) do
                local x1, y1 = joint(bone[1], bone[2])
                local x2, y2 = joint(bone[3], bone[4])
                renderer.line(x1 + o, y1 + o, x2 + o, y2 + o, lr, lg, lb, la)
            end
            if sget(style.head_circle, true) then
                local hx, hy = joint(SKELETON_HEAD[1], SKELETON_HEAD[2])
                local _, radius = joint(0, SKELETON_HEAD[2] + SKELETON_HEAD[3])
                renderer.circle_outline(hx + o, hy + o, lr, lg, lb, la, math.max(2, math.floor(radius - hy)), 0, 1, 1)
            end
        end
    end
    if on(esp.line_of_sight) then
        local r, g, b, la = color(esp.line_of_sight, a)
        local x1, y1 = project(0, 0, 64)
        local x2, y2 = project(fx * 40, fy * 40, 64)
        renderer.line(x1, y1, x2, y2, r, g, b, la)
    end
end

-- The cogwheel under the model: what the preview shows. Kept in skeet's database between sessions.
local OPTIONS = {
    { "esp", "ESP" }, { "flags", "Flags" }, { "skeleton", "Skeleton" }, { "glow", "Glow" },
    { "invisible", "Invisible (behind wall)" }, { "spin", "Auto rotate" },
}
local DB = "madrilla_player_preview"
options = database.read(DB) or {}
for key, default in pairs({ esp = true, flags = true, skeleton = true, glow = true, invisible = false, spin = false }) do
    if options[key] == nil then options[key] = default end
end
client.set_event_callback("shutdown", function() database.write(DB, options) end)
local gear_icon = sdk.get_icon and sdk.get_icon("gear") or "*"
local popup_open, was_down = false, false

local texture, texture_w, texture_h
local yaw, dragging, last_x = 0, false, 0

local function scale()
    local ok, value = pcall(ui.get, dpi_ref)
    local percent = ok and tonumber(tostring(value):match("%d+")) or 100
    return percent / 100
end

-- A texture of exactly the shown size (it is drawn 1:1); made again when the size changes.
local function texture_for(w, h)
    if texture == nil or texture_w ~= w or texture_h ~= h then
        texture = renderer.load_rgba(string.rep("\0", w * h * 4), w, h) -- ponytail: old ones are not freed (no API); only on resize
        texture_w, texture_h = w, h
    end
    return texture
end

local function frame(x, y, w, h, a)
    for i, shade in ipairs(FRAME) do
        local o = i - 1
        renderer.rectangle(x + o, y + o, w - 2 * o, h - 2 * o, shade, shade, shade, a)
    end
    local inset = #FRAME
    renderer.rectangle(x + inset, y + inset, w - 2 * inset, h - 2 * inset, BACKGROUND, BACKGROUND, BACKGROUND, a)
    -- gradient bar: a bright line, then the same at half strength
    local bx, by, bw = x + inset, y + inset + 1, w - 2 * inset
    local half = math.floor(bw / 2)
    for row, strength in ipairs({ 1, 0.5 }) do
        local la = math.floor(a * strength)
        local c1, c2, c3 = BAR[1], BAR[2], BAR[3]
        renderer.gradient(bx, by + row - 1, half, 1, c1[1], c1[2], c1[3], la, c2[1], c2[2], c2[3], la, true)
        renderer.gradient(bx + half, by + row - 1, bw - half, 1, c2[1], c2[2], c2[3], la, c3[1], c3[2], c3[3], la, true)
    end
end

-- skeet's container (groupbox): dark outline, mid border, lighter fill, bold title above it
local function container(x, y, w, h, title, a, s)
    renderer.rectangle(x, y, w, h, 12, 12, 12, a)
    renderer.rectangle(x + 1, y + 1, w - 2, h - 2, 40, 40, 40, a)
    renderer.rectangle(x + 2, y + 2, w - 4, h - 4, 23, 23, 23, a)
    renderer.text(x + math.floor(14 * s), y - math.floor(13 * s), 205, 205, 205, a, "b", 0, title)
end

client.set_event_callback("paint_ui", function()
    if ui.get(enabled) and client.key_state(PANIC_KEY) then ui.set(enabled, false) end
    if not ui.get(enabled) then dragging = false return end
    -- only on the VISUALS tab, like the community build's preview (needs skeetsdk.current_tab)
    if sdk.current_tab and sdk.current_tab() ~= "VISUALS" then dragging, popup_open = false, false return end

    local s = scale()
    local mx, my = ui.menu_position()
    local mw, mh = ui.menu_size()
    local w, h = math.floor(mh * WIDTH), mh
    local x, y = mx + mw + math.floor(GAP * s), my

    -- the model area: a container inside the window, like skeet's tab content
    local side, top, bottom = math.floor(20 * s), math.floor(36 * s), math.floor(20 * s)
    local cx, cy, cw, ch = x + side, y + top, w - 2 * side, h - top - bottom
    local inset = math.floor(8 * s)
    local ix, iy, iw, ih = cx + inset, cy + inset, cw - 2 * inset, ch - 2 * inset
    if iw < 16 or ih < 16 then return end

    -- Asked every frame: madrillasense renders only while the menu shows, and the alpha is skeet's own
    -- menu fade, so the panel opens and closes together with the menu.
    local id = texture_for(iw, ih)
    -- 2: skeet's enemy chams; then the glow colour (alpha 0 = none), drawn around the model by madrillasense
    local gr, gg, gb, ga = 0, 0, 0, 0
    if on(esp.glow) and options.glow then gr, gg, gb, ga = color(esp.glow, 255) end
    -- "Invisible": our own shaded material in skeet's "Player behind wall" colour (chams mode 1)
    local chams, cr, cg, cb, ca = 2, 255, 255, 255, 255
    if options.invisible then chams = 3 end -- skeet's behind-wall chams, chams_extra material included
    if options.spin and not dragging then yaw = (yaw + globals.frametime() * 45) % 360 end
    local drawn, status, alpha = sdk.player_preview(id, yaw, chams, cr, cg, cb, ca, 0, iw, ih, gr, gg, gb, ga)
    alpha = alpha or (ui.is_menu_open() and 1 or 0)
    if alpha <= 0 then dragging = false return end
    local a = math.floor(alpha * 255)

    -- the cogwheel at the bottom right under the model area, its popup above it
    local px, py = ui.mouse_position()
    local down = client.key_state(0x01)
    local clicked = down and not was_down and alpha >= 1
    was_down = down
    local gear_w, gear_h = renderer.measure_text("", gear_icon)
    local gx, gy = cx + cw - gear_w - math.floor(4 * s), cy + ch + math.floor((bottom - gear_h) / 2)
    local row_h = math.floor(16 * s)
    local pw, ph = math.floor(150 * s), row_h * #OPTIONS + 4
    local popx, popy = cx + cw - pw, cy + ch - ph - 2
    local function inside(rx, ry, rw, rh) return px >= rx and px < rx + rw and py >= ry and py < ry + rh end
    local hit_ui = false
    if clicked and inside(gx - 3, gy - 3, gear_w + 6, gear_h + 6) then
        popup_open, hit_ui = not popup_open, true
    elseif clicked and popup_open then
        if inside(popx, popy, pw, ph) then
            local row = OPTIONS[math.floor((py - popy - 2) / row_h) + 1]
            if row then options[row[1]] = not options[row[1]]; database.write(DB, options) end
            hit_ui = true
        else
            popup_open = false
        end
    end

    -- drag to rotate
    if down and not dragging and not hit_ui and not (popup_open and inside(popx, popy, pw, ph)) and alpha >= 1 and px >= ix and px <= ix + iw and py >= iy and py <= iy + ih then
        dragging = true
    elseif not down then
        dragging = false
    end
    if dragging then yaw = (yaw + (px - last_x) * DRAG_SPEED) % 360 end
    last_x = px

    frame(x, y, w, h, a)
    container(cx, cy, cw, ch, "Player preview", a, s)
    renderer.texture(id, ix, iy, iw, ih, 255, 255, 255, a, "f")
    -- ESP problems are written into the model area instead of breaking the panel
    local ok, err = true, nil
    if options.esp then ok, err = pcall(draw_esp, ix, iy, iw, ih, a, yaw) end
    local missing = {}
    for key, ref in pairs(esp) do if ref == nil then missing[#missing + 1] = key end end
    if not ok then renderer.text(ix + 4, iy + 4, 255, 90, 90, a, "", iw - 8, "ESP error: " .. tostring(err)) end
    if #missing > 0 then
        renderer.text(ix + 4, iy + 16, 255, 200, 90, a, "", iw - 8, "ESP settings not found: " .. table.concat(missing, ", "))
    end

    local hover = inside(gx - 3, gy - 3, gear_w + 6, gear_h + 6)
    renderer.text(gx, gy, hover and 255 or 160, hover and 255 or 160, hover and 255 or 160, a, "", 0, gear_icon)
    if popup_open then
        local ar, ag, ab = 149, 184, 6 -- skeet's default accent
        renderer.rectangle(popx, popy, pw, ph, 12, 12, 12, a)
        renderer.rectangle(popx + 1, popy + 1, pw - 2, ph - 2, 35, 35, 35, a)
        for i, row in ipairs(OPTIONS) do
            local ry = popy + 2 + (i - 1) * row_h
            if inside(popx, ry, pw, row_h) then renderer.rectangle(popx + 2, ry, pw - 4, row_h, 45, 45, 45, a) end
            local box = math.floor(8 * s)
            local by = ry + math.floor((row_h - box) / 2)
            renderer.rectangle(popx + 8, by, box, box, 12, 12, 12, a)
            if options[row[1]] then renderer.rectangle(popx + 9, by + 1, box - 2, box - 2, ar, ag, ab, a)
            else renderer.rectangle(popx + 9, by + 1, box - 2, box - 2, 60, 60, 60, a) end
            renderer.text(popx + 14 + box, ry + math.floor((row_h - 12) / 2), 205, 205, 205, a, "", 0, row[2])
        end
    end

    if DEBUG then
        local ok = drawn == 1
        renderer.text(ix, iy + ih - 24, ok and 120 or 255, ok and 200 or 90, 90, a, "", iw,
            "texture " .. tostring(id) .. "  " .. (ok and "drawn" or "not drawn"))
        renderer.text(ix, iy + ih - 12, 160, 160, 160, a, "", iw, tostring(status or "old build: no status"))
    end
end)
