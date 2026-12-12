-- Persistence features: ports of the Neverlose script "persistence" (Persistence_opensource.lua), specs in
-- docs/persistence_features_spec.md.
--   RAGE / Other:              Force shot, Hide shots priority, Jumpscout
--   MISC / Miscellaneous:      No fall damage, Discord status
--   VISUALS / Effects:         Smooth scope, Custom scope, Model brightness
-- Not ported: Predict (it only automates the cl_lagcompensation 0 team-switch trick), the other "Shaders" sliders
-- (bloom / exposure are already in world.lua), No fall damage's ledge guard (needs movement simulation).

local sdk = skeetsdk or {}

local function ref(...)
    local ok, a, b = pcall(ui.reference, ...)
    if ok then return a, b end
end

-- hold a skeet menu value while a feature needs it, give the user's value back after
local held = {}
local function hold(item, value)
    if not item then return end
    if held[item] == nil then held[item] = ui.get(item) end
    if ui.get(item) ~= value then ui.set(item, value) end
end
local function release(item)
    if item and held[item] ~= nil then ui.set(item, held[item]); held[item] = nil end
end

local function weapon_def(me)
    local w = entity.get_player_weapon(me)
    return w and bit.band(entity.get_prop(w, "m_iItemDefinitionIndex") or 0, 0xFFFF) or 0, w
end
local function scoped(me) return entity.get_prop(me, "m_bIsScoped") == 1 end
local function on_ground(me) return bit.band(entity.get_prop(me, "m_fFlags") or 0, 1) == 1 end

------------------------------------------------------------------ Force shot (hitchance drop at max accuracy)
local GROUPS = { "SSG-08", "AWP", "Auto snipers", "R8 Revolver", "Desert Eagle", "Pistols", "Other" }
local GROUP_OF = { [40] = "SSG-08", [9] = "AWP", [11] = "Auto snipers", [38] = "Auto snipers", [64] = "R8 Revolver", [1] = "Desert Eagle",
    [2] = "Pistols", [3] = "Pistols", [4] = "Pistols", [30] = "Pistols", [32] = "Pistols", [36] = "Pistols", [61] = "Pistols", [63] = "Pistols" }
local fs_on = ui.new_checkbox("RAGE", "Other", "Force shot")
local fs_group = ui.new_combobox("RAGE", "Other", "\nForce shot weapon", GROUPS)
local fs_hc, fs_acc = {}, {}
for _, g in ipairs(GROUPS) do
    fs_hc[g] = ui.new_slider("RAGE", "Other", "Force shot hitchance\n" .. g, 0, 100, 0, true, "%")
    fs_acc[g] = ui.new_slider("RAGE", "Other", "Force shot accuracy\n" .. g, 80, 100, 95, true, "%")
end

------------------------------------------------------------------ Hide shots priority
local hsp_on = ui.new_checkbox("RAGE", "Other", "Hide shots priority")
local dt, dt_key = ref("RAGE", "Aimbot", "Double tap")
local hs, hs_key = ref("AA", "Other", "On shot anti-aim")

------------------------------------------------------------------ Jumpscout
local js_on = ui.new_checkbox("RAGE", "Other", "Jumpscout")
local js_range = ui.new_slider("RAGE", "Other", "Jumpscout range", 0, 1500, 1000, true, "u")
local js_hc = ui.new_slider("RAGE", "Other", "Jumpscout air hitchance", 20, 65, 59, true, "%")
local js_land = ui.new_checkbox("RAGE", "Other", "Jumpscout stop on land")
local air_strafe = ref("MISC", "Movement", "Air strafe")
local bunny_hop = ref("MISC", "Movement", "Bunny hop")
local quick_stop = ref("RAGE", "Aimbot", "Quick stop")
local min_damage = ref("RAGE", "Aimbot", "Minimum damage")

------------------------------------------------------------------ No fall damage / Discord
local nfd_on = ui.new_checkbox("MISC", "Miscellaneous", "No fall damage")
local nfd_thr = ui.new_slider("MISC", "Miscellaneous", "\nNo fall damage threshold", 1, 100, 1, true, "hp")
local rpc_on = ui.new_checkbox("MISC", "Miscellaneous", "Discord status")
local rpc_label = ui.new_label("MISC", "Miscellaneous", "Discord application ID")
local rpc_id = ui.new_textbox("MISC", "Miscellaneous", "\nDiscord application ID")
if ui.get(rpc_id) == "" then ui.set(rpc_id, "1527759022307147806") end -- Persistence's app

------------------------------------------------------------------ Smooth / custom scope, model brightness
local ss_on = ui.new_checkbox("VISUALS", "Effects", "Smooth scope")
local ss_zoom = ui.new_slider("VISUALS", "Effects", "Smooth scope zoom", 0, 100, 100, true, "%")
local ss_time = ui.new_slider("VISUALS", "Effects", "Smooth scope duration", 1, 100, 25, true, "s", 0.01)
local cs_on = ui.new_checkbox("VISUALS", "Effects", "Custom scope")
local cs_color = ui.new_color_picker("VISUALS", "Effects", "Custom scope color", 255, 255, 255, 255)
local cs_edge_label = ui.new_label("VISUALS", "Effects", "Custom scope edge")
local cs_edge = ui.new_color_picker("VISUALS", "Effects", "Custom scope edge color", 0, 0, 0, 0)
local cs_dist = ui.new_slider("VISUALS", "Effects", "Custom scope gap", -15, 300, 10, true, "px")
local cs_len = ui.new_slider("VISUALS", "Effects", "Custom scope length", 0, 300, 100, true, "px")
local cs_invert = ui.new_checkbox("VISUALS", "Effects", "Custom scope invert")
local remove_scope = ref("VISUALS", "Effects", "Remove scope overlay")
local brightness = ui.new_slider("VISUALS", "Effects", "Model brightness", 0, 100, 0, true, "", 0.05)

local function sync_menu()
    local fs, g = ui.get(fs_on), ui.get(fs_group)
    ui.set_visible(fs_group, fs)
    for _, k in ipairs(GROUPS) do ui.set_visible(fs_hc[k], fs and k == g); ui.set_visible(fs_acc[k], fs and k == g) end
    for _, it in ipairs({ js_range, js_hc, js_land }) do ui.set_visible(it, ui.get(js_on)) end
    ui.set_visible(nfd_thr, ui.get(nfd_on))
    ui.set_visible(rpc_label, ui.get(rpc_on)); ui.set_visible(rpc_id, ui.get(rpc_on))
    ui.set_visible(ss_zoom, ui.get(ss_on)); ui.set_visible(ss_time, ui.get(ss_on))
    for _, it in ipairs({ cs_edge_label, cs_edge, cs_dist, cs_len, cs_invert }) do ui.set_visible(it, ui.get(cs_on)) end
end
for _, it in ipairs({ fs_on, fs_group, js_on, nfd_on, rpc_on, ss_on, cs_on }) do ui.set_callback(it, sync_menu) end
sync_menu()

------------------------------------------------------------------ setup_command
local js_active, js_jumped = false, false

local function jumpscout_target(me)
    local t = client.current_threat()
    if not t or not entity.is_alive(t) or entity.is_dormant(t) then return false end
    local mx, my, mz = entity.get_prop(me, "m_vecOrigin")
    local tx, ty, tz = entity.get_prop(t, "m_vecOrigin")
    if not tx or (tx - mx) ^ 2 + (ty - my) ^ 2 + (tz - mz) ^ 2 >= ui.get(js_range) ^ 2 then return false end
    local md = min_damage and ui.get(min_damage) or 1
    local hp = entity.get_prop(t, "m_iHealth") or 100
    if md > 100 then md = hp + md - 100 end -- skeet's "HP + n" encoding
    local ex, ey, ez = client.eye_position()
    for _, hb in ipairs({ 0, 2, 5 }) do -- head, pelvis, chest
        local x, y, z = entity.hitbox_position(t, hb)
        if x then
            local _, dmg = client.trace_bullet(me, ex, ey, ez, x, y, z)
            if dmg and (dmg >= md or dmg >= hp) then return true end
            if hb == 0 and hp >= 93 and md >= 93 then return false end -- the body can't reach it
        end
    end
    return false
end

-- full counter-strafe against the horizontal velocity
local function air_stop(me, cmd)
    local vx, vy = entity.get_prop(me, "m_vecVelocity")
    cmd.sidemove = 0
    if math.sqrt(vx * vx + vy * vy) <= 2 then cmd.forwardmove = 0 return end
    local d = math.rad(math.deg(math.atan2(-vy, -vx)) - cmd.yaw)
    cmd.forwardmove, cmd.sidemove = 450 * math.cos(d), -450 * math.sin(d)
end

local function jumpscout_off()
    if not js_active then return end
    js_active = false
    release(air_strafe); release(bunny_hop); release(quick_stop)
end

local function jumpscout(cmd, me, def)
    if not (ui.get(js_on) and def == 40 and scoped(me)) then js_jumped = false; jumpscout_off() return false end
    local ground = on_ground(me)
    if ground then
        if js_jumped and (cmd.in_jump == 1 or cmd.in_jump == true) and ui.get(js_land) and jumpscout_target(me) then cmd.in_jump = 0 end
        js_jumped = false
        jumpscout_off()
        return false
    end
    local _, _, vz = entity.get_prop(me, "m_vecVelocity")
    local apex = math.abs(vz) <= cvar.sv_gravity:get_float() * globals.tickinterval()
    if not js_active and not apex then return false end
    if not jumpscout_target(me) then jumpscout_off() return false end
    js_active, js_jumped = true, true
    hold(air_strafe, false); hold(bunny_hop, false); hold(quick_stop, false)
    air_stop(me, cmd)
    return true
end

local function force_shot(def, air_hc)
    if not sdk.rage_force_shot then return end
    if air_hc then return sdk.rage_force_shot(0, air_hc) end -- accuracy 0: always
    if not ui.get(fs_on) then return sdk.rage_force_shot(false) end
    local g = GROUP_OF[def] or "Other"
    sdk.rage_force_shot(ui.get(fs_acc[g]) / 100, ui.get(fs_hc[g]))
end

local function hide_shots_priority()
    if not (dt and hs) then return end
    local want = ui.get(hsp_on) and ui.get(hs) and ui.get(hs_key)
    if want then hold(dt, false) else release(dt) end
end

-- No fall damage: ballistic landing estimate (centre trace straight down) and a jumpbug on the landing tick.
-- ponytail: no hull trace / movement sim, so slopes and ledge edges can miss; a C++ CGameMovement sim fixes that.
local function fall_damage(speed)
    return math.max(0, speed - 580) * 100 / (1024 - 580) * cvar.sv_falldamage_scale:get_float()
end

local function no_fall_damage(cmd, me)
    if not ui.get(nfd_on) or on_ground(me) then return end
    local _, _, vz = entity.get_prop(me, "m_vecVelocity")
    if vz >= 0 then return end
    local x, y, z = entity.get_prop(me, "m_vecOrigin")
    local frac = client.trace_line(me, x, y, z, x, y, z - 4096)
    local floor = z - 4096 * frac
    if frac >= 1 then return end
    local g, ti = cvar.sv_gravity:get_float(), globals.tickinterval()
    local ticks, pz, v = 0, z, vz
    while pz > floor and ticks < 128 do
        v = v - g * ti
        pz = pz + v * ti
        ticks = ticks + 1
    end
    if ticks >= 128 or fall_damage(-v) < ui.get(nfd_thr) then return end
    if ticks <= 1 then cmd.in_duck, cmd.in_jump = 0, 1 else cmd.in_duck, cmd.in_jump = 1, 0 end
end

client.set_event_callback("setup_command", function(cmd)
    local me = entity.get_local_player()
    if not me or not entity.is_alive(me) then jumpscout_off() return end
    local def = weapon_def(me)
    hide_shots_priority()
    local jumping = jumpscout(cmd, me, def)
    force_shot(def, jumping and ui.get(js_hc) or nil)
    no_fall_damage(cmd, me)
end)

------------------------------------------------------------------ Smooth scope
local ZOOM = { [40] = { 40, 15 }, [38] = { 40, 15 }, [11] = { 40, 15 }, [9] = { 40, 10 }, [39] = { 54.5, 54.5 }, [8] = { 54.5, 54.5 } }
local spring = { value = nil, velocity = 0, time = 0, base = 90, weapon = nil }

client.set_event_callback("override_view", function(view)
    if not ui.get(ss_on) or not view.fov then spring.value = nil return end
    local me = entity.get_local_player()
    if not me or not entity.is_alive(me) then spring.value = nil return end
    local def, weapon = weapon_def(me)
    if weapon ~= spring.weapon then spring.value, spring.velocity, spring.weapon = nil, 0, weapon end
    local fov = view.fov
    if fov ~= fov or fov < 5 or fov > 170 then return end
    local zoom = scoped(me) and (entity.get_prop(weapon, "m_zoomLevel") or 0) or 0
    if zoom == 0 then spring.base = fov end
    local target = fov
    if zoom > 0 then
        local z = ZOOM[def] and ZOOM[def][math.min(zoom, 2)] or (zoom == 1 and 40 or 10)
        target = spring.base + (z - spring.base) * ui.get(ss_zoom) / 100
    end
    local now = globals.realtime()
    local T = ui.get(ss_time) / 100
    if spring.value == nil then spring.value, spring.velocity = target, 0 end
    -- critically damped spring, exact step (frame-rate independent)
    local w, dt = 8 / T, math.min(math.max(now - spring.time, 0), 0.1)
    local x0 = spring.value - target
    local k = (spring.velocity + w * x0) * dt
    local e = math.exp(-w * dt)
    spring.value, spring.velocity = target + (x0 + k) * e, (spring.velocity - w * k) * e
    if math.abs(spring.value - target) < 0.01 and math.abs(spring.velocity) < 0.1 then spring.value, spring.velocity = target, 0 end
    spring.time = now
    view.fov = spring.value
end)

------------------------------------------------------------------ Custom scope + model brightness
local scope_alpha = 0
local brightness_set = false

client.set_event_callback("paint", function()
    local v = ui.get(brightness)
    if v > 0 or brightness_set then cvar.r_modelAmbientMin:set_float(v * 0.05); brightness_set = v > 0 end
end)

-- paint_ui: after skeet's own features, so skeet's scope lines (Remove scope overlay) don't cover these
client.set_event_callback("paint_ui", function()
    if not ui.get(cs_on) then release(remove_scope) scope_alpha = 0 return end
    hold(remove_scope, true)
    local me = entity.get_local_player()
    if not me or not entity.is_alive(me) then scope_alpha = 0 return end
    local target = scoped(me) and 1 or 0
    scope_alpha = scope_alpha + (target - scope_alpha) * (1 - 0.95 ^ (globals.frametime() * 60))
    if target == 0 and scope_alpha < 0.002 then scope_alpha = 0 return end
    local r1, g1, b1, a1 = ui.get(cs_color)
    local r2, g2, b2, a2 = ui.get(cs_edge)
    if ui.get(cs_invert) then r1, g1, b1, a1, r2, g2, b2, a2 = r2, g2, b2, a2, r1, g1, b1, a1 end
    a1, a2 = math.floor(a1 * scope_alpha + 0.5), math.floor(a2 * scope_alpha + 0.5)
    local sw, sh = client.screen_size()
    local cx, cy = math.floor(sw / 2), math.floor(sh / 2)
    local inner, len = ui.get(cs_dist) + 12, ui.get(cs_len)
    if len <= 0 then return end
    renderer.gradient(cx, cy - inner - len, 1, len, r2, g2, b2, a2, r1, g1, b1, a1, false) -- top
    renderer.gradient(cx, cy + inner, 1, len, r1, g1, b1, a1, r2, g2, b2, a2, false)       -- bottom
    renderer.gradient(cx - inner - len, cy, len, 1, r2, g2, b2, a2, r1, g1, b1, a1, true)  -- left
    renderer.gradient(cx + inner, cy, len, 1, r1, g1, b1, a1, r2, g2, b2, a2, true)        -- right
end)

------------------------------------------------------------------ Discord status (raw IPC over the named pipe)
local ffi = require "ffi"
-- the sandbox has no ffi.load / ffi.C: kernel32 comes through skeetsdk.proc_address (madrillasense)
local k32 = (function()
    if not sdk.proc_address then return nil end
    local sigs = {
        CreateFileA = "void*(__stdcall*)(const char*, unsigned long, unsigned long, void*, unsigned long, unsigned long, void*)",
        WriteFile = "int(__stdcall*)(void*, const void*, unsigned long, unsigned long*, void*)",
        ReadFile = "int(__stdcall*)(void*, void*, unsigned long, unsigned long*, void*)",
        PeekNamedPipe = "int(__stdcall*)(void*, void*, unsigned long, unsigned long*, unsigned long*, unsigned long*)",
        CloseHandle = "int(__stdcall*)(void*)",
        GetCurrentProcessId = "unsigned long(__stdcall*)(void)",
    }
    local lib = {}
    for name, sig in pairs(sigs) do
        local address = sdk.proc_address("kernel32.dll", name)
        if not address then return nil end
        lib[name] = ffi.cast(sig, address)
    end
    return lib
end)()

local INVALID = ffi.cast("void*", -1)
local rpc = { pipe = nil, ready = false, handshake = 0, retry = 0, next = 0, nonce = 0, sent = nil, started = client.unix_time() }
local map_started, map_seen = nil, nil
local u32 = ffi.typeof("unsigned long[1]")

local function rpc_close()
    if rpc.pipe then k32.CloseHandle(rpc.pipe) end
    rpc.pipe, rpc.ready, rpc.sent = nil, false, nil
end

local function rpc_send(op, json)
    local header = ffi.new("uint32_t[2]", op, #json)
    local n = u32()
    if k32.WriteFile(rpc.pipe, header, 8, n, nil) == 0 or k32.WriteFile(rpc.pipe, json, #json, n, nil) == 0 or n[0] ~= #json then
        rpc_close()
        return false
    end
    return true
end

-- the next whole frame, if one is waiting: opcode, body
local function rpc_read()
    local header, avail = ffi.new("uint32_t[2]"), u32()
    if k32.PeekNamedPipe(rpc.pipe, header, 8, nil, avail, nil) == 0 then rpc_close() return end
    if avail[0] < 8 then return end
    local len = header[1]
    if len > 65536 then rpc_close() return end
    if avail[0] < 8 + len then return end
    local buf, n = ffi.new("char[?]", 8 + len), u32()
    if k32.ReadFile(rpc.pipe, buf, 8 + len, n, nil) == 0 then rpc_close() return end
    return header[0], ffi.string(buf + 8, len)
end

local function rpc_connect(now)
    if rpc.pipe then
        local op, body = rpc_read()
        if rpc.ready then
            if op == 2 then rpc_close() end
        elseif op then
            if op == 1 and body:find('"evt":"READY"', 1, true) then rpc.ready = true else rpc_close() end
        elseif now - rpc.handshake > 2 then
            rpc_close()
        end
        return
    end
    if now < rpc.retry then return end
    rpc.retry = now + 2
    for i = 0, 9 do
        local h = k32.CreateFileA("\\\\.\\pipe\\discord-ipc-" .. i, 0xC0000000, 0, nil, 3, 0, nil)
        if h ~= INVALID and h ~= nil then rpc.pipe = h break end
    end
    if not rpc.pipe then return end
    local id = ui.get(rpc_id):gsub("%D", "")
    rpc.handshake = now
    rpc_send(0, string.format('{"v":1,"client_id":"%s"}', id))
end

client.set_event_callback("level_init", function() map_started, map_seen = nil, nil end)

client.set_event_callback("paint_ui", function()
    if not ui.get(rpc_on) or not k32 then if rpc.pipe then rpc_close() end return end
    local now = globals.realtime()
    if now < rpc.next then return end
    rpc.next = now + (rpc.ready and 0.5 or 0.1)
    rpc_connect(now)
    if not rpc.ready then return end

    local me = entity.get_local_player()
    local map = globals.mapname()
    local details, state, start = "Menu", nil, rpc.started
    if me and map then
        map = (map:match("[^/\\]+$") or map):gsub('[%c"\\]', "")
        if map ~= map_seen then map_seen, map_started = map, client.unix_time() end
        details, start = map, map_started
        local pr = entity.get_player_resource()
        if pr then
            state = string.format("K/D: %d/%d", entity.get_prop(pr, "m_iKills", me) or 0, entity.get_prop(pr, "m_iDeaths", me) or 0)
        end
    end
    local key = details .. "|" .. (state or "") .. "|" .. start
    if key == rpc.sent then return end
    rpc.nonce = rpc.nonce + 1
    local json = string.format('{"cmd":"SET_ACTIVITY","nonce":"%d","args":{"pid":%d,"activity":{"type":0,"details":"%s"%s,"timestamps":{"start":%d}}}}',
        rpc.nonce, tonumber(k32.GetCurrentProcessId()), details, state and string.format(',"state":"%s"', state) or "", start)
    if rpc_send(1, json) then rpc.sent = key end
end)
ui.set_callback(rpc_on, function() sync_menu() if not ui.get(rpc_on) then rpc_close() end end)

------------------------------------------------------------------ shutdown
client.set_event_callback("shutdown", function()
    if sdk.rage_force_shot then sdk.rage_force_shot(false) end
    for item in pairs(held) do release(item) end
    if brightness_set then cvar.r_modelAmbientMin:set_float(0) end
    rpc_close()
end)
