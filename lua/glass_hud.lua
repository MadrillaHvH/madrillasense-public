-- Glass HUD: a port of Persistence's "Glass HUD" and "1000$ Indicators" (Neverlose script Persistence_opensource.lua,
-- persistence/features/visual/glass_hud) to skeet Lua.
--
-- The original draws through its own D3D9 overlay DLL with a liquid-glass shader, Segoe UI text and Font Awesome
-- icons. Here:
--   * glass panels go through skeetsdk.glass (madrillasense: the blurred frame, tinted, brightened and bent along a
--     rounded rim, drawn under everything the cheat draws);
--   * text goes through skeetsdk.glyph (GDI glyphs in Segoe UI / Bahnschrift, icons from the Font Awesome fonts
--     madrillasense embeds), cached as textures;
--   * stock-HUD hiding and the chat capture are Persistence's own Panorama code (set_mask / restore / live_chat);
--   * the stats are Persistence's formulas: var = std deviation of the frame time over 128 frames, choke = choked
--     commands, sv / dev = the server's frame time and deviation (skeetsdk.net_info).
-- Without those natives (an older skeet.dll) it falls back to flat panels and skeet's fonts.
--
-- VISUALS > Other ESP: "Glass HUD" (parts, colours, font, glass) and "Glass indicators" (side indicators, usable
-- without the rest).

local ffi = require "ffi"
local sdk = skeetsdk or {}

local TAB, GROUP = "VISUALS", "Other ESP"
local PARTS = { "Watermark", "Score bar", "Scoreboard", "Health / armor", "Weapons / ammo", "Stats panel",
    "Kill feed", "Chat", "Radar", "Keybinds", "Spectators", "Console" }
local enabled = ui.new_checkbox(TAB, GROUP, "Glass HUD")
local accent = ui.new_color_picker(TAB, GROUP, "Glass HUD accent", 110, 165, 255, 255)
local parts = ui.new_multiselect(TAB, GROUP, "\nGlass HUD parts", PARTS)
local panel_label = ui.new_label(TAB, GROUP, "Glass HUD tint")
local panel_color = ui.new_color_picker(TAB, GROUP, "Glass HUD tint color", 24, 30, 42, 105)
local font_choice = ui.new_combobox(TAB, GROUP, "Glass HUD font", { "Segoe UI", "Bahnschrift", "Skeet" })
local watermark_label = ui.new_label(TAB, GROUP, "Glass HUD watermark text")
local watermark_text = ui.new_textbox(TAB, GROUP, "\nGlass HUD watermark")
ui.set(parts, PARTS)

local INDICATORS = { "Double tap", "Hide shots", "Hit chance", "Min damage", "Manual yaw", "Fake duck", "Freestanding",
    "Body aim", "Safe point", "Fakewalk", "Massive fake", "Ping spike" }
local ind_enabled = ui.new_checkbox(TAB, GROUP, "Glass indicators")
local ind_color = ui.new_color_picker(TAB, GROUP, "Glass indicators color", 120, 175, 255, 255)
local ind_list = ui.new_multiselect(TAB, GROUP, "\nGlass indicators list", INDICATORS)
local ind_y = ui.new_slider(TAB, GROUP, "\nGlass indicators height", 10, 90, 45, true, "%")
ui.set(ind_list, { "Double tap", "Hide shots", "Hit chance", "Min damage", "Manual yaw", "Fake duck", "Freestanding" })

local function sync_visibility()
    local on = ui.get(enabled)
    for _, item in ipairs({ parts, panel_label, panel_color, font_choice, watermark_label, watermark_text }) do ui.set_visible(item, on) end
    ui.set_visible(ind_list, ui.get(ind_enabled))
    ui.set_visible(ind_y, ui.get(ind_enabled))
end
sync_visibility()
ui.set_callback(ind_enabled, sync_visibility)

------------------------------------------------------------------ panorama: stock HUD hiding, chat, game info
local js = panorama.loadstring([[
    var changed = [], current_mask = -1, names = {}, live_nodes = [], live_serial = 0;
    function valid(p) { try { return p && p.IsValid(); } catch (e) { return false; } }
    function child(id) { var r = $.GetContextPanel(); return valid(r) ? r.FindChildTraverse(id) : null; }
    function restore() {
        for (var i = 0; i < changed.length; i++) if (valid(changed[i].panel)) {
            try { changed[i].panel.style.opacity = changed[i].opacity; changed[i].panel.style.visibility = changed[i].visibility || null; } catch (e) {}
            if (changed[i].soft) try { changed[i].panel.hittest = true; changed[i].panel.hittestchildren = true; } catch (e) {}
        }
        changed = []; current_mask = -1;
    }
    // Game animations may write opacity back every frame; visibility keeps replaced panels hidden anyway.
    // soft: opacity only, the panel stays live (the scoreboard keeps its right-click mouse mode), but takes no
    // clicks: the invisible stock rows would otherwise catch the ones meant for ours
    function hide_panel(p, soft) {
        if (!valid(p)) return;
        if (soft) try { p.hittest = false; p.hittestchildren = false; } catch (e) {}
        for (var i = 0; i < changed.length; i++) if (changed[i].panel === p) { p.style.opacity = '0'; if (!soft) p.style.visibility = 'collapse'; return; }
        var o = p.style.opacity;
        changed.push({ panel: p, soft: soft, opacity: (o === undefined || o === null || o === '') ? '1' : String(o), visibility: p.style.visibility });
        p.style.opacity = '0'; if (!soft) p.style.visibility = 'collapse';
    }
    function hide(id, soft) { hide_panel(child(id), soft); }
    function plain(text) {
        return String(text).replace(/<br\s*\/?\s*>/gi, ' ').replace(/<\/?(?:font|span|b|i|u|p)(?:\s[^>]*)?>/gi, '').replace(/<img\b[^>]*>/gi, '')
            .replace(/&lt;/g, '<').replace(/&gt;/g, '>').replace(/&amp;/g, '&').replace(/&quot;/g, '"')
            .replace(/\x07[0-9a-f]{6}|\x08[0-9a-f]{8}/gi, '').replace(/[\x01-\x08\x0b-\x1f]/g, '');
    }
    // Persistence's live_chat: every chat label, with an id that stays with the panel.
    function live_chat(hide_them) {
        var chat = child('HudChat'), result = [];
        function visit(p, depth) {
            if (!valid(p) || depth > 10 || result.length >= 64) return;
            try { if (p.BHasClass('ChatLabelClass')) {
                var node = null;
                for (var i = 0; i < live_nodes.length; i++) if (live_nodes[i].panel === p) { node = live_nodes[i]; break; }
                if (!node) { node = { panel: p, id: ++live_serial }; live_nodes.push(node); }
                var text = plain(p.text || '').trim();
                if (text) result.push(node.id + '\x01' + text);
                if (hide_them) hide_panel(p);
            } } catch (e) {}
            try { for (var j = 0; j < p.GetChildCount(); j++) visit(p.GetChild(j), depth + 1); } catch (e) {}
        }
        visit(chat, 0);
        live_nodes = live_nodes.filter(function(n) { return valid(n.panel); }).slice(-128);
        return result.join('\x02');
    }
    return {
        set_mask: function(mask) {
            if (mask !== current_mask) restore();
            current_mask = mask;
            if (mask & 1) hide('HudHealthArmor');
            if (mask & 2) { hide('HudWeaponPanel'); hide('HudWeaponSelection'); }
            if (mask & 4) { hide('HudTeamCounter'); hide('HudMoney'); }
            if (mask & 8) hide('ScoreboardContainer', true);
            if (mask & 32) hide('HudDeathNotice');
            if (mask & 128) {
                hide('HudRadar');
                // the bomb / defuse block is a radar sibling, not part of HudRadar
                var icons = child('HudGameIcons'), bomb = valid(icons) ? icons.GetChild(0) : null;
                if (valid(bomb) && bomb.BHasClass('hud-game-icons-defuse')) hide_panel(bomb);
            }
        },
        chat: function(hide_them) { return live_chat(hide_them); },
        chat_open: function() {
            var chat = child('HudChat');
            try { return valid(chat) && (chat.BHasClass('chat-open') || chat.BHasClass('chat-focus') || chat.BHasClass('hudchat-open')); } catch (e) { return false; }
        },
        restore: restore,
        // the stock scoreboard's player menu (profile, mute, block, report, commend) for one of our rows
        player_card: function(index) {
            try {
                var xuid = GameStateAPI.GetPlayerXuidStringFromEntIndex(index);
                if (!xuid || xuid === '0') return false;
                UiToolkitAPI.ShowCustomLayoutContextMenuParameters('', '', 'file://{resources}/layout/context_menus/context_menu_playercard.xml', 'xuid=' + xuid);
                return true;
            } catch (e) { return false; }
        },
        server: function() { try { return GameStateAPI.GetServerName() || ''; } catch (e) { return ''; } },
        mode: function() { try { return GameStateAPI.GetGameModeName(true) || ''; } catch (e) { return ''; } },
        // the stock scoreboard's round history: one letter per round, c / t / - (not played or unknown)
        rounds: function() {
            try {
                var data = GameStateAPI.GetScoreDataJSO().rounddata, out = '';
                for (var i = 1; i <= 64; i++) {
                    var r = data[i];
                    if (typeof r !== 'object' || !r.result) { out += '-'; continue; }
                    out += r.result.charAt(0) === 'c' ? 'c' : (r.result.charAt(0) === 't' ? 't' : '-');
                }
                return out;
            } catch (e) { return ''; }
        },
        // skill group icon name for a player ('' when unranked)
        rank: function(ent) {
            try {
                var n = GameStateAPI.GetPlayerCompetitiveRanking(GameStateAPI.GetPlayerXuidStringFromEntIndex(ent));
                if (!(n > 0)) return '';
                return (GameStateAPI.GetGameModeInternalName(false) === 'scrimcomp2v2' ? 'wingman' : 'skillgroup') + n;
            } catch (e) { return ''; }
        },
        weapon: function(def) {
            if (names[def] === undefined) {
                try { names[def] = InventoryAPI.GetItemDefinitionName(InventoryAPI.GetFauxItemIDFromDefAndPaintIndex(def, 0)) || ''; }
                catch (e) { names[def] = ''; }
            }
            return names[def];
        }
    };
]], "CSGOHud")()

-- the stats panel replaces CS:GO's net_graph: keep it at 0 while the panel is on, give the old value back after
local saved_net_graph = nil
local function net_graph(off)
    if off then
        local v = cvar.net_graph:get_int()
        if v ~= 0 then saved_net_graph = saved_net_graph or v; cvar.net_graph:set_int(0) end
    elseif saved_net_graph then
        cvar.net_graph:set_int(saved_net_graph)
        saved_net_graph = nil
    end
end

local function restore() pcall(js.restore) net_graph(false) end
client.set_event_callback("shutdown", restore)
ui.set_callback(enabled, function() sync_visibility() if not ui.get(enabled) then restore() end end)

------------------------------------------------------------------ game files: SVG icons, radar overviews
local file_system = ffi.cast("void***", client.create_interface("filesystem_stdio.dll", "VBaseFileSystem011"))
local fs_vt = file_system[0] -- IBaseFileSystem: 0 Read, 2 Open, 3 Close, 7 Size
local fs_read = ffi.cast("int(__thiscall*)(void*, void*, int, void*)", fs_vt[0])
local fs_open = ffi.cast("void*(__thiscall*)(void*, const char*, const char*, const char*)", fs_vt[2])
local fs_close = ffi.cast("void(__thiscall*)(void*, void*)", fs_vt[3])
local fs_size = ffi.cast("unsigned int(__thiscall*)(void*, void*)", fs_vt[7])

local function read_game_file(path)
    local handle = fs_open(file_system, path, "rb", "GAME")
    if handle == nil then return nil end
    local size = fs_size(file_system, handle)
    local buffer = ffi.new("uint8_t[?]", size)
    fs_read(file_system, buffer, size, handle)
    fs_close(file_system, handle)
    return buffer, size
end

local svgs = {} -- "path@height" -> { texture, w, h } or false
local function svg(path, height)
    local key = path .. "@" .. height
    if svgs[key] == nil then
        svgs[key] = false
        pcall(function()
            local buffer, size = read_game_file("materials/panorama/images/" .. path .. ".svg")
            if not buffer then return end
            local text = ffi.string(buffer, size)
            local vw, vh = text:match('viewBox="[%d%.%-]+[%s,]+[%d%.%-]+[%s,]+([%d%.]+)[%s,]+([%d%.]+)"')
            local w = math.max(1, math.floor(height * ((tonumber(vw) or 1) / (tonumber(vh) or 1)) + 0.5))
            local texture = renderer.load_svg(text, w, height)
            if texture then svgs[key] = { texture, w, height } end
        end)
    end
    return svgs[key] or nil
end

-- draws an SVG icon, returns its width (0 when it isn't there)
local function draw_svg(path, x, y, height, r, g, b, a)
    local i = svg(path, height)
    if not i then return 0 end
    renderer.texture(i[1], x, y, i[2], i[3], r, g, b, a, "f")
    return i[2]
end

------------------------------------------------------------------ text: GDI glyphs (Segoe UI, Font Awesome)
local FA_FACE = "Font Awesome 7 Free Solid"
-- flag -> size, weight: "" body, "b" bold, "+" large, "-" small, "i" indicators
local STYLES = { [""] = { 13, 600 }, b = { 13, 700 }, ["+"] = { 21, 600 }, ["-"] = { 10, 700 }, i = { 16, 700 }, x = { 27, 600 } }

local function utf8_codes(s)
    local codes = {}
    for ch in s:gmatch("[%z\1-\127\194-\244][\128-\191]*") do
        local b1, n = ch:byte(1), #ch
        local cp = n == 1 and b1 or n == 2 and (b1 % 32) * 64 + ch:byte(2) % 64
            or n == 3 and ((b1 % 16) * 64 + ch:byte(2) % 64) * 64 + ch:byte(3) % 64
            or (((b1 % 8) * 64 + ch:byte(2) % 64) * 64 + ch:byte(3) % 64) * 64 + ch:byte(4) % 64
        codes[#codes + 1] = cp
    end
    return codes
end

local glyphs = {}
local function glyph(face, size, weight, cp)
    local key = face .. "|" .. size .. "|" .. weight .. "|" .. cp
    local g = glyphs[key]
    if g == nil then
        g = false
        local rgba, w, h, advance, pad = sdk.glyph(face, size, weight, cp)
        if rgba and w then g = { renderer.load_rgba(rgba, w, h), w, h, advance, pad } end
        glyphs[key] = g
    end
    return g or nil
end

local function face()
    local choice = ui.get(font_choice)
    if choice == "Skeet" or not sdk.glyph then return nil end
    return choice
end

local function style_of(flags)
    if flags:find("x", 1, true) then return "x" end
    if flags:find("i", 1, true) then return "i" end
    if flags:find("+", 1, true) then return "+" end
    if flags:find("-", 1, true) then return "-" end
    if flags:find("b", 1, true) then return "b" end
    return ""
end

local function measure(flags, s)
    s = tostring(s)
    local f = face()
    if not f then
        local w, h = renderer.measure_text((flags:gsub("x", "+"):gsub("[is]", "b")), s)
        return w, h
    end
    local st = STYLES[style_of(flags)]
    local w, h = 0, math.floor(st[1] * 1.33 + 0.5)
    for _, cp in ipairs(utf8_codes(s)) do
        local g = glyph(f, st[1], st[2], cp)
        if g then w, h = w + g[4], g[3] end
    end
    return w, h
end

-- renderer.text, with flags "c" (centre), "r" (right), "b" / "+" / "-" / "i" (style); "s" adds a soft dark shadow
local function text(x, y, r, g, b, a, flags, s)
    s = tostring(s)
    local f = face()
    if not f then
        local sf = flags:gsub("x", "+"):gsub("[is]", "")
        if flags:find("i", 1, true) then sf = sf .. "b" end
        if flags:find("s", 1, true) then renderer.text(x + 1, y + 1, 0, 0, 0, math.floor(a * 0.6), sf, 0, s) end
        renderer.text(x, y, r, g, b, a, sf, 0, s)
        return
    end
    local w, h = measure(flags, s)
    if flags:find("c", 1, true) then x, y = x - w / 2, y - h / 2 elseif flags:find("r", 1, true) then x = x - w end
    x, y = math.floor(x + 0.5), math.floor(y + 0.5)
    local st = STYLES[style_of(flags)]
    local codes = utf8_codes(s)
    if flags:find("s", 1, true) then
        local sx = x
        for _, cp in ipairs(codes) do
            local gl = glyph(f, st[1], st[2], cp)
            if gl then
                for _, o in ipairs({ { 1, 1, 0.55 }, { 0, 1, 0.3 }, { 1, 0, 0.3 }, { -1, 0, 0.2 }, { 0, -1, 0.2 } }) do
                    renderer.texture(gl[1], math.floor(sx - gl[5] + 0.5) + o[1], y + o[2], gl[2], gl[3], 0, 0, 0, math.floor(a * o[3]), "f")
                end
                sx = sx + gl[4]
            end
        end
    end
    for _, cp in ipairs(codes) do
        local gl = glyph(f, st[1], st[2], cp)
        if gl then
            renderer.texture(gl[1], math.floor(x - gl[5] + 0.5), y, gl[2], gl[3], r, g, b, a, "f")
            x = x + gl[4]
        end
    end
end

-- a Font Awesome icon (skeetsdk.get_icon names), returns its width
local icon_codes = {}
local function fa(name, x, y, size, r, g, b, a, shadow)
    local code = icon_codes[name]
    if code == nil then
        local ch = sdk.get_icon and sdk.get_icon("solid/" .. name)
        code = ch and utf8_codes(ch)[1] or false
        icon_codes[name] = code
    end
    if not code then return 0 end
    if not sdk.glyph then
        local ch = sdk.get_icon("solid/" .. name)
        renderer.text(x, y, r, g, b, a, shadow and "d" or "", 0, ch)
        return (renderer.measure_text("", ch))
    end
    local gl = glyph(FA_FACE, size, 400, code)
    if not gl then return 0 end
    if shadow then
        renderer.texture(gl[1], x - gl[5] + 1, y + 1, gl[2], gl[3], 0, 0, 0, math.floor(a * 0.6), "f")
    end
    renderer.texture(gl[1], math.floor(x - gl[5] + 0.5), y, gl[2], gl[3], r, g, b, a, "f")
    return gl[4]
end

------------------------------------------------------------------ panels
local function rounded(x, y, w, h, rad, r, g, b, a)
    if w <= 0 or h <= 0 or a <= 0 then return end
    rad = math.min(rad, math.floor(math.min(w, h) / 2))
    renderer.rectangle(x + rad, y, w - rad * 2, h, r, g, b, a)
    renderer.rectangle(x, y + rad, rad, h - rad * 2, r, g, b, a)
    renderer.rectangle(x + w - rad, y + rad, rad, h - rad * 2, r, g, b, a)
    renderer.circle(x + rad, y + rad, r, g, b, a, rad, 180, 0.25)
    renderer.circle(x + w - rad, y + rad, r, g, b, a, rad, 90, 0.25)
    renderer.circle(x + rad, y + h - rad, r, g, b, a, rad, 270, 0.25)
    renderer.circle(x + w - rad, y + h - rad, r, g, b, a, rad, 0, 0.25)
end

local function rounded_outline(x, y, w, h, rad, r, g, b, a)
    rad = math.min(rad, math.floor(math.min(w, h) / 2))
    renderer.rectangle(x + rad, y, w - rad * 2, 1, r, g, b, a)
    renderer.rectangle(x + rad, y + h - 1, w - rad * 2, 1, r, g, b, a)
    renderer.rectangle(x, y + rad, 1, h - rad * 2, r, g, b, a)
    renderer.rectangle(x + w - 1, y + rad, 1, h - rad * 2, r, g, b, a)
    renderer.circle_outline(x + rad, y + rad, r, g, b, a, rad, 180, 0.25, 1)
    renderer.circle_outline(x + w - rad, y + rad, r, g, b, a, rad, 270, 0.25, 1)
    renderer.circle_outline(x + rad, y + h - rad, r, g, b, a, rad, 90, 0.25, 1)
    renderer.circle_outline(x + w - rad, y + h - rad, r, g, b, a, rad, 0, 0.25, 1)
end

local glass_warned = false
-- a glass panel: real glass (skeetsdk.glass) when on, else a flat tinted fill; a faint light edge either way
local function glass(x, y, w, h, rad, fade)
    fade = fade or 1
    local r, g, b, a = ui.get(panel_color)
    local real, why = false, nil
    if sdk.glass and fade > 0.98 then
        local ok, reason = sdk.glass(x, y, w, h, rad, r, g, b, a, 0.22, math.min(12, h / 3), math.min(14, h / 2.5))
        real, why = ok == 1, reason
    end
    if not real and why and why ~= 0 and not glass_warned then
        glass_warned = true
        print(why == 1 and "glass hud: renderer hooks not installed, drawing flat panels"
            or "glass hud: glass shader failed (%TEMP%/madrillasense_glass.log), drawing flat panels")
    end
    if not real then
        rounded(x, y, w, h, rad, r, g, b, math.floor(math.max(a, 170) * fade))
        rounded_outline(x, y, w, h, rad, 255, 255, 255, math.floor(40 * fade))
    end
end

-- a pill like the screenshot's health / ammo: glass with an accent rim along the bottom
local function pill(x, y, w, h)
    glass(x, y, w, h, math.floor(h / 2))
    local r, g, b = ui.get(accent)
    renderer.rectangle(x + math.floor(h / 2), y + h - 1, w - h, 1, r, g, b, 200)
end

------------------------------------------------------------------ game data
local CT, T = 3, 2
local CT_COLOR, T_COLOR = { 110, 165, 255 }, { 235, 190, 80 }

local function team_scores()
    local ct, t = 0, 0
    for _, team in ipairs(entity.get_all("CCSTeam")) do
        local num = entity.get_prop(team, "m_iTeamNum")
        if num == CT then ct = entity.get_prop(team, "m_scoreTotal") or 0 elseif num == T then t = entity.get_prop(team, "m_scoreTotal") or 0 end
    end
    return ct, t
end

local function round_time_left()
    local rules = entity.get_game_rules()
    if not rules then return 0 end
    local start = entity.get_prop(rules, "m_fRoundStartTime") or 0
    if entity.get_prop(rules, "m_bFreezePeriod") == 1 then return math.max(0, start - globals.curtime()) end
    return math.max(0, start + (entity.get_prop(rules, "m_iRoundTime") or 0) - globals.curtime())
end

-- Panorama answers, asked at most every `every` seconds
local cache = {}
local function cached(key, every, fn, ...)
    local entry = cache[key]
    local now = globals.realtime()
    if entry and now < entry.next then return entry.value end
    local ok, value = pcall(fn, ...)
    cache[key] = { value = ok and value or "", next = now + every }
    return cache[key].value
end

local function map_name()
    local map = (globals.mapname() or ""):gsub("^.*/", ""):gsub("^%a%a_", "")
    return (map:gsub("^%l", string.upper))
end

-- Steam avatars, as esp_styles.lua: one texture per account, asked again every 0.6 s, 12 times at most
local avatars = {}
local function avatar_texture(player)
    local account = entity.get_steam64(player)
    if not (sdk.steam_avatar and account and account > 0) then return nil end
    local entry = avatars[account]
    if entry == nil then entry = { tries = 0, next = 0 } avatars[account] = entry end
    if entry.texture or entry.tries >= 12 or globals.realtime() < entry.next then return entry.texture end
    entry.tries, entry.next = entry.tries + 1, globals.realtime() + 0.6
    local rgba, w, h = sdk.steam_avatar(account)
    if rgba and w then entry.texture = renderer.load_rgba(rgba, w, h) end
    return entry.texture
end

local revealer_ok, revealer = pcall(require, "gamesense/cheat_revealer")
local function cheat_of(player)
    if not revealer_ok then return nil end
    local ok, cheat = pcall(revealer.get_cheat, player)
    if ok and cheat and cheat.cheat_id and cheat.cheat_id ~= "wh" then return cheat end
end

-- mouse: clicks on the HUD (scoreboard icons) while the cursor is free (menu open or the scoreboard's mouse mode)
local mouse_was_down, right_was_down, scoreboard_mouse = false, false, false
local function clicked_in(x, y, w, h)
    -- skeetsdk.cursor follows the scoreboard's free cursor; ui.mouse_position only moves with the menu open
    local mx, my
    if sdk.cursor and not ui.is_menu_open() then mx, my = sdk.cursor() end
    if not mx then mx, my = ui.mouse_position() end
    return mx >= x and mx <= x + w and my >= y and my <= y + h
end

------------------------------------------------------------------ watermark (top right)
local fps = 0
local function draw_watermark(sw)
    local ft = globals.absoluteframetime()
    if ft > 0 then fps = fps * 0.95 + (1 / ft) * 0.05 end
    local ping = client.latency() * 1000
    if sdk.net_info then
        local lo, li = sdk.net_info()
        if lo then ping = (lo + li) * 1000 end
    end
    local r, g, b = ui.get(accent)
    local name = ui.get(watermark_text)
    if name == "" then name = "madrillasense" end
    -- one layout pass measures (draw = false), the second draws: the box always fits what is drawn
    local H, PAD, ICON = 26, 12, 12
    local items = { { "t", name, r, g, b, 18 }, { "i", "gauge-high", 5 }, { "t", string.format("%d fps", fps), 235, 235, 235, 14 },
        { "i", "signal", 5 }, { "t", string.format("%d ms", ping), 235, 235, 235, 0 } }
    local function layout(x, y, draw)
        for _, it in ipairs(items) do
            if it[1] == "t" then
                local tw, th = measure("b", it[2])
                if draw then text(x, y + math.floor((H - th) / 2), it[3], it[4], it[5], 255, "b", it[2]) end
                x = x + tw + it[6]
            else
                local iw = draw and fa(it[2], x, y + math.floor((H - ICON * 1.33) / 2), ICON, r, g, b, 255)
                    or fa(it[2], -100, -100, ICON, 0, 0, 0, 0)
                x = x + iw + it[3]
            end
        end
        return x
    end
    local w = layout(0, 0, false) + PAD * 2
    local x, y = sw - w - 20, 12
    glass(x, y, w, H, 9)
    layout(x + PAD, y, true)
end

------------------------------------------------------------------ score pill (top centre)
local PILL_W, PILL_H = 130, 28
local function draw_score_pill(cx, y)
    local ct, t = team_scores()
    local left = math.floor(round_time_left())
    local x = cx - PILL_W / 2
    glass(x, y, PILL_W, PILL_H, PILL_H / 2)
    text(x + 22, y + PILL_H / 2, CT_COLOR[1], CT_COLOR[2], CT_COLOR[3], 255, "c+", ct)
    text(cx, y + PILL_H / 2, 235, 235, 235, 255, "cb", string.format("%d:%02d", left / 60, left % 60))
    text(x + PILL_W - 22, y + PILL_H / 2, T_COLOR[1], T_COLOR[2], T_COLOR[3], 255, "c+", t)
end

------------------------------------------------------------------ scoreboard
local BOARD_W, ROW_H = 720, 34
local COLUMNS = { { "Money", 369 }, { "Ping", 417 }, { "K", 477 }, { "A", 530 }, { "D", 584 }, { "MVP", 634 }, { "Score", 684 } }
local saved_volume = nil

local function team_rows(team)
    local resource = entity.get_player_resource()
    local rows = {}
    if not resource then return rows end
    for i = 1, globals.maxplayers() do
        if entity.get_prop(resource, "m_bConnected", i) == 1 and entity.get_prop(resource, "m_iTeam", i) == team then
            rows[#rows + 1] = {
                index = i,
                name = entity.get_player_name(i),
                alive = entity.get_prop(resource, "m_bAlive", i) == 1,
                money = entity.get_prop(i, "m_iAccount"),
                ping = entity.get_prop(resource, "m_iPing", i) or 0,
                k = entity.get_prop(resource, "m_iKills", i) or 0,
                a = entity.get_prop(resource, "m_iAssists", i) or 0,
                d = entity.get_prop(resource, "m_iDeaths", i) or 0,
                mvp = entity.get_prop(resource, "m_iMVPs", i) or 0,
                score = entity.get_prop(resource, "m_iScore", i) or 0,
            }
        end
    end
    table.sort(rows, function(p, q) if p.score ~= q.score then return p.score > q.score end return p.index < q.index end)
    return rows
end

local function spectator_count()
    local resource = entity.get_player_resource()
    local n = 0
    if resource then
        for i = 1, globals.maxplayers() do
            if entity.get_prop(resource, "m_bConnected", i) == 1 and entity.get_prop(resource, "m_iTeam", i) == 1 then n = n + 1 end
        end
    end
    return n
end

local function fit(flags, s, width)
    if measure(flags, s) <= width then return s end
    local codes = {}
    for ch in s:gmatch("[%z\1-\127\194-\244][\128-\191]*") do codes[#codes + 1] = ch end
    while #codes > 1 and measure(flags, table.concat(codes) .. "...") > width do codes[#codes] = nil end
    return table.concat(codes) .. "..."
end

local function draw_team(x, y, title, color, rows, me, mouse_click)
    text(x + 12, y, color[1], color[2], color[3], 255, "b", title)
    for _, col in ipairs(COLUMNS) do text(x + col[2], y + 8, 150, 150, 160, 255, "c", col[1]) end
    y = y + 22
    for _, row in ipairs(rows) do
        local a = row.alive and 255 or 120
        local hover = clicked_in(x + 6, y, BOARD_W - 12, ROW_H - 3)
        if row.index == me or hover then rounded(x + 6, y, BOARD_W - 12, ROW_H - 3, 5, 255, 255, 255, hover and 26 or 14) end
        if hover and mouse_click then pcall(js.player_card, row.index) end
        renderer.rectangle(x + 12, y + 4, 2, ROW_H - 11, color[1], color[2], color[3], a)
        local cx = x + 20
        local avatar = avatar_texture(row.index)
        if avatar then
            renderer.texture(avatar, cx, y + 2, 26, 26, 255, 255, 255, a, "f")
        else
            rounded(cx, y + 2, 26, 26, 4, 40, 42, 50, 220)
            text(cx + 13, y + 15, 200, 200, 200, a, "cb", "?")
        end
        cx = cx + 32
        local cheat = cheat_of(row.index)
        if cheat then
            rounded(cx, y + 3, 18, 13, 3, 0, 0, 0, 170)
            text(cx + 9, y + 9, 235, 235, 235, a, "c-", cheat.cheat_id:upper():sub(1, 2))
            cx = cx + 22
        end
        local name = fit("", row.name, x + 330 - cx)
        text(cx, y + 2, 235, 235, 235, a, "", name)
        if not row.alive then
            fa("skull", math.min(cx + measure("", name) + 6, x + 334), y + 4, 11, 220, 220, 220, 200)
        end
        local rank = cached("rank" .. row.index, 3, js.rank, row.index)
        if rank ~= "" then draw_svg("icons/skillgroups/" .. rank, cx, y + 19, 11, 255, 255, 255, a) end
        local values = { row.money and ("$" .. row.money) or "", row.ping, row.k, row.a, row.d, row.mvp > 0 and row.mvp or "", row.score }
        for i, col in ipairs(COLUMNS) do text(x + col[2], y + ROW_H / 2 - 1, 230, 230, 230, a, "c", values[i]) end
        y = y + ROW_H
    end
    return y + 8
end

-- the three header icons: net graph (toggles the stats panel), sound (mutes the game), voice (mutes players)
local function header_icons(x, y, mouse_click)
    local on = {}
    for _, p in ipairs(ui.get(parts)) do on[p] = true end
    local voice = cvar.voice_enable and cvar.voice_enable:get_int() == 1
    local icons = {
        { "chart-line", on["Stats panel"], function()
            local list = {}
            for _, p in ipairs(ui.get(parts)) do if p ~= "Stats panel" then list[#list + 1] = p end end
            if not on["Stats panel"] then list[#list + 1] = "Stats panel" end
            ui.set(parts, list)
        end },
        { saved_volume and "volume-xmark" or "volume-high", saved_volume == nil, function()
            if saved_volume then cvar.volume:set_float(saved_volume) saved_volume = nil
            else saved_volume = cvar.volume:get_float() cvar.volume:set_float(0) end
        end },
        { voice and "user" or "user-slash", voice, function() cvar.voice_enable:set_int(voice and 0 or 1) end },
    }
    for _, icon in ipairs(icons) do
        local hover = clicked_in(x - 4, y - 4, 22, 22)
        local c = icon[2] and 220 or 120
        if hover then rounded(x - 4, y - 4, 22, 22, 5, 255, 255, 255, 20) end
        fa(icon[1], x, y, 13, c, c, c + 10, 255)
        if hover and mouse_click then icon[3]() end
        x = x + 30
    end
end

local function draw_scoreboard(sw, sh, mouse_click)
    local ct_rows, t_rows = team_rows(CT), team_rows(T)
    local rows = #ct_rows + #t_rows
    local h = 32 + 2 * 30 + rows * ROW_H + 16
    local x = math.floor((sw - BOARD_W) / 2)
    local y = math.floor((sh - h - 80) / 2)
    local r, g, b = ui.get(accent)

    -- header row: map + mode, score pill, icons
    local map = map_name()
    text(x + 12, y - 31, 240, 240, 240, 255, "b", map)
    text(x + 18 + measure("b", map), y - 30, 170, 170, 180, 255, "", cached("mode", 2, js.mode))
    draw_score_pill(x + BOARD_W / 2, y - 38)
    header_icons(x + BOARD_W - 84, y - 31, mouse_click)

    glass(x, y, BOARD_W, h, 12)
    local tr, tg, tb = ui.get(panel_color)
    rounded(x, y, BOARD_W, h, 12, tr, tg, tb, 130) -- covers the ESP, which is drawn before paint_ui
    text(x + 12, y + 10, 200, 200, 210, 255, "", fit("", "Server: " .. tostring(cached("server", 2, js.server)):gsub("^%s*[Ss]erver:%s*", ""), BOARD_W - 140))
    local ct, t = team_scores()
    local max_rounds = cvar.mp_maxrounds and cvar.mp_maxrounds:get_int() or 0
    text(x + BOARD_W - 12, y + 10, 200, 200, 210, 255, "r",
        max_rounds > 0 and string.format("Round %d / %d", ct + t + 1, max_rounds) or string.format("Round %d", ct + t + 1))
    renderer.gradient(x + 12, y + 30, BOARD_W - 24, 1, r, g, b, 120, r, g, b, 0, true)

    local me = entity.get_local_player()
    local ty = draw_team(x, y + 40, "COUNTER-TERRORISTS", CT_COLOR, ct_rows, me, mouse_click)
    draw_team(x, ty, "TERRORISTS", T_COLOR, t_rows, me, mouse_click)

    -- rounds strip, coloured by winner from the stock scoreboard's history
    local sy = y + h + 8
    glass(x, sy, BOARD_W, 28, 9)
    text(x + 12, sy + 7, 170, 170, 180, 255, "", "Rounds")
    local history = cached("rounds", 1, js.rounds)
    local played = ct + t
    for i = 1, math.min(played, 24) do
        local won = history:sub(i, i)
        local c = won == "c" and CT_COLOR or won == "t" and T_COLOR or { 200, 200, 210 }
        text(x + 78 + (i - 1) * 24, sy + 14, c[1], c[2], c[3], 255, "c", i)
    end
    text(x + BOARD_W - 12, sy + 7, 170, 170, 180, 255, "r", "Spectators: " .. spectator_count())
end

------------------------------------------------------------------ health / armor (bottom left)
local function draw_health(sh, me)
    local hp = entity.get_prop(me, "m_iHealth") or 0
    local armor = entity.get_prop(me, "m_ArmorValue") or 0
    local helmet = entity.get_prop(me, "m_bHasHelmet") == 1
    local r, g, b = ui.get(accent)
    local x, y, h = 24, sh - 60, 34
    for _, item in ipairs({ { "heart", hp, hp <= 25 }, { helmet and "helmet-safety" or "shield-halved", armor, false } }) do
        local value = tostring(item[2])
        local w = 40 + measure("+", value) + 14
        pill(x, y, w, h)
        local ir, ig, ib = item[3] and 255 or r, item[3] and 80 or g, item[3] and 80 or b
        fa(item[1], x + 13, y + 9, 16, ir, ig, ib, 255)
        local _, th = measure("+", value)
        text(x + 38, y + (h - th) / 2, 240, 240, 240, 255, "+", value)
        x = x + w + 10
    end
end

------------------------------------------------------------------ weapons + ammo (bottom right)
local PISTOLS = { glock = 1, hkp2000 = 1, usp_silencer = 1, p250 = 1, fiveseven = 1, tec9 = 1, cz75a = 1, deagle = 1, revolver = 1, elite = 1 }
local GRENADES = { hegrenade = 1, flashbang = 1, smokegrenade = 1, molotov = 1, incgrenade = 1, decoy = 1, tagrenade = 1 }

local function weapon_name(weapon)
    local def = bit.band(entity.get_prop(weapon, "m_iItemDefinitionIndex") or 0, 0xFFFF)
    local ok, name = pcall(js.weapon, def)
    name = ok and tostring(name or "") or ""
    return (name:gsub("^weapon_", ""))
end

local function slot_of(name)
    if PISTOLS[name] then return 2 end
    if name == "taser" or name:find("^knife") or name:find("^bayonet") then return 3 end
    if GRENADES[name] then return 4 end
    if name == "c4" then return 5 end
    return 1
end

local function draw_weapons(sw, sh, me)
    local r, g, b = ui.get(accent)
    local active = entity.get_player_weapon(me)
    local list = {}
    for i = 0, 63 do
        local weapon = entity.get_prop(me, "m_hMyWeapons", i)
        if weapon then
            local name = weapon_name(weapon)
            if name ~= "" then list[#list + 1] = { entity = weapon, name = name, slot = slot_of(name) } end
        end
    end
    table.sort(list, function(p, q) if p.slot ~= q.slot then return p.slot < q.slot end return p.entity < q.entity end)

    local right = sw - 26
    local ROW_W, ROW_H2, ICON_H = 150, 46, 30
    local y = sh - 70 - 14 - #list * ROW_H2
    for _, w in ipairs(list) do
        local is_active = w.entity == active
        local a = is_active and 255 or 140
        if is_active then
            glass(right - ROW_W, y, ROW_W, ROW_H2 - 6, 10)
            renderer.gradient(right - ROW_W + 10, y + ROW_H2 - 8, ROW_W - 20, 2, r, g, b, 0, r, g, b, 255, true)
        end
        local iw = svg("icons/equipment/" .. w.name, ICON_H)
        if iw then
            renderer.texture(iw[1], right - 34 - iw[2], y + 5, iw[2], iw[3], 255, 255, 255, a, "f")
        else
            text(right - 34, y + 10, 255, 255, 255, a, "rb", w.name:upper())
        end
        text(right - 12, y + 12, is_active and r or 200, is_active and g or 200, is_active and b or 210, a, "rb", w.slot)
        y = y + ROW_H2
    end

    local clip = active and entity.get_prop(active, "m_iClip1")
    if clip and clip >= 0 then
        local reserve = entity.get_prop(active, "m_iPrimaryReserveAmmoCount") or 0
        local s = string.format("%d / %d", clip, reserve)
        local w, h = measure("x", s) + 40, 46
        local px = right - w
        pill(px, sh - 70, w, h)
        text(px + w / 2, sh - 70 + h / 2, 255, clip == 0 and 80 or 255, clip == 0 and 80 or 255, 255, "cx", s)
    end
end

------------------------------------------------------------------ stats panel (bottom right, left of the ammo)
-- Persistence's var: the standard deviation of the frame time (ms) over the last 128 frames
local frames, frame_index, frame_sum, frame_sq, frame_count = {}, 0, 0, 0, 0
local function sample_frame()
    local v = math.max(0, globals.absoluteframetime()) * 1000
    frame_index = frame_index % 128 + 1
    local old = frames[frame_index]
    if old then frame_sum, frame_sq = frame_sum - old, frame_sq - old * old else frame_count = frame_count + 1 end
    frames[frame_index] = v
    frame_sum, frame_sq = frame_sum + v, frame_sq + v * v
    return math.sqrt(math.max(0, frame_sq / frame_count - (frame_sum / frame_count) ^ 2))
end

-- skeet's own charge (E+0x104) against what a full charge needs (E+0xFC), from skeetsdk.exploit_state
local function dt_charge()
    if not sdk.exploit_state then return 0 end
    local _, _, _, charged, _, _, _, _, needed = sdk.exploit_state()
    if not needed or needed <= 0 then
        needed = math.max(1, (cvar.sv_maxusrcmdprocessticks and cvar.sv_maxusrcmdprocessticks:get_int() or 16) - 3)
    end
    return math.min(1, (charged or 0) / needed)
end

local stats_widths = { 0, 0, 0, 0 } -- only ever grow (per session), so the columns stay put
local function draw_stats(sw, sh, var)
    local r, g, b = ui.get(accent)
    local loss, din, dout, sv, dev
    if sdk.net_info then
        local _, _, l, _, _, _, i, o, _, f, d = sdk.net_info()
        loss, din, dout, sv, dev = l, i, o, f, d
    end
    local tick = math.floor(1 / globals.tickinterval() + 0.5)
    local rows = {
        { "network-wired", "Net Graph", din and string.format("in %.1f kB/s", din / 1000) or "in --",
            dout and string.format("out %.1f kB/s", dout / 1000) or "out --", string.format("%d tick", tick) },
        { "server", "Network", string.format("loss %.0f%%", (loss or 0) * 100), string.format("choke %d", globals.chokedcommands()),
            string.format("charge %d%%", dt_charge() * 100) },
        { "clock", "Timing", string.format("var %.1fms", var), sv and string.format("sv %.2f", sv * 1000) or "sv --",
            dev and string.format("dev %.3f", dev * 1000) or "dev --" },
    }
    local widths = stats_widths
    for _, row in ipairs(rows) do
        for i = 1, 4 do widths[i] = math.max(widths[i], measure("b", row[i + 1])) end
    end
    local w = 18 + widths[1] + widths[2] + widths[3] + widths[4] + 3 * 18 + 24
    local x, y = sw - 26 - 190 - w, sh - 70 - 60
    glass(x, y, w, 96, 12)
    for i, row in ipairs(rows) do
        local ry, cx = y + 10 + (i - 1) * 27, x + 12
        fa(row[1], cx, ry + 1, 12, r, g, b, 255)
        cx = cx + 18
        text(cx, ry, r, g, b, 255, "b", row[2])
        cx = cx + widths[1] + 18
        for c = 3, 5 do
            text(cx, ry, 230, 230, 230, 255, "b", row[c])
            cx = cx + widths[c - 1] + 18
        end
    end
end

------------------------------------------------------------------ kill feed (top right, under the watermark)
local kills = {}
client.set_event_callback("player_death", function(e)
    local victim, attacker, assister = client.userid_to_entindex(e.userid), client.userid_to_entindex(e.attacker),
        e.assister and client.userid_to_entindex(e.assister) or 0
    local me = entity.get_local_player()
    table.insert(kills, 1, {
        time = globals.realtime(),
        attacker = attacker ~= 0 and attacker ~= victim and entity.get_player_name(attacker) or nil,
        attacker_team = attacker ~= 0 and entity.get_prop(attacker, "m_iTeamNum") or 0,
        assister = assister ~= 0 and entity.get_player_name(assister) or nil,
        victim = entity.get_player_name(victim),
        victim_team = entity.get_prop(victim, "m_iTeamNum") or 0,
        weapon = e.weapon or "",
        headshot = e.headshot, penetrated = (e.penetrated or 0) > 0, noscope = e.noscope, smoke = e.thrusmoke,
        blind = e.attackerblind,
        mine = me ~= nil and (attacker == me or victim == me or assister == me),
    })
    while #kills > 6 do kills[#kills] = nil end
end)

local function team_color(team) return team == CT and CT_COLOR or team == T and T_COLOR or { 220, 220, 220 } end

local function draw_kills(sw)
    local r, g, b = ui.get(accent)
    local y = 48
    local now = globals.realtime()
    for i = #kills, 1, -1 do if now - kills[i].time > 8 then table.remove(kills, i) end end
    for _, k in ipairs(kills) do
        local fade = math.min(1, (8 - (now - k.time)) / 0.5, (now - k.time) / 0.15)
        local a = math.floor(255 * fade)
        local pieces, w = {}, 12
        local function add(kind, v, c)
            local pw = kind == "text" and measure("b", v) or kind == "svg" and ((svg(v, 16) or { 0, 0 })[2]) or 0
            if pw > 0 then pieces[#pieces + 1] = { kind, v, c, pw } w = w + pw + 6 end
        end
        if k.attacker then add("text", k.attacker, team_color(k.attacker_team)) end
        if k.assister then add("text", "+ " .. k.assister, { 200, 200, 200 }) end
        if k.blind then add("svg", "hud/deathnotice/blind_kill") end
        add("svg", "icons/equipment/" .. k.weapon)
        if k.noscope then add("svg", "hud/deathnotice/noscope") end
        if k.smoke then add("svg", "hud/deathnotice/smoke_kill") end
        if k.penetrated then add("svg", "hud/deathnotice/penetrate") end
        if k.headshot then add("svg", "hud/deathnotice/icon_headshot") end
        if not k.attacker then add("svg", "hud/deathnotice/icon_suicide") end
        add("text", k.victim, team_color(k.victim_team))
        w = w + 6
        local x = sw - 20 - w
        glass(x, y, w, 26, 9, fade)
        if k.mine then rounded_outline(x, y, w, 26, 9, r, g, b, math.floor(200 * fade)) end
        local cx = x + 12
        for _, p in ipairs(pieces) do
            if p[1] == "text" then text(cx, y + 6, p[3][1], p[3][2], p[3][3], a, "b", p[2])
            else draw_svg(p[2], cx, y + 5, 16, 255, 255, 255, a) end
            cx = cx + p[4] + 6
        end
        y = y + 30
    end
end

------------------------------------------------------------------ chat (bottom left, above health)
local chat_seen = {} -- label id -> first time seen
local function draw_chat(sh, hide_native)
    local raw = cached("chat", 0.1, js.chat, hide_native)
    if type(raw) ~= "string" or raw == "" then return end
    local lines = {}
    for entry in raw:gmatch("[^\2]+") do
        local id, line = entry:match("^(%d+)\1(.*)$")
        if id then lines[#lines + 1] = { tonumber(id), line } end
    end
    local now, open = globals.realtime(), cached("chat_open", 0.1, js.chat_open) == true
    local shown = {}
    for i = #lines, math.max(1, #lines - 7), -1 do
        local id = lines[i][1]
        chat_seen[id] = chat_seen[id] or now
        local age = now - chat_seen[id]
        local fade = open and 1 or math.min(1, (12 - age) / 1)
        if fade > 0 then table.insert(shown, 1, { lines[i][2], fade }) end
    end
    local y = sh - 60 - 14 - #shown * 26
    for _, line in ipairs(shown) do
        local s = fit("", line[1], 460)
        local w = measure("", s) + 20
        glass(20, y, w, 22, 7, line[2])
        text(30, y + 4, 235, 235, 235, math.floor(255 * line[2]), "", s)
        y = y + 26
    end
end

------------------------------------------------------------------ radar (top left): the map's overview, north up
local radar = { map = nil }
local function load_radar(map)
    radar = { map = map }
    pcall(function()
        local buffer, size = read_game_file("resource/overviews/" .. map .. ".txt")
        if not buffer then return end
        local txt = ffi.string(buffer, size)
        radar.pos_x = tonumber(txt:match('"pos_x"%s+"([%-%d%.]+)"'))
        radar.pos_y = tonumber(txt:match('"pos_y"%s+"([%-%d%.]+)"'))
        radar.scale = tonumber(txt:match('"scale"%s+"([%-%d%.]+)"'))
        local dds, dsize = read_game_file("resource/overviews/" .. map .. "_radar.dds")
        if not dds or dsize < 128 then return end
        local u32 = function(o) return dds[o] + dds[o + 1] * 256 + dds[o + 2] * 65536 + dds[o + 3] * 16777216 end
        local height, width = u32(12), u32(16)
        local fourcc = ffi.string(dds + 84, 4)
        -- decoded at half size: 2 x 2 of each 4 x 4 block (or every other pixel of an uncompressed map)
        local ow, oh = math.floor(width / 2), math.floor(height / 2)
        local out = ffi.new("uint8_t[?]", ow * oh * 4)
        local function rgb565(v) return bit.rshift(v, 11) * 255 / 31, bit.band(bit.rshift(v, 5), 63) * 255 / 63, bit.band(v, 31) * 255 / 31 end
        if fourcc == "DXT1" or fourcc == "DXT5" then
            local block_size = fourcc == "DXT1" and 8 or 16
            local bw = math.floor(width / 4)
            for by = 0, math.floor(height / 4) - 1 do
                for bx = 0, bw - 1 do
                    local o = 128 + (by * bw + bx) * block_size
                    local alpha = nil
                    if block_size == 16 then
                        local a0, a1 = dds[o], dds[o + 1]
                        local pal = { [0] = a0, a1 }
                        if a0 > a1 then for j = 1, 6 do pal[j + 1] = ((7 - j) * a0 + j * a1) / 7 end
                        else for j = 1, 4 do pal[j + 1] = ((5 - j) * a0 + j * a1) / 5 end pal[6], pal[7] = 0, 255 end
                        local bits = 0
                        for j = 5, 0, -1 do bits = bits * 256 + dds[o + 2 + j] end
                        alpha = function(px) return pal[math.floor(bits / 2 ^ (px * 3)) % 8] end
                        o = o + 8
                    end
                    local c0, c1 = dds[o] + dds[o + 1] * 256, dds[o + 2] + dds[o + 3] * 256
                    local r0, g0, b0 = rgb565(c0)
                    local r1, g1, b1 = rgb565(c1)
                    local pal = { { r0, g0, b0, 255 }, { r1, g1, b1, 255 } }
                    if c0 > c1 or block_size == 16 then
                        pal[3] = { (2 * r0 + r1) / 3, (2 * g0 + g1) / 3, (2 * b0 + b1) / 3, 255 }
                        pal[4] = { (r0 + 2 * r1) / 3, (g0 + 2 * g1) / 3, (b0 + 2 * b1) / 3, 255 }
                    else
                        pal[3] = { (r0 + r1) / 2, (g0 + g1) / 2, (b0 + b1) / 2, 255 }
                        pal[4] = { 0, 0, 0, 0 }
                    end
                    for py = 0, 1 do
                        local row = dds[o + 4 + py * 2]
                        for pxi = 0, 1 do
                            local idx = bit.band(bit.rshift(row, pxi * 4), 3) -- pixel (pxi * 2, py * 2)
                            local c = pal[idx + 1]
                            local d = ((by * 2 + py) * ow + bx * 2 + pxi) * 4
                            out[d], out[d + 1], out[d + 2] = c[1], c[2], c[3]
                            out[d + 3] = alpha and alpha(py * 8 + pxi * 2) or c[4]
                        end
                    end
                end
            end
        elseif u32(88) == 32 then -- uncompressed BGRA
            for y = 0, oh - 1 do
                for x = 0, ow - 1 do
                    local s, d = 128 + ((y * 2) * width + x * 2) * 4, (y * ow + x) * 4
                    out[d], out[d + 1], out[d + 2], out[d + 3] = dds[s + 2], dds[s + 1], dds[s], dds[s + 3]
                end
            end
        else
            return
        end
        radar.texture = renderer.load_rgba(ffi.string(out, ow * oh * 4), ow, oh)
        radar.source = width
    end)
end

local RADAR = 220
local function draw_radar(me)
    local map = globals.mapname()
    if not map then return end
    if radar.map ~= map then load_radar(map) end
    if not (radar.texture and radar.scale) then return end
    local x, y = 20, 20
    glass(x - 6, y - 6, RADAR + 12, RADAR + 12, 14)
    renderer.texture(radar.texture, x, y, RADAR, RADAR, 255, 255, 255, 230, "f")
    local k = RADAR / (radar.source * radar.scale)
    local function to_radar(wx, wy)
        return x + (wx - radar.pos_x) * k, y + (radar.pos_y - wy) * k
    end
    local my_team = entity.get_prop(me, "m_iTeamNum")
    for _, player in ipairs(entity.get_players(false)) do
        local px, py = entity.get_prop(player, "m_vecOrigin")
        if px and entity.is_alive(player) and player ~= me then
            local team = entity.get_prop(player, "m_iTeamNum")
            if team == my_team or not entity.is_dormant(player) then
                local c = team == my_team and CT_COLOR or { 255, 80, 80 }
                if team == my_team and team == T then c = T_COLOR end
                local rx, ry = to_radar(px, py)
                renderer.circle(rx, ry, 0, 0, 0, 200, 4, 0, 1)
                renderer.circle(rx, ry, c[1], c[2], c[3], 255, 3, 0, 1)
            end
        end
    end
    if entity.is_alive(me) then
        local mx, my = entity.get_prop(me, "m_vecOrigin")
        local _, yaw = client.camera_angles()
        local rx, ry = to_radar(mx, my)
        local a = math.rad(yaw)
        local fx, fy = math.cos(a), -math.sin(a)
        local r, g, b = ui.get(accent)
        renderer.triangle(rx + fx * 8, ry + fy * 8, rx - fx * 4 - fy * 5, ry - fy * 4 + fx * 5, rx - fx * 4 + fy * 5, ry - fy * 4 - fx * 5, r, g, b, 255)
    end
end

------------------------------------------------------------------ side indicators (Persistence's 1000$ Indicators)
local function ref(...)
    local ok, a, b, c = pcall(ui.reference, ...)
    if ok then return { a, b, c } end
end
local refs = {
    dt = ref("RAGE", "Aimbot", "Double tap"),
    hs = ref("AA", "Other", "On shot anti-aim"),
    hc = ref("RAGE", "Aimbot", "Minimum hit chance"),
    md = ref("RAGE", "Aimbot", "Minimum damage"),
    mdo = ref("RAGE", "Aimbot", "Minimum damage override"),
    duck = ref("RAGE", "Other", "Duck peek assist"),
    fs = ref("AA", "Anti-aimbot angles", "Freestanding"),
    yaw = ref("AA", "Anti-aimbot angles", "Yaw"),
    body = ref("RAGE", "Aimbot", "Force body aim"),
    safe = ref("RAGE", "Aimbot", "Force safe point"),
    slow = ref("AA", "Other", "Slow motion"),
    ping = ref("MISC", "Miscellaneous", "Ping spike"),
}
-- scripts' own hotkeys (massive_fake.lua, desync_fakewalk.lua), found once they are loaded
local function script_ref(key, ...)
    if refs[key] == nil or (refs[key] == false and globals.realtime() > (refs[key .. "_retry"] or 0)) then
        refs[key] = ref(...) or false
        refs[key .. "_retry"] = globals.realtime() + 5
    end
    return refs[key] or nil
end

local function get(r, i) if not r or not r[i] then return nil end local ok, v = pcall(ui.get, r[i]) return ok and v or nil end
local function hotkey_on(r, check_index, key_index)
    if not r then return false end
    if check_index and not get(r, check_index) then return false end
    if key_index then return get(r, key_index) == true end
    return true
end

-- each: label, icon, active, bright (else dim), value text
local function indicator_states()
    local s = {}
    local charge = dt_charge()
    local dt_on = refs.dt and hotkey_on(refs.dt, 1, 2)
    s["Double tap"] = { "DT", "bolt", dt_on, charge >= 1, charge < 1 and string.format("%d%%", charge * 100) or nil, charge }
    s["Hide shots"] = { "OSAA", "eye-slash", refs.hs and hotkey_on(refs.hs, 1, 2) and not dt_on, true }
    local hc = get(refs.hc, 1)
    s["Hit chance"] = { "HC", "wand-magic-sparkles", hc ~= nil, true, hc and string.format("%d%%", hc) }
    local override = refs.mdo and hotkey_on(refs.mdo, 1, 2)
    local damage = override and get(refs.mdo, 3) or get(refs.md, 1)
    s["Min damage"] = { "MD", "crosshairs", damage ~= nil, override, damage and (damage > 100 and "HP+" .. (damage - 100) or tostring(damage)) }
    local offset = get(refs.yaw, 2)
    local side = offset and (offset <= -60 and "left" or offset >= 60 and "right") or nil
    s["Manual yaw"] = { "YAW", side and ("arrow-" .. side) or "arrow-left", side ~= nil, true }
    s["Fake duck"] = { "DUCK", "person-arrow-down-to-line", refs.duck and (refs.duck[2] and get(refs.duck, 2) == true or get(refs.duck, 1) == true), true }
    local fs = get(refs.fs, 1)
    local fs_on = fs and (type(fs) ~= "table" or #fs > 0) and (not refs.fs[2] or get(refs.fs, 2) == true)
    s["Freestanding"] = { "FS", "arrows-left-right", fs_on, true }
    s["Body aim"] = { "BODY", "person", refs.body and get(refs.body, 1) == true, true }
    s["Safe point"] = { "SAFE", "shield-halved", refs.safe and get(refs.safe, 1) == true, true }
    local fw = script_ref("fw", "AA", "Other", "Desync fakewalk")
    s["Fakewalk"] = { "FW", "person-walking", (fw and get(fw, 1) == true) or (refs.slow and hotkey_on(refs.slow, 1, 2)), true }
    local mf = script_ref("mf", "AA", "Other", "Massive fake")
    s["Massive fake"] = { "FAKE", "masks-theater", mf and get(mf, 1) == true, true }
    s["Ping spike"] = { "PING", "signal", refs.ping and hotkey_on(refs.ping, 1, 2), true, refs.ping and get(refs.ping, 3) and (get(refs.ping, 3) .. "ms") }
    return s
end

local fades = {} -- indicator -> { visible 0..1, bright 0..1 }
local function approach(v, target, speed)
    local step = globals.frametime() * speed
    if v < target then return math.min(target, v + step) end
    return math.max(target, v - step)
end

-- skeet's own indicator stack: while a Lua "indicator" callback is registered, skeet's indicator helper (0x4340047A,
-- docs/skeet_indicators_re.md) draws nothing and hands each one to the callback instead, built-in and
-- renderer.indicator alike. The ones this list already covers are dropped; the rest get a glass row.
local COVERED = { DT = 1, DUCK = 1, FS = 1, PING = 1, MD = 1, DMG = 1, BAIM = 1, BODY = 1, SAFE = 1, FAKE = 1,
    FAKEWALK = 1, FW = 1, OSAA = 1, HS = 1, ONSHOT = 1, YAW = 1, HC = 1 }
local captured, extra_order = {}, {}
local function on_indicator(e)
    local t = tostring(e.text or "")
    local first = (t:match("^%s*(%S+)") or ""):upper()
    if t ~= "" and not COVERED[first] then captured[#captured + 1] = t end
end
local indicator_hooked = false
local function hook_indicators(on)
    if on == indicator_hooked then return end
    if on then client.set_event_callback("indicator", on_indicator)
    else pcall(client.unset_event_callback, "indicator", on_indicator) end
    indicator_hooked = on
end
client.set_event_callback("shutdown", function() hook_indicators(false) end)

local function draw_indicators(sh)
    local me = entity.get_local_player()
    local frame_extra = captured
    captured = {}
    if not me or not entity.is_alive(me) then return end
    local r, g, b = ui.get(ind_color)
    local states = indicator_states()
    local y = math.floor(sh * ui.get(ind_y) / 100)
    -- the chosen indicators, then skeet's / scripts' other ones (kept in first-seen order so rows don't jump)
    local keys = {}
    for _, name in ipairs(ui.get(ind_list)) do keys[#keys + 1] = name end
    local now_extra = {}
    for _, t in ipairs(frame_extra) do
        local key = "x:" .. t:match("^%s*(%S+)")
        now_extra[key] = t
        local known = false
        for _, k in ipairs(extra_order) do if k == key then known = true end end
        if not known then extra_order[#extra_order + 1] = key end
    end
    for i = #extra_order, 1, -1 do
        local key = extra_order[i]
        if not now_extra[key] and (not fades[key] or fades[key][1] <= 0.01) then table.remove(extra_order, i)
        else keys[#keys + 1] = key end
    end
    for _, name in ipairs(keys) do
        local st = states[name]
        if name:sub(1, 2) == "x:" then st = { now_extra[name] or (fades[name] and fades[name][3] or ""), nil, now_extra[name] ~= nil, true } end
        local f = fades[name] or { 0, 0 }
        fades[name] = f
        if st and st[3] then f[3] = st[1] end
        f[1] = approach(f[1], st and st[3] and 1 or 0, 6)
        f[2] = approach(f[2], st and st[3] and st[4] and 1 or 0, 6)
        if f[1] > 0.01 then
            local a = f[1]
            local slide = math.floor((1 - a) * -24)
            local row_h = math.floor(28 * a + 0.5)
            local bright = 0.45 + 0.55 * f[2]
            local cy = y + row_h / 2
            -- glow bar flush with the edge: soft layers, then the bar
            local glow = math.floor(255 * a * f[2])
            if glow > 0 then
                for i = 1, 6 do renderer.rectangle(0, cy - 11 - i, 3 + i * 3, 22 + i * 2, r, g, b, math.floor(glow * 0.07)) end
                renderer.gradient(3, cy - 11, 26, 22, r, g, b, math.floor(glow * 0.35), r, g, b, 0, true)
            end
            renderer.rectangle(0, cy - 11, 3, 22, r, g, b, math.floor(255 * a * (0.3 + 0.7 * f[2])))
            local alpha = math.floor(255 * a * bright)
            local x = 14 + slide
            local iw = st[2] and fa(st[2], x, cy - 8, 15, 255, 255, 255, alpha, true) or 0
            x = x + (iw > 0 and iw + 9 or 0)
            local label = st[5] or st[1]
            if st[5] and name ~= "Hit chance" then label = st[1] .. " " .. st[5] end
            local _, th = measure("i", label)
            text(x, cy - th / 2, 255, 255, 255, alpha, "is", label)
            -- DT charging: a thin bar under the text
            if name == "Double tap" and st[6] and st[6] < 1 then
                local tw = measure("i", label)
                renderer.rectangle(x, cy + 10, tw, 2, 0, 0, 0, math.floor(120 * a))
                renderer.rectangle(x, cy + 10, math.floor(tw * st[6]), 2, r, g, b, math.floor(255 * a))
            end
            y = y + row_h
        end
    end
end

------------------------------------------------------------------ keybinds / spectators windows (glass style)
-- the list info_windows.lua shows: each skeet element whose hotkey is active, plus madrillasense's right-click binds
local KEYBINDS = {
    { "Ragebot", "RAGE", "Aimbot", "Enabled" }, { "Force safe point", "RAGE", "Aimbot", "Force safe point" },
    { "Force body aim", "RAGE", "Aimbot", "Force body aim" }, { "Quick stop", "RAGE", "Aimbot", "Quick stop" },
    { "Double tap", "RAGE", "Aimbot", "Double tap" }, { "Damage override", "RAGE", "Aimbot", "Minimum damage override" },
    { "Quick peek", "RAGE", "Other", "Quick peek assist" }, { "Duck peek", "RAGE", "Other", "Duck peek assist" },
    { "Delay shot", "RAGE", "Other", "Delay shot" }, { "Slow motion", "AA", "Other", "Slow motion" },
    { "Hide shots", "AA", "Other", "On shot anti-aim" }, { "Fake lag", "AA", "Fake lag", "Enabled" },
    { "Freestanding", "AA", "Anti-aimbot angles", "Freestanding" },
    { "Third person", "VISUALS", "Effects", "Force third person (alive)" },
    { "Ping spike", "MISC", "Miscellaneous", "Ping spike" }, { "Free look", "MISC", "Miscellaneous", "Free look" },
    { "Last second defuse", "MISC", "Miscellaneous", "Last second defuse" }, { "Blockbot", "MISC", "Movement", "Blockbot" },
    { "Jump at edge", "MISC", "Movement", "Jump at edge" }, { "Z-Hop", "MISC", "Movement", "Z-Hop" },
    { "Legit aimbot", "LEGIT", "Aimbot", "Enabled" }, { "Triggerbot", "LEGIT", "Triggerbot", "Enabled" },
}
local MODES = { [1] = "holding", [2] = "toggled", [3] = "off hold" }
local bind_refs = {}
for _, k in ipairs(KEYBINDS) do
    local ok, r1, r2, r3 = pcall(ui.reference, k[2], k[3], k[4])
    if ok then
        local checkbox, hotkey
        for _, r in ipairs({ r1, r2, r3 }) do
            local t = r and ui.type(r)
            if t == "hotkey" then hotkey = r elseif t == "checkbox" and not checkbox then checkbox = r end
        end
        if hotkey then bind_refs[#bind_refs + 1] = { k[1], checkbox, hotkey } end
    end
end

local function keybind_rows()
    local rows = {}
    for _, b in ipairs(bind_refs) do
        local active, mode = ui.get(b[3])
        if active and mode ~= 0 and (b[2] == nil or ui.get(b[2])) then rows[#rows + 1] = { b[1], MODES[mode] } end
    end
    if sdk.binds then
        for name, mode in sdk.binds():gmatch("([^|;]+)|(%d);") do rows[#rows + 1] = { name, MODES[tonumber(mode)] } end
    end
    return rows
end

local function spectator_rows()
    local me = entity.get_local_player()
    if me == nil then return {} end
    local target = entity.is_alive(me) and me or entity.get_prop(me, "m_hObserverTarget")
    local rows = {}
    for _, p in ipairs(entity.get_all("CCSPlayer")) do
        if p ~= me and not entity.is_alive(p) and entity.get_prop(p, "m_hObserverTarget") == target then
            rows[#rows + 1] = { entity.get_player_name(p) }
        end
    end
    return rows
end

local WINDOWS_DB = "glass_hud_windows"
local win_pos = database.read(WINDOWS_DB) or { keybinds = { 20, 380 }, spectators = { 20, 560 } }
client.set_event_callback("shutdown", function() database.write(WINDOWS_DB, win_pos) end)
local dragging, drag_dx, drag_dy, drag_was_down

local win_height = {}
local function glass_window(key, icon, title, rows, menu)
    local pos = win_pos[key]
    local W, HEADER, ROW = 190, 30, 20
    local target_h = HEADER + #rows * ROW + (#rows > 0 and 6 or 0)
    win_height[key] = win_height[key] and win_height[key] + (target_h - win_height[key]) * math.min(1, globals.frametime() * 14) or target_h
    local h = math.floor(win_height[key] + 0.5)
    if menu then
        local mx, my = ui.mouse_position()
        local down = client.key_state(0x01)
        if down and not drag_was_down and not dragging and mx >= pos[1] and mx <= pos[1] + W and my >= pos[2] and my <= pos[2] + HEADER then
            dragging, drag_dx, drag_dy = key, mx - pos[1], my - pos[2]
        end
        if dragging == key then
            if down then pos[1], pos[2] = mx - drag_dx, my - drag_dy else dragging = nil end
        end
    end
    local x, y = pos[1], pos[2]
    local r, g, b = ui.get(accent)
    glass(x, y, W, h, 10)
    fa(icon, x + 12, y + 9, 12, r, g, b, 255)
    text(x + 32, y + 8, 240, 240, 240, 255, "b", title)
    if #rows > 0 then renderer.gradient(x + 10, y + HEADER - 2, W - 20, 1, r, g, b, 140, r, g, b, 0, true) end
    for i, row in ipairs(rows) do
        local ry = y + HEADER + 3 + (i - 1) * ROW
        if ry + ROW <= y + h + 2 then
            text(x + 12, ry, 225, 225, 225, 255, "", fit("", row[1], W - 90))
            if row[2] then text(x + W - 12, ry, r, g, b, 255, "r", row[2]) end
        end
    end
end

-- info_windows.lua draws the same two lists; switch its copies off while the glass ones are on
local info_windows_ref
local function silence_info_windows(on)
    if info_windows_ref == nil then
        local ok, r = pcall(ui.reference, "VISUALS", "Other ESP", "Info windows")
        info_windows_ref = ok and r or false
    end
    if not info_windows_ref then return end
    local current, keep, changed = ui.get(info_windows_ref), {}, false
    for _, v in ipairs(current) do
        if (v == "Keybinds" and on["Keybinds"]) or (v == "Spectators" and on["Spectators"]) then changed = true
        else keep[#keep + 1] = v end
    end
    if changed then ui.set(info_windows_ref, keep) end
end

------------------------------------------------------------------ console (Persistence's vgui_color: the console's materials tinted)
local CONSOLE_MATERIALS = { "vgui_white", "vgui/hud/800corner1", "vgui/hud/800corner2", "vgui/hud/800corner3", "vgui/hud/800corner4" }
local console_tinted = false
local function tint_console(on)
    if not on and not console_tinted then return end
    local r, g, b, a = ui.get(panel_color)
    for _, name in ipairs(CONSOLE_MATERIALS) do
        local ok, material = pcall(materialsystem.find_material, name)
        if ok and material then
            if on then
                material:color_modulate(r, g, b)
                material:alpha_modulate(math.max(a, 200))
            else
                material:color_modulate(255, 255, 255)
                material:alpha_modulate(255)
            end
        end
    end
    console_tinted = on
end
client.set_event_callback("shutdown", function() tint_console(false) end)

------------------------------------------------------------------ paint
local next_mask, next_slow = 0, 0
client.set_event_callback("level_init", function() restore() next_mask = 0 cache = {} chat_seen = {} kills = {} end)

local function parts_on()
    local on = {}
    for _, p in ipairs(ui.get(parts)) do on[p] = true end
    return on
end

client.set_event_callback("paint", function()
    local sw, sh = client.screen_size()
    local var = sample_frame()
    if not ui.get(enabled) then net_graph(false) return end

    local on = parts_on()
    net_graph(on["Stats panel"])
    local me = entity.get_local_player()
    local scoreboard_open = on["Scoreboard"] and client.key_state(0x09)

    -- hide what this replaces; re-applied twice a second (panels are rebuilt on map change), every frame while the
    -- scoreboard is open (its open animation writes opacity back)
    local mask = (on["Health / armor"] and 1 or 0) + (on["Weapons / ammo"] and 2 or 0) + (on["Score bar"] and 4 or 0)
        + (on["Scoreboard"] and 8 or 0) + (on["Chat"] and 16 or 0) + (on["Kill feed"] and 32 or 0) + (on["Radar"] and 128 or 0)
    if scoreboard_open or globals.realtime() >= next_mask then
        next_mask = globals.realtime() + 0.5
        pcall(js.set_mask, mask)
    end

    if on["Watermark"] then draw_watermark(sw) end
    if not me then return end
    if on["Radar"] then draw_radar(me) end
    if on["Kill feed"] then draw_kills(sw) end
    if on["Chat"] then draw_chat(sh, true) end
    if not scoreboard_open and on["Score bar"] then draw_score_pill(sw / 2, 12) end
    if entity.is_alive(me) then
        if on["Health / armor"] then draw_health(sh, me) end
        if on["Weapons / ammo"] then draw_weapons(sw, sh, me) end
    end
    if on["Stats panel"] then draw_stats(sw, sh, var) end
end)

-- paint_ui runs after the ESP, so the scoreboard and the windows sit on top of it (and the windows show in the menu)
client.set_event_callback("paint_ui", function()
    -- indicators here: every indicator of the frame (features loop, paint callbacks) has been handed over by now
    hook_indicators(ui.get(ind_enabled))
    if ui.get(ind_enabled) then draw_indicators(select(2, client.screen_size())) end
    local on = ui.get(enabled) and parts_on() or {}
    if globals.realtime() >= next_slow then
        next_slow = globals.realtime() + 0.5
        silence_info_windows(on)
        tint_console(on["Console"] == true)
    end
    if not ui.get(enabled) then return end
    local sw, sh = client.screen_size()
    local menu = ui.is_menu_open()
    local down = client.key_state(0x01)
    local mouse_click = down and not mouse_was_down
    mouse_was_down = down

    if on["Keybinds"] then
        local rows = keybind_rows()
        if #rows > 0 or menu then glass_window("keybinds", "keyboard", "Keybinds", rows, menu) end
    end
    if on["Spectators"] then
        local rows = spectator_rows()
        if #rows > 0 or menu then glass_window("spectators", "eye", "Spectators", rows, menu) end
    end
    drag_was_down = down

    -- the scoreboard's mouse mode: a right click while Tab is held frees the cursor until Tab is let go. Clicks
    -- count only then (or with the menu open), so shooting with Tab held never opens a player menu.
    local tab = client.key_state(0x09)
    local right = client.key_state(0x02)
    if not tab then scoreboard_mouse = false elseif right and not right_was_down then scoreboard_mouse = true end
    right_was_down = right
    if on["Scoreboard"] and tab and entity.get_local_player() then
        draw_scoreboard(sw, sh, mouse_click and (scoreboard_mouse or menu))
    end
end)
