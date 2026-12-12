-- Persistence AA: the anti-aim builder of "persistence" (Neverlose Lua, Persistence_opensource.lua build 22), ported onto
-- skeet's own AA items. Every command it works out the yaw / body yaw / pitch persistence would ask Neverlose for and
-- writes them into skeet's Yaw (180 + offset), Yaw jitter (Off), Body yaw (Static +-), Yaw base, Pitch, Freestanding and
-- Fake lag limit; your own values come back when it's off or unloaded (same hold/release as anti_neverlose.lua).
-- Sources (lines in Persistence_opensource.lua): builder tick L12407, yaw L15059, timing L14125, sway L13650,
-- body L10653, defensive tick L12239, safehead L12652, warmup / round end L12997, UI L144916.
-- Not ported: On peek state, body yaw limits (skeet always drags the feet to the clamp), Freestanding "Peek Real",
-- defensive flick / airlag / teleporter (need a forced tickbase shift: C++), extended yaw, leg breaker / pitch on land.
-- Don't run it together with Better Aesthetic's builder or Anti neverlose: they write the same skeet items.

local function refs(tab, group, name)
    local ok, a, b, c = pcall(ui.reference, tab, group, name)
    if ok then return a, b, c end
end

local r = {}
r.pitch_mode, r.pitch_value = refs("AA", "Anti-aimbot angles", "Pitch")
r.yaw_base = refs("AA", "Anti-aimbot angles", "Yaw base")
r.yaw_mode, r.yaw_value = refs("AA", "Anti-aimbot angles", "Yaw")
r.jit_mode, r.jit_value = refs("AA", "Anti-aimbot angles", "Yaw jitter")
r.body_mode, r.body_value = refs("AA", "Anti-aimbot angles", "Body yaw")
r.fs_body = refs("AA", "Anti-aimbot angles", "Freestanding body yaw")
r.fs = refs("AA", "Anti-aimbot angles", "Freestanding")
r.fl_limit = refs("AA", "Fake lag", "Limit")
local slow, slow_key = refs("AA", "Other", "Slow motion")
local dt, dt_key = refs("RAGE", "Aimbot", "Double tap")
local hs, hs_key = refs("AA", "Other", "On shot anti-aim")
if not (r.yaw_mode and r.yaw_value and r.body_mode and r.body_value and r.yaw_base and r.jit_mode and r.pitch_mode) then
    return print("persistence aa: AA menu items not found")
end

-- write order: a mode before its value (skeet keeps one offset per mode); released in reverse
local ORDER = { "yaw_base", "yaw_mode", "yaw_value", "jit_mode", "jit_value", "body_mode", "body_value", "fs_body", "fs",
    "pitch_mode", "pitch_value", "fl_limit" }
local saved = {}
local function apply(want)
    for _, k in ipairs(ORDER) do
        local item, v = r[k], want[k]
        if item and v ~= nil then
            if saved[k] == nil then saved[k] = ui.get(item) end
            if ui.get(item) ~= v then ui.set(item, v) end
        end
    end
    for i = #ORDER, 1, -1 do
        local k = ORDER[i]
        if want[k] == nil and saved[k] ~= nil then ui.set(r[k], saved[k]); saved[k] = nil end
    end
end

---------------------------------------------------------------------------------------------------------------- menu
local TAB, BOX = "AA", "Anti-aimbot angles"
local STATES = { "Global", "Stand", "Walk", "Move", "Crouch", "Crouch Move", "Air", "Air Crouch" }
local tips = {}
local function tip(name, text) tips[#tips + 1] = { TAB .. "/" .. BOX .. "/" .. name, text } end
local function el(fn, name, text, ...)
    local e = fn(TAB, BOX, name, ...)
    tip(name, text)
    return e
end

local master = el(ui.new_checkbox, "Persistence AA", "Persistence's anti-aim builder. Drives skeet's Yaw, Yaw jitter, Body yaw, Yaw base, Pitch and Freestanding while on; your values come back when off.")
local section = el(ui.new_combobox, "Section\npaa", "Builder: yaw / body yaw per movement state. Defensive: angles while skeet's tickbase shift holds you back. Additions: manual yaw, E, anti-backstab and the rest.", "Builder", "Defensive", "Additions")
local state_sel = el(ui.new_combobox, "State\npaa", "Movement state to edit. A state that isn't enabled uses Global.", unpack(STATES))

local B, D = {}, {}
for _, s in ipairs(STATES) do
    local k = "\nb_" .. s
    local b = {}
    if s ~= "Global" then b.enable = el(ui.new_checkbox, "Enable" .. k, "Use these settings while " .. s:lower() .. "; off = Global.") end
    b.yaw = el(ui.new_multiselect, "Yaw" .. k, "L/R: alternate between Left and Right on each flip (Timing). Offset: add a fixed offset. Both: added together.", "L/R", "Offset")
    b.left = el(ui.new_slider, "Left" .. k, "Yaw offset on the left side.", -180, 180, -20, true, "°")
    b.right = el(ui.new_slider, "Right" .. k, "Yaw offset on the right side.", -180, 180, 20, true, "°")
    b.offset = el(ui.new_slider, "Offset" .. k, "Fixed yaw offset (0 = backwards).", -180, 180, 0, true, "°")
    b.rand_sides = el(ui.new_slider, "Randomize sides" .. k, "Adds up to +-this to Left / Right, re-rolled on every flip. 0 = off.", 0, 60, 0, true, "°")
    b.mod = el(ui.new_combobox, "Yaw modifier" .. k, "Jitter: +-Amount. X-ways: cycle through Ways angles spread over +-Angle. Sway: glide between Min and Max at Speed.", "None", "Jitter", "X-ways", "Sway")
    b.amount = el(ui.new_slider, "Amount" .. k, "Jitter size: the yaw goes +Amount and -Amount.", 0, 180, 30, true, "°")
    b.rand_amount = el(ui.new_slider, "Randomize amount" .. k, "Adds up to +-this to the jitter / X-ways angle on each flip. 0 = off.", 0, 60, 0, true, "°")
    b.ways = el(ui.new_slider, "Ways" .. k, "Number of X-ways angles.", 2, 7, 3, true)
    b.angle = el(ui.new_slider, "Angle" .. k, "X-ways spread: angles evenly from -Angle to +Angle.", 0, 180, 45, true, "°")
    b.sway_min = el(ui.new_slider, "Min" .. k, "Sway lower bound.", -180, 180, -30, true, "°")
    b.sway_max = el(ui.new_slider, "Max" .. k, "Sway upper bound.", -180, 180, 30, true, "°")
    b.sway_speed = el(ui.new_slider, "Speed" .. k, "Sway speed.", 1, 60, 8, true, "°/t")
    b.timing = el(ui.new_combobox, "Timing" .. k, "When L/R, the modifier and Body yaw Delay flip. Packet: every sent packet. Ticks: every Delay ticks. Random: every Delay..Max delay ticks.", "Packet", "Ticks", "Random")
    b.delay = el(ui.new_slider, "Delay" .. k, "Ticks between flips.", 1, 24, 2, true, "t")
    b.delay_max = el(ui.new_slider, "Max delay" .. k, "Random: upper bound of the delay.", 1, 24, 6, true, "t")
    b.freeze = el(ui.new_slider, "Freeze chance" .. k, "Chance that a flip holds its side for Freeze for ticks.", 0, 100, 0, true, "%")
    b.freeze_for = el(ui.new_slider, "Freeze for" .. k, "How long a freeze holds.", 1, 24, 4, true, "t")
    b.body = el(ui.new_combobox, "Body yaw" .. k, "Desync. Always on, Random (on or off, re-rolled per side) or Delay (toggled by Timing). Sets skeet's Body yaw to Static +-.", "Off", "Always on", "Random", "Delay")
    b.body_jitter = el(ui.new_checkbox, "Jitter" .. k, "Body yaw side follows the yaw side (L/R, else the modifier).")
    b.inverter = el(ui.new_checkbox, "Inverter" .. k, "Flips the body yaw side.")
    b.body_fs = el(ui.new_combobox, "Freestanding" .. k, "Peek Fake: skeet's Freestanding body yaw (real head behind cover, needs Yaw Base At target). Peek Real isn't ported.", "Off", "Peek Fake")
    B[s] = b

    k = "\nd_" .. s
    local d = {}
    d.enable = el(ui.new_checkbox, "Defensive" .. k, "Other angles while skeet's tickbase shift holds you back (DT / hide shots in Defensive mode). Those ticks are what other players don't see lag compensated.")
    d.triggers = el(ui.new_multiselect, "Triggers" .. k, "Only while these are on.", "Double tap", "Hide shots")
    d.pitch = el(ui.new_combobox, "Pitch" .. k, "Static: Angle. Switch: Up / Down every tick. Spin: glide Up..Down. Random: anywhere in Up..Down. Negative is up.", "Off", "Static", "Switch", "Spin", "Random")
    d.pitch_angle = el(ui.new_slider, "Angle" .. k, "Static pitch.", -89, 89, -89, true, "°")
    d.pitch_up = el(ui.new_slider, "Up angle" .. k, "Switch / Spin / Random: upper pitch.", -89, 89, -89, true, "°")
    d.pitch_down = el(ui.new_slider, "Down angle" .. k, "Switch / Spin / Random: lower pitch.", -89, 89, 89, true, "°")
    d.pitch_speed = el(ui.new_slider, "Speed" .. k, "Spin pitch speed.", 1, 60, 15, true, "°/t")
    d.yaw = el(ui.new_combobox, "Yaw" .. k, "Static: Value. Spinbot: spin at Spin Speed. Jitter: Left / Right every tick. Random: any yaw.", "Off", "Static", "Spinbot", "Jitter", "Random")
    d.yaw_value = el(ui.new_slider, "Value" .. k, "Static yaw offset (0 = backwards).", -180, 180, 180, true, "°")
    d.yaw_left = el(ui.new_slider, "Left" .. k, "Jitter left offset.", -180, 180, -90, true, "°")
    d.yaw_right = el(ui.new_slider, "Right" .. k, "Jitter right offset.", -180, 180, 90, true, "°")
    d.spin_speed = el(ui.new_slider, "Spin Speed" .. k, "Spinbot speed.", 1, 60, 20, true, "°/t")
    D[s] = d
end

local add = {}
add.base = el(ui.new_combobox, "Yaw Base\npaa", "At target: yaw relative to the nearest enemy. Local view: relative to your camera.", "At target", "Local view")
add.m_left = el(ui.new_hotkey, "Manual yaw: left", "Face left (Local view, no modifier). Set the key to Toggle to keep it.")
add.m_right = el(ui.new_hotkey, "Manual yaw: right", "Face right.")
add.m_back = el(ui.new_hotkey, "Manual yaw: back", "Face backwards from your camera.")
add.m_forward = el(ui.new_hotkey, "Manual yaw: forward", "Face where you look.")
add.no_def_manual = el(ui.new_checkbox, "Disable Defensive AA on Manual", "No defensive angles while a manual yaw or freestanding is active.")
add.e = el(ui.new_combobox, "E Interaction", "Legit AA: holding E keeps desync with your real looking forward and pitch off (E still works on the bomb). Disable \"E\": E does nothing (except the bomb).", "Default", "Legit AA", "Disable \"E\"")
add.fs_disable = el(ui.new_multiselect, "Disable FS on", "Turns skeet's Freestanding off in these states (and during manual yaw).", unpack(STATES, 2))
add.fl_rand = el(ui.new_checkbox, "Random Fakelag", "New random fake lag limit between Min and Max every sent packet.")
add.fl_min = el(ui.new_slider, "Min\nfl", "Lowest fake lag limit.", 1, 15, 8, true, "t")
add.fl_max = el(ui.new_slider, "Max\nfl", "Highest fake lag limit.", 1, 15, 14, true, "t")
add.backstab = el(ui.new_checkbox, "Anti-backstab", "Faces an enemy holding a knife within Range so he can't stab your back.")
add.backstab_range = el(ui.new_slider, "Range\nbs", "Anti-backstab distance.", 100, 500, 250, true, "u")
add.safehead = el(ui.new_multiselect, "Safehead", "In air crouch with a knife / taser: yaw backwards, no modifier, pitch down, freestanding off.", "Knife air crouch", "Taser air crouch")
add.safehead_no_def = el(ui.new_checkbox, "Disable Defensive AA\nsh", "No defensive angles during safehead.")
add.warmup = el(ui.new_combobox, "WarmUp", "AA during warmup. Static: backwards, pitch down. Spin: 24°/command. Legit: pitch off, random yaw and pitch.", "Default", "Static", "Spin", "Legit")
add.round_end = el(ui.new_combobox, "On Round End", "AA after the round ends, until the next one starts.", "Default", "Static", "Spin", "Legit")

if skeetsdk and skeetsdk.set_tooltip then
    for _, t in ipairs(tips) do skeetsdk.set_tooltip(t[1], t[2]) end
end

local function has(t, v)
    for _, x in ipairs(t) do if x == v then return true end end
    return false
end

local SKEET_DRIVEN = { "yaw_base", "yaw_mode", "yaw_value", "jit_mode", "jit_value", "body_mode", "body_value" }
local function update_visibility()
    local on = ui.get(master)
    local sec, st = ui.get(section), ui.get(state_sel)
    ui.set_visible(section, on)
    ui.set_visible(state_sel, on and sec ~= "Additions")
    for _, s in ipairs(STATES) do
        local b, show = B[s], on and sec == "Builder" and s == st
        local en = show and (s == "Global" or ui.get(b.enable))
        if b.enable then ui.set_visible(b.enable, show) end
        local yaw, mod, timing, body = ui.get(b.yaw), ui.get(b.mod), ui.get(b.timing), ui.get(b.body)
        local lr = has(yaw, "L/R")
        ui.set_visible(b.yaw, en)
        ui.set_visible(b.left, en and lr); ui.set_visible(b.right, en and lr); ui.set_visible(b.rand_sides, en and lr)
        ui.set_visible(b.offset, en and has(yaw, "Offset"))
        ui.set_visible(b.mod, en)
        ui.set_visible(b.amount, en and mod == "Jitter")
        ui.set_visible(b.rand_amount, en and (mod == "Jitter" or mod == "X-ways"))
        ui.set_visible(b.ways, en and mod == "X-ways"); ui.set_visible(b.angle, en and mod == "X-ways")
        ui.set_visible(b.sway_min, en and mod == "Sway"); ui.set_visible(b.sway_max, en and mod == "Sway")
        ui.set_visible(b.sway_speed, en and mod == "Sway")
        ui.set_visible(b.timing, en)
        ui.set_visible(b.delay, en and timing ~= "Packet"); ui.set_visible(b.delay_max, en and timing == "Random")
        ui.set_visible(b.freeze, en); ui.set_visible(b.freeze_for, en and ui.get(b.freeze) > 0)
        ui.set_visible(b.body, en)
        ui.set_visible(b.body_jitter, en and body ~= "Off"); ui.set_visible(b.inverter, en and body ~= "Off")
        ui.set_visible(b.body_fs, en and body ~= "Off")

        local d, dshow = D[s], on and sec == "Defensive" and s == st
        local den = dshow and ui.get(d.enable)
        local p, y = ui.get(d.pitch), ui.get(d.yaw)
        ui.set_visible(d.enable, dshow)
        ui.set_visible(d.triggers, den); ui.set_visible(d.pitch, den); ui.set_visible(d.yaw, den)
        ui.set_visible(d.pitch_angle, den and p == "Static")
        ui.set_visible(d.pitch_up, den and (p == "Switch" or p == "Spin" or p == "Random"))
        ui.set_visible(d.pitch_down, den and (p == "Switch" or p == "Spin" or p == "Random"))
        ui.set_visible(d.pitch_speed, den and p == "Spin")
        ui.set_visible(d.yaw_value, den and y == "Static")
        ui.set_visible(d.yaw_left, den and y == "Jitter"); ui.set_visible(d.yaw_right, den and y == "Jitter")
        ui.set_visible(d.spin_speed, den and y == "Spinbot")
    end
    local a = on and sec == "Additions"
    for name, e in pairs(add) do ui.set_visible(e, a) end
    ui.set_visible(add.fl_min, a and ui.get(add.fl_rand)); ui.set_visible(add.fl_max, a and ui.get(add.fl_rand))
    ui.set_visible(add.backstab_range, a and ui.get(add.backstab))
    ui.set_visible(add.safehead_no_def, a and #ui.get(add.safehead) > 0)
    for _, k in ipairs(SKEET_DRIVEN) do if r[k] then ui.set_visible(r[k], not on) end end
end

local function hook_visibility(e) ui.set_callback(e, update_visibility) end
hook_visibility(master); hook_visibility(section); hook_visibility(state_sel)
for _, s in ipairs(STATES) do
    local b, d = B[s], D[s]
    for _, e in ipairs({ b.enable, b.yaw, b.mod, b.timing, b.freeze, b.body, d.enable, d.pitch, d.yaw }) do
        if e then hook_visibility(e) end
    end
end
hook_visibility(add.fl_rand); hook_visibility(add.backstab); hook_visibility(add.safehead)
update_visibility()

------------------------------------------------------------------------------------------------------------- runtime
local function normalize(a) a = (a + 180) % 360 - 180; return a end
local function round(a) return math.floor(normalize(a) + 0.5) end
local function rand_pm(x) return x > 0 and client.random_float(-x, x) or 0 end

-- persistence/features/antiaim/builder/timing (L14125): flips only on the first command of a choke cycle
local function new_timer() return { side = false, last = nil, delay = nil, frozen = 0 } end
local function step(t, b, tick, packet)
    if t.last == nil or tick < t.last then t.last = tick end
    if not packet or tick < t.frozen then return t.side, false end
    local mode = ui.get(b.timing)
    if mode ~= "Packet" then
        local lo = math.max(1, ui.get(b.delay))
        local hi = math.max(lo, ui.get(b.delay_max))
        local d = lo
        if mode == "Random" then
            if not t.delay or t.delay < lo or t.delay > hi then t.delay = client.random_int(lo, hi) end
            d = t.delay
        end
        if tick - t.last < d then return t.side, false end
        if mode == "Random" then t.delay = client.random_int(lo, hi) end
    end
    t.side, t.last = not t.side, tick
    local freeze = ui.get(b.freeze)
    if freeze > 0 and client.random_int(1, 100) <= freeze then t.frozen = tick + ui.get(b.freeze_for) end
    return t.side, true
end

local rt
local function reset()
    rt = { side = new_timer(), mod = new_timer(), body = new_timer(), rand_side = 0, rand_mod = 0, xway = 1,
        sway = nil, sway_dir = 1, sway_tick = 0, body_random = nil, body_side = nil }
end
reset()

-- persistence/features/antiaim/builder/motion sway (L13650): triangle wave between min and max at speed deg/tick
local function sway(lo, hi, speed, tick)
    if lo > hi then lo, hi = hi, lo end
    if rt.sway == nil or rt.sway < lo or rt.sway > hi then rt.sway, rt.sway_dir, rt.sway_tick = lo, 1, tick end
    local dt = tick - rt.sway_tick
    if dt > 0 then
        rt.sway_tick = tick
        local v = rt.sway + rt.sway_dir * speed * dt
        if v >= hi then v, rt.sway_dir = hi - (v - hi), -1 elseif v <= lo then v, rt.sway_dir = lo + (lo - v), 1 end
        rt.sway = math.max(lo, math.min(hi, v))
    end
    return rt.sway
end

-- builder yaw (L15128): returns the yaw offset and the side the body yaw jitter follows
local function builder_yaw(b, tick, packet)
    local yaw_sel = ui.get(b.yaw)
    local lr, off = has(yaw_sel, "L/R"), has(yaw_sel, "Offset")
    local yaw, side = 0, rt.side.side
    if lr then
        local s, flipped = step(rt.side, b, tick, packet)
        if flipped then rt.rand_side = rand_pm(ui.get(b.rand_sides)) end
        side = s
        yaw = (s and ui.get(b.right) or ui.get(b.left)) + rt.rand_side
    end
    if off then yaw = yaw + ui.get(b.offset) end

    local mod, mside = ui.get(b.mod), nil
    if mod == "Jitter" then
        local s, flipped = step(rt.mod, b, tick, packet)
        if flipped then rt.rand_mod = rand_pm(ui.get(b.rand_amount)) end
        local amt = ui.get(b.amount) + rt.rand_mod
        yaw, mside = yaw + (s and amt or -amt), s
    elseif mod == "X-ways" then
        local ways = ui.get(b.ways)
        local _, flipped = step(rt.mod, b, tick, packet)
        if flipped or rt.xway > ways then
            rt.xway = rt.xway % ways + 1
            rt.rand_mod = rand_pm(ui.get(b.rand_amount))
        end
        local spread = ui.get(b.angle)
        yaw = yaw - spread + 2 * spread * (rt.xway - 1) / (ways - 1) + rt.rand_mod
        mside = rt.xway % 2 == 0
    elseif mod == "Sway" then
        local v = sway(ui.get(b.sway_min), ui.get(b.sway_max), ui.get(b.sway_speed), tick)
        yaw, mside = yaw + v, v >= 0
    end
    if not lr and mside ~= nil then side = mside end
    return yaw, side
end

-- builder body (L10850): skeet Body yaw Static +-60, or Off
local function builder_body(b, want, side, tick, packet)
    local mode = ui.get(b.body)
    if mode == "Off" then want.body_mode = "Off"; return end
    if rt.body_side ~= side then rt.body_side, rt.body_random = side, nil end
    local on = true
    if mode == "Random" then
        if rt.body_random == nil then rt.body_random = client.random_int(0, 1) == 1 end
        on = rt.body_random
    elseif mode == "Delay" then
        on = step(rt.body, b, tick, packet)
    end
    if not on then want.body_mode = "Off"; return end
    local inv = ui.get(b.inverter)
    if ui.get(b.body_jitter) then inv = (not side) ~= inv end
    want.body_mode, want.body_value = "Static", inv and -60 or 60
    if r.fs_body then want.fs_body = ui.get(b.body_fs) == "Peek Fake" end
end

local function defensive_angles(d, want, tick)
    local p = ui.get(d.pitch)
    if p == "Static" then want.pitch_mode, want.pitch_value = "Custom", ui.get(d.pitch_angle)
    elseif p ~= "Off" then
        local up, down = ui.get(d.pitch_up), ui.get(d.pitch_down)
        local v
        if p == "Switch" then v = tick % 2 == 0 and up or down
        elseif p == "Random" then v = client.random_int(math.min(up, down), math.max(up, down))
        else -- Spin: triangle between up and down
            local span = math.abs(down - up)
            local ph = span > 0 and (tick * ui.get(d.pitch_speed)) % (2 * span) or 0
            v = math.min(up, down) + (ph <= span and ph or 2 * span - ph)
        end
        want.pitch_mode, want.pitch_value = "Custom", math.floor(v + 0.5)
    end
    local y = ui.get(d.yaw)
    if y == "Static" then want.yaw_value = round(ui.get(d.yaw_value))
    elseif y == "Spinbot" then want.yaw_value = round(tick * ui.get(d.spin_speed))
    elseif y == "Jitter" then want.yaw_value = round(tick % 2 == 0 and ui.get(d.yaw_left) or ui.get(d.yaw_right))
    elseif y == "Random" then want.yaw_value = client.random_int(-180, 180) end
    if y ~= "Off" then want.jit_mode = "Off" end
end

local function get_state(me, cmd)
    local flags = entity.get_prop(me, "m_fFlags") or 0
    local air = bit.band(flags, 1) == 0 or cmd.in_jump == 1
    local duck = (entity.get_prop(me, "m_flDuckAmount") or 0) > 0.7 or cmd.in_duck == 1
    local vx, vy = entity.get_prop(me, "m_vecVelocity")
    local moving = math.sqrt((vx or 0) ^ 2 + (vy or 0) ^ 2) > 5
    if air then return duck and "Air Crouch" or "Air" end
    if duck then return moving and "Crouch Move" or "Crouch" end
    if moving and slow and ui.get(slow) and ui.get(slow_key) then return "Walk" end
    return moving and "Move" or "Stand"
end

local function manual_yaw()
    if ui.get(add.m_left) then return -90 end
    if ui.get(add.m_right) then return 90 end
    if ui.get(add.m_back) then return 0 end
    if ui.get(add.m_forward) then return 180 end
end

local function weapon_class(p)
    local w = entity.get_player_weapon(p)
    return w and entity.get_classname(w)
end

-- the closest enemy holding a knife within range: world yaw towards him
local function knife_threat(me)
    local mx, my, mz = entity.get_origin(me)
    local range, best, best_d = ui.get(add.backstab_range), nil, math.huge
    for _, p in ipairs(entity.get_players(true)) do
        local c = weapon_class(p)
        if c == "CKnife" or c == "CKnifeGG" then
            local x, y, z = entity.get_origin(p)
            local d = x and math.sqrt((x - mx) ^ 2 + (y - my) ^ 2 + (z - mz) ^ 2)
            if d and d < range and d < best_d then best, best_d = math.deg(math.atan2(y - my, x - mx)), d end
        end
    end
    return best
end

-- E on the bomb (carrying it in a bomb site / near the planted one) must keep working
local function bomb_use(me)
    if weapon_class(me) == "CC4" then return true end
    local mx, my, mz = entity.get_origin(me)
    for _, c4 in ipairs(entity.get_all("CPlantedC4")) do
        local x, y, z = entity.get_origin(c4)
        if x and (x - mx) ^ 2 + (y - my) ^ 2 + (z - mz) ^ 2 < 90 * 90 then return true end
    end
    return false
end

local round_over = false
client.set_event_callback("round_end", function() round_over = true end)
client.set_event_callback("round_prestart", function() round_over = false end)

local function situational()
    local gr = entity.get_game_rules()
    if gr and entity.get_prop(gr, "m_bWarmupPeriod") == 1 and ui.get(add.warmup) ~= "Default" then return ui.get(add.warmup) end
    if round_over and ui.get(add.round_end) ~= "Default" then return ui.get(add.round_end) end
end

local fl_current, last_state, active_state = nil, nil, nil

client.set_event_callback("setup_command", function(cmd)
    local me = entity.get_local_player()
    if not ui.get(master) or me == nil or not entity.is_alive(me) then
        apply({}); active_state = nil
        return
    end
    local tick = globals.tickcount()
    local packet = cmd.chokedcommands == 0
    local want = { yaw_mode = "180", jit_mode = "Off", yaw_base = ui.get(add.base) == "Local view" and "Local view" or "At targets" }

    -- random fakelag: a new limit on every sent packet (builder tick L12407)
    if ui.get(add.fl_rand) and r.fl_limit then
        if packet or not fl_current then
            fl_current = client.random_int(math.min(ui.get(add.fl_min), ui.get(add.fl_max)), math.max(ui.get(add.fl_min), ui.get(add.fl_max)))
        end
        want.fl_limit = fl_current
    end

    -- warmup / round end (L12997)
    local sit = situational()
    if sit then
        active_state = sit
        want.body_mode = "Off"
        if sit == "Legit" then
            want.pitch_mode, want.yaw_base, want.yaw_value = "Off", "Local view", client.random_int(-180, 180)
            cmd.pitch = client.random_float(-89, 89)
        else
            want.pitch_mode, want.yaw_base = "Down", "At targets"
            want.yaw_value = sit == "Spin" and round(cmd.command_number * 24) or 0
        end
        return apply(want)
    end

    local state = get_state(me, cmd)
    local profile = B[state].enable and ui.get(B[state].enable) and state or "Global"
    if profile ~= last_state then reset(); last_state = profile end
    active_state = profile
    local b = B[profile]

    local yaw, side = builder_yaw(b, tick, packet)
    builder_body(b, want, side, tick, packet)

    -- manual yaw replaces the builder yaw and forces Local view (builder tick: up[8][manual])
    local manual = manual_yaw()
    if manual then want.yaw_base, yaw = "Local view", manual end
    want.yaw_value = round(yaw)

    -- freestanding off in the chosen states and while manual
    if r.fs and (manual or has(ui.get(add.fs_disable), state)) then want.fs = false end

    -- E interaction (builder use)
    local e = ui.get(add.e)
    if cmd.in_use == 1 and e ~= "Default" and not bomb_use(me) then
        cmd.in_use = 0
        if e == "Legit AA" then
            want.pitch_mode, want.yaw_base, want.yaw_value = "Off", "Local view", 180
        end
    end

    -- safehead (L12652): knife / taser in air crouch
    local safehead = false
    local sh = ui.get(add.safehead)
    if state == "Air Crouch" and #sh > 0 then
        local c = weapon_class(me)
        if (c == "CKnife" and has(sh, "Knife air crouch")) or (c == "CWeaponTaser" and has(sh, "Taser air crouch")) then
            safehead = true
            want.yaw_value, want.pitch_mode = 0, "Down"
            if r.fs then want.fs = false end
        end
    end

    -- anti-backstab: face the knifer
    if ui.get(add.backstab) then
        local face = knife_threat(me)
        -- Local view + 180: world yaw = view - 180 + offset
        if face then want.yaw_base, want.yaw_value = "Local view", round(face - cmd.yaw + 180) end
    end

    -- defensive builder (defensive_tick L12239): while skeet's tickbase shift holds us back
    local d = D[state].enable and ui.get(D[state].enable) and D[state] or (ui.get(D.Global.enable) and D.Global)
    if d and skeetsdk and skeetsdk.exploit_state then
        local blocked = (safehead and ui.get(add.safehead_no_def))
            or (ui.get(add.no_def_manual) and (manual or (r.fs and ui.get(r.fs) and want.fs ~= false)))
        local trig = ui.get(d.triggers)
        local triggered = (has(trig, "Double tap") and dt and ui.get(dt) and ui.get(dt_key))
            or (has(trig, "Hide shots") and hs and ui.get(hs) and ui.get(hs_key))
        local defensive = skeetsdk.exploit_state()
        if not blocked and triggered and defensive and defensive > 0 then defensive_angles(d, want, tick) end
    end

    apply(want)
end)

client.set_event_callback("paint", function()
    local me = entity.get_local_player()
    if ui.get(master) and active_state and me and entity.is_alive(me) then
        renderer.indicator(200, 170, 255, 255, "PAA " .. active_state:upper())
    end
end)

client.set_event_callback("shutdown", function()
    apply({})
    for _, k in ipairs(SKEET_DRIVEN) do if r[k] then ui.set_visible(r[k], true) end end
end)
