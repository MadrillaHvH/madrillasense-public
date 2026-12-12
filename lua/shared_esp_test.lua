-- Shared ESP sender test: sends skeet shared ESP updates (skeetsdk.shared_esp_send, docs/skeet_shared_esp_re.md) for
-- the enemy closest to you, at its real origin plus the offset below. Receivers with Shared ESP on who have that enemy
-- dormant (and Restrict off or you allowed) see its dormant box at that spot. Needs madrillasense's skeet.dll.

local toggle = ui.new_checkbox("MISC", "Miscellaneous", "Shared ESP test sender")
local key = ui.new_hotkey("MISC", "Miscellaneous", "Shared ESP test sender key", true)
local offset_x = ui.new_slider("MISC", "Miscellaneous", "Shared ESP test: offset X", -2000, 2000, 0, true, "u")
local offset_y = ui.new_slider("MISC", "Miscellaneous", "Shared ESP test: offset Y", -2000, 2000, 0, true, "u")
local offset_z = ui.new_slider("MISC", "Miscellaneous", "Shared ESP test: offset Z", -2000, 2000, 0, true, "u")
local only_dormant = ui.new_checkbox("MISC", "Miscellaneous", "Shared ESP test: only dormant enemies")
ui.set(only_dormant, true)

local interval = 1 / 16 -- skeet's own rate limit
local last_send, last_error = 0, nil

client.set_event_callback("setup_command", function()
    if not ui.get(toggle) or not ui.get(key) then return end
    local sdk = skeetsdk
    if type(sdk) ~= "table" or type(sdk.shared_esp_send) ~= "function" then return end
    local now = globals.realtime()
    if now - last_send < interval then return end

    local me = entity.get_local_player()
    if me == nil or not entity.is_alive(me) then return end
    local mx, my, mz = entity.get_origin(me)
    if mx == nil then return end

    local best, best_dist
    for _, player in ipairs(entity.get_players(true)) do
        local x, y, z = entity.get_origin(player)
        if x ~= nil and (not ui.get(only_dormant) or entity.is_dormant(player)) then
            local dist = (x - mx) ^ 2 + (y - my) ^ 2 + (z - mz) ^ 2
            if best == nil or dist < best_dist then best, best_dist = player, dist end
        end
    end
    if best == nil then return end

    local x, y, z = entity.get_origin(best)
    last_send = now
    local ok, err = sdk.shared_esp_send(best, x + ui.get(offset_x), y + ui.get(offset_y), z + ui.get(offset_z))
    if not ok and err ~= last_error then
        last_error = err
        client.error_log("shared_esp_send: " .. tostring(err))
    end
end)
