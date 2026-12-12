-- SAVED VARIANT ("shallow"): the skeet port before the depth gate. It keeps cycling down to duck speed 2.0, so as
-- the server drains duck speed the cycles get shallow and you are sent mostly standing, which in practice made
-- enemies dump shots. The live script (lua/anti_fakeduck_bypass.lua) only cycles while the sent duck stays >= 0.6.
-- To use this one instead, copy it into the CS:GO folder as anti_fakeduck_bypass.lua.
--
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
local show_debug = ui.new_checkbox("RAGE", "Other", "Show anti fake duck bypass debug")

local max_n = 14            -- choked commands per packet (skeet: n = min(max_choke_ticks - 1, fake lag Limit))
local min_duck_speed = 2.0  -- MOD (skeet: 6, then it stands you up): below this, stay crouched while it recovers
local view_height = 64      -- standing camera (skeet forces m_vecViewOffset.z = 64 on the long path)
local full_duck_speed = 8
local strip_drop = 0.5      -- duck speed drop while sending IN_BULLRUSH counted as one strip (tune)
local strips_to_stop = { Auto = 1, On = 16 } -- On = primordial (16 per life)
local settle_time = 5       -- seconds alive before counting strips

local last_active, fd_view, engaged = -1, false, false
local stopped, strips, alive_since, was_full = false, 0, nil, true
local cycle_max, last_cycle_max = 0, 0 -- highest choke this packet / last packet (debug)
local unsent_shots, sent_at = {}, {} -- logged shots whose packet hasn't gone out / id -> choke it went out at
local tick_state = nil
local shot_logs = {}
local sv_maxusrcmdprocessticks = cvar.sv_maxusrcmdprocessticks
local sv_timebetweenducks = cvar.sv_timebetweenducks
local ready = false -- skeet M+0x544: ducked to thr once, cycles from then on (latched while the key is held)

local function held(v) return v == true or v == 1 end

-- n choked + 1 sent commands must fit sv_maxusrcmdprocessticks, or the server drops the extra ones (rubberbanding).
local function choke_n()
    local max = sv_maxusrcmdprocessticks and sv_maxusrcmdprocessticks:get_int() or 16
    return math.min(max_n, math.max(max - 1, 2))
end

-- madrillasense C++ natives (no-ops on builds without them)
local skeetsdk_ = skeetsdk or {}
local cmd_shoot_pos = skeetsdk_.rage_cmd_shoot_pos or function() end -- per-command shoot position
local hold_choke = skeetsdk_.rage_hold_choke or function() end       -- re-choke after skeet's ragebot / fake lag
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

local saved = {} -- menu item -> the user's value while we override it
local function hold(item, value)
    if not item then return end
    if saved[item] == nil then saved[item] = ui.get(item) end
    ui.set(item, value)
end
local function release()
    if not engaged then return end -- idle: touch nothing
    engaged, ready = false, false
    for item, v in pairs(saved) do ui.set(item, v) end
    saved = {}
    cmd_shoot_pos(false)
    hold_choke(false)
end

local function step(cmd, lp)
    local curtime = globals.curtime()
    alive_since = alive_since or curtime
    if not (ui.get(toggle) and ui.get(key)) then
        release()
        fd_view = curtime < last_active + globals.tickinterval() * 8 -- camera stays up 8 ticks after release
        return
    end

    engaged = true
    hold(double_tap, false)
    hold(hide_shots, false)
    cmd_shoot_pos(true)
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

    -- skeet's fake duck tick (all props pre-prediction, like skeet's movement slot 2)
    local d = entity.get_prop(lp, "m_flDuckAmount") or 0
    local duck_speed = entity.get_prop(lp, "m_flDuckSpeed") or 0
    local flags = entity.get_prop(lp, "m_fFlags") or 0
    local last_duck = entity.get_prop(lp, "m_flLastDuckTime")
    local holding = false
    if bit.band(flags, 1) == 0 or held(cmd.in_jump) then
        ready = false -- skeet: no fake duck in the air or while jumping
    elseif sv_timebetweenducks and last_duck and last_duck + sv_timebetweenducks:get_float() > curtime then
        cmd.in_duck = 1 -- duck cooldown still running: hold duck (skeet)
    elseif duck_speed < min_duck_speed or n <= 9 then
        -- MOD: skeet stands you up here; stay crouched so duck speed recovers. (n <= 9 is skeet's Valve-server
        -- short path, not ported.)
        ready = false
        cmd.in_duck = 1
    else
        local i = globals.tickinterval()
        local a = math.max(1.5, duck_speed) * i -- MOD: real stand-up rate per tick (skeet: 8 * i)
        local b = 0.8 * duck_speed * i          -- MOD: real duck rate per tick (skeet: 0.8 * 8 * i)
        cmd.in_duck = 1
        -- thr: the deepest duck you can leave and get back to within n ticks; send at thr, stand up mid-choke
        local thr = math.max(0, math.min(1, n * a * b / (a + b)))
        if d >= thr then ready = true end
        holding = ready and choked < n
        if holding then
            local k = math.floor(thr / b + 0.5) -- ticks to duck from 0 back to thr: duck for the last k
            if n - choked >= k or d > thr then cmd.in_duck = 0 end
            cmd.allow_send_packet = false
        elseif ready then
            cmd.allow_send_packet = true -- choked == n: send (skeet leaves this to fake lag at its limit n)
        end
        if held(cmd.in_duck) and d + b > 0.99 then cmd.in_duck = 0 end -- never all the way to 1.0 (skeet)
    end
    hold_choke(holding)
    tick_state = { choked = choked, limit = n, duck = d, speed = duck_speed }

    local mode = ui.get(bullrush_mode)
    local sending = mode ~= "Off" and not stopped
    if sending then cmd.in_bullrush = 1 end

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
        "[fd shot] choke %d/%d  duck %.2f  eye %.1f  duck_speed %.2f  cmd eye %s  bullrush %s  -> %s %s dmg %s hc %d%%",
        t.choked, t.limit, t.duck, eye_z and origin_z and eye_z - origin_z or -1, t.speed,
        eye_rebuilt() and "ok" or "off", stopped and "stopped" or ui.get(bullrush_mode),
        entity.get_player_name(e.target) or "?", tostring(e.hitgroup), tostring(e.damage), math.floor(e.hit_chance or 0))
end)
local function log_result(e, result)
    local line = shot_logs[e.id]
    if not line then return end
    local sent = sent_at[e.id]
    shot_logs[e.id], sent_at[e.id], unsent_shots[e.id] = nil, nil, nil
    print(line .. "  => " .. result .. string.format("  (shot's packet sent at choke %s/%d)",
        sent and tostring(sent) or "?", choke_n()))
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
        "%s  choke %d/%d (server max %s)  duck %.2f  duck_speed %.2f  dt %s  cmd eye %s  bullrush %s (%d strips)",
        engaged and (ready and "fake ducking" or "getting down") or "idle", last_cycle_max, choke_n(),
        sv_maxusrcmdprocessticks and sv_maxusrcmdprocessticks:get_int() or "?",
        lp and entity.get_prop(lp, "m_flDuckAmount") or -1, lp and entity.get_prop(lp, "m_flDuckSpeed") or -1,
        double_tap and tostring(ui.get(double_tap)) or "no ref",
        eye_rebuilt() and "ok" or skeetsdk_.rage_cmd_shoot_pos and "no sig" or "no build",
        mode == "Off" and "off" or stopped and "stopped" or "sending", strips))
end)
