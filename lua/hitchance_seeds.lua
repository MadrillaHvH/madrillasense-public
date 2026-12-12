-- "Hitchance seeds" under RAGE > Aimbot > Minimum hit chance: how many spread seeds the C++ ragebot's final hitchance
-- tests (skeetsdk.rage_hc_seeds). 64 = skeet's sampling; 256 = every seed the server can pick (clear cases stop after 64; testing all of them was ~2.5x the cost:
-- 78 vs 196 us per check, measured on the SSG); Auto = 256 while the average FPS over the last 5 s is above 150.
local sdk = skeetsdk
if not (sdk and sdk.rage_hc_seeds) then
    return print("hitchance seeds: needs a madrillasense build with skeetsdk.rage_hc_seeds")
end

local hc_ref = ui.reference("RAGE", "Aimbot", "Minimum hit chance")
local mode = ui.new_combobox("RAGE", "Aimbot", "Hitchance seeds", "64", "256", "Auto (FPS)")
local FPS_MIN = 150 -- Auto: 256 seeds at or above this 5 s average
if sdk.ui_move then sdk.ui_move(mode, hc_ref) end

-- average FPS over the last 5 seconds: frames counted in 5 one-second buckets
local buckets, bucket_start, frames = {}, globals.realtime(), 0
local function average_fps()
    frames = frames + 1
    local now = globals.realtime()
    if now - bucket_start >= 1 then
        table.insert(buckets, { frames, now - bucket_start })
        if #buckets > 5 then table.remove(buckets, 1) end
        bucket_start, frames = now, 0
    end
    local count, time = 0, 0
    for _, b in ipairs(buckets) do count, time = count + b[1], time + b[2] end
    return time > 0 and count / time or nil
end

local current = nil
client.set_event_callback("paint", function()
    local m = ui.get(mode)
    local fps = average_fps()
    local want = 64
    if m == "256" then
        want = 256
    elseif m == "Auto (FPS)" and fps then
        -- 10% gap between switching down and back up so it doesn't flicker
        want = current == 256 and (fps >= FPS_MIN * 0.9 and 256 or 64) or (fps >= FPS_MIN * 1.1 and 256 or 64)
    end
    if want ~= current then current = sdk.rage_hc_seeds(want) end
end)
client.set_event_callback("shutdown", function() sdk.rage_hc_seeds(64) end)
