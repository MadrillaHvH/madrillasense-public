-- Script debugger. Load it from the LUA tab (copy into the CS:GO folder first).
--   * Runs Lua chunks sent with the madrillasense MCP tool lua_exec, from this script's paint_ui callback (skeet's
--     normal Lua context, so it works in menus too). Expressions return their values, print() is captured, errors
--     come back with a traceback.
--   * The same from the menu: LUA > B > "Debug: Lua" box + "Run", result in the console.
--   * Logs the console to csgo\madrilla_console.log (MCP console_log) so script errors can be read back.
local sdk = skeetsdk
if not (sdk and sdk.debug_poll) then
    return print("madrilla debug: needs a madrillasense build with skeetsdk.debug_poll")
end

client.exec("con_logfile madrilla_console.log")

-- one value as text; tables one level deep
local function show(v)
    if type(v) == "string" then return string.format("%q", v) end
    if type(v) ~= "table" then return tostring(v) end
    local parts, n = {}, 0
    for k, x in pairs(v) do
        n = n + 1
        if n > 50 then parts[#parts + 1] = "..."; break end
        parts[#parts + 1] = tostring(k) .. " = " .. (type(x) == "string" and string.format("%q", x) or tostring(x))
    end
    return "{ " .. table.concat(parts, ", ") .. " }"
end

local env = setmetatable({}, { __index = _G }) -- chunk globals persist between runs
local function run(code)
    local out = {}
    env.print = function(...)
        local t = {}
        for i = 1, select("#", ...) do t[i] = tostring((select(i, ...))) end
        out[#out + 1] = table.concat(t, "\t")
    end
    local fn, err = loadstring("return " .. code, "=lua_exec")
    if not fn then fn, err = loadstring(code, "=lua_exec") end
    if not fn then return "err: " .. err end
    setfenv(fn, env)
    local res = { xpcall(fn, debug.traceback) }
    if not res[1] then out[#out + 1] = "err: " .. tostring(res[2]) end
    for i = 2, res[1] and table.maxn(res) or 1 do out[#out + 1] = show(res[i]) end
    return #out > 0 and table.concat(out, "\n") or "(no result)"
end

client.set_event_callback("paint_ui", function()
    local code = sdk.debug_poll()
    if code then sdk.debug_reply(run(code)) end
end)

local box = ui.new_textbox("LUA", "B", "Debug: Lua")
ui.new_button("LUA", "B", "Run", function() print(run(ui.get(box))) end)

client.set_event_callback("shutdown", function() client.exec("con_logfile \"\"") end)
