-- Draws the server's hitboxes on every player (listen server only: offline with bots / local server).
local enabled = ui.new_checkbox("VISUALS", "Effects", "Server hitboxes")
local self_too = ui.new_checkbox("VISUALS", "Effects", "Server hitboxes: local player")

client.set_event_callback("pre_render", function()
    if not ui.get(enabled) or skeetsdk == nil or skeetsdk.server_hitboxes == nil then return end
    local me = entity.get_local_player()
    for _, player in ipairs(entity.get_players(false)) do
        if player ~= me or ui.get(self_too) then skeetsdk.server_hitboxes(player, 0, 1) end
    end
end)
