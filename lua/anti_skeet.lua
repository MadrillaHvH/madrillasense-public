-- Anti skeet: anti-aim against skeet's own resolver, from docs/skeet_resolver_flaws.md (reconstruction, unverified).
--
-- Keep it off (F1): skeet only starts resolving you after 1.2 s of choked updates with pitch > 70 or |LBY - eye| > 40.
-- Any 1-tick update (a packet sent right after another one) resets both timers, and until it starts it animates you
-- from your networked angles, i.e. it shoots your fake. Once on it stays on for that enemy.
--   Timer reset: force a 1-tick update every N seconds (keeps pitch down usable).
--   Pitch 69:    alternative, pitch 69 never starts the pitch timer (the yaw timer still needs LBY near your eye).
-- After it is on:
--   Flip on miss (F3): its brute force walks -max -> +max -> eye one step per miss; flipping your body yaw side after
--   each miss puts you on the pose it just tested.
--   Flip on hit / spawn (F2): it keeps the side that last hit you across deaths and rounds.
-- Avoid defensive / tickbase shifting while relying on it: a simtime discontinuity turns the resolver on instantly.

local function refs(tab, group, name)
    local ok, a, b = pcall(ui.reference, tab, group, name)
    if ok then return a, b end
end

local pitch_mode, pitch_value = refs("AA", "Anti-aimbot angles", "Pitch")
local body_mode, body_value = refs("AA", "Anti-aimbot angles", "Body yaw")
if not (pitch_mode and body_mode and body_value) then
    return print("anti skeet: AA menu items not found")
end

local enabled = ui.new_checkbox("AA", "Other", "Anti skeet")
local reset_timer = ui.new_checkbox("AA", "Other", "Anti skeet: timer reset")
local reset_every = ui.new_slider("AA", "Other", "Anti skeet: reset every", 2, 11, 9, true, "s", 0.1)
local low_pitch = ui.new_checkbox("AA", "Other", "Anti skeet: pitch 69")
local flip_miss = ui.new_checkbox("AA", "Other", "Anti skeet: flip on miss")
local flip_hit = ui.new_checkbox("AA", "Other", "Anti skeet: flip on hit / spawn")
local indicator = ui.new_checkbox("AA", "Other", "Anti skeet: indicator")
ui.set(reset_timer, true); ui.set(flip_miss, true); ui.set(flip_hit, true)

-- menu item -> the user's value while we override it
local saved = {}
local function hold(item, value)
    if not item then return end
    if saved[item] == nil then saved[item] = ui.get(item) end
    ui.set(item, value)
end
local function release(item)
    if item and saved[item] ~= nil then ui.set(item, saved[item]); saved[item] = nil end
end
local function release_all()
    for item, value in pairs(saved) do ui.set(item, value) end
    saved = {}
end

local flips = 0
local function flip()
    if ui.get(body_mode) ~= "Static" then return end -- Opposite / Jitter have no side to flip
    local v = ui.get(body_value)
    ui.set(body_value, v == 0 and 60 or -v)
    flips = flips + 1
end

local last_reset = 0
client.set_event_callback("setup_command", function(cmd)
    if not ui.get(enabled) then return end
    local lp = entity.get_local_player()
    if not lp or not entity.is_alive(lp) then return end

    if ui.get(low_pitch) then
        hold(pitch_mode, "Custom"); if pitch_value then hold(pitch_value, 69) end
    else
        release(pitch_mode); release(pitch_value)
    end
    if ui.get(body_mode) == "Off" then hold(body_mode, "Static") end -- the flips need a side

    -- 1-tick update: the previous command was sent (chokedcommands == 0), send this one too.
    -- Not while a duck script owns the choke (forcing a send would show you standing).
    local now = globals.realtime()
    if ui.get(reset_timer) and cmd.chokedcommands == 0 and now - last_reset >= ui.get(reset_every) / 10
        and not (skeetsdk and skeetsdk.duck_owner) then
        cmd.allow_send_packet = true
        last_reset = now
    end
end)

-- Miss detection: an enemy bullet passing within 32 units of our head on a tick we weren't hurt.
local function dist_to_segment(px, py, pz, ax, ay, az, bx, by, bz)
    local dx, dy, dz = bx - ax, by - ay, bz - az
    local len = dx * dx + dy * dy + dz * dz
    local t = len > 0 and math.max(0, math.min(1, ((px - ax) * dx + (py - ay) * dy + (pz - az) * dz) / len)) or 0
    local cx, cy, cz = ax + dx * t - px, ay + dy * t - py, az + dz * t - pz
    return math.sqrt(cx * cx + cy * cy + cz * cz)
end

local near_miss_tick, hurt_tick, counted_tick = -1, -1, -1
client.set_event_callback("bullet_impact", function(e)
    if not ui.get(enabled) or not ui.get(flip_miss) then return end
    local lp = entity.get_local_player()
    local shooter = client.userid_to_entindex(e.userid)
    if not lp or not entity.is_alive(lp) or shooter == lp or not entity.is_enemy(shooter) then return end
    local hx, hy, hz = entity.hitbox_position(lp, 0)
    local sx, sy, sz = entity.get_prop(shooter, "m_vecOrigin")
    if not hx or not sx then return end
    sz = sz + (entity.get_prop(shooter, "m_vecViewOffset[2]") or 64)
    if dist_to_segment(hx, hy, hz, sx, sy, sz, e.x, e.y, e.z) < 32 then near_miss_tick = globals.tickcount() end
end)

client.set_event_callback("player_hurt", function(e)
    local lp = entity.get_local_player()
    if not ui.get(enabled) or client.userid_to_entindex(e.userid) ~= lp then return end
    hurt_tick = globals.tickcount()
    if ui.get(flip_hit) then flip() end
end)

client.set_event_callback("player_spawn", function(e)
    if ui.get(enabled) and ui.get(flip_hit) and client.userid_to_entindex(e.userid) == entity.get_local_player() then flip() end
end)

client.set_event_callback("paint", function()
    if not ui.get(enabled) then return end
    -- settle a near miss one tick later, once player_hurt for that tick had its chance
    local tick = globals.tickcount()
    if near_miss_tick >= 0 and tick > near_miss_tick and near_miss_tick ~= counted_tick then
        counted_tick = near_miss_tick
        if hurt_tick ~= near_miss_tick then flip() end
        near_miss_tick = -1
    end
    if ui.get(indicator) then
        local side = ui.get(body_mode) == "Static" and (ui.get(body_value) > 0 and "R" or "L") or "-"
        renderer.indicator(150, 200, 60, 255, "AS " .. side .. " " .. flips)
    end
end)

ui.set_callback(enabled, function() if not ui.get(enabled) then release_all() end end)
client.set_event_callback("shutdown", release_all)
