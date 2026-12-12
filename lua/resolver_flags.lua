-- Resolver confidence ESP flag, laid out like Divinity's (visuals.cpp case 10): VLOW / LOW in coral, MED / HIGH in
-- white, VHIGH / FULL in mint.
-- Divinity scores a certainty 0..1 from its own resolver's evidence; skeet keeps no such number, so the level comes from
-- what skeetsdk.resolver_info and the netvars give:
--   FULL   moving on the ground (Divinity's moving resolver is MAX as well)
--   VHIGH  standing, skeet sees no desync side on the newest record (side 0)
--   HIGH   standing, desync, no resolver misses on this player yet
--   MED    1 miss
--   LOW    2-3 misses (Divinity caps at LOW from 2 yaw misses too)
--   VLOW   4+ misses, or in the air
if not (skeetsdk and skeetsdk.resolver_info) then
    return print("resolver flags: needs a madrillasense build with skeetsdk.resolver_info")
end

local enabled = ui.new_checkbox("VISUALS", "Player ESP", "Resolver confidence flag")
local show_mode = ui.new_checkbox("VISUALS", "Player ESP", "Resolver flag: misses / side / mode")
-- under skeet's Flags (they only draw while it is on)
local flags_ref = ui.reference("VISUALS", "Player ESP", "Flags")
if skeetsdk.ui_move then skeetsdk.ui_move(enabled, flags_ref, 1) skeetsdk.ui_move(show_mode, enabled) end
local function show()
    ui.set_visible(enabled, ui.get(flags_ref))
    ui.set_visible(show_mode, ui.get(flags_ref) and ui.get(enabled))
end
ui.set_callback(flags_ref, show)
ui.set_callback(enabled, show)
show()

local coral, white, mint = { 226, 114, 104 }, { 255, 255, 255 }, { 104, 226, 155 }
local color_of = { VLOW = coral, LOW = coral, MED = white, HIGH = white, VHIGH = mint, FULL = mint }

local function level(player)
    local misses, side, mode = skeetsdk.resolver_info(player)
    if misses == nil then return nil end
    misses = math.max(misses, 0)
    local vx, vy = entity.get_prop(player, "m_vecVelocity")
    local on_ground = bit.band(entity.get_prop(player, "m_fFlags") or 0, 1) == 1
    local moving = vx and math.sqrt(vx * vx + vy * vy) > 1.1
    local name
    if not on_ground then name = "VLOW"
    elseif moving then name = "FULL"
    elseif misses >= 4 then name = "VLOW"
    elseif misses >= 2 then name = "LOW"
    elseif misses == 1 then name = "MED"
    elseif side == 0 then name = "VHIGH"
    else name = "HIGH" end
    return name, misses, side, mode
end

local function register(color)
    client.register_esp_flag("", color[1], color[2], color[3], function(player)
        if not ui.get(enabled) or not entity.is_enemy(player) then return false end
        if plist.get(player, "Correction active") == false then return false end
        local name, misses, side, mode = level(player)
        if name == nil or color_of[name] ~= color then return false end
        if ui.get(show_mode) then return true, string.format("%s %d s%dm%d", name, misses, side, mode) end
        return true, name
    end)
end
register(coral)
register(white)
register(mint)
