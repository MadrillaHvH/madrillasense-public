-- Switches between skeet's ragebot and the C++ rebuild (madrillasense rage_aimbot.cpp), with a status
-- line showing what the rebuild did last tick. Copy into the CS:GO folder and load it from the LUA tab.

local sdk = skeetsdk
if not (sdk and sdk.rage_mode and sdk.rage_status) then
    return print("rage mode: needs a madrillasense build with skeetsdk.rage_mode")
end

local toggle = ui.new_checkbox("RAGE", "Other", "Use C++ ragebot (rebuild)")
local show_status = ui.new_checkbox("RAGE", "Other", "Show C++ ragebot status")

ui.set_callback(toggle, function() sdk.rage_mode(ui.get(toggle)) end)
sdk.rage_mode(ui.get(toggle))

client.set_event_callback("paint", function()
    if not (ui.get(toggle) and ui.get(show_status)) then return end
    local w, h = client.screen_size()
    renderer.text(w / 2, h / 2 + 40, 255, 255, 255, 220, "c", 0, sdk.rage_status())
end)

client.set_event_callback("shutdown", function() sdk.rage_mode(false) end)
