-- Duck peek: a real duck peek, not a fake duck. While the key is held you stay crouched. When an enemy is hittable for
-- min damage you stand up only as far as the shot needs (lowest eye height that hits), the ragebot shoots, and you
-- crouch again. The rise is choked with fake lag, so other players see as little of it as possible:
--   hidden  rise + shot + crouch back fit in one choke window: the whole peek goes out as one packet, others only
--           ever see you crouched (the shot still lands, the server runs every command)
--   split   it doesn't fit: the rise is choked, skeet sends on the shot, the crouch back is choked again
-- Stamina: on servers that block IN_BULLRUSH every duck / unduck press costs m_flDuckSpeed, and a slower duck speed
-- makes the rise and the crouch back take longer. The cost per press and the recovery rate are measured live from
-- your duck speed (nothing hardcoded per server), rise / fall times use the speed after the press, and no peek starts
-- if the two presses would leave you below "min duck speed": you stay crouched and it recovers.
-- Needs the madrillasense natives rage_hold_choke / rage_cmd_shoot_pos (shots from the right height mid-choke).
-- Don't hold this and the anti fake duck bypass key at once (they share the probe and the choke).
-- Copy into the CS:GO folder and load it from the LUA tab.

local toggle = ui.new_checkbox("RAGE", "Other", "Duck peek")
local key = ui.new_hotkey("RAGE", "Other", "Duck peek key", true)
local min_speed = ui.new_slider("RAGE", "Other", "Duck peek: min duck speed", 0, 8, 4, true)
-- Skeet's own Quick peek assist runs while the key is held: it brings you back after the shot (and draws its circle).
local with_quick_peek = ui.new_checkbox("RAGE", "Other", "Duck peek: with quick peek")
-- Keep skeet's double tap on (second shot, and the fast return with quick peek). Skeet limits fake lag while DT is
-- charged, so the rise is not choked in this mode ("dt"): others see you stand, but only to the lowest height that hits.
local with_double_tap = ui.new_checkbox("RAGE", "Other", "Duck peek: with double tap")
local indicator = ui.new_checkbox("RAGE", "Other", "Duck peek: indicator")
-- 3D: the eye point of the last peek and a line to what it found; 2D: duck speed bar with the cost of one peek.
local visuals = ui.new_checkbox("RAGE", "Other", "Duck peek: visuals")
local visual_color = ui.new_color_picker("RAGE", "Other", "Duck peek: visuals color", 120, 200, 255, 255)

local sdk = skeetsdk or {}
local hold_choke = sdk.rage_hold_choke or function() end
local cmd_shoot_pos = sdk.rage_cmd_shoot_pos or function() end
local sv_maxusrcmdprocessticks = cvar.sv_maxusrcmdprocessticks

local stand_eye, duck_eye = 64, 46               -- eye height above the origin standing / fully crouched
local heights = { 49, 52, 55, 58, 61, 64 }       -- eye heights tried, lowest first (crouched shots need no peek)
local trace_hitboxes = { 0, 2, 3, 5, 6 }         -- head, pelvis, stomach, lower / upper chest
local ideal_speed = 8
-- Duck speed lost per press until one has been measured. ponytail: guess, replaced by the live measurement.
local penalty, regen = 2.0, 0                    -- per press / per second, learned below

local function ref(...)
    for _, path in ipairs({ ... }) do
        local ok, item = pcall(ui.reference, path[1], path[2], path[3])
        if ok and item then return item end
    end
end
local min_damage = ref({ "RAGE", "Aimbot", "Minimum damage" })
local override_ok, override_on, override_key, override_value = pcall(ui.reference, "RAGE", "Aimbot", "Minimum damage override")
-- Double tap / hide shots shift ticks and break the choke: off while the key is held (DT stays on with "with double tap").
local double_tap = ref({ "RAGE", "Aimbot", "Double tap" }, { "RAGE", "Other", "Double tap" })
local hide_shots = ref({ "AA", "Other", "On shot anti-aim" })
local qp_ok, quick_peek, quick_peek_key = pcall(ui.reference, "RAGE", "Other", "Quick peek assist")
local qp_modes = { [0] = "Always on", "On hotkey", "Toggle", "Off hotkey" } -- ui.get(hotkey) mode index -> ui.set name
local qp_saved_mode -- the hotkey mode while we force "Always on"

local saved = {}
local function hold(item, value)
    if not item then return end
    if saved[item] == nil then saved[item] = ui.get(item) end
    ui.set(item, value)
end

-- The weapon's base damage from the last rage tick (0 on builds without it: Auto then needs 1).
local function weapon_damage() return sdk.rage_skeet_state and select(4, sdk.rage_skeet_state()) or 0 end
-- The min damage the ragebot uses right now (skeet: 0 = auto, 100 and up = HP + rest).
local function needed_damage(health)
    local v = min_damage and ui.get(min_damage) or 1
    if override_ok and override_value and ui.get(override_on) and ui.get(override_key) then v = ui.get(override_value) end
    if v == 0 then return math.min(health, math.max(1, weapon_damage() - 1)) end -- Auto, as rage_aimbot.cpp
    if v >= 100 then return health + v - 100 end -- HP + rest
    return math.min(v, health + 5)
end

-- n choked + 1 sent commands must fit sv_maxusrcmdprocessticks or the server drops the extra ones.
local function choke_budget()
    local max = sv_maxusrcmdprocessticks and sv_maxusrcmdprocessticks:get_int() or 16
    return math.min(14, math.max(max - 1, 2))
end

local function velocity(ent)
    local vx, vy, vz = entity.get_prop(ent, "m_vecVelocity")
    return vx or 0, vy or 0, vz or 0
end

-- Is any enemy hittable for min damage from eye height `eye` above the origin, `ahead` seconds from now?
-- Returns the eye point and the hitbox point that hit, or nothing.
local function hittable(lp, eye, ahead)
    local x, y, z = entity.get_prop(lp, "m_vecOrigin")
    if not x then return end
    local vx, vy = velocity(lp)
    x, y, z = x + vx * ahead, y + vy * ahead, z + eye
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
                    if damage and damage >= need then return { x, y, z, hx, hy, hz } end
                end
            end
        end
    end
end

local function duck_for(eye) return (stand_eye - eye) / (stand_eye - duck_eye) end
-- Ticks to go from duck amount `from` up to `to` / down to fully crouched (skeet_antiaim_re.md: released
-- d -= max(1.5, s) * dt, held d += 0.8 * s * dt).
local function rise_ticks(from, to, s) return math.ceil(math.max(from - to, 0) / (math.max(1.5, s) * globals.tickinterval())) end
local function fall_ticks(from, s) return math.ceil(math.max(1 - from, 0) / (0.8 * math.max(s, 0.1) * globals.tickinterval())) end

local function fire_delay(lp, curtime)
    local wpn = entity.get_player_weapon(lp)
    if not wpn or (entity.get_prop(wpn, "m_iClip1") or 0) <= 0 then return math.huge end
    local ready = math.max(entity.get_prop(lp, "m_flNextAttack") or 0, entity.get_prop(wpn, "m_flNextPrimaryAttack") or 0)
    return math.max(ready - curtime, 0)
end

-- state: "down" crouched and waiting, "rise" unducking to target_d, "fall" crouching back after the shot / abort
local active, engaged, state, mode, target_d, shot = false, false, "down", "", 1, false
local rise_count = 0 -- commands spent rising this peek (caps the rise in dt mode, where nothing is choked)
local prev_speed, prev_press -- duck speed seen last command, and whether that command changed IN_DUCK
local last_duck_button = 1
local plan, plan_time -- eye + target points of the last peek (visuals), and when it started

client.set_event_callback("aim_fire", function() if active and state == "rise" then shot = true end end)

local function release()
    if not engaged then return end
    engaged, state, shot = false, "down", false
    if sdk.duck_owner == "duck_peek" then sdk.duck_owner = nil end
    for item, v in pairs(saved) do ui.set(item, v) end
    saved = {}
    if qp_saved_mode then pcall(ui.set, quick_peek_key, qp_saved_mode); qp_saved_mode = nil end
    hold_choke(false)
    cmd_shoot_pos(false)
end

-- Quick peek assist on while the key is held: its checkbox through hold(), its hotkey forced to "Always on".
local function engage_quick_peek()
    if not (qp_ok and quick_peek and quick_peek_key and ui.get(with_quick_peek)) then return end
    hold(quick_peek, true)
    if not qp_saved_mode then
        local _, mode = ui.get(quick_peek_key)
        qp_saved_mode = qp_modes[mode] or "On hotkey"
        pcall(ui.set, quick_peek_key, "Always on")
    end
end

-- Stamina: the change in duck speed over the last command, split into the press cost and the recovery rate.
local function learn(speed)
    if prev_speed then
        local delta = speed - prev_speed
        if prev_press then
            local cost = -(delta - regen * globals.tickinterval())
            if cost >= 0 then penalty = penalty * 0.5 + cost * 0.5 end -- 0 on servers that honour IN_BULLRUSH
        elseif delta > 0 and speed < ideal_speed then
            regen = regen * 0.8 + delta / globals.tickinterval() * 0.2
        end
    end
    prev_speed = speed
end

local function set_duck(cmd, down)
    local b = down and 1 or 0
    cmd.in_duck = b
    prev_press = b ~= last_duck_button
    last_duck_button = b
end

client.set_event_callback("setup_command", function(cmd)
    local lp = entity.get_local_player()
    -- one duck script at a time: they save / restore the same settings and share rage_cmd_shoot_pos
    active = ui.get(toggle) and ui.get(key) and lp ~= nil and entity.is_alive(lp)
        and (sdk.duck_owner == nil or sdk.duck_owner == "duck_peek")
        and bit.band(entity.get_prop(lp, "m_fFlags") or 0, 1) ~= 0 -- on the ground
    if not active then
        release()
        prev_speed, prev_press = nil, false
        last_duck_button = (cmd.in_duck == 1 or cmd.in_duck == true) and 1 or 0
        return
    end
    engaged = true
    sdk.duck_owner = "duck_peek"
    local dt = ui.get(with_double_tap)
    if not dt then hold(double_tap, false) end
    hold(hide_shots, false)
    engage_quick_peek()
    cmd_shoot_pos(true)

    local curtime = globals.curtime()
    local d = entity.get_prop(lp, "m_flDuckAmount") or 1
    local speed = entity.get_prop(lp, "m_flDuckSpeed") or ideal_speed
    learn(speed)
    local choked, budget = cmd.chokedcommands, choke_budget()

    if state == "down" then
        set_duck(cmd, true)
        hold_choke(false)
        -- Start a peek only at the start of a packet, crouched, with stamina for both presses.
        local after = speed - penalty           -- duck speed while rising (the release press)
        if choked == 0 and d >= 0.95 and speed - 2 * penalty >= ui.get(min_speed) then
            for _, eye in ipairs(heights) do
                local to = duck_for(eye)
                local up = rise_ticks(d, to, after)
                local ahead = up * globals.tickinterval()
                local hit = up < budget and fire_delay(lp, curtime) == 0 and hittable(lp, eye, ahead)
                if hit then
                    local down = fall_ticks(to, after - penalty) -- the crouch press costs again
                    mode = dt and "dt" or up + 1 + down <= budget and "hidden" or "split"
                    state, target_d, shot, rise_count = "rise", to, false, 0
                    plan, plan_time = hit, curtime
                    plan.eye = eye
                    break
                end
            end
        end
    end

    if state == "rise" then
        if shot then
            state = "fall"
        elseif choked >= budget or rise_count >= budget then
            state = "fall" -- the ragebot didn't fire in time: forced send, crouch back
        else
            -- No hover at the target (each press costs stamina): keep rising until the shot, the window caps it.
            set_duck(cmd, false)
            rise_count = rise_count + 1
            if mode ~= "dt" then
                cmd.allow_send_packet = false
                hold_choke(mode == "hidden") -- hidden: keep the shot in this packet too
            end
        end
    end

    if state == "fall" then
        set_duck(cmd, true)
        if mode == "dt" then
            if d >= 0.99 then state = "down" end
        elseif d >= 0.99 or choked >= budget then
            cmd.allow_send_packet = true
            hold_choke(false)
            state = "down"
        else
            cmd.allow_send_packet = false
            hold_choke(true)
        end
    end
end)

local plan_show = 0.6 -- seconds the last peek's marker stays on screen

-- The last peek: a cross at the eye point it rose to and a line to the hitbox that hit.
local function draw_plan(r, g, b, a)
    if not plan or globals.curtime() - plan_time > plan_show then return end
    local fade = 1 - (globals.curtime() - plan_time) / plan_show
    local ex, ey = renderer.world_to_screen(plan[1], plan[2], plan[3])
    local tx, ty = renderer.world_to_screen(plan[4], plan[5], plan[6])
    if not (ex and tx) then return end
    a = math.floor(a * fade)
    renderer.line(ex - 5, ey, ex + 5, ey, r, g, b, a)
    renderer.line(ex, ey - 5, ex, ey + 5, r, g, b, a)
    renderer.line(ex, ey, tx, ty, r, g, b, a)
    renderer.text(ex, ey - 8, r, g, b, a, "cb", 0, string.format("+%d", plan.eye - duck_eye)) -- units above full crouch
end

-- Duck speed bar: fill = current speed / 8, a dark tick at the min duck speed, a dim part for the two presses one peek
-- costs (if the fill ends inside it, the next peek is refused).
local function draw_stamina(x, y, r, g, b, a, speed)
    local width, height = 120, 4
    renderer.rectangle(x - width / 2, y, width, height, 0, 0, 0, 150)
    local fill = math.max(math.min(speed / ideal_speed, 1), 0) * width
    local cost = math.min(2 * penalty / ideal_speed * width, fill)
    renderer.rectangle(x - width / 2, y, fill - cost, height, r, g, b, a)
    renderer.rectangle(x - width / 2 + fill - cost, y, cost, height, r, g, b, math.floor(a * 0.35))
    local mx = x - width / 2 + ui.get(min_speed) / ideal_speed * width
    renderer.rectangle(mx, y - 2, 1, height + 4, 255, 80, 80, 255)
end

-- Indicator position (text + duck speed bar), in thousandths of the screen so it survives a resolution change.
-- Hidden sliders, so it is saved with the config. Drag it with the left mouse button while the menu is open.
local pos_x = ui.new_slider("RAGE", "Other", "Duck peek: indicator x", 0, 1000, 500)
local pos_y = ui.new_slider("RAGE", "Other", "Duck peek: indicator y", 0, 1000, 530)
ui.set_visible(pos_x, false)
ui.set_visible(pos_y, false)
local box_w, box_h = 260, 26 -- grab area around the indicator's centre
local drag_dx, drag_dy -- mouse offset from the centre while dragging, nil otherwise

local function drag(w, h)
    local cx, cy = ui.get(pos_x) / 1000 * w, ui.get(pos_y) / 1000 * h
    if not (ui.is_menu_open() and client.key_state(0x01)) then drag_dx = nil; return cx, cy end
    local mx, my = ui.mouse_position()
    if not drag_dx then
        if math.abs(mx - cx) > box_w / 2 or my < cy - 8 or my > cy + box_h - 8 then return cx, cy end
        drag_dx, drag_dy = mx - cx, my - cy
    end
    cx = math.min(math.max(mx - drag_dx, 0), w)
    cy = math.min(math.max(my - drag_dy, 0), h)
    ui.set(pos_x, math.floor(cx / w * 1000 + 0.5))
    ui.set(pos_y, math.floor(cy / h * 1000 + 0.5))
    return cx, cy
end

client.set_event_callback("paint", function()
    local menu = ui.is_menu_open()
    if not (active or (menu and ui.get(toggle))) then drag_dx = nil; return end
    local lp = entity.get_local_player()
    local speed = lp and entity.get_prop(lp, "m_flDuckSpeed") or 0
    local w, h = client.screen_size()
    local x, y = drag(w, h)
    local up = active and state ~= "down"
    if menu and (ui.get(indicator) or ui.get(visuals)) then -- grab area, so you can see what to drag
        renderer.rectangle(x - box_w / 2, y - 8, box_w, box_h, 255, 255, 255, drag_dx and 40 or 15)
    end
    if ui.get(indicator) then
        renderer.text(x, y, up and 120 or 255, up and 255 or 200, 80, 255, "cb", 0,
            string.format("%s%s  speed %.1f  -%.1f/press  +%.1f/s", (active and state or "down"):upper(),
                up and (" " .. mode) or "", speed, penalty, regen))
    end
    if ui.get(visuals) then
        local r, g, b, a = ui.get(visual_color)
        if active then draw_plan(r, g, b, a) end
        draw_stamina(x, y + 12, r, g, b, a, speed)
    end
end)

client.set_event_callback("shutdown", release)
