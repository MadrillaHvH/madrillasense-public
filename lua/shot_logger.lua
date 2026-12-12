-- Logs every ragebot shot as one JSON line in shot_log.jsonl (CS:GO folder), for resolver / prediction work.
-- Each line: what the ragebot aimed at (aim_fire), the target's networked state at fire time, our exploit / network
-- state, the result (aim_hit / aim_miss) and where our bullet actually landed relative to the aim point.
-- gamesense's writefile has no append: the session's lines are kept and the file is rewritten every flush_every shots,
-- on round end and on unload; after max_lines the file is moved to shot_log_<unix time>.jsonl and a new one starts.
local enabled = ui.new_checkbox("RAGE", "Other", "Shot logger")
local to_console = ui.new_checkbox("RAGE", "Other", "Shot logger: console")

local file_name, max_lines, flush_every = "shot_log.jsonl", 3000, 10
local lines, unflushed = {}, 0
do
    local ok, text = pcall(readfile, file_name)
    if ok and type(text) == "string" then
        for line in text:gmatch("[^\n]+") do lines[#lines + 1] = line end
    end
end

local function flush()
    unflushed = 0
    if #lines >= max_lines then
        pcall(writefile, string.format("shot_log_%d.jsonl", client.unix_time()), table.concat(lines, "\n") .. "\n")
        lines = {}
        return pcall(writefile, file_name, "")
    end
    pcall(writefile, file_name, table.concat(lines, "\n") .. "\n")
end

local revealer_ok, cheat_revealer = pcall(require, "gamesense/cheat_revealer")
if not revealer_ok then cheat_revealer = nil end

local hitgroups ={ [0] = "generic", "head", "chest", "stomach", "left arm", "right arm", "left leg", "right leg", [10] = "gear" }
local function round(v, n) local m = 10 ^ (n or 2); return v and math.floor(v * m + 0.5) / m end

-- Per-player simulation time history, from net_update_end: how many ticks each update moved the simtime (choke),
-- and whether it ever went backwards (tickbase shift / defensive).
local sim = {}
client.set_event_callback("net_update_end", function()
    local interval = globals.tickinterval()
    for _, p in ipairs(entity.get_players(true)) do
        local t = entity.get_prop(p, "m_flSimulationTime")
        local s = sim[p]
        if s == nil or s.time == nil then
            sim[p] = { time = t, choke = 0, back = 0, history = {} }
        elseif t and t ~= s.time then
            local ticks = math.floor((t - s.time) / interval + 0.5)
            if ticks < 0 then s.back = s.back + 1 end
            s.choke = ticks - 1
            s.history[#s.history + 1] = ticks
            if #s.history > 8 then table.remove(s.history, 1) end
            s.time = t
            s.updated = globals.realtime()
        end
    end
end)
client.set_event_callback("player_spawn", function(e)
    local p = client.userid_to_entindex(e.userid)
    if p then sim[p] = nil end
end)

local function target_state(p)
    local pitch, yaw = entity.get_prop(p, "m_angEyeAngles")
    local vx, vy, vz = entity.get_prop(p, "m_vecVelocity")
    local x, y, z = entity.get_prop(p, "m_vecOrigin")
    local flags = entity.get_prop(p, "m_fFlags") or 0
    local body_pose = entity.get_prop(p, "m_flPoseParameter", 11)
    local s = sim[p] or {}
    local cheat
    if cheat_revealer then pcall(function() cheat = cheat_revealer.get_cheat(p) end) end
    local plist_state = {}
    for _, key in ipairs({ "Correction active", "Force body yaw", "Force body yaw value", "Override prefer body aim", "Force pitch" }) do
        local ok, v = pcall(plist.get, p, key)
        if ok then plist_state[key] = v end
    end
    return {
        name = entity.get_player_name(p),
        health = entity.get_prop(p, "m_iHealth"),
        pitch = round(pitch), yaw = round(yaw),
        lby = round(entity.get_prop(p, "m_flLowerBodyYawTarget")),
        body_yaw = body_pose and round(body_pose * 120 - 60) or nil,
        duck = round(entity.get_prop(p, "m_flDuckAmount")),
        speed = vx and round(math.sqrt(vx * vx + vy * vy)) or nil,
        vz = round(vz),
        on_ground = bit.band(flags, 1) == 1,
        origin = x and { round(x, 1), round(y, 1), round(z, 1) } or nil,
        choke = s.choke, choke_history = s.history, simtime_back = s.back,
        since_update = s.updated and round(globals.realtime() - s.updated, 3) or nil,
        dormant = entity.is_dormant(p),
        cheat = cheat,
        plist = plist_state,
    }
end

local function local_state()
    local lp = entity.get_local_player()
    local vx, vy = entity.get_prop(lp, "m_vecVelocity")
    local st = {
        speed = vx and round(math.sqrt(vx * vx + vy * vy)) or nil,
        scoped = entity.get_prop(lp, "m_bIsScoped") == 1,
        duck = round(entity.get_prop(lp, "m_flDuckAmount")),
        weapon = entity.get_classname(entity.get_player_weapon(lp) or 0),
    }
    if skeetsdk and skeetsdk.exploit_state then
        local d, sw, mode, charged = skeetsdk.exploit_state()
        st.exploit = { defensive = d, shift_window = sw, mode = mode, charged = charged }
    end
    if skeetsdk and skeetsdk.net_info then
        local out, inn, loss, choke = skeetsdk.net_info()
        if out then st.net = { ping_out = round(out * 1000, 1), ping_in = round(inn * 1000, 1), loss = round(loss, 3), choke = round(choke, 3) } end
    end
    return st
end

-- Distance from the aim point to the line eye -> bullet impact: small = the bullet went where we aimed (a miss there is
-- resolver / prediction), large = spread.
local function miss_distance(eye, aim, impact)
    if not (eye and aim and impact) then return nil end
    local dx, dy, dz = impact[1] - eye[1], impact[2] - eye[2], impact[3] - eye[3]
    local len = math.sqrt(dx * dx + dy * dy + dz * dz)
    if len < 1 then return nil end
    dx, dy, dz = dx / len, dy / len, dz / len
    local ax, ay, az = aim[1] - eye[1], aim[2] - eye[2], aim[3] - eye[3]
    local t = ax * dx + ay * dy + az * dz
    local px, py, pz = ax - dx * t, ay - dy * t, az - dz * t
    return round(math.sqrt(px * px + py * py + pz * pz))
end

-- Some game values come back as LuaJIT cdata (64-bit numbers, pointers), which json.stringify rejects.
local function plain(v)
    local kind = type(v)
    if kind == "table" then
        local out = {}
        for k, x in pairs(v) do out[k] = plain(x) end
        return out
    elseif kind == "cdata" then
        return tonumber(v) or tostring(v)
    elseif kind == "function" or kind == "userdata" then
        return tostring(v)
    end
    return v
end

local pending = {}
client.set_event_callback("aim_fire", function(e)
    if not ui.get(enabled) then return end
    local ex, ey, ez = client.eye_position()
    local shot = {
        time = client.unix_time(), map = globals.mapname(), tick = globals.tickcount(),
        build = skeetsdk and skeetsdk.build or "?", -- skeet.dll link time, to tell which build a shot came from
        ragebot = skeetsdk and skeetsdk.rage_mode and (skeetsdk.rage_mode() == 1 and "cpp" or "skeet") or "?",
        id = e.id,
        aim = {
            hitgroup = hitgroups[e.hitgroup] or e.hitgroup, damage = e.damage, hit_chance = round(e.hit_chance, 1),
            backtrack = e.backtrack, boosted = e.boosted, high_priority = e.high_priority,
            interpolated = e.interpolated, extrapolated = e.extrapolated, teleported = e.teleported,
            target_tick = e.tick, point = { round(e.x, 1), round(e.y, 1), round(e.z, 1) },
        },
        eye = { round(ex, 1), round(ey, 1), round(ez, 1) },
        target = target_state(e.target),
        ["local"] = local_state(),
    }
    -- shots that never got a result (disconnect, map change) would stay forever
    for id, old in pairs(pending) do if shot.time - old.time > 10 then pending[id] = nil end end
    pending[e.id] = shot
end)

-- Our bullet impacts arrive a round trip after aim_fire, so with a double tap the next shot has often fired already:
-- each impact goes to the pending shot whose eye -> aim line it lies closest to, and each shot keeps the impact
-- furthest from its eye (the furthest point the bullet reached).
client.set_event_callback("bullet_impact", function(e)
    if client.userid_to_entindex(e.userid) ~= entity.get_local_player() then return end
    local impact = { round(e.x, 1), round(e.y, 1), round(e.z, 1) }
    local best, best_distance
    for _, shot in pairs(pending) do
        local d = miss_distance(shot.eye, shot.aim.point, impact)
        if d and (best_distance == nil or d < best_distance or (d == best_distance and shot.id < best.id)) then best, best_distance = shot, d end
    end
    if best == nil then return end
    local function reach(p) local dx, dy, dz = p[1] - best.eye[1], p[2] - best.eye[2], p[3] - best.eye[3]; return dx * dx + dy * dy + dz * dz end
    if best.impact == nil or reach(impact) > reach(best.impact) then best.impact = impact end
end)

local function finish(e, result)
    local shot = pending[e.id]
    if shot == nil then return end
    pending[e.id] = nil
    result.hitgroup = hitgroups[e.hitgroup] or e.hitgroup
    shot.result = result
    shot.miss_distance = miss_distance(shot.eye, shot.aim.point, shot.impact)
    shot.target_after = target_state(e.target)
    lines[#lines + 1] = json.stringify(plain(shot))
    unflushed = unflushed + 1
    if unflushed >= flush_every or #lines >= max_lines then flush() end
    if ui.get(to_console) then
        local t = shot.target
        print(string.format("[shot %d] %s %s -> %s | aimed %s %d hc %s bt %s | choke %s yaw %s lby %s body %s pitch %s spd %s | off %s",
            shot.id, result.type, tostring(result.reason or result.damage), t.name or "?", tostring(shot.aim.hitgroup),
            shot.aim.damage or 0, tostring(shot.aim.hit_chance), tostring(shot.aim.backtrack), tostring(t.choke),
            tostring(t.yaw), tostring(t.lby), tostring(t.body_yaw), tostring(t.pitch), tostring(t.speed),
            tostring(shot.miss_distance)))
    end
end

client.set_event_callback("aim_hit", function(e) finish(e, { type = "hit", damage = e.damage }) end)
client.set_event_callback("aim_miss", function(e) finish(e, { type = "miss", reason = e.reason }) end)
client.set_event_callback("round_end", function() if unflushed > 0 then flush() end end)
client.set_event_callback("shutdown", flush)
