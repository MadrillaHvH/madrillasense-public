-- DT shot size per weapon: for the ticked weapons a DT shot shifts only "Shot ticks" instead of the whole charge,
-- so fewer ticks are spent (and recharged) on the shot, and you aren't carried back to full speed after it.
if not (skeetsdk and skeetsdk.dt_shot_ticks) then
    return print("dt shot ticks: needs a madrillasense build with skeetsdk.dt_shot_ticks")
end

local groups = {
    { "SSG 08", { [40] = true } },
    { "AWP", { [9] = true } },
    { "Auto snipers", { [11] = true, [38] = true } },
    { "Desert Eagle", { [1] = true } },
    { "R8 Revolver", { [64] = true } },
    { "Pistols", { [2] = true, [3] = true, [4] = true, [30] = true, [32] = true, [36] = true, [61] = true, [63] = true } },
}
local names = {}
for i, g in ipairs(groups) do names[i] = g[1] end

local weapons = ui.new_multiselect("RAGE", "Other", "Limit DT shot ticks", names)
local ticks = ui.new_slider("RAGE", "Other", "Shot ticks", 1, 11, 4)
local peek, peek_key = ui.reference("RAGE", "Other", "Quick peek assist")

client.set_event_callback("setup_command", function()
    local limit = 0
    local wpn = entity.get_player_weapon(entity.get_local_player())
    -- ideal ticking (quick peek assist held): normal full DT shot
    if wpn and not (ui.get(peek) and ui.get(peek_key)) then
        local def = bit.band(entity.get_prop(wpn, "m_iItemDefinitionIndex") or 0, 0xFFFF)
        for _, name in ipairs(ui.get(weapons)) do
            for _, g in ipairs(groups) do
                if g[1] == name and g[2][def] then limit = ui.get(ticks) end
            end
        end
    end
    skeetsdk.dt_shot_ticks(limit)
end)

client.set_event_callback("shutdown", function() skeetsdk.dt_shot_ticks(0) end)
