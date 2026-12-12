-- Massive fake (docs/massive_fake_research.md): chokes to the limit and turns choked commands 2.. by +-offset, the sent
-- command keeps your anti-aim yaw. On the server it is a held ~58 deg desync with the networked LBY baited ~offset away
-- (offset >= 120 keeps it there; at 90 the LBY timer snaps back to the real eye half the time, docs/extrapolation_review.md);
-- other clients that animate once per update draw it ~80-90 deg, and so do the fake chams (keep Body yaw on in the menu,
-- any mode: skeet only updates and draws them then; the C++ side pauses Body yaw itself while massive fake runs).
-- Off while DT / hide shots are on, on shot ticks and during the fake duck hold.
if not (skeetsdk and skeetsdk.massive_fake) then
    return print("massive fake: needs a madrillasense build with skeetsdk.massive_fake")
end

local hotkey = ui.new_hotkey("AA", "Other", "Massive fake")
local invert = ui.new_hotkey("AA", "Other", "Massive fake: invert side")
local choke = ui.new_slider("AA", "Other", "Massive fake: choke", 4, 16, 15, true, "t")
local offset = ui.new_slider("AA", "Other", "Massive fake: offset", 30, 180, 120, true, "°")
local indicator = ui.new_checkbox("AA", "Other", "Massive fake: indicator")

local active, side = false, 1

client.set_event_callback("setup_command", function()
    side = ui.get(invert) and -1 or 1
    active = skeetsdk.massive_fake(ui.get(hotkey) and side or 0, ui.get(choke), ui.get(offset)) == 1
end)

client.set_event_callback("paint", function()
    if not ui.get(indicator) or not ui.get(hotkey) then return end
    local r, g = active and 150 or 255, active and 200 or 80
    renderer.indicator(r, g, 60, 255, side > 0 and "FAKE <" or "FAKE >")
end)

client.set_event_callback("shutdown", function() skeetsdk.massive_fake(0) end)
