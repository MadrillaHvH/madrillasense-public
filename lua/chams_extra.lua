-- Extra chams materials from the community skeet build. They are added to skeet's own material dropdowns
-- (skeetsdk.chams_extend; tinted with the row's material colour). The rows with no dropdown of their own (Player,
-- Teammate: they share the "behind wall" one; Shadow) get a "<row> material" combo plus tint right under them, shown
-- while the row is on. "Skeet" keeps what skeet draws. The row's colour and on/off stay skeet's.
local sdk = skeetsdk
if not (sdk and sdk.chams_material) then return error("chams_extra.lua needs madrillasense's skeetsdk.chams_material") end

local TAB, BOX = "VISUALS", "Colored models"
-- the order of Pass in chams_extra.cpp: {built-in row, label}; false: the row has skeet's dropdown, extended instead
local PASSES = { { "Player" }, false, { "Teammate" }, false, false, false, false, false, false, false,
    { "Shadow", "History (shadow)" } }
-- "Skeet", then the order of Material in chams_extra.cpp
local MATERIALS = { "Skeet", "Solid", "Shaded", "Metallic", "Glow", "Bubble", "Pulse glow", "Wireframe", "Ghost",
    "Pearlescent", "Rainbow glow", "Crystal", "Crystal blue", "Gold", "Velvet", "Glass", "Scanline", "Fishnet",
    "Hydra crystal" }
local TINTED = { Shaded = true, Metallic = true, Glow = true, Bubble = true, ["Pulse glow"] = true,
    Ghost = true, Pearlescent = true }

local rows = {}
if sdk.chams_extend then sdk.chams_extend(ui.reference(TAB, BOX, "Player")) end
for i = 1, #PASSES do
    local pass = PASSES[i]
    if pass then
    local label = pass[2] or pass[1]
    local ok, anchor = pcall(ui.reference, TAB, BOX, pass[1])
    local row = {
        anchor = ok and anchor or nil,
        material = ui.new_combobox(TAB, BOX, label .. " material", unpack(MATERIALS)),
        tint = ui.new_color_picker(TAB, BOX, label .. " material tint", 255, 255, 255, 255),
    }
    if row.anchor and sdk.ui_move then
        sdk.ui_move(row.material, row.anchor, 1) -- under the row and its own sub-items (e.g. the "Solid" combo)
        sdk.ui_move(row.tint, row.material)
    end
    rows[i] = row
    end
end

local function show()
    for _, row in pairs(rows) do
        local on = row.anchor == nil or ui.get(row.anchor)
        ui.set_visible(row.material, on)
        ui.set_visible(row.tint, on and TINTED[ui.get(row.material)] == true)
    end
end
for _, row in pairs(rows) do
    ui.set_callback(row.material, show)
    if row.anchor then ui.set_callback(row.anchor, show) end
end
show()

local function material_index(name)
    for i, m in ipairs(MATERIALS) do if m == name then return i - 1 end end
    return 0
end

client.set_event_callback("paint", function()
    for i, row in pairs(rows) do
        local r, g, b, a = ui.get(row.tint)
        sdk.chams_material(i - 1, material_index(ui.get(row.material)), r, g, b, a)
    end
end)
client.set_event_callback("shutdown", function()
    for i = 1, #PASSES do sdk.chams_material(i - 1, 0, 255, 255, 255, 255) end
end)
