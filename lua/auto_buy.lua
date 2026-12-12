-- Auto buy at the start of every round (MISC > Miscellaneous). Each choice sends both teams' buy commands;
-- the server ignores the one for the other team.

local PRIMARY = {
    ["AWP"] = "buy awp", ["SSG 08"] = "buy ssg08", ["Auto"] = "buy scar20; buy g3sg1",
    ["AK-47 / M4"] = "buy ak47; buy m4a1", ["Galil / FAMAS"] = "buy galilar; buy famas",
}
local SECONDARY = {
    ["Desert Eagle / R8"] = "buy deagle", ["Dual Berettas"] = "buy elite",
    ["Tec-9 / Five-SeveN"] = "buy tec9; buy fiveseven", ["P250"] = "buy p250",
}
local UTILITY = {
    ["Armor"] = "buy vesthelm; buy vest", ["Defuser"] = "buy defuser", ["HE grenade"] = "buy hegrenade",
    ["Molotov"] = "buy molotov; buy incgrenade", ["Smoke"] = "buy smokegrenade", ["Flashbang"] = "buy flashbang",
    ["Zeus"] = "buy taser",
}
local function names(t) local n = {} for k in pairs(t) do n[#n + 1] = k end table.sort(n) return n end

local enabled = ui.new_checkbox("MISC", "Miscellaneous", "Auto buy")
local primary = ui.new_combobox("MISC", "Miscellaneous", "\nAuto buy primary", "Off", unpack(names(PRIMARY)))
local secondary = ui.new_combobox("MISC", "Miscellaneous", "\nAuto buy secondary", "Off", unpack(names(SECONDARY)))
local utility = ui.new_multiselect("MISC", "Miscellaneous", "\nAuto buy utility", unpack(names(UTILITY)))

local function update()
    local on = ui.get(enabled)
    ui.set_visible(primary, on); ui.set_visible(secondary, on); ui.set_visible(utility, on)
end
ui.set_callback(enabled, update)
update()

client.set_event_callback("round_prestart", function()
    if not ui.get(enabled) then return end
    local commands = { PRIMARY[ui.get(primary)], SECONDARY[ui.get(secondary)] }
    for _, u in ipairs(ui.get(utility)) do commands[#commands + 1] = UTILITY[u] end
    -- ponytail: fixed delay after round_prestart so the server takes the buys; tune if they drop
    client.delay_call(0.1, client.exec, table.concat(commands, "; "))
end)
