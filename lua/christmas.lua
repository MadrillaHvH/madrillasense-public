-- Christmas mode: one checkbox (VISUALS > Effects) plus a list of parts.
--   Snow          falling snow over everything, skeet's menu included (skeetsdk.snow; Lua fallback under the menu)
--   Menu decorations  a snow ledge, icicles and blinking lights along the top of skeet's menu (skeetsdk.snow)
--   Festive HUD   glass_hud.lua's accent / indicator colours and "N days to Christmas" under the score
--   Festive world world.lua's colours, fog, bloom and a night sky
--   Festive players  candy-cane chams (red / white behind walls), green + gold glow, gold hit marker, jingle hit sound
--   Santa hats    a hat drawn on each enemy's head (and yours in third person)
--   Gift kills    a gift box and a snow burst where your kills drop
--   Killsay       a festive line in all chat on your kills (off until picked)
-- The HUD / world / players parts set the other scripts' own menu items and put back what was there when they turn off
-- (part dropped, Christmas mode off, script unloaded). Saving a config while they are on saves the festive values.

local TAB, BOX = "VISUALS", "Effects"
local PARTS = { "Snow", "Menu decorations", "Festive HUD", "Festive world", "Festive players", "Santa hats", "Gift kills", "Killsay" }
local master = ui.new_checkbox(TAB, BOX, "Christmas mode")
local parts = ui.new_multiselect(TAB, BOX, "Christmas parts", PARTS)
local snow_amount = ui.new_slider(TAB, BOX, "Snow amount", 20, 400, 150)
ui.set(parts, { "Snow", "Menu decorations", "Festive HUD", "Festive world", "Festive players", "Santa hats", "Gift kills" })

local function part_on(name)
    if not ui.get(master) then return false end
    for _, p in ipairs(ui.get(parts)) do if p == name then return true end end
    return false
end

-- days to Christmas -----------------------------------------------------------------------------------------------
local function days_from_civil(y, m, d) -- days since 1970-01-01 (Howard Hinnant)
    if m <= 2 then y = y - 1 end
    local era = math.floor(y / 400)
    local yoe = y - era * 400
    local mp = (m + 9) % 12
    local doy = math.floor((153 * mp + 2) / 5) + d - 1
    local doe = yoe * 365 + math.floor(yoe / 4) - math.floor(yoe / 100) + doy
    return era * 146097 + doe - 719468
end
local function days_to_christmas()
    local ok, now = pcall(client.unix_time)
    if not ok or not now then now = os and os.time and os.time() or 0 end
    local today = math.floor(now / 86400)
    local y = 1970 + math.floor(today / 365.2425)
    if days_from_civil(y, 1, 1) > today then y = y - 1 end
    local left = days_from_civil(y, 12, 25) - today
    if left < -1 then left = days_from_civil(y + 1, 12, 25) - today end
    return left
end
local function countdown_text()
    local d = days_to_christmas()
    if d <= 0 then return "Merry Christmas!" end
    if d == 1 then return "Christmas Eve!" end
    return string.format("%d days to Christmas", d)
end
-- self-check of the date math (runs once on load, costs nothing)
assert(days_from_civil(1970, 1, 1) == 0 and days_from_civil(2026, 12, 25) - days_from_civil(2026, 12, 10) == 15)

-- overrides of other scripts' menu items --------------------------------------------------------------------------
local function ref(tab, box, name, n)
    local ok, a, b = pcall(ui.reference, tab, box, name)
    if not ok then return nil end
    if n == 2 then return b end
    return a
end
-- { tab, box, name, which ref, value(s) }. A colour picker belongs to the row above it (checkbox, label or combo):
-- ui.reference finds it only as that row's 2nd value. Names starting with "\n" can't be looked up (they match the wrong
-- item). A function value is re-applied every second.
local OVERRIDES = {
    ["Festive HUD"] = {
        { "VISUALS", "Other ESP", "Glass HUD", 2, { 225, 45, 55, 255 } },
        { "VISUALS", "Other ESP", "Glass indicators", 2, { 70, 205, 100, 255 } },
    },
    ["Festive world"] = {
        { TAB, BOX, "World modulation", 1, { true } },
        { TAB, BOX, "Walls", 2, { 210, 222, 240, 255 } },
        { TAB, BOX, "Props", 2, { 195, 205, 225, 255 } },
        { TAB, BOX, "Sky", 2, { 60, 70, 120, 255 } },
        { TAB, BOX, "Custom fog", 1, { true } },
        { TAB, BOX, "Custom fog", 2, { 200, 215, 240, 255 } },
        { TAB, BOX, "Fog start", 1, { 200 } },
        { TAB, BOX, "Fog end", 1, { 4500 } },
        { TAB, BOX, "Fog density", 1, { 35 } },
        { TAB, BOX, "Custom bloom", 1, { true } },
        { TAB, BOX, "Bloom scale", 1, { 30 } },
        { TAB, BOX, "Skybox", 1, { "sky_csgo_night02" } },
    },
    ["Festive players"] = {
        { "VISUALS", "Colored models", "Player", 2, { 220, 30, 45, 255 } },
        { "VISUALS", "Colored models", "Player behind wall", 2, { 245, 245, 245, 255 } },
        { "VISUALS", "Player ESP", "Glow", 2, { 40, 220, 90, 200 } },
        { "VISUALS", "Player ESP", "Visible glow color", 1, { true } },
        { "VISUALS", "Player ESP", "Visible glow color", 2, { 255, 200, 60, 220 } },
        { "VISUALS", "Player ESP", "Hit marker style", 1, { "Custom" } },
        { "VISUALS", "Player ESP", "Hit marker style", 2, { 255, 210, 70, 255 } },
        { "VISUALS", "Player ESP", "Hit sound", 1, { "jingle.wav" } }, -- csgo\sound\hitsounds\jingle.wav
    },
}

local active, saved = {}, {}
local function set_override(part, on)
    if (active[part] or false) == on then return end
    active[part] = on
    local list = OVERRIDES[part]
    if on then
        saved[part] = {}
        for i, o in ipairs(list) do
            local r = ref(o[1], o[2], o[3], o[4])
            if r then
                local value = type(o[5]) == "function" and o[5]() or o[5]
                local ok, old = pcall(function() return { ui.get(r) } end)
                if ok and pcall(ui.set, r, unpack(value)) then saved[part][i] = { r, old } end
            else
                client.log("christmas: not found: " .. o[3])
            end
        end
    else
        for i = #list, 1, -1 do -- reverse: colours go back before their checkbox turns off
            local s = saved[part] and saved[part][i]
            if s then pcall(ui.set, s[1], unpack(s[2])) end
        end
        saved[part] = nil
    end
end
local function sync_overrides()
    for part in pairs(OVERRIDES) do set_override(part, part_on(part)) end
    ui.set_visible(parts, ui.get(master))
    ui.set_visible(snow_amount, part_on("Snow"))
end
ui.set_callback(master, sync_overrides)
ui.set_callback(parts, sync_overrides)
client.set_event_callback("shutdown", function() for part in pairs(OVERRIDES) do set_override(part, false) end end)

local next_refresh = 0
local function refresh_dynamic()
    if globals.realtime() < next_refresh then return end
    next_refresh = globals.realtime() + 1
    for part, list in pairs(OVERRIDES) do
        if active[part] then
            for _, o in ipairs(list) do
                if type(o[5]) == "function" then
                    local r = ref(o[1], o[2], o[3], o[4])
                    local v = o[5]()
                    if r and ui.get(r) ~= v[1] then pcall(ui.set, r, unpack(v)) end
                end
            end
        end
    end
end

-- snow ------------------------------------------------------------------------------------------------------------
local flakes = {}
local function new_flake(sw, sh, anywhere)
    return { x = math.random() * sw, y = anywhere and math.random() * sh or -5, speed = 25 + math.random() * 55,
        size = 1 + math.random() * 2.2, phase = math.random() * 6.28, sway = 10 + math.random() * 25 }
end
local function draw_snow()
    local sw, sh = client.screen_size()
    local want = ui.get(snow_amount)
    while #flakes < want do flakes[#flakes + 1] = new_flake(sw, sh, true) end
    while #flakes > want do flakes[#flakes] = nil end
    local dt = math.min(globals.absoluteframetime(), 0.1)
    local t = globals.realtime()
    for i, f in ipairs(flakes) do
        f.y = f.y + f.speed * dt
        if f.y > sh + 5 then flakes[i] = new_flake(sw, sh, false) end
        local x = f.x + math.sin(t * 0.8 + f.phase) * f.sway
        renderer.circle(x, f.y, 255, 255, 255, math.floor(110 + f.size * 50), f.size, 0, 1)
    end
end

-- countdown, under the score bar ---------------------------------------------------------------------------------
local function draw_countdown()
    local sw = client.screen_size()
    local t = globals.realtime()
    local r, g, b = 225, 45, 55
    if math.floor(t * 1.5) % 2 == 1 then r, g, b = 70, 205, 100 end
    renderer.text(sw / 2, 52, r, g, b, 230, "cb", 0, countdown_text())
end

-- Santa hats ------------------------------------------------------------------------------------------------------
local SEGMENTS = 14
local function draw_hat(player, yaw)
    local hx, hy, hz = entity.hitbox_position(player, 0)
    if not hx then return end
    hz = hz + 3.5
    local rad = math.rad(yaw)
    local fx, fy = math.cos(rad), math.sin(rad)
    -- tip droops back and down
    local tx, ty, tz = hx - fx * 7, hy - fy * 7, hz + 9
    local R = 6
    local ring, outer = {}, {}
    for i = 0, SEGMENTS - 1 do
        local a = i / SEGMENTS * math.pi * 2
        local ca, sa = math.cos(a), math.sin(a)
        local sx, sy = renderer.world_to_screen(hx + ca * R, hy + sa * R, hz)
        local ox, oy = renderer.world_to_screen(hx + ca * (R + 1.2), hy + sa * (R + 1.2), hz - 1.2)
        if not sx or not ox then return end
        ring[i], outer[i] = { sx, sy, hx + ca * R, hy + sa * R }, { ox, oy }
    end
    local px, py = renderer.world_to_screen(tx, ty, tz)
    if not px then return end
    local cx, cy, cz = client.camera_position()
    -- cone faces, far ones first; shading by how much each face turns away from the camera
    local faces = {}
    for i = 0, SEGMENTS - 1 do
        local a, b = ring[i], ring[(i + 1) % SEGMENTS]
        local mx, my = (a[3] + b[3]) / 2, (a[4] + b[4]) / 2
        local dist = (mx - cx) ^ 2 + (my - cy) ^ 2 + (hz - cz) ^ 2
        local nx, ny = mx - hx, my - hy
        local vx, vy = cx - mx, cy - my
        local facing = (nx * vx + ny * vy) / (math.sqrt(nx * nx + ny * ny) * math.sqrt(vx * vx + vy * vy) + 0.001)
        faces[#faces + 1] = { dist, a, b, facing }
    end
    table.sort(faces, function(p, q) return p[1] > q[1] end)
    for _, f in ipairs(faces) do
        local shade = 0.55 + 0.45 * math.max(f[4], 0)
        local r, g, b = math.floor(205 * shade), math.floor(25 * shade), math.floor(35 * shade)
        renderer.triangle(f[2][1], f[2][2], f[3][1], f[3][2], px, py, r, g, b, 255)
    end
    -- fur brim: a band between the ring and a slightly lower, wider ring
    for i = 0, SEGMENTS - 1 do
        local j = (i + 1) % SEGMENTS
        local a, b, c, d = ring[i], ring[j], outer[j], outer[i]
        renderer.triangle(a[1], a[2], b[1], b[2], c[1], c[2], 240, 240, 240, 255)
        renderer.triangle(a[1], a[2], c[1], c[2], d[1], d[2], 240, 240, 240, 255)
    end
    -- pompom sized from the brim's on-screen width
    local width = math.abs(ring[0][1] - ring[SEGMENTS / 2][1]) + math.abs(ring[0][2] - ring[SEGMENTS / 2][2])
    renderer.circle(px, py, 250, 250, 250, 255, math.max(width * 0.16, 2), 0, 1)
end
local function draw_hats()
    local me = entity.get_local_player()
    if not me then return end
    for _, p in ipairs(entity.get_players(true)) do
        draw_hat(p, entity.get_prop(p, "m_angEyeAngles[1]") or 0)
    end
    -- yours, when the camera is off your head (third person)
    if entity.is_alive(me) then
        local ex, ey, ez = client.eye_position()
        local cx, cy, cz = client.camera_position()
        if ex and (ex - cx) ^ 2 + (ey - cy) ^ 2 + (ez - cz) ^ 2 > 400 then
            draw_hat(me, select(2, client.camera_angles()))
        end
    end
end

-- gift kills / killsay --------------------------------------------------------------------------------------------
local GIFT_TIME = 1.8
local gifts = {}
local KILLSAY = {
    "ho ho ho, someone's on the naughty list",
    "you got coal this year",
    "wrapped and delivered",
    "merry christmas, now sit down",
    "santa saw that one",
    "sleigh'd",
    "jingle all the way back to spawn",
    "all i want for christmas is your elo",
}
client.set_event_callback("player_death", function(e)
    local me = entity.get_local_player()
    if not me or client.userid_to_entindex(e.attacker) ~= me then return end
    local victim = client.userid_to_entindex(e.userid)
    if victim == me or not entity.is_enemy(victim) then return end
    if part_on("Gift kills") then
        local x, y, z = entity.get_origin(victim)
        if x then
            local burst = {}
            for i = 1, 14 do
                local a = math.random() * math.pi * 2
                burst[i] = { math.cos(a) * (40 + math.random() * 60), math.sin(a) * (40 + math.random() * 60) - 40 }
            end
            gifts[#gifts + 1] = { x = x, y = y, z = z, t = globals.realtime(), burst = burst }
        end
    end
    if part_on("Killsay") then
        client.exec("say " .. KILLSAY[math.random(#KILLSAY)])
    end
end)
client.set_event_callback("round_start", function() gifts = {} end)

local function draw_gifts()
    local now = globals.realtime()
    local cx, cy, cz = client.camera_position()
    for i = #gifts, 1, -1 do
        local g = gifts[i]
        local life = (now - g.t) / GIFT_TIME
        if life >= 1 then table.remove(gifts, i) else
            local sx, sy = renderer.world_to_screen(g.x, g.y, g.z + 12 + life * 30)
            if sx then
                local dist = math.sqrt((g.x - cx) ^ 2 + (g.y - cy) ^ 2 + (g.z - cz) ^ 2)
                local s = math.max(math.min(4000 / math.max(dist, 1), 40), 8) * math.min(life * 6, 1)
                local a = math.floor(255 * (1 - life * life))
                local h = s / 2
                renderer.rectangle(sx - h, sy - h, s, s, 200, 30, 40, a)
                renderer.rectangle(sx - s / 10, sy - h, s / 5, s, 255, 205, 60, a)
                renderer.rectangle(sx - h, sy - s / 10, s, s / 5, 255, 205, 60, a)
                renderer.circle(sx - s / 6, sy - h - s / 8, 255, 205, 60, a, s / 6, 0, 1)
                renderer.circle(sx + s / 6, sy - h - s / 8, 255, 205, 60, a, s / 6, 0, 1)
                for _, b in ipairs(g.burst) do
                    renderer.circle(sx + b[1] * life, sy + b[2] * life + 60 * life * life, 255, 255, 255, a, 2, 0, 1)
                end
            end
        end
    end
end

-- draw ------------------------------------------------------------------------------------------------------------
client.set_event_callback("paint", function()
    if not ui.get(master) then return end
    refresh_dynamic()
    if part_on("Santa hats") then draw_hats() end
    if part_on("Gift kills") then draw_gifts() end
end)
-- skeetsdk.snow (madrillasense) draws the snow at present time, over skeet's menu; Lua's own snow stays under it
local native_snow = skeetsdk and skeetsdk.snow
client.set_event_callback("paint_ui", function()
    sync_overrides() -- every frame: callbacks don't fire for ui.set from other scripts or (always) for config loads
    local snow = part_on("Snow")
    if native_snow then
        local mx, my, mw = 0, 0, 0
        if part_on("Menu decorations") and ui.is_menu_open() then
            mx, my = ui.menu_position()
            mw = ui.menu_size()
        end
        native_snow(snow and ui.get(snow_amount) or 0, mx, my, mw)
    elseif snow then draw_snow() end
    if part_on("Festive HUD") then draw_countdown() end
end)
client.set_event_callback("shutdown", function() if native_snow then native_snow(0) end end)

sync_overrides()
