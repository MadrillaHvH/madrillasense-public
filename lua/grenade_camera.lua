-- Grenade camera: a little picture-in-picture view of where the grenade you hold will land. The landing point is
-- skeet's own trajectory prediction (turn on skeet's grenade trajectory visual), the view is rendered by the
-- madrillasense skeet.dll (skeetsdk.grenade_camera). Copy into the CS:GO folder and load it from the LUA tab.

local enabled = ui.new_checkbox("VISUALS", "Other ESP", "Grenade camera")
local size = ui.new_slider("VISUALS", "Other ESP", "Grenade camera size", 128, 512, 256, true, "px")
local pos_x = ui.new_slider("VISUALS", "Other ESP", "Grenade camera x", 0, 100, 1, true, "%")
local pos_y = ui.new_slider("VISUALS", "Other ESP", "Grenade camera y", 0, 100, 33, true, "%")
local show_path = ui.new_checkbox("VISUALS", "Other ESP", "Grenade camera: trajectory")
local path_color = ui.new_color_picker("VISUALS", "Other ESP", "Grenade camera trajectory color", 120, 200, 255, 255)
local show_status = ui.new_checkbox("VISUALS", "Other ESP", "Grenade camera: status")
ui.set(show_path, true)

local camera = skeetsdk and skeetsdk.grenade_camera
if not camera then return print("grenade camera: needs the madrillasense skeet.dll with skeetsdk.grenade_camera") end
local camera_path = skeetsdk.grenade_camera_path

-- skeet's predicted path, projected into the box (0..1 from its top-left; "-" = behind the camera, breaks the line).
local function draw_path(x, y, s)
    local text = camera_path and camera_path()
    if not text then return end
    local r, g, b, a = ui.get(path_color)
    local px, py
    for point in text:gmatch("[^;]+") do
        local u, v = point:match("([%-%d%.]+) ([%-%d%.]+)")
        u, v = tonumber(u), tonumber(v)
        if u and v and u >= 0 and u <= 1 and v >= 0 and v <= 1 then
            local nx, ny = x + u * s, y + v * s
            if px then renderer.line(px, py, nx, ny, r, g, b, a) end
            px, py = nx, ny
        else
            px, py = nil, nil -- behind the camera or outside the box: the line breaks there
        end
    end
end

client.set_event_callback("paint", function()
    if not ui.get(enabled) then return end
    local lp = entity.get_local_player()
    if not (lp and entity.is_alive(lp)) then return end
    local w, h = client.screen_size()
    local s = ui.get(size)
    local x, y = math.floor(ui.get(pos_x) / 100 * (w - s)), math.floor(ui.get(pos_y) / 100 * (h - s))
    local showing, why = camera(x, y, s)
    if showing == 1 then
        renderer.rectangle(x - 1, y - 1, s + 2, 1, 0, 0, 0, 200) -- frame
        renderer.rectangle(x - 1, y + s, s + 2, 1, 0, 0, 0, 200)
        renderer.rectangle(x - 1, y, 1, s, 0, 0, 0, 200)
        renderer.rectangle(x + s, y, 1, s, 0, 0, 0, 200)
        if ui.get(show_path) then draw_path(x, y, s) end
        local cx, cy = x + s / 2, y + s / 2 -- the camera looks straight at the landing point
        renderer.line(cx - 6, cy, cx + 6, cy, 255, 255, 255, 220)
        renderer.line(cx, cy - 6, cx, cy + 6, 255, 255, 255, 220)
    elseif ui.get(show_status) and why and why ~= "" then
        renderer.text(x, y, 255, 200, 120, 255, "", 0, "grenade camera: " .. why)
    end
end)

-- Auto release: save the spot a grenade should land on (aim until the camera's crosshair / skeet's landing point is
-- there, press the hotkey), then hold attack: attack is let go on the tick skeet's predicted landing point comes within
-- the radius of a saved target for that grenade type, which throws it. Targets are kept per map. Stand still while it
-- aims: skeet predicts a release now, the game throws ~0.1 s later from wherever you are then.
local landing = skeetsdk.grenade_landing
local release_on = ui.new_checkbox("VISUALS", "Other ESP", "Grenade auto release")
local release_radius = ui.new_slider("VISUALS", "Other ESP", "Grenade auto release radius", 5, 100, 20, true, "u", 0.1)
local save_key = ui.new_hotkey("VISUALS", "Other ESP", "Grenade auto release: save target")

local names = { [43] = "flash", [44] = "HE", [45] = "smoke", [46] = "molotov", [47] = "decoy", [48] = "incendiary" }
local db_key = "madrilla_grenade_targets"
local targets = database.read(db_key) or {} -- map name -> { {x, y, z, id}, ... }
local function map_targets()
    local map = globals.mapname()
    if not map then return {} end
    targets[map] = targets[map] or {}
    return targets[map]
end
local function save() database.write(db_key, targets) end
ui.new_button("VISUALS", "Other ESP", "Grenade auto release: clear this map", function()
    targets[globals.mapname() or ""] = nil
    save()
    print("grenade auto release: cleared the targets on " .. tostring(globals.mapname()))
end)

-- Moves the saved spot (of the grenade you hold, else the decoy's) into the nearest corner, worked out from the map's
-- walls and props (a closed door counts) by madrillasense's skeet.dll. Stand near it so the door is networked, door shut.
ui.new_button("VISUALS", "Other ESP", "Grenade auto release: snap spot to corner", function()
    if not skeetsdk.snap_to_corner then return print("grenade auto release: needs the skeet.dll with snap_to_corner") end
    local id = select(4, landing()) or 47
    for _, t in ipairs(map_targets()) do
        if t[4] == id then
            local x, y, z = skeetsdk.snap_to_corner(t[1], t[2], t[3])
            if type(x) ~= "number" then return print("grenade auto release: no corner: " .. tostring(x)) end
            print(string.format("grenade auto release: %s spot moved %.1fu into the corner (%.1f %.1f %.1f)", names[id] or "?",
                math.sqrt((x - t[1]) ^ 2 + (y - t[2]) ^ 2 + (z - t[3]) ^ 2), x, y, z))
            t[1], t[2], t[3] = x, y, z
            return save()
        end
    end
    print("grenade auto release: no saved " .. (names[id] or "?") .. " spot on this map")
end)

-- Throws like Helper V3 (its var_0_200 / 201 / 205): a spot remembers where you stood, your view, duck and throw strength
-- when you saved it; skeet's prediction from there is exact, so throwing from the same stance lands on the dot.
--   lock: holding the grenade and looking at its dot (lock fov) engages; while engaged and not pressing movement keys,
--         you are walked onto the stand spot (full speed past 14 u, then speed = max(1.1 + duck * 10, dist * 9), no
--         pressing while 15 u/s too fast), duck and strength are set as saved, and the aim goes to the saved angles:
--         Legit eases the camera there, Rage leaves the camera and only puts them on the throw tick.
--   throw: on the spot (< 0.5 u), under 2 u/s, duck and strength as saved, attack held -> attack is let go. Until the
--         grenade is out every movement key is cleared (jump, walk too); on the throw tick (m_fThrowTime passed) the
--         saved angles go into the command with the packet choked; skeet's super toss, automatic grenade release,
--         faster grenade toss and strafe / air duck helpers are off meanwhile (they change throws) and restored after.
-- Spots saved before this have no stance: they only get the landing-radius release.
local lock_on = ui.new_checkbox("VISUALS", "Other ESP", "Grenade auto release: aim lock")
local lock_mode = ui.new_combobox("VISUALS", "Other ESP", "Grenade aim lock mode", "Legit", "Rage")
local lock_fov = ui.new_slider("VISUALS", "Other ESP", "Grenade aim lock fov", 1, 30, 8, true, "°")
local lock_speed = ui.new_slider("VISUALS", "Other ESP", "Grenade aim lock speed", 1, 100, 75, true, "%")

local function ref(tab, group, name) local ok, a = pcall(ui.reference, tab, group, name); return ok and a or nil end
local faster_toss = ref("MISC", "Settings", "Faster grenade toss")
local throw_settings = { -- skeet settings that change a throw: off while one is in progress (Helper V3's list)
    { ref("MISC", "Movement", "Air strafe"), false }, { ref("MISC", "Miscellaneous", "Automatic grenade release"), false },
    { ref("MISC", "Movement", "Easy strafe"), false }, { ref("MISC", "Movement", "Avoid collisions"), false },
    { ref("MISC", "Movement", "Air duck"), "Off" }, { ref("MISC", "Miscellaneous", "Super toss"), false },
    { faster_toss, false },
}
local held_settings = {}
local function hold(item, value)
    if item and held_settings[item] == nil then held_settings[item] = ui.get(item); ui.set(item, value) end
end
local function hold_settings() for _, s in ipairs(throw_settings) do hold(s[1], s[2]) end end
local function restore_settings()
    for item, value in pairs(held_settings) do ui.set(item, value) end
    held_settings = {}
end

local function norm_yaw(a) return (a + 180) % 360 - 180 end
local function strength_buttons(cmd, strength) -- Helper V3: 1 = left, 0.5 = both, 0 = right
    if strength == 1 then cmd.in_attack, cmd.in_attack2 = 1, 0
    elseif strength == 0.5 then cmd.in_attack, cmd.in_attack2 = 1, 1
    elseif strength == 0 then cmd.in_attack, cmd.in_attack2 = 0, 1 end
end
local function clear_movement(cmd) -- Helper V3 var_0_200
    cmd.in_forward, cmd.in_back, cmd.in_moveleft, cmd.in_moveright = 0, 0, 0, 0
    cmd.forwardmove, cmd.sidemove, cmd.in_jump, cmd.in_speed = 0, 0, 0, 0
end

local key_was_down = false
local warned_mouse = false
client.set_event_callback("paint", function()
    local down, _, key = ui.get(save_key)
    if down and (key == 1 or key == 2) then -- bound to the throw buttons: every throw would move the spot
        if not warned_mouse then print("grenade auto release: the save key is a mouse button you throw with; bind it to another key") end
        warned_mouse, down = true, false
    end
    if down and not key_was_down and landing then
        local x, y, z, id = landing()
        local lp = entity.get_local_player()
        local weapon = lp and entity.get_player_weapon(lp)
        if x and weapon then
            -- one spot per grenade type and map: saving again moves it
            local list = map_targets()
            for i = #list, 1, -1 do if list[i][4] == id then table.remove(list, i) end end
            local ox, oy, oz = entity.get_prop(lp, "m_vecAbsOrigin")
            local pitch, yaw = client.camera_angles()
            local strength = entity.get_prop(weapon, "m_flThrowStrength") or 1
            strength = strength > 0.75 and 1 or strength > 0.25 and 0.5 or 0
            table.insert(list, { x, y, z, id, stand = { ox, oy, oz }, pitch = pitch, yaw = yaw,
                duck = (entity.get_prop(lp, "m_flDuckAmount") or 0) > 0.5 and 1 or 0, strength = strength })
            save()
            print(string.format("grenade auto release: saved %s spot %.1f %.1f %.1f, thrown from %.1f %.1f %.1f at %.2f %.2f (strength %.1f) on %s",
                names[id] or tostring(id), x, y, z, ox, oy, oz, pitch, yaw, strength, globals.mapname()))
        else
            print("grenade auto release: no landing point (hold the grenade with skeet's grenade trajectory on)")
        end
    end
    key_was_down = down
    if not ui.get(release_on) then return end
    for _, t in ipairs(map_targets()) do
        local sx, sy = renderer.world_to_screen(t[1], t[2], t[3])
        if sx then
            renderer.circle(sx, sy, 0, 0, 0, 160, 4, 0, 1)
            renderer.circle(sx, sy, 255, 210, 80, 255, 3, 0, 1) -- line skeet's red landing dot up with this
            renderer.text(sx, sy - 14, 255, 210, 80, 220, "c-", 0, (names[t[4]] or "?"):upper())
        end
        if t.stand then -- where to stand
            local px, py = renderer.world_to_screen(t.stand[1], t.stand[2], t.stand[3])
            if px then renderer.circle_outline(px, py, 255, 210, 80, 200, 8, 0, 1, 2) end
        end
    end
end)

local seen = { text = "", fired_at = -1 }
local throwing -- { pitch, yaw, weapon, deadline } from the release until the grenade is out
local engaged  -- the spot being thrown, while the lock holds
local max_speed = 2 -- u/s (Helper V3)

local function target_for(id)
    for _, t in ipairs(map_targets()) do if t[4] == id then return t end end
end

local function held_grenade(lp)
    local weapon = lp and entity.is_alive(lp) and entity.get_player_weapon(lp)
    local id = weapon and bit.band(entity.get_prop(weapon, "m_iItemDefinitionIndex") or 0, 0xFFFF)
    if id and names[id] then return weapon, id end
end

local function release(cmd, weapon, pitch, yaw)
    cmd.in_attack, cmd.in_attack2 = 0, 0 -- let go: the game throws ~0.1 s later
    throwing = { pitch = pitch, yaw = yaw, weapon = weapon, deadline = globals.realtime() + 0.5 }
    hold_settings()
    seen.fired_at = globals.realtime()
end

client.set_event_callback("setup_command", function(cmd)
    local lp = entity.get_local_player()
    local weapon, id = held_grenade(lp)
    if throwing then
        if throwing.done or weapon ~= throwing.weapon or globals.realtime() > throwing.deadline then
            throwing, engaged = nil, nil -- it's out (or something interrupted it)
            restore_settings()
        else
            cmd.in_attack, cmd.in_attack2 = 0, 0
            clear_movement(cmd)
            local throw_time = entity.get_prop(weapon, "m_fThrowTime")
            if throw_time and throw_time > 0 and throw_time < globals.curtime() then -- the throw tick (Helper V3's check)
                cmd.pitch, cmd.yaw = throwing.pitch, throwing.yaw
                cmd.allow_send_packet = false
                throwing.done = true
            end
            seen.text = "release: waiting for the throw"
            return
        end
    end
    if not (ui.get(release_on) and weapon) then
        seen.text, engaged = "", nil
        restore_settings()
        return
    end
    local t = target_for(id)
    if not t then seen.text, engaged = "release: no saved " .. names[id] .. " spot here", nil; return end
    local attack = cmd.in_attack == 1 or cmd.in_attack2 == 1
    local pin = entity.get_prop(weapon, "m_bPinPulled") == 1
    local vx, vy = entity.get_prop(lp, "m_vecAbsVelocity")
    local speed = math.sqrt((vx or 0) ^ 2 + (vy or 0) ^ 2)

    -- a spot with a saved stance: Helper V3's way
    if t.stand and ui.get(lock_on) then
        local ox, oy, oz = entity.get_prop(lp, "m_vecAbsOrigin")
        local sx, sy, sz = t.stand[1], t.stand[2], t.stand[3]
        local dist2d = math.sqrt((sx - ox) ^ 2 + (sy - oy) ^ 2)
        if engaged ~= t or dist2d >= 64 then engaged = nil end
        if not engaged and dist2d < 64 then
            local pitch, yaw = client.camera_angles()
            local to_dot_yaw = math.deg(math.atan2(t[2] - oy, t[1] - ox))
            local to_dot_pitch = -math.deg(math.atan2(t[3] - (oz + 64), math.sqrt((t[1] - ox) ^ 2 + (t[2] - oy) ^ 2)))
            if math.sqrt(norm_yaw(to_dot_yaw - yaw) ^ 2 + (to_dot_pitch - pitch) ^ 2) <= ui.get(lock_fov) then engaged = t end
        end
        if engaged then
            hold(faster_toss, false) -- Helper V3 keeps it off while a location is active
            if t.duck == 1 then cmd.in_duck = 1 end
            if attack then strength_buttons(cmd, t.strength) end
            local pressing = cmd.in_forward == 1 or cmd.in_back == 1 or cmd.in_moveleft == 1 or cmd.in_moveright == 1
            local on_spot = dist2d < 0.5 and math.abs(sz - oz) < 5
            if not on_spot and not pressing then -- walk onto the stand spot (Helper V3 approach)
                local ax, ay = sx - ox, sy - oy
                local len = math.max(dist2d, 0.001)
                cmd.move_yaw = math.deg(math.atan2(ay + ay / len * 10, ax + ax / len * 10))
                cmd.in_speed, cmd.in_moveleft, cmd.in_moveright, cmd.sidemove = 0, 0, 0, 0
                if dist2d > 14 then
                    cmd.forwardmove, cmd.in_forward = 450, 1
                else
                    local want = math.min(450, math.max(1.1 + (entity.get_prop(lp, "m_flDuckAmount") or 0) * 10, dist2d * 9))
                    if speed >= math.min(250, want) + 15 then
                        cmd.forwardmove, cmd.in_forward = 0, 0
                    else
                        cmd.forwardmove, cmd.in_forward = math.max(6, speed >= math.min(250, want) and want * 0.9 or want), 1
                    end
                end
            end
            local duck_ok = (t.duck == 1) == ((entity.get_prop(lp, "m_flDuckAmount") or 0) > 0.5)
            local strength_ok = math.abs((entity.get_prop(weapon, "m_flThrowStrength") or 1) - t.strength) < 0.01
            seen.text = string.format("lock: %s | %.1fu to the spot | %s | attack %s | pin %s | duck %s | strength %s",
                ui.get(lock_mode), dist2d, speed < max_speed and "still" or string.format("moving %.0f u/s", speed),
                attack and "held" or "up", pin and "pulled" or "in", duck_ok and "ok" or "no", strength_ok and "ok" or "no")
            if on_spot and speed < max_speed and attack and pin and duck_ok and strength_ok then
                release(cmd, weapon, t.pitch, t.yaw)
                print("grenade auto release: thrown from the saved stance")
            end
            return
        end
    end
    restore_settings()

    -- no stance saved (or lock off): release when skeet's predicted landing reaches the dot
    local x, y, z, lid
    if landing then x, y, z, lid = landing() end
    if not x or lid ~= id then seen.text = "release: no landing point from skeet"; return end
    local d = math.sqrt((x - t[1]) ^ 2 + (y - t[2]) ^ 2 + (z - t[3]) ^ 2)
    local radius = ui.get(release_radius) / 10
    seen.text = string.format("release: %s spot %.1fu | attack %s | pin %s | %s | radius %.1f", names[id], d,
        attack and "held" or "up", pin and "pulled" or "in", speed < max_speed and "still" or string.format("moving %.0f u/s", speed), radius)
    if attack and pin and d <= radius and speed < max_speed then
        local pitch, yaw = client.camera_angles()
        release(cmd, weapon, pitch, yaw)
        print(string.format("grenade auto release: thrown, landing %.1fu from the saved spot", d))
    end
end)

-- Legit lock: ease the camera onto the saved angles (Helper V3: frametime * 15 * speed, slightly random).
client.set_event_callback("paint", function()
    if not engaged or throwing or ui.get(lock_mode) ~= "Legit" then return end
    local pitch, yaw = client.camera_angles()
    local dp, dy = engaged.pitch - pitch, norm_yaw(engaged.yaw - yaw)
    local dist = math.sqrt(dp * dp + dy * dy)
    if dist < 0.01 then return end
    local base = math.min(1, dist / 3) * 0.5
    local step = math.min(dist, (base + dist * (1 - base)) * globals.frametime() * 15 * ui.get(lock_speed) / 100)
    client.camera_angles(pitch + dp / dist * step * client.random_float(0.7, 1.2), norm_yaw(yaw + dy / dist * step * client.random_float(0.7, 1.2)))
end)

client.set_event_callback("paint", function()
    if seen.text == "" then return end
    local w, h = client.screen_size()
    local fired = globals.realtime() - seen.fired_at < 1
    renderer.text(w / 2, h / 2 + 60, fired and 120 or 255, 255, fired and 120 or 255, 230, "c", 0, fired and "release: THROWN" or seen.text)
end)

client.set_event_callback("shutdown", restore_settings)
