-- Fake lag on peek: when you are about to come out from cover (an enemy becomes hittable from where you will be in
-- a few ticks, but isn't from where you are now), choke as many commands as the server allows. Enemies keep seeing
-- you behind cover until the burst is sent, then you appear already out. One burst per peek; skeet's own fake lag
-- runs the rest of the time. Copy into the CS:GO folder and load it from the LUA tab.

local enable = ui.new_checkbox("AA", "Fake lag", "Fake lag on peek (madrilla)")
local key = ui.new_hotkey("AA", "Fake lag", "Fake lag on peek key", true)
local lookahead = ui.new_slider("AA", "Fake lag", "Peek lookahead", 2, 16, 6, true, "t")
local amount = ui.new_slider("AA", "Fake lag", "Peek choke", 2, 14, 14, true, "t")

local sv_maxusrcmdprocessticks = cvar.sv_maxusrcmdprocessticks
local hitboxes = { 0, 2, 5 } -- head, pelvis, chest

-- n choked + 1 sent commands must fit sv_maxusrcmdprocessticks or the server drops the extra ones.
local function choke_budget()
    local max = sv_maxusrcmdprocessticks and sv_maxusrcmdprocessticks:get_int() or 16
    return math.min(ui.get(amount), math.max(max - 2, 1))
end

-- Can any enemy be hit from our eye `ahead` seconds from now (both sides extrapolated by velocity)?
local function exposed(lp, ahead)
    local x, y, z = client.eye_position()
    if not x then return false end
    local vx, vy, vz = entity.get_prop(lp, "m_vecVelocity")
    x, y, z = x + (vx or 0) * ahead, y + (vy or 0) * ahead, z + (vz or 0) * ahead
    for _, enemy in ipairs(entity.get_players(true)) do
        if entity.is_alive(enemy) then
            local ex, ey, ez = entity.get_prop(enemy, "m_vecVelocity")
            for _, hitbox in ipairs(hitboxes) do
                local hx, hy, hz = entity.hitbox_position(enemy, hitbox)
                if hx then
                    hx, hy, hz = hx + (ex or 0) * ahead, hy + (ey or 0) * ahead, hz + (ez or 0) * ahead
                    local _, damage = client.trace_bullet(lp, x, y, z, hx, hy, hz)
                    if damage and damage > 0 then return true end
                end
            end
        end
    end
    return false
end

local bursting, armed = false, true

client.set_event_callback("setup_command", function(cmd)
    local lp = entity.get_local_player()
    if not (ui.get(enable) and ui.get(key) and lp and entity.is_alive(lp)) then
        bursting, armed = false, true
        return
    end

    if bursting then
        -- hold until the budget is used, then let this command carry the whole burst
        local done = cmd.chokedcommands >= choke_budget()
        cmd.allow_send_packet = done
        if done then bursting = false end
        return
    end

    local vx, vy = entity.get_prop(lp, "m_vecVelocity")
    if math.sqrt((vx or 0) ^ 2 + (vy or 0) ^ 2) < 5 then armed = true return end

    local soon = exposed(lp, ui.get(lookahead) * globals.tickinterval())
    if not soon then armed = true return end -- back in cover: the next peek may burst again
    if armed and not exposed(lp, 0) then
        bursting, armed = true, false
        cmd.allow_send_packet = cmd.chokedcommands >= choke_budget()
    end
end)
