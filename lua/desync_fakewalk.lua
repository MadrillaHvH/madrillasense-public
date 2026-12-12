-- Fakewalk, ported from supreme (Movement::FakeWalk movement.cpp:306 + the choke in AntiAim::HandleFakelag).
-- Every cmd is choked and only the one at the limit (14 on default servers) is sent. Each tick the friction of
-- CGameMovement is simulated from the current velocity: once letting go of the keys would take as many ticks to stop as
-- are left in the cycle, the move is zeroed and friction brakes you, so the sent cmd carries ~0 speed. The first cmd of
-- every cycle is zeroed too. Enemies see you standing (or crawling) while you cover ground between packets.
-- The choke is C++ (skeetsdk.fakewalk): off while DT / hide shots are on or fake duck holds the choke; a shot sends at
-- once (skeet's on-shot path). While held it wins over massive fake and parks skeet's body yaw micro-move, so the first
-- cmd of each packet (the one the server animates on) is at 0 speed. Replaces the old counter-strafe "desync fakewalk"; same hotkey name, so binds carry over.
if not (skeetsdk and skeetsdk.fakewalk) then
    return print("fakewalk: needs a madrillasense build with skeetsdk.fakewalk")
end

local hotkey = ui.new_hotkey("AA", "Other", "Desync fakewalk")
local choke = ui.new_slider("AA", "Other", "Fakewalk: choke", 4, 14, 14, true, "t")
local indicator = ui.new_checkbox("AA", "Other", "Fakewalk: indicator")

local sv_friction, sv_stopspeed = cvar.sv_friction, cvar.sv_stopspeed
local active = false

-- CGameMovement::Friction + WalkMove's maxspeed clamp with no input: ticks until speed < 0.1 (capped at limit).
local function ticks_to_stop(lp, speed, limit)
    local friction = (sv_friction and sv_friction:get_float() or 5.2) * (entity.get_prop(lp, "m_surfaceFriction") or 1)
    local stopspeed = sv_stopspeed and sv_stopspeed:get_float() or 80
    local maxspeed = entity.get_prop(lp, "m_flMaxspeed") or 250
    local interval = globals.tickinterval()
    local ticks = 0
    while ticks < limit and speed >= 0.1 do
        speed = math.max(0, speed - math.max(speed, stopspeed) * friction * interval)
        speed = math.min(speed, maxspeed)
        if speed < 0.1 then break end
        ticks = ticks + 1
    end
    return ticks
end

client.set_event_callback("setup_command", function(cmd)
    active = false
    local lp = entity.get_local_player()
    if not ui.get(hotkey) or lp == nil or not entity.is_alive(lp) then return end
    if bit.band(entity.get_prop(lp, "m_fFlags") or 0, 1) == 0 or entity.get_prop(lp, "m_MoveType") ~= 2 then return end
    if cmd.in_attack == 1 then return end -- the shot goes out now; next cycle starts after it

    local limit = skeetsdk.fakewalk(ui.get(choke))
    if limit == 0 then return end -- DT / hide shots / fake duck own the choke
    active = true

    local vx, vy = entity.get_prop(lp, "m_vecVelocity")
    local speed = math.sqrt((vx or 0) ^ 2 + (vy or 0) ^ 2)
    local choked = cmd.chokedcommands
    if choked == 0 or ticks_to_stop(lp, speed, limit) >= limit - choked then
        cmd.forwardmove, cmd.sidemove = 0, 0
    end
end)

client.set_event_callback("paint", function()
    if active and ui.get(indicator) then renderer.indicator(150, 200, 255, 255, "FAKEWALK") end
end)

client.set_event_callback("shutdown", function() skeetsdk.fakewalk(0) end)
