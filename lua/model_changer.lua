-- Weapon model (MIGI) and sleeve changer, ported from FamilyHook's model_changer.lua. Sleeves under SKINS > Model
-- options, weapon models under the Weapon skin list (held weapon only). Agents stay with skeet's own Agent changer.
-- Sleeves on "match model" follow whatever player model you have.
local ffi = require "ffi"

local vtable_t = ffi.typeof("void***")
local ptr_from_int_t = ffi.typeof("void*(__thiscall*)(void*, int)")
local int_from_str_t = ffi.typeof("int(__thiscall*)(void*, const char*)")
local ptr_from_str_t = ffi.typeof("void*(__thiscall*)(void*, const char*)")
local add_string_t = ffi.typeof("int(__thiscall*)(void*, bool, const char*, int, const void*)")
local set_model_index_t = ffi.typeof("void(__thiscall*)(void*, int)")

local function vfunc(ptr, index, ct)
    return ffi.cast(ct, ffi.cast(vtable_t, ptr)[0][index])
end

local entity_list = client.create_interface("client.dll", "VClientEntityList003")
local model_info = client.create_interface("engine.dll", "VModelInfoClient004")
local string_tables = client.create_interface("engine.dll", "VEngineClientStringTable001")

local get_client_entity = vfunc(entity_list, 3, ptr_from_int_t)
local get_model_index = vfunc(model_info, 2, int_from_str_t)
local find_or_load_model = vfunc(model_info, 43, ptr_from_str_t)
local find_table = vfunc(string_tables, 3, ptr_from_str_t)

local function precache(path)
    local index = get_model_index(model_info, path)
    if index > 0 then return index end
    local tbl = find_table(string_tables, "modelprecache")
    if tbl == nil then return index end
    find_or_load_model(model_info, path)
    vfunc(tbl, 8, add_string_t)(tbl, false, path, -1, nil)
    return get_model_index(model_info, path)
end

-- Sleeves: the local player's m_szArmsModel string, found through the CCSPlayer recv table.
local this_only_t = ffi.typeof("void*(__thiscall*)(void*)")
local char_ptr_t = ffi.typeof("char*")
local client_class_t = ffi.typeof("struct { void* create; void* create_event; const char* name; void* table; void* next; int id; } *")
local recv_table_t = ffi.typeof("struct { void* props; int count; void* decoder; const char* name; } *")
local recv_prop_t = ffi.typeof([[struct { const char* name; int type; int flags; int buffer_size; bool inside_array;
    const void* extra; void* array_prop; void* array_length_proxy; void* proxy; void* table_proxy; void* table;
    int offset; int stride; int elements; const char* parent; } *]])

local base_client = client.create_interface("client.dll", "VClient018")

local function find_prop(table_ptr, name)
    local tbl = ffi.cast(recv_table_t, table_ptr)
    local props = ffi.cast(recv_prop_t, tbl.props)
    for i = 0, tbl.count - 1 do
        local prop = props[i]
        if ffi.string(prop.name) == name then return prop.offset, prop.buffer_size end
        if prop.table ~= nil then
            local offset, size = find_prop(prop.table, name)
            if offset then return prop.offset + offset, size end
        end
    end
end

local arms_offset, arms_size
local function arms_buffer(me)
    if not arms_offset then
        local cls = ffi.cast(client_class_t, vfunc(base_client, 8, this_only_t)(base_client))
        while cls ~= nil do
            if ffi.string(cls.name) == "CCSPlayer" then
                arms_offset, arms_size = find_prop(cls.table, "m_szArmsModel")
                break
            end
            cls = ffi.cast(client_class_t, cls.next)
        end
        if not arms_offset then arms_offset = false; client.error_log("[model] m_szArmsModel not found, sleeves off") end
    end
    if not arms_offset then return nil end
    local ptr = get_client_entity(entity_list, me)
    if ptr == nil then return nil end
    return ffi.cast(char_ptr_t, ptr) + arms_offset, (arms_size and arms_size > 0) and arms_size or 128
end

local sleeve_dirs = {
    fbi = "fbi", st6 = "st6", swat = "swat", sas = "sas", gendarmerie = "gign", diver = "st6",
    balkan = "balkan", professional = "professional", jungle_raider = "separatist",
}

local sleeve_options = {
    { "FBI", "fbi" }, { "SEAL Team 6", "st6" }, { "SWAT", "swat" }, { "SAS", "sas" }, { "GIGN", "gign" },
    { "GSG-9", "gsg9" }, { "IDF", "idf" }, { "Heavy (CT)", "ctm_heavy" },
    { "Balkan", "balkan" }, { "Anarchist", "anarchist" }, { "Separatist", "separatist" },
    { "Professional", "professional" }, { "Heavy (T)", "phoenix_heavy" },
}

local function sleeve_file(dir)
    return dir and ("models/weapons/v_models/arms/" .. dir .. "/v_sleeve_" .. dir .. ".mdl")
end

local function sleeve_path(pick, model_path)
    if pick == "match model" then
        return model_path and sleeve_file(sleeve_dirs[model_path:match("legacy/c?tm_(.-)_var")])
    end
    for _, s in ipairs(sleeve_options) do
        if s[1] == pick then return sleeve_file(s[2]) end
    end
end

local sleeve_names = { "default", "match model" }
for _, s in ipairs(sleeve_options) do sleeve_names[#sleeve_names + 1] = s[1] end

local sleeve_index = {}
local sleeve_original, sleeve_applied

local function set_sleeve(me, path)
    local buf, size = arms_buffer(me)
    if not buf then return end
    local current = ffi.string(buf)
    if path then
        if current == path or #path >= size then return end
        if current ~= sleeve_applied then sleeve_original = current end
        ffi.copy(buf, path)
        sleeve_applied = path
    else
        if sleeve_applied and sleeve_original and current == sleeve_applied then ffi.copy(buf, sleeve_original) end
        sleeve_original, sleeve_applied = nil, nil
    end
end

local TAB, BOX = "SKINS", "Model options"
local enabled = ui.new_checkbox(TAB, BOX, "Model changer")
local sleeves = ui.new_combobox(TAB, BOX, "Sleeves", sleeve_names)

-- MIGI (FamilyHook's weapon model changer): mods grouped per weapon like migi_enabled.txt, the
-- mods from migi\csgo\migi_addons. A pick shows at once: the engine's model precache list gets the mod's renamed copy
-- in the stock model's place, so whatever sets that index (the game, prediction, the knife changer) draws the mod.
-- The pick's pack also goes first in the file search order, for stock-named sounds and textures.
-- skeet's Lua has no file or Windows API, so tools/migi_prep.py builds the copies, packs and migi_manifest.lua.
local manifest = (function()
    local text = readfile("migi_manifest.lua")
    local chunk = text and loadstring(text)
    return chunk and chunk() or nil
end)()
local enabled_list = readfile("migi/csgo/migi_enabled.txt")
if not manifest or not enabled_list then
    client.error_log("[migi] migi_manifest.lua or migi/csgo/migi_enabled.txt missing (run tools/migi_prep.py), MIGI off")
end

local weapon_names = {
    v_bare_hands = "Arms", v_glove_anarchist = "Arms", v_glove_bloodhound = "Arms",
    gloves_ct = "Gloves (CT)", gloves_t = "Gloves (T)", glove_changer = "Glove changer gloves",
    v_knife_default_ct = "Knife", v_knife_default_t = "Knife", v_mach_negev = "Negev",
    v_pist_223 = "USP-S", v_pist_deagle = "Desert Eagle", v_pist_glock18 = "Glock-18", v_pist_hkp2000 = "P2000",
    v_rif_ak47 = "AK-47", v_rif_aug = "AUG", v_rif_famas = "FAMAS", v_rif_galilar = "Galil AR",
    v_rif_m4a1 = "M4A4", v_rif_m4a1_s = "M4A1-S", v_shot_mag7 = "MAG-7", v_shot_nova = "Nova",
    v_shot_xm1014 = "XM1014", v_smg_mp7 = "MP7", v_smg_mp9 = "MP9", v_smg_p90 = "P90",
    v_snip_awp = "AWP", v_snip_ssg08 = "SSG 08", v_snip_scar20 = "SCAR-20", v_snip_g3sg1 = "G3SG1",
}
local function slot_label(head)
    if head == "v_knife_default_t" then return "Knife (T only)" end
    local parts, seen = {}, {}
    for model in head:gmatch("%S+") do
        local name = weapon_names[model] or model
        if not seen[name] then seen[name] = true; parts[#parts + 1] = name end
    end
    return table.concat(parts, " + ")
end
local function addon_label(addon)
    return (addon:gsub("^p_", ""):gsub("_", " "):gsub("(%l)(%u)", "%1 %2"):gsub("(%d)(%u%l)", "%1 %2"):gsub("%f[%w]%l", string.upper))
end

local migi_groups = {}
if manifest and enabled_list then
    local group
    for line in enabled_list:gmatch("[^\r\n]+") do
        local head = line:match("^##%s*(.-)%s*$")
        if head then
            group = { key = head, label = slot_label(head), addons = { "off" }, names = { "Stock" }, raw = { Stock = "off" } }
            migi_groups[#migi_groups + 1] = group
        elseif group then
            local off, name = line:match("^%s*(#?)%s*(p_.-)%s*$")
            if name and manifest[name] then
                local label = addon_label(name)
                group.addons[#group.addons + 1] = name
                group.names[#group.names + 1] = label
                group.raw[label] = name
                if off == "" then group.default = name end
            end
        end
    end
end

-- Weapon mods are rows of skeet's own Weapon skin list (skeetsdk.skin_model_rows / skin_model, skin_models.cpp): the
-- held weapon's list shows its mods after the skins; clicking one toggles it, the skin pick stays. Arms mods (all
-- weapons) are a combo here next to the sleeves. Picks are kept in one saved string, "def=addon,...".
local sdk = skeetsdk
if not (sdk and sdk.skin_model_rows) then return error("model_changer: needs madrillasense with skeetsdk.skin_model_rows") end
local migi_picks = ui.new_string("MIGI picks", "")
local weapon_defs = {
    v_mach_negev = { 28 }, v_pist_223 = { 61 }, v_pist_deagle = { 1 }, v_pist_glock18 = { 4 }, v_pist_hkp2000 = { 32 },
    v_rif_ak47 = { 7 }, v_rif_aug = { 8 }, v_rif_famas = { 10 }, v_rif_galilar = { 13 }, v_rif_m4a1 = { 16 },
    v_rif_m4a1_s = { 60 }, v_shot_mag7 = { 27 }, v_shot_nova = { 35 }, v_shot_xm1014 = { 25 }, v_smg_mp7 = { 33 },
    v_smg_mp9 = { 34 }, v_smg_p90 = { 19 }, v_snip_awp = { 9 }, v_snip_ssg08 = { 40 }, v_snip_scar20 = { 38 },
    v_snip_g3sg1 = { 11 },
}
local knife_list_defs = { 42, 59 } -- skeet lists the held knife's own def (500..525) or the default knives
for d = 500, 525 do knife_list_defs[#knife_list_defs + 1] = d end
local is_knife_def = {}
for _, d in ipairs(knife_list_defs) do is_knife_def[d] = true end
weapon_defs.v_knife_default_ct, weapon_defs.v_knife_default_t = knife_list_defs, knife_list_defs

local def_addons, arms_addons = {}, { "off" } -- def -> ordered addon list (row n = addon n)
local arms_names, arms_raw, arms_default = { "Stock" }, { Stock = "off" }, nil
for _, g in ipairs(migi_groups) do
    if g.key:find("v_bare_hands", 1, true) then
        for i = 2, #g.addons do
            arms_addons[#arms_addons + 1] = g.addons[i]; arms_names[#arms_names + 1] = g.names[i]; arms_raw[g.names[i]] = g.addons[i]
        end
        arms_default = arms_default or g.default
    elseif not g.key:find("glove", 1, true) then -- gloves stay with skeet
        for m in g.key:gmatch("%S+") do
            for _, d in ipairs(weapon_defs[m] or {}) do
                local list = def_addons[d] or {}
                def_addons[d] = list
                for i = 2, #g.addons do
                    local dup = false
                    for _, a in ipairs(list) do dup = dup or a == g.addons[i] end
                    if not dup then list[#list + 1] = g.addons[i] end
                end
            end
        end
    end
end
local arms_combo = ui.new_combobox(TAB, BOX, "Arms model", arms_names)
if arms_default then ui.set(arms_combo, addon_label(arms_default)) end

local function parse_picks()
    local picks = {}
    for d, a in (ui.get(migi_picks) or ""):gmatch("(%d+)=([^,]+)") do picks[tonumber(d)] = a end
    if (ui.get(migi_picks) or "") == "" then -- first run: what the 2018 migi_enabled.txt had enabled
        for _, g in ipairs(migi_groups) do
            if g.default and not g.key:find("v_bare_hands", 1, true) then
                for m in g.key:gmatch("%S+") do for _, d in ipairs(weapon_defs[m] or {}) do picks[d] = g.default end end
            end
        end
    end
    return picks
end
local picks = parse_picks()
local picks_text = ui.get(migi_picks) -- what the saved string held when picks were last read or written

local function save_picks()
    local parts = {}
    for d, a in pairs(picks) do parts[#parts + 1] = d .. "=" .. a end
    table.sort(parts)
    picks_text = #parts > 0 and table.concat(parts, ",") or "none"
    ui.set(migi_picks, picks_text)
end

-- the picks into the skin list (marks which row is on)
local function push_choices()
    for d, list in pairs(def_addons) do
        local n = 0
        for i, a in ipairs(list) do if a == picks[d] then n = i end end
        sdk.skin_model(d, n)
    end
end

-- push the rows and the picks to the skin list
for d, list in pairs(def_addons) do
    local labels = {}
    for i, a in ipairs(list) do labels[i] = addon_label(a) end
    sdk.skin_model_rows(d, table.concat(labels, string.char(10)))
end
push_choices()

local function migi_saved_addons()
    local seen, out = {}, {}
    local arms = arms_raw[ui.get(arms_combo)]
    if arms and arms ~= "off" then seen[arms] = true; out[1] = arms end
    for d, a in pairs(picks) do
        if def_addons[d] and not seen[a] then seen[a] = true; out[#out + 1] = a end
    end
    table.sort(out, function(x, y) return x == arms or (y ~= arms and x < y) end)
    return out
end

-- IFileSystem::AddVPKFile / RemoveVPKFile: slots 112/113 (the function that warns "Extensionless VPK file", same as
-- the 2018 build); ISoundEmitterSystemBase::AddSoundOverrides / ClearSoundOverrides: slots 54/55.
local file_system = client.create_interface("filesystem_stdio.dll", "VFileSystem017")
local vpk_add = vfunc(file_system, 112, ffi.typeof("void(__thiscall*)(void*, const char*, int)"))
local vpk_remove = vfunc(file_system, 113, ffi.typeof("void(__thiscall*)(void*, const char*)"))
local emitter = client.create_interface("soundemittersystem.dll", "VSoundEmitter003")
local sound_add = emitter and vfunc(emitter, 54, ffi.typeof("void(__thiscall*)(void*, const char*)"))
local sound_clear = emitter and vfunc(emitter, 55, ffi.typeof("void(__thiscall*)(void*)"))

local sound_scripts_on = {}
local function apply_sound_scripts(addons, new_map) -- new_map: the engine already dropped every override
    if not emitter then return end
    if new_map then sound_scripts_on = {} end
    local want, lost = {}, false
    for _, a in ipairs(addons) do
        for _, s in ipairs(manifest[a].sounds) do want[s] = true end
    end
    for s in pairs(sound_scripts_on) do lost = lost or not want[s] end
    -- ponytail: clearing also drops the map's own sound overrides; scoped removal needs the saved-entry list
    if lost then sound_clear(emitter); sound_scripts_on = {} end
    for s in pairs(want) do
        if not sound_scripts_on[s] then sound_add(emitter, s); sound_scripts_on[s] = true end
    end
end

local migi_mounted, migi_vpks = {}, {}
local function migi_mount(addons)
    if table.concat(addons, "|") == table.concat(migi_mounted, "|") then return end
    for _, p in ipairs(migi_vpks) do vpk_remove(file_system, p) end
    migi_vpks = {}
    for _, a in ipairs(addons) do
        local p = manifest[a].vpk
        if p then vpk_add(file_system, p, 0); migi_vpks[#migi_vpks + 1] = p end
    end
    apply_sound_scripts(addons)
    migi_mounted = addons
    -- ponytail: FamilyHook called Snd_Restart_f directly (snd_restart needs sv_cheats); swapped sounds that were
    -- already played keep their old data until the next map. No mat_reloadtextures either (it blanked the Panorama
    -- HUD into black boxes): a mod's stock-named textures show from the next map
end

-- The HUD icon, weapon name and kill icon come from the knife's item definition, not its model: a knife mod built from
-- another knife gives your knives that knife's definition (on your client only; the server's comes back each update)
local knife_defs = {
    v_knife_bayonet = 500, v_knife_flip = 505, v_knife_gut = 506, v_knife_karam = 507, v_knife_m9_bay = 508,
    v_knife_tactical = 509, v_knife_falchion_advanced = 512, v_knife_survival_bowie = 514, v_knife_butterfly = 515,
    v_knife_push = 516, v_knife_ursus = 519, v_knife_gypsy_jackknife = 520, v_knife_stiletto = 522,
    v_knife_widowmaker = 523,
}
local migi_knife_def
local function knife_icon(me)
    if not migi_knife_def then return end
    for i = 0, 63 do
        local w = entity.get_prop(me, "m_hMyWeapons", i)
        if w and w > 0 and entity.get_classname(w) == "CKnife"
            and entity.get_prop(w, "m_iItemDefinitionIndex") ~= migi_knife_def then
            entity.set_prop(w, "m_iItemDefinitionIndex", migi_knife_def)
        end
    end
end

local migi_instant, migi_index = {}, {}
local function migi_rebuild()
    local addons, instant = {}, {}
    if manifest then
        for _, addon in ipairs(migi_saved_addons()) do
            addons[#addons + 1] = addon
            for stock, path in pairs(manifest[addon].copies) do instant[stock] = path end
        end
    end
    migi_mount(addons)
    -- The viewmodel flips between the T and CT default knife (the game vs the knife changer): both get the same copy,
    -- and a knife mod built from another knife (Karambit inside) also takes that knife's place
    local t, ct = "models/weapons/v_knife_default_t.mdl", "models/weapons/v_knife_default_ct.mdl"
    if instant[ct] or instant[t] then
        instant[t] = instant[ct] or instant[t]
        instant[ct] = instant[t]
        local inner = instant[t]:match("/(v_knife_[%w_]+%.mdl)$")
        if inner and not inner:find("^v_knife_default_") then instant["models/weapons/" .. inner] = instant[t] end
        migi_knife_def = inner and knife_defs[inner:sub(1, -5)]
    else
        migi_knife_def = nil
    end
    migi_instant = instant
end

-- The list (CClientState::model_precache) sits inside the client state, a heap object reached through a pointer the
-- engine loads as "mov ecx, [client state]; push 1; lea ecx, [ecx+8]; call GetModel". 8 bytes per model.
local get_model = vfunc(model_info, 1, ffi.typeof("void*(__thiscall*)(void*, int)"))
local function model_word(i)
    local m = i and i > 0 and get_model(model_info, i) or nil
    return m ~= nil and tonumber(ffi.cast("uint32_t", m)) or nil
end
local precache_list, migi_redirected = nil, {} -- stock index -> the engine's own model pointer
local function find_precache_list()
    local code = client.find_signature("engine.dll", "\x8B\x0D\xCC\xCC\xCC\xCC\x6A\x01\x8D\x49\x08\xE8")
    local holder = code and ffi.cast("uint32_t**", ffi.cast("uint32_t*", ffi.cast("uint8_t*", code) + 2)[0])[0]
    local a = get_model_index(model_info, "models/weapons/v_knife_default_ct.mdl")
    local wa, wb, wc = model_word(a), model_word(a + 1), model_word(a - 1)
    if holder == nil or not wa or not wb then return false end
    for i = 4, 0x4000 do -- the list starts ~0x5000 bytes in
        if holder[i] == wa then
            for s = 1, 4 do -- entry size in words, found from the neighbours
                if holder[i + s] == wb and (not wc or holder[i - s] == wc) then
                    return { base = holder + i - a * s, stride = s }
                end
            end
        end
    end
    client.error_log("[migi] model precache list not found, picks show after a map reload")
    return false
end

local migi_next_check = 0
local function migi_redirect(force)
    if not force and globals.realtime() < migi_next_check then return end
    migi_next_check = globals.realtime() + 0.25
    if precache_list == nil and next(migi_instant) then precache_list = find_precache_list() end
    local list = precache_list
    if not list then return end
    local want = {}
    for stock, path in pairs(migi_instant) do
        local si = get_model_index(model_info, stock)
        if si and si > 0 then
            if migi_index[path] == nil then migi_index[path] = precache(path) end
            want[si] = model_word(migi_index[path])
        end
    end
    local changed = false
    for si, original in pairs(migi_redirected) do
        if not want[si] then
            list.base[si * list.stride] = original
            migi_redirected[si], changed = nil, true
        end
    end
    for si, w in pairs(want) do
        local slot = list.base + si * list.stride
        if slot[0] ~= w then
            migi_redirected[si] = slot[0]
            slot[0] = w
            changed = true
        end
    end
    if changed then
        -- entities keep the model they looked up, so the local viewmodel looks its index up again once
        local me = entity.get_local_player()
        local vm = me and entity.get_prop(me, "m_hViewModel", 0)
        local ptr = vm and vm > 0 and get_client_entity(entity_list, vm)
        if ptr and ptr ~= nil then vfunc(ptr, 75, set_model_index_t)(ptr, entity.get_prop(vm, "m_nModelIndex")) end
    end
end

-- Clicks in the skin list land in skin_models.cpp; poll them (knife rows are shared by every knife def).
local next_poll = 0
local arms_pick = ui.get(arms_combo)
local function poll_picks()
    if globals.realtime() < next_poll then return end
    next_poll = globals.realtime() + 0.2
    -- a config load replaced the saved picks string: take its picks
    if ui.get(migi_picks) ~= picks_text or ui.get(arms_combo) ~= arms_pick then
        picks, picks_text, arms_pick = parse_picks(), ui.get(migi_picks), ui.get(arms_combo)
        push_choices()
        return migi_rebuild()
    end
    local changed = false
    for d, list in pairs(def_addons) do
        local n = sdk.skin_model(d)
        local a = n > 0 and list[n] or nil
        if a ~= picks[d] then
            picks[d], changed = a, true
            if is_knife_def[d] then
                for _, k in ipairs(knife_list_defs) do
                    if k ~= d and def_addons[k] then
                        picks[k] = a
                        local m = 0
                        for i, x in ipairs(def_addons[k]) do if x == a then m = i end end
                        sdk.skin_model(k, m)
                    end
                end
            end
            break
        end
    end
    if changed then save_picks(); migi_rebuild() end
end
ui.set_callback(arms_combo, function() migi_rebuild() end)
migi_rebuild()

local get_model_name = vfunc(model_info, 3, ffi.typeof("const char*(__thiscall*)(void*, void*)"))
local function current_model(me)
    local model = get_model(model_info, entity.get_prop(me, "m_nModelIndex") or 0)
    return model ~= nil and ffi.string(get_model_name(model_info, model)) or nil
end

client.set_event_callback("pre_render", function()
    local me = entity.get_local_player()
    poll_picks()
    if not me or not entity.is_alive(me) then return end
    migi_redirect()
    knife_icon(me)
    local sleeve = ui.get(enabled) and sleeve_path(ui.get(sleeves), current_model(me)) or nil
    if sleeve then
        if sleeve_index[sleeve] == nil then
            sleeve_index[sleeve] = precache(sleeve)
            if sleeve_index[sleeve] <= 0 then client.error_log("[model] ", sleeve, " could not be loaded") end
        end
        if sleeve_index[sleeve] <= 0 then sleeve = nil end
    end
    set_sleeve(me, sleeve)
end)

client.set_event_callback("net_update_end", function()
    local me = entity.get_local_player()
    if not me or not entity.is_alive(me) then return end
    migi_redirect()
    knife_icon(me)
end)

client.set_event_callback("level_init", function()
    migi_index, migi_redirected = {}, {} -- the new map filled the precache list afresh
    if precache_list == false then precache_list = nil end -- try finding it again
    migi_rebuild()
    apply_sound_scripts(migi_mounted, true) -- the map change cleared them
    sleeve_index, sleeve_original, sleeve_applied = {}, nil, nil
end)

client.set_event_callback("shutdown", function()
    local me = entity.get_local_player()
    if me then set_sleeve(me, nil) end
    migi_instant = {}
    migi_redirect(true)
    migi_mount({})
end)
