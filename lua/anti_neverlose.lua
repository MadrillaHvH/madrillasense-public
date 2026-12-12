-- Anti neverlose: anti-aim against Neverlose's resolver, from docs/nl_resolver_safepoint_re.md (5b, 7, 8). Not tested live.
--
-- Who uses it: the built-in cheat revealer recognises the voice packets Neverlose sends and remembers the player by
-- SteamID. The AA items below are overridden only while you and a Neverlose user can hit each other, or will be able to
-- 0.3 s from now if you both keep moving (you peek them or they peek you), and for 0.5 s after. Then your own values
-- come back.
--
-- Moving: Neverlose finds your side by comparing the server's leg animation speed with each side's. After a body yaw flip
-- the leg direction (move_yaw) lags behind, and it only tests one sign of that lag, so a side that flips is misread.
-- Never slide keeps the lag: once the game sees strafing (Always slide presses the reversed buttons) it snaps
-- move_yaw to the exact direction, which is the easy case for Neverlose. Always slide is only here to compare.
-- Standing: the first shot goes by freestanding, which assumes you hide your head, so freestanding body yaw is off.
-- Random wide yaw (off by default, it can turn your head out of cover): Neverlose looks up earlier shots within 35 degrees
-- of your yaw and predicts yaws that repeat, so every packet gets a random yaw more than 35 degrees from the last one.
-- Pitch 0 (off by default): at exactly 0 Neverlose first aims at a looking-down pose. After about two resolver misses it
-- uses the right pitch but no longer picks a side, for as long as the pitch stays 0 (8.3).

local function refs(tab, group, name)
    local ok, a, b = pcall(ui.reference, tab, group, name)
    if ok then return a, b end
end

local body_mode, body_value = refs("AA", "Anti-aimbot angles", "Body yaw")
local fs_body = refs("AA", "Anti-aimbot angles", "Freestanding body yaw")
local yaw_mode, yaw_value = refs("AA", "Anti-aimbot angles", "Yaw")
local yaw_jitter = refs("AA", "Anti-aimbot angles", "Yaw jitter")
local pitch_mode, pitch_value = refs("AA", "Anti-aimbot angles", "Pitch")
local legs = refs("AA", "Other", "Leg movement")
local revealer_on = refs("VISUALS", "Player ESP", "Cheat revealer")
local revealer_ok, revealer = pcall(require, "gamesense/cheat_revealer")
if not (body_mode and body_value and legs and yaw_mode and yaw_value and pitch_mode and pitch_value) then return print("anti neverlose: AA menu items not found") end
if not (revealer_ok and type(revealer) == "table" and revealer.get_cheat) then
    return print("anti neverlose: cheat revealer not found")
end

local enabled = ui.new_checkbox("AA", "Other", "Anti neverlose")
local against = ui.new_combobox("AA", "Other", "Anti neverlose: against", "Detected users", "Everyone")
local leg_mode = ui.new_combobox("AA", "Other", "Anti neverlose: legs", "Never slide", "Always slide", "Don't change")
local jitter = ui.new_checkbox("AA", "Other", "Anti neverlose: body yaw jitter")
local wide_yaw = ui.new_checkbox("AA", "Other", "Anti neverlose: random wide yaw")
local yaw_range = ui.new_slider("AA", "Other", "Anti neverlose: yaw range", 40, 90, 60, true, "°")
local pitch_zero = ui.new_checkbox("AA", "Other", "Anti neverlose: pitch 0")
local indicator = ui.new_checkbox("AA", "Other", "Anti neverlose: indicator")
ui.set(jitter, true); ui.set(indicator, true)

-- menu item -> the user's value while we override it
local saved = {}
local function hold(item, value)
    if not item then return end
    if saved[item] == nil then saved[item] = ui.get(item) end
    if ui.get(item) ~= value then ui.set(item, value) end
end
local function release(item)
    if item and saved[item] ~= nil then ui.set(item, saved[item]); saved[item] = nil end
end
-- the offset sliders have one value per mode: set them after the mode, give them back before the mode
local function release_body() release(body_value); release(body_mode); release(fs_body) end
local function release_yaw() release(yaw_value); release(yaw_mode); release(yaw_jitter) end
local function release_pitch() release(pitch_value); release(pitch_mode) end

-- Uniform in [-range, range] without the 37 degrees either side of the last one (range >= 40 always leaves room).
local min_step = 37 -- over 35 after rounding
local yaw_offset = 0
local function next_offset(range)
    local below = math.max(0, yaw_offset - min_step + range) -- room in [-range, last - min_step]
    local above = math.max(0, range - yaw_offset - min_step) -- room in [last + min_step, range]
    local r = math.random() * (below + above)
    return r < below and -range + r or yaw_offset + min_step + (r - below)
end

local active = false
local function stop()
    release_body(); release_yaw(); release_pitch(); release(legs)
    active = false
end

local function is_neverlose(player)
    return revealer.get_cheat(player).cheat_id == "nl"
end

local lookahead, linger = 0.3, 0.5 -- seconds
local hitboxes = { 0, 2, 5 } -- head, pelvis, chest

-- How far the player moves during the lookahead, stopped by walls.
local function movement(player, x, y, z)
    local vx, vy, vz = entity.get_prop(player, "m_vecVelocity")
    vx, vy, vz = (vx or 0) * lookahead, (vy or 0) * lookahead, (vz or 0) * lookahead
    local fraction = client.trace_line(player, x, y, z, x + vx, y + vy, z + vz)
    return { vx * fraction, vy * fraction, vz * fraction }
end

-- Can the shooter see or wallbang the target from x, y, z, with the target moved by `move`?
local function can_hit(shooter, x, y, z, target, move)
    for _, hitbox in ipairs(hitboxes) do
        local hx, hy, hz = entity.hitbox_position(target, hitbox)
        if hx then
            hx, hy, hz = hx + move[1], hy + move[2], hz + move[3]
            local fraction, hit = client.trace_line(shooter, x, y, z, hx, hy, hz)
            if hit == target or fraction > 0.99 then return true end
            local _, damage = client.trace_bullet(shooter, x, y, z, hx, hy, hz, true)
            if damage and damage > 0 then return true end
        end
    end
    return false
end

local still = { 0, 0, 0 }
local function in_contact(me, enemy)
    local x, y, z = client.eye_position()
    local ex, ey, ez = entity.hitbox_position(enemy, 0) -- their eyes, near enough
    if not x or not ex then return false end
    if can_hit(me, x, y, z, enemy, still) or can_hit(enemy, ex, ey, ez, me, still) then return true end
    local a, b = movement(me, x, y, z), movement(enemy, ex, ey, ez)
    return can_hit(me, x + a[1], y + a[2], z + a[3], enemy, b)
        or can_hit(enemy, ex + b[1], ey + b[2], ez + b[3], me, a)
end

local active_until, next_check = 0, 0
local function facing_neverlose()
    local me, now = entity.get_local_player(), globals.realtime()
    if not me or not entity.is_alive(me) then active_until = 0 return false end
    if now >= next_check then
        next_check = now + 0.03 -- every other tick is enough
        for _, enemy in ipairs(entity.get_players(true)) do
            if entity.is_alive(enemy) and (ui.get(against) == "Everyone" or is_neverlose(enemy)) and in_contact(me, enemy) then
                active_until = now + linger
                break
            end
        end
    end
    return now < active_until
end

client.set_event_callback("setup_command", function(cmd)
    if not ui.get(enabled) then return end
    hold(revealer_on, true) -- it only reads voice packets while its checkbox is on
    active = facing_neverlose()
    if not active then return stop() end

    local mode = ui.get(leg_mode)
    if mode == "Don't change" then release(legs) else hold(legs, mode) end
    if ui.get(jitter) then
        hold(body_mode, "Jitter")
        hold(body_value, 0) -- 0 = both sides at the maximum
        hold(fs_body, false)
    else
        release_body()
    end

    if ui.get(wide_yaw) then
        hold(yaw_mode, "180")
        hold(yaw_jitter, "Off")
        -- one yaw per packet: the previous command was sent
        if cmd.chokedcommands == 0 then yaw_offset = next_offset(ui.get(yaw_range)) end
        local base = saved[yaw_value] or ui.get(yaw_value) -- your own offset stays the middle
        hold(yaw_value, math.floor((base + yaw_offset + 180.5) % 360) - 180)
    else
        release_yaw()
    end

    if ui.get(pitch_zero) then
        hold(pitch_mode, "Custom")
        hold(pitch_value, 0)
    else
        release_pitch()
    end
end)

client.set_event_callback("paint", function()
    if active and ui.get(enabled) and ui.get(indicator) and entity.is_alive(entity.get_local_player()) then
        renderer.indicator(3, 118, 150, 255, "ANTI NL")
    end
end)

local function shutdown() stop(); release(revealer_on) end
ui.set_callback(enabled, function() if not ui.get(enabled) then shutdown() end end)
client.set_event_callback("shutdown", shutdown)
