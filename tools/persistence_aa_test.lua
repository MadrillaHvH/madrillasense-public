-- Headless check of lua/persistence_aa.lua with a mocked gamesense API: lua tools/persistence_aa_test.lua (from madrillasense)
local vals, cbs, items = {}, {}, {}
local function mk(name, init, extra) local e = { name = name }; vals[e] = init; items[name] = e; for k, v in pairs(extra or {}) do e[k] = v end; return e end
local skeet = {
  ["Pitch"] = { mk("pitch", "Down"), mk("pitch_v", 0) }, ["Yaw base"] = { mk("yaw_base", "At targets") },
  ["Yaw"] = { mk("yaw", "Static"), mk("yaw_v", 42) }, ["Yaw jitter"] = { mk("jit", "Center"), mk("jit_v", 10) },
  ["Body yaw"] = { mk("body", "Jitter"), mk("body_v", 0) }, ["Freestanding body yaw"] = { mk("fsb", false) },
  ["Freestanding"] = { mk("fs", true), mk("fs_k", true) }, ["Limit"] = { mk("fl", 13) },
  ["Slow motion"] = { mk("slow", false), mk("slow_k", false) }, ["Double tap"] = { mk("dt", true), mk("dt_k", true), mk("dt_m", "Defensive") },
  ["On shot anti-aim"] = { mk("hs", false), mk("hs_k", false) },
}
local function new(kind) return function(_, _, name, ...)
  local a = { ... }
  local init = kind == "check" and false or kind == "hotkey" and false or kind == "multi" and {} or kind == "combo" and a[1] or kind == "slider" and a[3]
  return mk(name, init)
end end
ui = { reference = function(_, _, n) local t = assert(skeet[n], n); return t[1], t[2], t[3] end,
  new_checkbox = new("check"), new_hotkey = new("hotkey"), new_multiselect = new("multi"), new_combobox = new("combo"), new_slider = new("slider"),
  get = function(e) return vals[e] end, set = function(e, v) vals[e] = v end, set_visible = function() end, set_callback = function(e, f) end }
bit = { band = function(a, b) return a % 2 end }
math.random(1)
client = { random_int = function(a, b) return math.random(a, b) end, random_float = function(a, b) return a + (b - a) * math.random() end,
  set_event_callback = function(n, f) cbs[n] = f end }
local me_flags, me_vel, me_weapon, defensive = 1, 0, "CAK47", 0
entity = { get_local_player = function() return 1 end, is_alive = function() return true end,
  get_prop = function(_, p) if p == "m_fFlags" then return me_flags elseif p == "m_vecVelocity" then return me_vel, 0 elseif p == "m_flDuckAmount" then return 0 end end,
  get_players = function() return { 2 } end, get_player_weapon = function(p) return p end,
  get_classname = function(w) return w == 1 and me_weapon or "CKnife" end, get_origin = function(p) if p == 1 then return 0, 0, 0 end return 100, 0, 0 end,
  get_all = function() return {} end, get_game_rules = function() return nil end }
globals = { tickcount = function() return 0 end }
renderer = { indicator = function() end }
skeetsdk = { exploit_state = function() return defensive end }
local tick = 0; globals.tickcount = function() return tick end

dofile("lua/persistence_aa.lua")
local function run(n, cmd_mod)
  local out = {}
  for i = 1, n do
    tick = tick + 1
    local cmd = { chokedcommands = tick % 2, in_jump = 0, in_duck = 0, in_use = 0, command_number = tick, yaw = 0, pitch = 0 }
    if cmd_mod then cmd_mod(cmd) end
    cbs.setup_command(cmd); out[#out + 1] = cmd
  end
  return out
end
local S = function(name, v) vals[items[name]] = v end
local G = function(name) return vals[items[name]] end

-- off: nothing touched
run(4); assert(G("yaw") == "Static" and G("yaw_v") == 42)
S("Persistence AA", true)
S("Yaw\nb_Global", { "L/R" }); S("Body yaw\nb_Global", "Always on"); S("Jitter\nb_Global", true)
local seen = {}
for i = 1, 20 do run(1); seen[G("yaw_v")] = true; assert(G("yaw") == "180" and G("jit") == "Off" and G("body") == "Static") end
assert(seen[-20] and seen[20], "L/R should alternate on packets")
-- body follows the side
run(1); local a = { G("yaw_v"), G("body_v") }; run(2); assert(G("yaw_v") ~= a[1] and G("body_v") ~= a[2])
-- X-ways cycles 3 angles over +-45
S("Yaw\nb_Global", { "Offset" }); S("Yaw modifier\nb_Global", "X-ways"); seen = {}
for i = 1, 20 do run(1); seen[G("yaw_v")] = true end
assert(seen[-45] and seen[0] and seen[45], "x-ways angles")
-- sway stays inside min..max
S("Yaw modifier\nb_Global", "Sway"); for i = 1, 40 do run(1); assert(G("yaw_v") >= -30 and G("yaw_v") <= 30) end
-- manual left
S("Manual yaw: left", true); run(1); assert(G("yaw_v") == -90 and G("yaw_base") == "Local view" and G("fs") == false); S("Manual yaw: left", false)
-- anti-backstab: knifer at +x (world yaw 0), view yaw 0 -> offset 180
S("Anti-backstab", true); run(1); assert(G("yaw_v") == -180 or G("yaw_v") == 180, G("yaw_v")); S("Anti-backstab", false)
-- defensive: pitch Static -89 while exploit_state > 0
S("Defensive\nd_Global", true); S("Triggers\nd_Global", { "Double tap" }); S("Pitch\nd_Global", "Static")
defensive = 0; run(1); assert(G("pitch") == "Down")
defensive = 3; run(1); assert(G("pitch") == "Custom" and G("pitch_v") == -89)
defensive = 0; run(1); assert(G("pitch") == "Down" and G("pitch_v") == 0, "pitch released")
-- safehead (knife, air crouch)
me_weapon, me_flags = "CKnife", 0; S("Safehead", { "Knife air crouch" })
run(1, function(c) c.in_duck = 1 end); assert(G("yaw_v") == 0 and G("pitch") == "Down" and G("fs") == false)
me_weapon, me_flags = "CAK47", 1
-- E legit AA clears IN_USE
S("E Interaction", "Legit AA"); local c = run(1, function(c) c.in_use = 1 end)[1]; assert(c.in_use == 0 and G("pitch") == "Off" and G("yaw_v") == 180)
S("E Interaction", "Default")
-- random fakelag in range
S("Random Fakelag", true); for i = 1, 20 do run(1); assert(G("fl") >= 8 and G("fl") <= 14) end
-- off / unload: everything back
S("Persistence AA", false); run(1)
assert(G("yaw") == "Static" and G("yaw_v") == 42 and G("jit") == "Center" and G("jit_v") == 10 and G("body") == "Jitter"
  and G("fs") == true and G("fl") == 13 and G("pitch") == "Down" and G("yaw_base") == "At targets", "restore")
print("persistence_aa_test: OK")
