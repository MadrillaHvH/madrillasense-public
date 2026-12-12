-- Automatic scope mode dropdown under RAGE > Aimbot > Automatic scope. "On hitchance fail": scope only when skeet's shot
-- hitchance failed (obj flag 0x40 from rage_final_hitchance); skeet's own auto scope press is dropped otherwise. Both
-- are decided in the same command, right after skeet's rage tick (rage_hooks.cpp), so the shot is never delayed.
local sdk = skeetsdk
if not (sdk and sdk.rage_skeet_state) then
    return print("autoscope hitchance: needs a madrillasense build with skeetsdk.rage_skeet_state")
end

local scope_ref = ui.reference("RAGE", "Aimbot", "Automatic scope")
-- unlabelled dropdown right under the checkbox, like Double tap's mode (a leading "\n" hides the name)
local mode = ui.new_combobox("RAGE", "Aimbot", "\nAutomatic scope mode", "Default", "On hitchance fail")
if sdk.ui_move then sdk.ui_move(mode, scope_ref, 1) end
local function show() ui.set_visible(mode, ui.get(scope_ref)) end
ui.set_callback(scope_ref, show)
show()

-- scoped guns: AUG, AWP, G3SG1, SCAR-20, SG 553, SSG 08
local SCOPED = { [8] = true, [9] = true, [11] = true, [38] = true, [39] = true, [40] = true }

local same_tick = sdk.rage_scope_on_fail ~= nil
client.set_event_callback("setup_command", function(cmd)
    if not (ui.get(scope_ref) and ui.get(mode) == "On hitchance fail") or cmd.in_attack == 1 then return end
    local me = entity.get_local_player()
    local weapon = me and entity.get_player_weapon(me)
    if not weapon or entity.get_prop(me, "m_bIsScoped") == 1 or (entity.get_prop(weapon, "m_iClip1") or 0) <= 0 then return end
    if not SCOPED[bit.band(entity.get_prop(weapon, "m_iItemDefinitionIndex") or 0, 0xFFFF)] then return end
    -- madrillasense scopes right after skeet's rage tick in this same command if its hitchance fails there
    if same_tick then return sdk.rage_scope_on_fail() end
    -- older build: last command's result, one tick late
    local target, hc_failed = sdk.rage_skeet_state()
    if target >= 0 and hc_failed == 1 then cmd.in_attack2 = 1 end
end)
