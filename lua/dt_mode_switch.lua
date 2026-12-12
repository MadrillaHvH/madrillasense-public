-- Double tap mode by situation: Defensive while there is no rage target (peeking), Offensive while the ragebot has one
-- (and for a moment after); always Defensive while quick peek assist is held (ideal tick). So Defensive doesn't spend the charge the discharge quick stop / DT shot needs.
if not (skeetsdk and skeetsdk.rage_skeet_state) then
    return print("dt mode switch: needs a madrillasense build with skeetsdk.rage_skeet_state")
end

local _, _, dt_mode = ui.reference("RAGE", "Aimbot", "Double tap")
local peek, peek_key = ui.reference("RAGE", "Other", "Quick peek assist")
local enabled = ui.new_checkbox("RAGE", "Other", "Offensive DT while targeting")
local hold = ui.new_slider("RAGE", "Other", "Offensive hold", 0, 64, 16, true, "t")

local last_target_tick = nil
local user_mode = nil -- the DT mode before we first changed it, put back when off / unloaded
local function ideal_ticking() return ui.get(peek) and ui.get(peek_key) end
local DISCHARGE_DEFS = { [40] = true, [9] = true } -- SSG 08, AWP: the only weapons that get the discharge quick stop
local function discharge_weapon()
    local wpn = entity.get_player_weapon(entity.get_local_player())
    return wpn and DISCHARGE_DEFS[bit.band(entity.get_prop(wpn, "m_iItemDefinitionIndex") or 0, 0xFFFF)] or false
end
local function restore()
    if user_mode then ui.set(dt_mode, user_mode) end
    user_mode, last_target_tick = nil, nil
end

ui.set_callback(enabled, function() if not ui.get(enabled) then restore() end end)

client.set_event_callback("setup_command", function(cmd)
    -- discharge quick stop only on the scout / AWP and not while ideal ticking (skeet's own quick stop still runs)
    if skeetsdk.discharge_stop then skeetsdk.discharge_stop((discharge_weapon() and not ideal_ticking()) and 1 or 0) end
    if not ui.get(enabled) then return end
    -- game ticks, not command numbers: those jump by n + 1 on a DT shift and restart on reconnect
    local now = globals.tickcount()
    local target = skeetsdk.rage_skeet_state() -- last rage tick's target entindex, -1 none
    if target and target > 0 then last_target_tick = now end
    local since = last_target_tick and now - last_target_tick
    local want = since and since >= 0 and since <= ui.get(hold) and "Offensive" or "Defensive"
    -- ideal tick (quick peek assist held) stays Defensive
    if ideal_ticking() then want = "Defensive" end
    local mode = ui.get(dt_mode)
    if mode ~= want then
        user_mode = user_mode or mode
        ui.set(dt_mode, want)
    end
end)

client.set_event_callback("shutdown", function()
    if skeetsdk.discharge_stop then skeetsdk.discharge_stop(1) end
    restore()
end)
