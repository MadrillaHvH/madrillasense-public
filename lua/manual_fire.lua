-- Manual fire: Automatic fire keeps working as set, and clicking yourself fires a forced shot at the best target right
-- away (no hitchance / min damage). No target: the click shoots where you look. Needs skeetsdk.rage_manual_fire.

local sdk = skeetsdk
if not (sdk and sdk.rage_manual_fire) then
    return print("manual fire: needs a madrillasense build with skeetsdk.rage_manual_fire")
end

local toggle = ui.new_checkbox("RAGE", "Other", "Manual fire")
ui.set_callback(toggle, function() sdk.rage_manual_fire(ui.get(toggle)) end)
sdk.rage_manual_fire(ui.get(toggle))
client.set_event_callback("shutdown", function() sdk.rage_manual_fire(false) end)
