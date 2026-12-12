-- Pick which of skeet's built-in ESP flags draw (VISUALS > Player ESP > Flags must stay on: it is the master switch and
-- also gates Lua flags). Bits from docs/skeet_esp_flags_re.md.
if not (skeetsdk and skeetsdk.esp_flag_mask) then
    return print("esp flag filter: needs a madrillasense build with skeetsdk.esp_flag_mask")
end

local items = {
    { "Armor (H / K / HK)", 0x7 },
    { "ZOOM", 0x8 },
    { "BLIND", 0x10 },
    { "RELOAD", 0x20 },
    { "C4", 0x40 },
    { "VIP", 0x80 },
    { "DEFUSE", 0x100 },
    { "FD (fake duck)", 0x200 },
    { "PIN", 0x400 },
    { "HIT", 0x800 },
    { "O (rage target)", 0x1000 },
    { "X (record)", 0x2000 },
    { "X red (shifted tick)", 0x20000 },
}
local names, bit_of = {}, {}
for i, item in ipairs(items) do names[i], bit_of[item[1]] = item[1], item[2] end

local select = ui.new_multiselect("VISUALS", "Player ESP", "Shown flags", names)
ui.set(select, names)

local function apply()
    local mask = 0
    for _, name in ipairs(ui.get(select)) do mask = bit.bor(mask, bit_of[name]) end
    skeetsdk.esp_flag_mask(bit.band(mask, 0x7FFFFFFF)) -- all bits used are low; keeps the number positive
end
ui.set_callback(select, apply)
apply()

client.set_event_callback("shutdown", function() skeetsdk.esp_flag_mask(0xFFFFFFFF) end)
