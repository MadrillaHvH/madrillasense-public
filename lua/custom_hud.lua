-- Custom HUD + net graph. The HUD replaces the game's (cl_draw_only_deathnotices keeps the kill feed and crosshair);
-- the net graph reads loss / choke / packets from skeetsdk.net_info() (madrillasense native), and falls back to
-- client.latency() alone on an older skeet.dll. Copy into the CS:GO folder and load it from the LUA tab.

local net_info = skeetsdk and skeetsdk.net_info
local only_deathnotices = cvar.cl_draw_only_deathnotices

local hud = ui.new_checkbox("VISUALS", "Other ESP", "Custom HUD")
local accent = ui.new_color_picker("VISUALS", "Other ESP", "Custom HUD color", 150, 200, 60, 255)
local graph = ui.new_checkbox("VISUALS", "Other ESP", "Custom net graph")
local graph_x = ui.new_slider("VISUALS", "Other ESP", "Net graph X", 0, 100, 98, true, "%")
local graph_y = ui.new_slider("VISUALS", "Other ESP", "Net graph Y", 0, 100, 80, true, "%")

local function restore() only_deathnotices:set_int(0) end
ui.set_callback(hud, function() if not ui.get(hud) then restore() end end)
client.set_event_callback("shutdown", restore)

local function panel(x, y, w, h)
    local r, g, b = ui.get(accent)
    renderer.rectangle(x, y, w, h, 15, 15, 15, 190)
    renderer.gradient(x, y, w, 2, r, g, b, 255, r, g, b, 40, true)
end

local function bar(x, y, w, frac, r, g, b)
    renderer.rectangle(x, y, w, 4, 40, 40, 40, 255)
    renderer.rectangle(x, y, math.floor(w * math.max(0, math.min(1, frac)) + 0.5), 4, r, g, b, 255)
end

local function draw_hud(sw, sh)
    local lp = entity.get_local_player()
    if not lp or not entity.is_alive(lp) then return end
    local r, g, b = ui.get(accent)
    local hp = entity.get_prop(lp, "m_iHealth") or 0
    local armor = entity.get_prop(lp, "m_ArmorValue") or 0
    local helmet = entity.get_prop(lp, "m_bHasHelmet") == 1
    local money = entity.get_prop(lp, "m_iAccount") or 0

    -- health / armor, bottom left
    local x, y = 20, sh - 70
    panel(x, y, 200, 50)
    local hr, hg = hp > 50 and 150 or 255, hp > 25 and 220 or 60
    renderer.text(x + 10, y + 8, 255, 255, 255, 255, "+", 0, hp)
    renderer.text(x + 60, y + 10, 200, 200, 200, 255, "-", 0, "HEALTH")
    bar(x + 60, y + 24, 130, hp / 100, hr, hg, 60)
    renderer.text(x + 60, y + 32, 200, 200, 200, 255, "-", 0, (helmet and "ARMOR + HELMET  " or "ARMOR  ") .. armor)
    bar(x + 60, y + 43, 130, armor / 100, 90, 150, 255)

    -- money above it
    renderer.text(x, y - 18, r, g, b, 255, "b", 0, "$" .. money)

    -- ammo, bottom right
    local weapon = entity.get_player_weapon(lp)
    local clip = weapon and entity.get_prop(weapon, "m_iClip1")
    if clip and clip >= 0 then
        local reserve = entity.get_prop(weapon, "m_iPrimaryReserveAmmoCount") or 0
        local ax = sw - 160
        panel(ax, y, 140, 50)
        renderer.text(ax + 70, y + 8, 255, clip == 0 and 60 or 255, clip == 0 and 60 or 255, 255, "+r", 0, clip)
        renderer.text(ax + 76, y + 14, 200, 200, 200, 255, "", 0, "/ " .. reserve)
        renderer.text(ax + 70, y + 34, 170, 170, 170, 255, "-c", 0, "AMMO")
    end
end

-- net graph: 5 s of history, sampled every 50 ms
local samples, sample_every, history = 100, 0.05, { ping = {}, ft = {} }
local next_sample, fps = 0, 0

local function push(list, v)
    list[#list + 1] = v
    if #list > samples then table.remove(list, 1) end
end

local function draw_line_graph(list, x, y, w, h, top, r, g, b)
    local step = w / (samples - 1)
    for i = 2, #list do
        local y1 = y + h - math.min(list[i - 1] / top, 1) * h
        local y2 = y + h - math.min(list[i] / top, 1) * h
        renderer.line(x + (i - 2) * step, y1, x + (i - 1) * step, y2, r, g, b, 255)
    end
end

local function draw_graph(sw, sh)
    local ft = globals.absoluteframetime()
    fps = fps * 0.9 + (ft > 0 and 1 / ft or 0) * 0.1
    local ping, loss, choke, pin, pout, din, dout, loopback
    if net_info then
        local lo, li
        lo, li, loss, choke, pin, pout, din, dout, loopback = net_info()
        if not lo then return end -- not connected
        ping = (lo + li) * 1000
    else
        ping = client.latency() * 1000
    end
    local now = globals.realtime()
    if now >= next_sample then
        next_sample = now + sample_every
        push(history.ping, ping)
        push(history.ft, ft * 1000)
    end

    local w, h = 230, net_info and 110 or 80
    local x = math.floor((sw - w) * ui.get(graph_x) / 100)
    local y = math.floor((sh - h) * ui.get(graph_y) / 100)
    panel(x, y, w, h)

    local r, g, b = ui.get(accent)
    local tick = math.floor(1 / globals.tickinterval() + 0.5)
    renderer.text(x + 8, y + 6, 255, 255, 255, 255, "", 0, string.format("fps %d", fps))
    renderer.text(x + w - 8, y + 6, 255, 255, 255, 255, "r", 0, (loopback == 1 and "local  " or "") .. "tick " .. tick)
    local pr, pg = ping < 60 and 150 or 255, ping < 120 and 220 or 80
    renderer.text(x + 8, y + 20, pr, pg, 80, 255, "", 0, string.format("ping %d ms", ping))
    if net_info then
        renderer.text(x + w - 8, y + 20, loss > 0 and 255 or 200, loss > 0 and 80 or 200, loss > 0 and 80 or 200, 255, "r", 0,
            string.format("loss %d%%  choke %d%%", loss * 100, choke * 100))
        renderer.text(x + 8, y + 34, 170, 170, 170, 255, "-", 0,
            string.format("IN %d/s  %.1f KB/s    OUT %d/s  %.1f KB/s", pin, din / 1024, pout, dout / 1024))
    end

    -- ping (accent) and frame time (grey), graph tops: 200 ms ping, 33 ms frame time
    local gy, gh = y + h - 48, 40
    renderer.rectangle(x + 8, gy, w - 16, gh, 30, 30, 30, 200)
    draw_line_graph(history.ft, x + 8, gy, w - 16, gh, 33, 140, 140, 140)
    draw_line_graph(history.ping, x + 8, gy, w - 16, gh, 200, r, g, b)
end

client.set_event_callback("paint", function()
    local sw, sh = client.screen_size()
    if ui.get(hud) then
        if only_deathnotices:get_int() ~= 1 then only_deathnotices:set_int(1) end
        draw_hud(sw, sh)
    end
    if ui.get(graph) then draw_graph(sw, sh) end
end)
