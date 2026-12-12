-- Fake duck logic: primordial's fakeduck_createmove, 1:1 (see step()). Older header text below describes the skeet
-- port this replaced; the C++ parts it lists are unchanged.
-- Anti fake duck bypass: skeet's own Duck peek assist (long path, movement_main 0x4336FA59; docs/skeet_antiaim_re.md
-- "Fake duck (complete)") ported to Lua, modified for servers that strip IN_BULLRUSH: it times the cycle from your
-- real duck speed instead of skeet's ideal 8, and stays crouched when duck speed is too low instead of standing.
-- Plus the madrillasense C++ fixes: the choke hold (skeet's ragebot / fake lag can't send on a mid-cycle shot) and the
-- per-command shoot position (no prediction-error misses on shots during the cycle). Bind this hotkey instead of Duck
-- peek assist. Copy into the CS:GO folder and load it from the LUA tab.

local toggle = ui.new_checkbox("RAGE", "Other", "Anti fake duck bypass")
local key = ui.new_hotkey("RAGE", "Other", "Anti fake duck bypass key", true)
-- IN_BULLRUSH keeps duck speed full on servers that honour it. On a server that strips it, client prediction still
-- assumes it and shots miss due to prediction error. Auto: send it until the first strip is seen, then stop for the map.
local bullrush_mode = ui.new_combobox("RAGE", "Other", "Anti fake duck bypass: IN_BULLRUSH", "Off", "Auto", "On")
-- Only let the ragebot fire while you are (almost) fully standing mid-cycle: no crouched or half-way shots.
local force_standing = ui.new_checkbox("RAGE", "Other", "Anti fake duck bypass: force standing shot")
-- Like CS2-style duck peek: stay crouched, and only run cycles while an enemy is hittable from standing height.
local peek_only = ui.new_checkbox("RAGE", "Other", "Anti fake duck bypass: only stand up when hittable")
ui.set(peek_only, true)
-- Primordial: cycles only at full duck speed, duck on choked 7..14. Fakelag lite: starts from lite_start_speed and
-- ducks right after the shot, still inside the held choke; at low duck speed you may be sent half up (weaker hiding).
local fd_mode = ui.new_combobox("RAGE", "Other", "Anti fake duck bypass: mode", "Primordial", "Fakelag lite")
local lite_start_speed = 3.0
local lite_start_duck = 0.9 -- lite peeks start only from (nearly) full crouch
local cycle_shot = false -- the ragebot fired during this cycle (lite: duck from the next command)
local show_debug = ui.new_checkbox("RAGE", "Other", "Show anti fake duck bypass debug")

local max_n = 14            -- choked commands per packet (primordial: fakelag_request(1, 14))
local duck_from = 7         -- primordial community path: IN_DUCK while choked >= 7
local standing_duck = 0.2   -- "standing" for the force-standing option (each 0.1 is ~1.8 units below full height)
local running, force_duck = false, false -- primordial g_fd_running / g_fd_force_duck
local view_height = 64      -- standing camera (skeet forces m_vecViewOffset.z = 64 on the long path)
local full_duck_speed = 8
local strip_drop = 0.5      -- duck speed drop while sending IN_BULLRUSH counted as one strip (tune)
local strips_to_stop = { Auto = 1, On = math.huge } -- On never stops (the strip detector is only a duck speed guess)
local settle_time = 5       -- seconds alive before counting strips

local last_active, fd_view, engaged = -1, false, false
local stopped, strips, alive_since, was_full = false, 0, nil, true
local cycle_max, last_cycle_max = 0, 0 -- highest choke this packet / last packet (debug)
local unsent_shots, sent_at = {}, {} -- logged shots whose packet hasn't gone out / id -> choke it went out at
local tick_state = nil
local shot_logs = {}
local sv_maxusrcmdprocessticks = cvar.sv_maxusrcmdprocessticks
local sv_timebetweenducks = cvar.sv_timebetweenducks

local function held(v) return v == true or v == 1 end

-- Debug log file (CS:GO folder, anti_fakeduck_debug.txt) while "Show anti fake duck bypass debug" is on: the last
-- debug_keep lines, rewritten on every line (gamesense's writefile has no append).
local debug_file, debug_keep, debug_lines = "anti_fakeduck_debug.txt", 400, {}
local last_packet_log = 0
local last_bullrush_readback = nil
local function debug_log(line)
    if not ui.get(show_debug) then return end
    debug_lines[#debug_lines + 1] = string.format("[%.2f] %s", globals.realtime(), line)
    if #debug_lines > debug_keep then table.remove(debug_lines, 1) end
    pcall(writefile, debug_file, table.concat(debug_lines, "\n") .. "\n")
end

-- n choked + 1 sent commands must fit sv_maxusrcmdprocessticks, or the server drops the extra ones (rubberbanding).
local function choke_n()
    local max = sv_maxusrcmdprocessticks and sv_maxusrcmdprocessticks:get_int() or 16
    return math.min(max_n, math.max(max - 1, 2))
end

-- madrillasense C++ natives (no-ops on builds without them)
local skeetsdk_ = skeetsdk or {}
local cmd_shoot_pos = skeetsdk_.rage_cmd_shoot_pos or function() end -- per-command shoot position
local hold_choke = skeetsdk_.rage_hold_choke or function() end       -- re-choke after skeet's ragebot / fake lag
-- "MISSING": the dll's skeetsdk table lacks rage_hold_choke (old build, or a table from an earlier injection), so
-- skeet's on-shot send isn't undone and shots mid-cycle go out early. Restart the game after injecting a new build.
local function hold_status() return skeetsdk_.rage_hold_choke and "ok" or "MISSING" end
local function eye_rebuilt()
    return skeetsdk_.rage_cmd_shoot_pos and select(2, skeetsdk_.rage_cmd_shoot_pos()) == 1
end

local function ref(...) -- first menu path that exists
    for _, path in ipairs({ ... }) do
        local ok, item = pcall(ui.reference, path[1], path[2], path[3])
        if ok and item then return item end
    end
end
-- Double tap / hide shots recharge and shift ticks, which breaks the choke (you pop up): off while the key is held.
local double_tap = ref({ "RAGE", "Aimbot", "Double tap" }, { "RAGE", "Other", "Double tap" })
local hide_shots = ref({ "AA", "Other", "On shot anti-aim" })
local auto_fire = ref({ "RAGE", "Other", "Automatic fire" }, { "RAGE", "Aimbot", "Automatic fire" })
local min_damage = ref({ "RAGE", "Aimbot", "Minimum damage" })
local override_ok, override_on, override_key, override_value = pcall(ui.reference, "RAGE", "Aimbot", "Minimum damage override")

-- The weapon's base damage from the last rage tick (0 on builds without it: Auto then needs 1).
local function weapon_damage() return skeetsdk_.rage_skeet_state and select(4, skeetsdk_.rage_skeet_state()) or 0 end
-- The min damage the ragebot uses right now: the override's value while it is on and its key is active.
local function needed_damage(health)
    local v = min_damage and ui.get(min_damage) or 1
    if override_ok and override_value and ui.get(override_on) and ui.get(override_key) then v = ui.get(override_value) end
    if v == 0 then return math.min(health, math.max(1, weapon_damage() - 1)) end -- Auto, as rage_aimbot.cpp
    if v >= 100 then return health + v - 100 end -- HP + rest
    return math.min(v, health + 5)
end

-- Is any enemy hittable for min damage from standing height (origin + 64), `ahead` seconds from now? Your origin and
-- each enemy's hitboxes are moved forward by their velocity (linear prediction to the moment you'd be standing), then a
-- trace to the head / pelvis / stomach / chest centres. With ahead == 0 the C++ probe (our ragebot's scan from
-- standing height, one tick old) is tried first. Returns the damage, or nil.
local standing_probe = skeetsdk and skeetsdk.rage_standing_probe
local trace_hitboxes = { 0, 2, 3, 5, 6 }
local function velocity(ent)
    local vx, vy, vz = entity.get_prop(ent, "m_vecVelocity")
    return vx or 0, vy or 0, vz or 0
end
local function hittable_from_standing(lp, ahead)
    if ahead == 0 and standing_probe then
        local target, damage = standing_probe()
        if target >= 0 then return damage end
    end
    local x, y, z = entity.get_prop(lp, "m_vecOrigin")
    if not x then return nil end
    local vx, vy = velocity(lp)
    x, y, z = x + vx * ahead, y + vy * ahead, z + 64 -- on the ground: no vertical prediction for us
    for _, enemy in ipairs(entity.get_players(true)) do
        local health = entity.get_prop(enemy, "m_iHealth") or 0
        if health > 0 then
            local need = needed_damage(health)
            local ex, ey, ez = velocity(enemy)
            for _, hitbox in ipairs(trace_hitboxes) do
                local hx, hy, hz = entity.hitbox_position(enemy, hitbox)
                if hx then
                    hx, hy, hz = hx + ex * ahead, hy + ey * ahead, hz + ez * ahead
                    local _, damage = client.trace_bullet(lp, x, y, z, hx, hy, hz)
                    if damage and damage >= need then return damage end
                end
            end
        end
    end
    return nil
end

-- Seconds to stand up from duck amount d at duck speed s (the game's unduck rate: max(1.5, s) per second).
local function stand_up_time(d, s) return d / math.max(1.5, s) end

local saved = {} -- menu item -> the user's value while we override it
local function hold(item, value)
    if not item then return end
    if saved[item] == nil then saved[item] = ui.get(item) end
    ui.set(item, value)
end
-- primordial's fake duck shot timing (fakeduck_createmove "shot hold-back", docs/primordial_anti_fakeduck.md 5).
-- Rage shots are never held back (neither does primordial); a manual click is queued and fired once on the shot tick
-- (choked 7), and a released grenade is held until the next send. Revolver exempt.
local shot_tick = 7            -- community path (Valve: 3)
local queued, hold_attack, prev_attack = false, false, false
local rage_prev, rage_now = false, false -- primordial g_rage_shot_this_tick: the ragebot fired on the previous command
client.set_event_callback("aim_fire", function() rage_now = true; if running then cycle_shot = true end end)
local grenade_def = { [43] = true, [44] = true, [45] = true, [46] = true, [47] = true, [48] = true, [68] = true }

local function can_fire(lp, wpn, curtime) -- approximation of primordial update_can_fire (no burst / revolver cock)
    local clip = entity.get_prop(wpn, "m_iClip1") or -1
    return clip > 0 and curtime >= (entity.get_prop(lp, "m_flNextAttack") or 0)
        and curtime >= (entity.get_prop(wpn, "m_flNextPrimaryAttack") or 0)
end

local function shot_timing(cmd, lp, choked)
    rage_prev, rage_now = rage_now, false
    if not running then queued, hold_attack = false, false; prev_attack = held(cmd.in_attack); return end
    local wpn = entity.get_player_weapon(lp)
    local curtime = globals.curtime()
    local next_attack = entity.get_prop(lp, "m_flNextAttack") or 0
    if wpn then
        local def = bit.band(entity.get_prop(wpn, "m_iItemDefinitionIndex") or 0, 0xFFFF)
        if held(cmd.in_attack) and can_fire(lp, wpn, curtime) and def ~= 64 then -- manual shot: queue it
            cmd.in_attack = 0
            queued, hold_attack = true, false
        end
        if rage_prev then queued, hold_attack = false, false end -- the ragebot shot instead
        if not held(cmd.in_attack) and prev_attack and grenade_def[def] and curtime >= next_attack then
            cmd.in_attack = 1 -- grenade released: keep holding until the next send
            hold_attack, queued = true, false
        elseif hold_attack then
            cmd.in_attack = 1
        end
    end
    if choked == shot_tick and queued then cmd.in_attack = 1; queued = false end
    if choked == 0 and hold_attack and curtime >= next_attack then cmd.in_attack = 0; hold_attack = false end
    prev_attack = held(cmd.in_attack)
end

local function release()
    if not engaged then return end -- idle: touch nothing
    engaged, running, force_duck = false, false, false
    if skeetsdk_.duck_owner == "fakeduck" then skeetsdk_.duck_owner = nil end
    queued, hold_attack = false, false
    if standing_probe then standing_probe(false) end
    for item, v in pairs(saved) do ui.set(item, v) end
    saved = {}
    cmd_shoot_pos(false)
    hold_choke(false)
end

local function step(cmd, lp)
    local curtime = globals.curtime()
    alive_since = alive_since or curtime
    -- one duck script at a time: they save / restore the same settings and share rage_cmd_shoot_pos
    if not (ui.get(toggle) and ui.get(key)) or (skeetsdk_.duck_owner ~= nil and skeetsdk_.duck_owner ~= "fakeduck") then
        release()
        fd_view = curtime < last_active + globals.tickinterval() * 8 -- camera stays up 8 ticks after release
        return
    end

    engaged = true
    skeetsdk_.duck_owner = "fakeduck"
    hold(double_tap, false)
    hold(hide_shots, false)
    cmd_shoot_pos(true)
    if standing_probe then standing_probe(ui.get(peek_only)) end -- result arrives from the next rage tick
    last_active, fd_view = curtime, true

    local choked = cmd.chokedcommands
    local n = choke_n()
    if choked == 0 then -- the previous packet went out with cycle_max commands choked
        for id in pairs(unsent_shots) do sent_at[id] = cycle_max end
        unsent_shots = {}
        if cycle_max > 0 then last_cycle_max = cycle_max end
        cycle_max = 0
    end
    cycle_max = math.max(cycle_max, choked)

    -- primordial's fakeduck_createmove 0x401D1890, 1:1 (docs/primordial_anti_fakeduck.md 2.4), community path.
    -- All props pre-prediction, like primordial's `pre` snapshot.
    local d = entity.get_prop(lp, "m_flDuckAmount") or 0
    local duck_speed = entity.get_prop(lp, "m_flDuckSpeed") or 0
    local flags = entity.get_prop(lp, "m_fFlags") or 0
    local last_duck = entity.get_prop(lp, "m_flLastDuckTime")
    local was_running = running
    local lite = ui.get(fd_mode) == "Fakelag lite"
    if running and choked == 0 then running = false end -- only (re)start on a sent tick
    local start_speed = lite and lite_start_speed or full_duck_speed - 0.01 -- primordial: == 8.0
    -- lite: a new peek only from full crouch, so a peek without a shot can't roll straight into the next one
    if not running and not held(cmd.in_duck) and duck_speed >= start_speed and (not lite or d >= lite_start_duck)
        and entity.get_prop(lp, "m_MoveType") == 2 and not held(cmd.in_jump) and bit.band(flags, 1) ~= 0
        -- duck peek: only when someone's hittable from standing; lite predicts that for the moment you'd be up
        and (not ui.get(peek_only) or hittable_from_standing(lp, lite and stand_up_time(d, duck_speed) or 0)) then
        running, force_duck, cycle_shot = true, false, false
    end
    -- duck cooldown (primordial: convar hash 0x4B480A8E + player float 0x3058; skeet does the same with these names)
    if running and sv_timebetweenducks and last_duck and last_duck + sv_timebetweenducks:get_float() > curtime then
        force_duck = true
    end
    if choked == 0 and (running ~= was_running or running or globals.realtime() - last_packet_log >= 0.2) then
        last_packet_log = globals.realtime()
        local mode = ui.get(bullrush_mode)
        debug_log(string.format("packet: last sent at choke %d  duck %.2f  speed %.2f  bullrush %s  ->  %s", last_cycle_max,
            d, duck_speed, mode == "Off" and "off" or stopped and "stopped" or "sending",
            running and (lite and "lite peek" or "cycle") or "waiting crouched"))
    end

    local holding = false
    if not running then
        -- wait crouched while duck speed recovers (primordial); in duck peek mode always crouched between peeks
        if duck_speed < full_duck_speed or ui.get(peek_only) then cmd.in_duck = 1 end
    else
        if choked < n then cmd.allow_send_packet = false; holding = true -- fakelag_request(1, 14)
        else cmd.allow_send_packet = true end
        -- primordial: up on 0..6, down on 7..14; lite: up until the shot (at the latest until choked 7), then down
        local down = choked >= duck_from or (lite and cycle_shot) or force_duck
        cmd.in_duck = down and 1 or 0
    end
    hold_choke(holding)
    shot_timing(cmd, lp, choked)
    -- force standing: Automatic fire only on ticks you're up (setup_command runs before the ragebot); your setting
    -- comes back when the key is released
    if auto_fire then
        local user = saved[auto_fire]
        if user == nil then user = ui.get(auto_fire) end
        hold(auto_fire, user and (not ui.get(force_standing) or d <= standing_duck))
    end
    tick_state = { choked = choked, limit = n, duck = d, speed = duck_speed }

    local mode = ui.get(bullrush_mode)
    local sending = mode ~= "Off" and not stopped
    if sending then
        cmd.in_bullrush = 1
        -- does gamesense expose this button at all? (nil = the field doesn't exist and the bit is never sent)
        local readback = tostring(cmd.in_bullrush)
        if readback ~= last_bullrush_readback then
            last_bullrush_readback = readback
            debug_log("IN_BULLRUSH set; cmd.in_bullrush reads back as " .. readback)
        end
    end

    -- With IN_BULLRUSH honoured duck speed stays full; each drop while we send it counts as one strip.
    if not sending or curtime - alive_since < settle_time or bit.band(flags, 64) ~= 0 then return end
    local full = duck_speed >= full_duck_speed - strip_drop
    if was_full and not full then
        strips = strips + 1
        if strips >= strips_to_stop[mode] then stopped = true end
    end
    was_full = full
end

client.set_event_callback("setup_command", function(cmd)
    local lp = entity.get_local_player()
    if not lp or not entity.is_alive(lp) then
        fd_view, strips, alive_since = false, 0, nil
        release()
        return
    end
    step(cmd, lp)
end)

client.set_event_callback("override_view", function(view)
    if not fd_view then return end
    local lp = entity.get_local_player()
    if not lp or not entity.is_alive(lp) then return end
    local _, _, z = entity.get_prop(lp, "m_vecOrigin")
    if z then view.z = z + view_height end
end)

-- Shot log (console, while "Show anti fake duck bypass debug" is on): the cycle state when the ragebot fired, then the
-- result and the choke its packet went out at (n = held to the end; lower = sent early, shown standing).
client.set_event_callback("aim_fire", function(e)
    if not (ui.get(show_debug) and ui.get(toggle) and ui.get(key) and tick_state) then return end
    local lp = entity.get_local_player()
    local _, _, eye_z = client.eye_position()
    local _, _, origin_z = entity.get_prop(lp, "m_vecOrigin")
    local t = tick_state
    unsent_shots[e.id] = true
    shot_logs[e.id] = string.format(
        "[fd shot] choke %d/%d  duck %.2f  eye %.1f  duck_speed %.2f  cmd eye %s  hold %s  bullrush %s  -> %s %s dmg %s hc %d%%",
        t.choked, t.limit, t.duck, eye_z and origin_z and eye_z - origin_z or -1, t.speed,
        eye_rebuilt() and "ok" or "off", hold_status(), stopped and "stopped" or ui.get(bullrush_mode),
        entity.get_player_name(e.target) or "?", tostring(e.hitgroup), tostring(e.damage), math.floor(e.hit_chance or 0))
end)
local function log_result(e, result)
    local line = shot_logs[e.id]
    if not line then return end
    local sent = sent_at[e.id]
    shot_logs[e.id], sent_at[e.id], unsent_shots[e.id] = nil, nil, nil
    line = line .. "  => " .. result .. string.format("  (shot's packet sent at choke %s/%d)",
        sent and tostring(sent) or "?", choke_n())
    print(line)
    debug_log(line)
end
client.set_event_callback("aim_hit", function(e) log_result(e, "hit " .. tostring(e.damage)) end)
client.set_event_callback("aim_miss", function(e) log_result(e, "MISS " .. tostring(e.reason)) end)

client.set_event_callback("level_init", function() stopped, strips = false, 0 end)
client.set_event_callback("shutdown", release)

client.set_event_callback("paint", function()
    if not ui.get(show_debug) then return end
    local lp = entity.get_local_player()
    local mode = ui.get(bullrush_mode)
    renderer.text(10, 400, 255, 255, 255, 255, "", 0, string.format(
        "%s  choke %d/%d (server max %s)  duck %.2f  duck_speed %.2f  dt %s  cmd eye %s  hold %s  bullrush %s (%d strips)",
        engaged and (running and (force_duck and "cycle (duck cooldown: forced duck)" or "cycle")
            or "waiting crouched for duck speed 8") or "idle",
        last_cycle_max, choke_n(),
        sv_maxusrcmdprocessticks and sv_maxusrcmdprocessticks:get_int() or "?",
        lp and entity.get_prop(lp, "m_flDuckAmount") or -1, lp and entity.get_prop(lp, "m_flDuckSpeed") or -1,
        double_tap and tostring(ui.get(double_tap)) or "no ref",
        eye_rebuilt() and "ok" or skeetsdk_.rage_cmd_shoot_pos and "no sig" or "no build", hold_status(),
        mode == "Off" and "off" or stopped and "stopped" or "sending", strips))
end)
