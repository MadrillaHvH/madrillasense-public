-- When any of an enemy's torso (pelvis to upper chest) is hittable but their head is not, force body aim on them and
-- lower the minimum damage to what the body shot actually does, so the ragebot takes it instead of waiting for the head.
local enabled = ui.new_checkbox("RAGE", "Other", "Head hidden: body aim")
local indicator = ui.new_checkbox("RAGE", "Other", "Head hidden: indicator")
local min_damage_ref = ui.reference("RAGE", "Aimbot", "Minimum damage")

local head, torso = 0, { 2, 3, 4, 5, 6 } -- pelvis, stomach, lower chest, chest, upper chest
local forced = {}      -- [player] = their plist value before we forced body aim
local lowered = {}     -- [player] = min damage we set for them (skeetsdk.rage_target_damage)
local active_damage = nil
local last_tick = nil  -- setup_command also runs for each DT shift's extra cmds: trace once per game tick

-- The menu's minimum damage for this target (>= 100 means HP + (value - 100)).
local function menu_min_damage(player)
    local v = ui.get(min_damage_ref)
    if v >= 100 then return (entity.get_prop(player, "m_iHealth") or 100) + v - 100 end
    return v
end

local function trace(lp, eye, player, hitbox)
    local x, y, z = entity.hitbox_position(player, hitbox)
    if x == nil then return 0 end
    local _, damage = client.trace_bullet(lp, eye[1], eye[2], eye[3], x, y, z)
    return damage or 0
end

-- Best body damage if any torso hitbox is hittable and the head is not, else nil.
local function body_only(lp, eye, player)
    if trace(lp, eye, player, head) > 0 then return nil end
    local best = 0
    for _, hb in ipairs(torso) do best = math.max(best, trace(lp, eye, player, hb)) end
    return best > 0 and best or nil
end

local function set_damage(player, damage)
    if lowered[player] == damage or skeetsdk.rage_target_damage == nil then return end -- nil: older skeet.dll
    skeetsdk.rage_target_damage(player, damage or -1)
    lowered[player] = damage
end

local function unforce(player)
    pcall(plist.set, player, "Override prefer body aim", forced[player])
    forced[player] = nil
    set_damage(player, nil)
end

local function release()
    for player in pairs(forced) do unforce(player) end
    for player in pairs(lowered) do set_damage(player, nil) end
    active_damage = nil
end

client.set_event_callback("setup_command", function()
    if not ui.get(enabled) then return release() end
    local lp = entity.get_local_player()
    if lp == nil or not entity.is_alive(lp) then return release() end
    local tick = globals.tickcount()
    if tick == last_tick then return end
    last_tick = tick
    local ex, ey, ez = client.eye_position()
    local eye = { ex, ey, ez }

    -- Only the head-hidden player gets the lower min damage (per target, in C++); everyone else keeps the menu value.
    local seen = {}
    active_damage = nil
    for _, player in ipairs(entity.get_players(true)) do
        local damage = body_only(lp, eye, player)
        if damage then
            seen[player] = true
            if forced[player] == nil then
                forced[player] = plist.get(player, "Override prefer body aim") or "-" -- nil would re-read our own "Force" next tick
                plist.set(player, "Override prefer body aim", "Force")
            end
            local required = math.floor(damage)
            if required >= 1 and required < menu_min_damage(player) then
                set_damage(player, required)
                active_damage = active_damage and math.min(active_damage, required) or required
            else
                set_damage(player, nil)
            end
        end
    end
    for player in pairs(forced) do
        if not seen[player] then unforce(player) end
    end
end)

client.set_event_callback("paint", function()
    if not (ui.get(enabled) and ui.get(indicator)) or next(forced) == nil then return end
    renderer.indicator(255, 200, 80, 255, active_damage and ("BODY " .. active_damage) or "BODY")
end)

-- restore while the entindex still belongs to the player we forced, not whoever takes it next
client.set_event_callback("player_disconnect", function(e)
    local player = client.userid_to_entindex(e.userid)
    if player and forced[player] ~= nil then unforce(player) elseif player then set_damage(player, nil) end
end)

client.set_event_callback("shutdown", release)
