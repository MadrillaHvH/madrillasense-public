-- Fake latency (ping spike) done by time instead of ticks: madrillasense acks the server packet that arrived
-- exactly N ms ago, so the server's latency for you is real + N, whatever its send rate. Clamped to skeet's
-- Settings "sv_maxunlag2" minus your real latency and lerp. Turn skeet's own Misc "Ping spike" off while using this.
-- Copy into the CS:GO folder and load it from the LUA tab.

local sdk = skeetsdk
if not (sdk and sdk.fake_latency) then
    return print("fake latency: needs a madrillasense build with skeetsdk.fake_latency")
end

local enable = ui.new_checkbox("MISC", "Miscellaneous", "Fake latency (madrilla)")
local hotkey = ui.new_hotkey("MISC", "Miscellaneous", "Fake latency key", true)
local amount = ui.new_slider("MISC", "Miscellaneous", "Fake latency amount", 0, 800, 200, true, "ms")
local show = ui.new_checkbox("MISC", "Miscellaneous", "Show fake latency")

client.set_event_callback("paint", function()
    local on = ui.get(enable) and ui.get(hotkey)
    local requested, applied, hooked = sdk.fake_latency(on and ui.get(amount) or 0)
    if not ui.get(show) then return end
    local w, h = client.screen_size()
    local text = hooked == 1 and string.format("fake latency %d / %d ms", applied, requested) or "fake latency: not hooked yet"
    renderer.text(w / 2, h / 2 + 56, 255, 255, 255, 220, "c", 0, text)
end)

client.set_event_callback("shutdown", function() sdk.fake_latency(0) end)
