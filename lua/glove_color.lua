-- Glove color: recolours parts of your glove skin while keeping its pattern, for every glove type.
-- Glove skins are composited from a palette of 8 colours, one per region of the glove's material
-- mask (skins with a pattern texture also colour the pattern from palette slots); madrillasense
-- (glove_tint.cpp) replaces those colours when the game builds the glove. The pickers start at the
-- equipped skin's own colours and follow the equipped glove, its mask and its pattern
-- (skeetsdk.glove_current). Colours are saved per skin.
-- Copy into the CS:GO folder and load it from the LUA tab.

-- Glove types: title and the order the palette slots are listed in (slots a skin doesn't use hide).
local GLOVES = {
    { folder = "glove_slick", title = "Driver Gloves", slots = { 4, 1, 2, 3, 6, 8, 5, 7 } },
    { folder = "glove_bloodhound", title = "Bloodhound / Hydra / Broken Fang", slots = { 1, 6, 2, 3, 7, 8, 5, 4 } },
    { folder = "glove_motorcycle", title = "Moto Gloves", slots = { 1, 2, 4, 3, 7, 5, 6, 8 } },
    { folder = "glove_sporty", title = "Sport Gloves", slots = { 1, 2, 8, 3, 4, 5, 6, 7 } },
    { folder = "glove_specialist", title = "Specialist Gloves", slots = { 1, 4, 6, 3, 8, 2, 5, 7 } },
    { folder = "glove_handwrap_leathery", title = "Hand Wraps", slots = { 2, 3, 5, 1, 4, 6, 7, 8 } },
}
local BASE_MASK = {
    glove_slick = "material_mask", glove_bloodhound = "material_mask", glove_motorcycle = "material_mask",
    glove_sporty = "material_mask", glove_specialist = "glove_specialist_01_id",
    glove_handwrap_leathery = "glove_handwrap_leathery_id",
}

-- "folder/mask" -> { [palette slot] = part name }. Generated from the game's masks: each region of
-- a variant is named after the parts of the base mask it covers (>= 20% of its pixels).
local VARIANTS = {
    ["glove_bloodhound/material_mask"] = { [1] = "Main leather", [2] = "Knuckles", [3] = "Knuckle plates", [4] = "Snap", [5] = "Trim", [6] = "Back panel", [7] = "Straps", [8] = "Wrist band" },
    ["glove_bloodhound/material_mask3"] = { [1] = "Main leather", [2] = "Knuckles", [3] = "Knuckle plates", [4] = "Snap", [5] = "Trim", [6] = "Back panel + Straps", [7] = "Straps + Back panel", [8] = "Wrist band" },
    ["glove_bloodhound/material_mask_2"] = { [1] = "Main leather", [2] = "Knuckles", [3] = "Knuckle plates", [4] = "Snap", [5] = "Trim", [6] = "Back panel", [7] = "Straps", [8] = "Wrist band" },
    ["glove_bloodhound/material_mask_brokenfang"] = { [1] = "Main leather", [2] = "Knuckles", [3] = "Knuckle plates", [4] = "Snap", [5] = "Trim", [6] = "Back panel", [7] = "Straps", [8] = "Wrist band" },
    ["glove_bloodhound/material_mask_brokenfang_2"] = { [1] = "Main leather", [2] = "Knuckles", [3] = "Knuckle plates", [4] = "Snap", [5] = "Trim", [6] = "Back panel", [7] = "Straps", [8] = "Wrist band" },
    ["glove_handwrap_leathery/glove_handwrap_fabric_id"] = { [1] = "Tag", [2] = "Upper wrap", [3] = "Lower wrap", [4] = "Logo", [5] = "Stitch bands" },
    ["glove_handwrap_leathery/glove_handwrap_leathery_id"] = { [1] = "Tag", [2] = "Upper wrap", [3] = "Lower wrap", [4] = "Logo", [5] = "Stitch bands" },
    ["glove_motorcycle/material_mask"] = { [1] = "Main", [2] = "Panels", [3] = "Thumb guard", [4] = "Knuckle pads", [5] = "Trim", [6] = "Stitching", [7] = "Finger strips", [8] = "Accents" },
    ["glove_motorcycle/material_mask2"] = { [1] = "Main", [2] = "Panels", [3] = "Thumb guard", [4] = "Knuckle pads", [5] = "Trim", [6] = "Stitching", [7] = "Finger strips", [8] = "Accents" },
    ["glove_motorcycle/material_mask3"] = { [1] = "Main", [2] = "Panels", [3] = "Thumb guard", [4] = "Knuckle pads", [5] = "Trim", [6] = "Stitching", [7] = "Finger strips", [8] = "Trim 2" },
    ["glove_motorcycle/material_mask4"] = { [1] = "Main", [2] = "Panels", [3] = "Thumb guard", [4] = "Knuckle pads", [5] = "Trim", [6] = "Stitching", [7] = "Finger strips", [8] = "Accents" },
    ["glove_slick/material_mask"] = { [1] = "Palm", [2] = "Woven panel", [3] = "Badge", [4] = "Back", [6] = "Strap", [8] = "Cuff" },
    ["glove_slick/material_mask2"] = { [1] = "Back + Woven panel", [2] = "Palm", [3] = "Badge", [6] = "Strap" },
    ["glove_slick/material_mask3"] = { [1] = "Back + Woven panel", [2] = "Palm", [3] = "Badge", [6] = "Strap + Woven panel" },
    ["glove_slick/material_mask4"] = { [1] = "Back + Woven panel", [2] = "Palm", [3] = "Badge", [6] = "Strap" },
    ["glove_specialist/glove_specialist_01_id"] = { [1] = "Main", [2] = "Logo strap", [3] = "Thumb", [4] = "Back", [5] = "Logo", [6] = "Pads", [7] = "Stitching", [8] = "Cuff" },
    ["glove_specialist/glove_specialist_02_id"] = { [1] = "Main", [2] = "Logo strap", [3] = "Thumb", [4] = "Back", [5] = "Back plate", [6] = "Pads", [7] = "Stitching", [8] = "Logo + Cuff" },
    ["glove_specialist/glove_specialist_03_id"] = { [1] = "Main", [2] = "Cuff + Logo strap", [3] = "Back + Logo + Thumb", [4] = "Back", [5] = "Logo + Cuff", [6] = "Pads", [7] = "Stitching" },
    ["glove_specialist/glove_specialist_04_id"] = { [1] = "Main", [2] = "Pads + Logo strap", [3] = "Thumb", [4] = "Back", [5] = "Logo", [6] = "Pads", [7] = "Stitching", [8] = "Cuff" },
    ["glove_specialist/glove_specialist_id_low"] = { [1] = "Main", [2] = "Logo strap", [3] = "Back + Thumb", [4] = "Back", [5] = "Logo", [6] = "Pads", [7] = "Stitching", [8] = "Cuff" },
    ["glove_sporty/material_mask"] = { [1] = "Main", [2] = "Fingers", [3] = "Palm grip", [4] = "Back stripe", [5] = "Trim", [6] = "Stitch lines", [8] = "Palm" },
    ["glove_sporty/material_mask01"] = { [1] = "Main", [2] = "Fingers", [3] = "Palm grip", [4] = "Back stripe + Fingers", [5] = "Trim", [6] = "Stitch lines", [8] = "Palm" },
}

local REBUILD_DELAY = 0.3 -- seconds after the last change, so dragging a picker doesn't spam rebuilds
local DB_KEY = "madrillasense_glove_color"
local SAVE_FILE = "madrillasense_glove_color.json"
local SAVE_DELAY = 0.5 -- debounce disk writes independently of network updates

local sdk = skeetsdk
if not (sdk and sdk.glove_tint and sdk.glove_current) then
    return print("glove color: needs a madrillasense build with skeetsdk.glove_tint / glove_current")
end

-- skin key -> { [slot] = { r, g, b } }: the user's colours, saved across sessions.
-- Slot keys are strings: JSON turns a table with only integer keys into an array, and a sparse one
-- comes back with nulls in the holes.
local function normalize(data)
    local out = {}
    if type(data) ~= "table" then return out end
    for skin, slots in pairs(data) do
        if type(skin) == "string" and type(slots) == "table" then
            for slot, c in pairs(slots) do
                local n = tonumber(slot)
                if slot == "overlay" and type(c) == "table" and type(c.path) == "string"
                    and tonumber(c.region) then
                    out[skin] = out[skin] or {}
                    out[skin].overlay = { path = c.path, region = tonumber(c.region), repeats = tonumber(c.repeats) or 1,
                        rotation = tonumber(c.rotation) or 0, opacity = tonumber(c.opacity) or 100, whole = c.whole == true,
                        offset_x = tonumber(c.offset_x) or 0, offset_y = tonumber(c.offset_y) or 0,
                        keep_detail = c.keep_detail ~= false, brightness = tonumber(c.brightness) or 100,
                        mask = type(c.mask) == "string" and c.mask or nil, repeats_y = tonumber(c.repeats_y),
                        base = type(c.base) == "string" and c.base or nil,
                        normal = type(c.normal) == "string" and c.normal or nil,
                        passes = type(c.passes) == "string" and c.passes or nil,
                        cs2 = type(c.cs2) == "table" and type(c.cs2.prefix) == "string" and c.cs2 or nil }
                elseif n and n >= 1 and n <= 8 and type(c) == "table"
                    and tonumber(c[1]) and tonumber(c[2]) and tonumber(c[3]) then
                    out[skin] = out[skin] or {}
                    out[skin][tostring(n)] = { tonumber(c[1]), tonumber(c[2]), tonumber(c[3]) }
                end
            end
        end
    end
    return out
end

local saved = normalize(database.read(DB_KEY))

-- Older builds have no database.flush. Keep a disk copy when the file/JSON APIs exist;
-- existing database-only saves remain supported and migrate on the next edit.
local file_storage = type(readfile) == "function" and type(writefile) == "function"
    and type(json) == "table" and type(json.parse) == "function" and type(json.stringify) == "function"
if file_storage then
    local ok, data = pcall(function()
        local text = readfile(SAVE_FILE)
        return text and json.parse(text)
    end)
    if ok and type(data) == "table" then saved = normalize(data) end
end

local save_at
local save_error_reported = false
local function queue_save()
    save_at = globals.realtime() + SAVE_DELAY
end

local function save_colors()
    local durable = false
    local ok, err = pcall(function()
        database.write(DB_KEY, saved)
        if type(database.flush) == "function" then
            database.flush()
            durable = true
        end
    end)
    if file_storage then
        local file_ok, result = pcall(function()
            return writefile(SAVE_FILE, json.stringify(saved))
        end)
        if file_ok and result ~= false then
            durable = true
        elseif not durable then
            err = result
        end
    end
    if durable then
        save_at = nil
        save_error_reported = false
    else
        save_at = globals.realtime() + 1 -- retry without writing every frame
        if not save_error_reported then
            print("glove color: could not save colors to disk: " .. tostring(err or
                (ok and "database.flush and file storage are unavailable" or "database write failed")))
            save_error_reported = true
        end
    end
end

-- Own GLOVES menu tab (skeetsdk.new_tab): colours in column A, overlay / CS2 / options in B. Without it the
-- controls go under SKINS > Model options as before.
local function tab_icon()
    if type(renderer) ~= "table" or type(renderer.load_png) ~= "function" then return nil end
    -- PNG, not load_svg: this build's SVG decode returns a blank (all transparent) texture.
    local ok, id = pcall(renderer.load_png, "\137\80\78\71\13\10\26\10\0\0\0\13\73\72\68\82\0\0\0\48\0\0\0\48\8\6\0\0\0\87\2\249\135\0\0\4\57\73\68\65\84\120\218\237\153\63\136\28\101\24\198\127\239\220\152\51\135\123\185\36\10\18\4\255\27\180\212\128\149\157\160\135\157\28\198\128\165\133\133\133\88\137\141\157\104\21\11\59\5\155\35\68\208\198\206\70\16\34\98\39\24\37\114\6\45\236\78\47\234\194\157\183\187\51\143\197\61\163\31\235\220\102\103\118\54\110\192\23\134\221\157\217\249\190\239\121\255\60\239\251\189\31\252\47\255\136\164\144\20\55\235\226\151\146\239\217\56\144\133\6\87\45\76\82\46\105\173\102\225\89\29\208\69\89\124\230\207\13\73\87\36\109\75\186\32\169\151\106\92\210\154\164\60\5\188\72\139\63\163\127\203\135\126\182\106\64\219\6\184\145\190\251\159\6\107\162\209\55\188\232\125\73\133\164\145\164\190\164\35\146\54\107\192\157\233\10\68\214\98\225\89\68\40\34\4\164\254\44\143\23\190\191\11\156\2\158\6\10\160\4\6\254\239\51\213\252\179\6\119\35\0\94\120\89\249\115\68\236\123\114\121\225\117\227\143\12\40\252\91\201\243\165\74\25\117\204\213\25\128\196\101\122\146\46\0\91\192\101\73\103\109\137\124\18\238\154\223\146\20\86\64\46\105\45\34\74\143\53\23\11\100\30\252\61\224\28\112\59\112\26\184\40\233\1\160\223\112\222\220\90\63\11\92\6\182\82\230\106\98\137\124\26\237\71\68\33\105\21\88\183\63\135\93\227\136\125\124\175\33\128\190\129\95\76\238\157\179\162\158\119\174\40\186\142\129\252\16\127\142\67\252\127\146\236\25\56\14\236\210\11\94\151\180\106\133\69\39\22\24\99\153\184\142\127\79\205\7\53\204\85\5\124\62\55\22\154\131\212\6\248\205\4\128\27\154\200\22\81\242\57\184\193\52\207\98\145\0\140\38\60\27\182\120\231\134\3\232\77\208\242\201\67\180\221\235\156\5\204\187\85\76\252\157\214\157\200\36\233\56\112\21\56\62\70\169\187\254\92\169\161\221\63\128\213\26\16\227\239\84\227\93\3\238\143\136\107\213\188\83\89\192\21\102\153\102\191\228\222\245\100\101\130\114\142\53\124\167\185\11\25\105\41\233\54\224\9\251\237\23\17\177\55\101\54\212\132\192\212\132\251\157\4\115\101\129\211\192\39\192\67\190\255\157\119\78\87\236\86\197\132\146\161\75\22\106\92\150\84\85\230\121\47\126\96\11\60\2\124\80\195\28\195\57\211\250\176\41\67\101\174\50\31\117\65\117\139\175\33\240\56\240\66\68\84\113\81\250\154\167\148\109\74\137\63\29\253\105\29\178\228\239\111\122\83\30\192\178\175\121\202\178\21\216\200\133\6\192\59\99\0\50\107\227\46\224\53\187\89\214\84\59\109\250\5\141\231\240\94\116\73\210\215\238\24\140\252\89\186\195\176\39\233\110\73\71\37\253\150\60\235\82\170\241\118\156\111\166\238\29\101\7\123\245\40\128\87\15\41\109\111\5\222\6\246\187\172\97\58\171\70\189\251\89\138\136\207\128\143\237\255\69\18\11\37\240\28\240\44\176\179\104\0\34\105\48\9\184\15\248\198\193\84\113\114\105\75\253\232\178\224\228\132\4\53\139\239\183\42\37\50\247\123\74\247\104\174\58\39\100\9\101\86\245\209\189\94\60\115\118\165\104\187\161\41\108\137\183\128\159\199\64\180\99\136\118\165\249\176\21\128\138\42\35\162\15\188\110\77\20\53\102\214\156\18\88\9\252\16\17\253\170\125\217\120\75\25\17\35\247\100\54\129\175\146\172\92\248\191\123\73\92\116\41\213\248\155\51\111\117\171\30\165\164\135\37\125\155\112\245\150\164\199\36\125\158\116\162\71\230\240\182\215\200\227\72\210\151\146\150\219\246\72\15\59\113\57\42\233\73\73\235\146\122\190\119\74\210\165\142\19\217\37\73\119\182\105\185\199\36\75\140\111\104\156\47\10\73\71\128\23\129\13\224\65\183\24\155\202\192\77\226\143\128\247\35\98\48\45\117\78\77\89\117\219\204\20\152\164\21\14\26\189\121\75\198\249\37\34\118\27\238\0\219\115\110\53\137\164\167\128\119\129\19\51\118\24\114\103\247\151\35\226\211\54\32\162\105\92\152\153\190\7\238\233\144\133\126\226\160\93\63\76\40\189\251\182\138\93\168\151\104\190\77\103\186\174\124\62\1\244\34\226\215\166\12\148\183\96\167\190\205\190\218\161\5\118\124\102\16\115\107\108\37\1\60\144\244\146\55\65\119\204\96\133\74\251\219\192\43\30\119\126\49\48\118\98\35\103\236\99\51\150\22\1\252\94\29\104\180\57\35\155\233\128\123\17\198\139\89\179\117\39\245\243\12\154\255\11\178\171\221\143\181\229\243\185\0\0\0\0\73\69\78\68\174\66\96\130", 48, 48)
    return ok and id or nil
end
local own_tab = sdk.new_tab ~= nil and sdk.new_tab("GLOVES", tab_icon()) ~= nil
local column = "A"
local function add(kind, name, ...)
    if own_tab then return ui[kind]("GLOVES", column, name, ...) end
    local ok, ref = pcall(ui[kind], "SKINS", "Model options", name, ...)
    return ok and ref or ui[kind]("LUA", "A", name, ...)
end

local changed_at -- realtime of the last change still waiting for a rebuild
local current     -- the equipped skin as glove_current reports it
local loading     -- true while the pickers are being set to a skin's colours

-- "r g b|r g b|..." -> { [slot] = { r, g, b } }
local function parse_palette(text)
    local out, slot = {}, 1
    for r, g, b in (text or ""):gmatch("(%-?%d+) (%-?%d+) (%-?%d+)") do
        out[slot] = { tonumber(r), tonumber(g), tonumber(b) }
        slot = slot + 1
    end
    return out
end

-- "replaced|c1 c2 c3 c4|full" -> replaced slot, set of slots colouring the pattern, full colour
local function parse_pattern(text)
    local replaced, colors, full = (text or ""):match("^(%d+)|([%d ]+)|(%d+)$")
    if not replaced then return nil, {}, false end
    local set = {}
    for slot in colors:gmatch("%d+") do
        if tonumber(slot) > 0 then set[tonumber(slot)] = true end
    end
    return tonumber(replaced), set, full == "1"
end

local function to_hex(r, g, b) return string.format("#%02X%02X%02X", r, g, b) end

-- "#A1B2C3", "a1b2c3" -> r, g, b (nil while it is not a full code, e.g. half typed). A "#A1B2C3"
-- pasted after the box's old code ("#CBC4BC#A1B2C3") counts too.
local function from_hex(text)
    text = tostring(text or "")
    local r, g, b = text:match("^%s*#?(%x%x)(%x%x)(%x%x)%s*$")
    if not r then r, g, b = text:match("#(%x%x)(%x%x)(%x%x)%s*$") end
    if r then return tonumber(r, 16), tonumber(g, 16), tonumber(b, 16) end
end

-- Shows the picker's colour in the row's hex box (and remembers it, so a paste is told apart).
local function sync_hex(row)
    local r, g, b = ui.get(row.picker)
    row.hex_text = to_hex(r, g, b)
    ui.set(row.hex, row.hex_text)
end

-- One label + picker (+ hex box, shown with "Hex codes") per palette slot; the label follows the skin.
for _, glove in ipairs(GLOVES) do
    glove.title_ref = add("new_label", glove.title .. " colors")
    glove.rows = {}
    for _, slot in ipairs(glove.slots) do
        local row = { slot = slot }
        row.label = add("new_label", glove.folder .. " slot " .. slot)
        row.picker = add("new_color_picker", glove.folder .. " slot " .. slot .. " color", 255, 255, 255, 255)
        row.hex = add("new_textbox", glove.folder .. " slot " .. slot .. " hex")
        row.apply = function()
            sync_hex(row)
            if loading or not current or current.folder ~= glove.folder then return end
            local r, g, b = ui.get(row.picker)
            saved[current.skin] = saved[current.skin] or {}
            saved[current.skin][tostring(slot)] = { r, g, b }
            queue_save()
            sdk.glove_tint(current.skin, slot, r, g, b)
            changed_at = globals.realtime()
        end
        ui.set_callback(row.picker, row.apply)
        table.insert(glove.rows, row)
    end
end

-- A part's hex box shows once its colour popup opens and stays (clicking the box closes the popup)
-- until another popup opens or the menu closes. Builds without color_picker_open show every box.
local popup_aware = sdk.color_picker_open ~= nil
local hex_row -- the row whose hex box is shown

local function update_hex_box()
    if not popup_aware or not current then return end
    local active = hex_row
    if not ui.is_menu_open() then active = nil end
    for _, glove in ipairs(GLOVES) do
        if glove.folder == current.folder then
            for _, row in ipairs(glove.rows) do
                if row.visible and sdk.color_picker_open(row.picker) then active = row end
            end
        end
    end
    if active ~= hex_row then
        if hex_row then ui.set_visible(hex_row.hex, false) end
        if active then ui.set_visible(active.hex, true) end
        hex_row = active
    end
end

-- Image overlay: a picture painted over one part in the glove's UV layout, or with "Cover whole glove"
-- laid flat and straight over the back of the hand; transparent pixels keep the part's colour.
-- Needs skeetsdk.glove_overlay (and tools/whole_glove_masks.py + glove_projection_maps.py run once).
local can_overlay = sdk.glove_overlay and sdk.glove_browse_png and sdk.glove_browsed_png
column = "B"
local overlay_toggle = add("new_checkbox", "Image overlay")
local overlay_choose = add("new_button", "Choose image...", function()
    if can_overlay then sdk.glove_browse_png() end
end)
local overlay_status = add("new_label", "glove overlay status")
local overlay_whole = add("new_checkbox", "Cover whole glove")
local overlay_detail = add("new_checkbox", "Keep skin details")
ui.set(overlay_detail, true)
local overlay_region = add("new_slider", "Overlay part", 1, 8, 1)
local overlay_repeats = add("new_slider", "Overlay repeats", 5, 100, 10, true, "x", 0.1) -- 0.5x .. 10x
local overlay_rotation = add("new_slider", "Overlay rotation", 0, 359, 0, true, "°")
local overlay_opacity = add("new_slider", "Overlay opacity", 0, 100, 100, true, "%")
local overlay_brightness = add("new_slider", "Overlay brightness", 0, 200, 100, true, "%")
local overlay_offset_x = add("new_slider", "Overlay offset X", 0, 100, 0, true, "%")
local overlay_offset_y = add("new_slider", "Overlay offset Y", 0, 100, 0, true, "%")
local overlay_sliders = { overlay_whole, overlay_detail, overlay_region, overlay_repeats, overlay_rotation, overlay_opacity,
    overlay_offset_x, overlay_offset_y, overlay_brightness }

local function part_name(slot)
    return current and current.names and current.names[slot] or ("part " .. slot)
end

local function show_overlay_status()
    local overlay = current and saved[current.skin] and saved[current.skin].overlay
    ui.set(overlay_status, overlay
        and (overlay.path:match("[^\\/]+$") .. " on " .. (overlay.whole and "the whole glove" or part_name(overlay.region)))
        or ("No image - will go on " .. (ui.get(overlay_whole) and "the whole glove" or part_name(ui.get(overlay_region)))))
end

local function show_overlay_controls()
    local on = (current ~= nil and can_overlay and ui.get(overlay_toggle)) == true
    ui.set_visible(overlay_toggle, current ~= nil and can_overlay ~= nil)
    ui.set_visible(overlay_choose, on)
    ui.set_visible(overlay_status, on)
    for _, ref in ipairs(overlay_sliders) do ui.set_visible(ref, on) end
    ui.set_visible(overlay_region, on and not ui.get(overlay_whole))
    ui.set_visible(overlay_detail, on and ui.get(overlay_whole))
    if on then show_overlay_status() end
end

-- Puts `path` on the equipped skin with the sliders' placement; path nil removes the overlay.
local function set_overlay(path)
    if not current or not can_overlay then return end
    local mine = saved[current.skin] or {}
    if path then
        local o = { path = path, region = ui.get(overlay_region), repeats = ui.get(overlay_repeats) / 10,
            rotation = ui.get(overlay_rotation), opacity = ui.get(overlay_opacity), whole = ui.get(overlay_whole),
            offset_x = ui.get(overlay_offset_x), offset_y = ui.get(overlay_offset_y), keep_detail = ui.get(overlay_detail),
            brightness = ui.get(overlay_brightness), mask = mine.overlay and mine.overlay.mask,
            -- a CS2 port keeps its own vertical tiling until the repeats slider changes it
            repeats_y = mine.overlay and mine.overlay.repeats == ui.get(overlay_repeats) / 10 and mine.overlay.repeats_y or nil,
            base = mine.overlay and mine.overlay.base, normal = mine.overlay and mine.overlay.normal,
            passes = mine.overlay and mine.overlay.passes,
            cs2 = mine.overlay and mine.overlay.path == path and mine.overlay.cs2 or nil }
        local err = sdk.glove_overlay(current.skin, path, o.region, o.repeats, o.rotation, o.opacity, o.whole and 1 or 0,
            o.offset_x / 100, o.offset_y / 100, o.keep_detail and 1 or 0, o.brightness, o.mask, o.repeats_y, o.base, o.normal, o.passes)
        if err then
            ui.set(overlay_status, (err:gsub("^glove_overlay: ", "")))
            return print("glove color: " .. err)
        end
        mine.overlay = o
    else
        sdk.glove_overlay(current.skin)
        mine.overlay = nil
    end
    saved[current.skin] = next(mine) and mine or nil
    queue_save()
    changed_at = globals.realtime()
    show_overlay_status()
end

ui.set_callback(overlay_toggle, function()
    if loading then return end
    if not ui.get(overlay_toggle) and current and saved[current.skin] and saved[current.skin].overlay then
        set_overlay(nil)
    end
    show_overlay_controls()
end)
for _, ref in ipairs(overlay_sliders) do
    ui.set_callback(ref, function()
        if loading then return end
        local overlay = current and saved[current.skin] and saved[current.skin].overlay
        if overlay then set_overlay(overlay.path) end
        show_overlay_controls()
    end)
end

-- CS2 glove skins ported with tools/port_cs2_gloves.py (catalogue madrillasense_cs2_gloves.json in the
-- CS:GO folder): the kit's part colours (palette slots 1..8) and its pattern on region 1 of a mask built
-- from the CS2 tint ids. Applied over whichever skin of that glove is equipped (the mask replaces its own).
local GLOVE_TITLE = { glove_slick = "Driver", glove_sporty = "Sport", glove_specialist = "Specialist" }
local CS2_SKINS = {}
do
    local ok, list = pcall(function() return json.parse(readfile("madrillasense_cs2_gloves.json")) end)
    for _, e in ipairs(ok and type(list) == "table" and list or {}) do
        local p = e.pattern
        if type(p) == "table" and type(e.colors) == "table" then
            CS2_SKINS[#CS2_SKINS + 1] = {
                name = (GLOVE_TITLE[e.folder] or e.folder) .. ": " .. e.name, folder = e.folder, colors = e.colors,
                cs2 = type(e.cs2) == "table" and e.cs2 or nil,
                overlay = { path = p.path, region = 1, repeats = p.repeats, repeats_y = p.repeats_y, rotation = p.rotation,
                            opacity = 100, whole = false, offset_x = p.offset_x, offset_y = p.offset_y,
                            keep_detail = true, brightness = 100, mask = e.mask, base = e.base, normal = e.normal, passes = e.passes },
            }
        end
    end
end
local cs2_names = { "None" } -- None: the glove stays its stock skin (any CS2 skin / colours on it are removed)
for _, skin in ipairs(CS2_SKINS) do cs2_names[#cs2_names + 1] = skin.name end
if #CS2_SKINS == 0 then cs2_names[2] = "(run tools/port_cs2_gloves.py)" end
local cs2_skin = add("new_combobox", "CS2 skin", cs2_names)
local function clear_glove()
    if not current then return end
    for slot = 1, 8 do sdk.glove_tint(current.skin, slot) end
    if sdk.glove_overlay then sdk.glove_overlay(current.skin) end
    saved[current.skin] = nil
    queue_save()
    current.loaded = nil -- reload the pickers from the skin
    changed_at = globals.realtime()
end
local cs2_apply = add("new_button", "Apply CS2 skin", function()
    if not current or not can_overlay then return end
    if ui.get(cs2_skin) == "None" then return clear_glove() end
    local skin
    for _, s in ipairs(CS2_SKINS) do if s.name == ui.get(cs2_skin) then skin = s end end
    if not skin then return end
    if current.folder ~= skin.folder then
        return print("glove color: equip any " .. (GLOVE_TITLE[skin.folder] or skin.folder) .. " Gloves skin first for " .. skin.name)
    end
    local o = skin.overlay
    local err = sdk.glove_overlay(current.skin, o.path, o.region, o.repeats, o.rotation, o.opacity, o.whole and 1 or 0,
        o.offset_x / 100, o.offset_y / 100, o.keep_detail and 1 or 0, o.brightness, o.mask, o.repeats_y, o.base, o.normal, o.passes)
    if err then return print("glove color: " .. err) end
    local mine = { overlay = {} }
    for k, v in pairs(o) do mine.overlay[k] = v end
    local c = skin.cs2
    if c and sdk.glove_cs2_pattern then -- starts at the kit's own placement (what the shipped albedo shows)
        mine.overlay.cs2 = { prefix = c.prefix, x = c.offset[1], y = c.offset[2], rot = c.rotation, range = c.range, normal = o.normal }
    end
    for slot, c in ipairs(skin.colors) do
        mine[tostring(slot)] = { c[1], c[2], c[3] }
        sdk.glove_tint(current.skin, slot, c[1], c[2], c[3])
    end
    saved[current.skin] = mine
    queue_save()
    current.loaded = nil -- reload the pickers and overlay controls
    changed_at = globals.realtime()
end)

-- CS2 pattern placement: CS2 rolls each glove's pattern offset/rotation from its paint seed (within the kit's
-- ranges), so two real gloves of a kit frame the pattern differently. These pick the placement; the DLL
-- re-applies the pattern there (skeetsdk.glove_cs2_pattern) and the result replaces the overlay image.
local cs2_x = add("new_slider", "CS2 pattern X", -100, 100, 0, true, "", 0.01)
local cs2_y = add("new_slider", "CS2 pattern Y", -100, 100, 0, true, "", 0.01)
local cs2_rot = add("new_slider", "CS2 pattern rotation", 0, 359, 0, true, "°")
local cs2_sliders = { cs2_x, cs2_y, cs2_rot }
local cs2_dirty_at -- realtime of the last placement change still waiting for a bake

-- Re-applies saved overlay `o` (with o.cs2) on `skin` at o.cs2's placement. -> error message or nil
local function bake_cs2(skin, o)
    local c = o.cs2
    local clamp = function(v, r) return r and math.min(r[2], math.max(r[1], v)) or v end
    local albedo, normal = sdk.glove_cs2_pattern(c.prefix, clamp(c.x, c.range and c.range[1]), clamp(c.y, c.range and c.range[2]), c.rot)
    if not normal then return albedo end
    o.path, o.normal = albedo, normal ~= "" and normal or c.normal
    return sdk.glove_overlay(skin, o.path, o.region, o.repeats, o.rotation, o.opacity, o.whole and 1 or 0,
        o.offset_x / 100, o.offset_y / 100, o.keep_detail and 1 or 0, o.brightness, o.mask, o.repeats_y, o.base, o.normal, o.passes)
end

local function show_cs2_sliders()
    local o = current and saved[current.skin] and saved[current.skin].overlay
    local r = o and o.cs2 and o.cs2.range
    for i, ref in ipairs(cs2_sliders) do
        ui.set_visible(ref, r ~= nil and r[i] ~= nil and r[i][1] ~= r[i][2])
    end
end

for _, ref in ipairs(cs2_sliders) do
    ui.set_callback(ref, function()
        if loading then return end
        local o = current and saved[current.skin] and saved[current.skin].overlay
        if not (o and o.cs2) then return end
        o.cs2.x, o.cs2.y, o.cs2.rot = ui.get(cs2_x) / 100, ui.get(cs2_y) / 100, ui.get(cs2_rot)
        cs2_dirty_at = globals.realtime()
    end)
end

local reset_ref = add("new_button", "Reset glove colors", clear_glove)

-- Shows the rows of the equipped glove, named after what each palette slot colours on this skin.
local function show(folder, mask, skin, palette, pattern)
    local key = skin or ""
    if current and current.skin == key and current.loaded then return end
    -- A newly equipped skin with saved colours may come back from the game's cache untinted: rebuild it.
    if skin and saved[skin] and not (current and current.skin == key) and sdk.glove_refresh then
        changed_at = globals.realtime()
    end
    current = skin and { folder = folder, skin = skin, loaded = true } or nil

    local colors = parse_palette(palette)
    local replaced, pattern_slots, full = parse_pattern(pattern)
    local names = folder and (VARIANTS[folder .. "/" .. (mask or "")] or VARIANTS[folder .. "/" .. (BASE_MASK[folder] or "")]) or {}
    local mine = skin and saved[skin] or {}
    if current then current.names = names end

    loading = true
    for _, glove in ipairs(GLOVES) do
        local active = glove.folder == folder
        ui.set_visible(glove.title_ref, active)
        if active then ui.set(glove.title_ref, glove.title .. (full and " (pattern keeps its own colours)" or " colors")) end
        for _, row in ipairs(glove.rows) do
            local slot = row.slot
            local name = names[slot]
            -- The pattern covers its region, so that region's own colour shows nowhere.
            if slot == replaced then name = nil end
            if pattern_slots[slot] then name = name and (name .. " + pattern") or "Pattern" end
            local visible = active and name ~= nil and colors[slot] ~= nil and colors[slot][1] >= 0
            ui.set_visible(row.label, visible)
            ui.set_visible(row.picker, visible)
            row.visible = visible
            ui.set_visible(row.hex, visible and not popup_aware)
            if visible then
                ui.set(row.label, name)
                local c = mine[tostring(slot)] or colors[slot]
                ui.set(row.picker, c[1], c[2], c[3], 255)
                sync_hex(row)
            end
        end
    end
    ui.set_visible(reset_ref, current ~= nil)
    ui.set_visible(cs2_skin, current ~= nil and can_overlay ~= nil)
    ui.set_visible(cs2_apply, current ~= nil and can_overlay ~= nil)
    hex_row = nil -- every hex box was just hidden
    ui.set(overlay_toggle, mine.overlay ~= nil)
    if mine.overlay then
        -- Sliders take whole numbers in range (CS2 ports carry e.g. negative rotations, fractional offsets).
        local function slider(ref, v, lo, hi) ui.set(ref, math.min(hi, math.max(lo, math.floor((tonumber(v) or lo) + 0.5)))) end
        local o = mine.overlay
        slider(overlay_region, o.region, 1, 8)
        ui.set(overlay_whole, o.whole == true)
        ui.set(overlay_detail, o.keep_detail ~= false)
        slider(overlay_brightness, o.brightness, 0, 200)
        slider(overlay_offset_x, (tonumber(o.offset_x) or 0) % 100, 0, 100)
        slider(overlay_offset_y, (tonumber(o.offset_y) or 0) % 100, 0, 100)
        slider(overlay_repeats, (tonumber(o.repeats) or 1) * 10, 5, 100)
        slider(overlay_rotation, (tonumber(o.rotation) or 0) % 360, 0, 359)
        slider(overlay_opacity, o.opacity, 0, 100)
        if o.cs2 then
            slider(cs2_x, (tonumber(o.cs2.x) or 0) * 100, -100, 100)
            slider(cs2_y, (tonumber(o.cs2.y) or 0) * 100, -100, 100)
            slider(cs2_rot, (tonumber(o.cs2.rot) or 0) % 360, 0, 359)
        end
    end
    show_overlay_controls()
    show_cs2_sliders()
    loading = false
end
show(nil)

-- A gamesense config load sets every control this script made (pickers, overlay sliders) to the values saved in
-- that config, and their callbacks would take them as edits of the equipped glove: an old config with the overlay
-- brightness up wrote it into this script's save, so every such load made the glove brighter for good. The glove's
-- own save is what counts: ignore the controls while a config loads, then show the saved values again.
client.set_event_callback("pre_config_load", function() loading = true end)
client.set_event_callback("post_config_load", function()
    loading = false
    if current then current.loaded = nil end -- show() refills the pickers and sliders from the save
end)

-- The game keeps a built glove cached, so a reload alone reuses the old colours. Switching the glove
-- changer off and back on drops the glove and builds a new one (the colours apply while building),
-- the same as switching skins by hand.
local glove_changer = select(2, pcall(ui.reference, "SKINS", "Model options", "Glove changer"))
-- The changer is off only from net_update_start to net_update_end of one tick (skeet applies it in
-- between), so the menu never draws it off; a longer off-time hid skeet's glove options and made the
-- menu jump its scroll.
local reenable_at -- true while the changer is off for a rebuild

-- On a new map the arms get built before skeet's agent changer applies, so the Golex sleeve (watch) stays fitted to
-- the stale arms and sinks into the forearm until a config switch. Do what that switch does, once per map: a moment
-- after your first spawn, the agent changer goes off for one tick too, alongside the glove rebuild.
local agent_changer = select(2, pcall(ui.reference, "SKINS", "Model options", "Agent changer"))
local map_rebuild, agent_reenable = false, false
client.set_event_callback("level_init", function() map_rebuild = true end)
client.set_event_callback("player_spawn", function(e)
    if map_rebuild and client.userid_to_entindex(e.userid) == entity.get_local_player() then
        map_rebuild = false
        changed_at = globals.realtime() + 0.5
        agent_reenable = type(agent_changer) == "number" and ui.get(agent_changer) and "pending" or false
    end
end)

-- HD gloves: skeetsdk.glove_hd patches the game so gloves composite at 2048 instead of 512. It applies to
-- every player's gloves while on, so it is on only around this script's rebuilds (and the local player's
-- respawn rebuild), then the game's code is put back: only your glove is built at 2048.
local HD_WINDOW = 2 -- seconds the patch stays on after a rebuild starts
local hd = sdk.glove_hd and add("new_checkbox", "HD gloves (2048)")
-- Clean gloves: drop CS:GO's grunge, grime and wear from glove composites (factory new, like CS2).
local clean = sdk.glove_clean and add("new_checkbox", "Clean gloves")
if clean then
    ui.set_callback(clean, function()
        sdk.glove_clean(ui.get(clean) and 1 or 0)
        changed_at = globals.realtime() -- rebuild with it
    end)
    sdk.glove_clean(ui.get(clean) and 1 or 0)
end

-- Model packs: every folder in <CS:GO>\madrilla_packs\ laid out like the game's files (models\, materials\, ...,
-- e.g. MIGI P_ addons or the Golex sleeve colours). Ticked packs go at the head of the GAME search path so they win
-- over the game's files; with two packs replacing the same file, the one lower in the list wins. The list is read
-- when the script loads (reload it after adding a pack). Models are cached per map: applies on the next map load.
-- Rejected on sv_pure servers.
local pack_names = {}
for name in (sdk.model_packs_mount and sdk.model_packs() or ""):gmatch("[^|]+") do pack_names[#pack_names + 1] = name end
local packs = #pack_names > 0 and add("new_multiselect", "Model packs", unpack(pack_names))
local function unmount_packs() if packs then sdk.model_packs_mount() end end
local function apply_packs() sdk.model_packs_mount(table.concat(ui.get(packs), "|")) end
if packs then
    -- no mat_reloadallmaterials here: it frees materials the queued render thread still uses (crash on config load)
    ui.set_callback(packs, apply_packs)
    apply_packs()
end

-- Pack debug line: your player model and how many of the sleeve models the game has loaded come from a pack, and
-- whether the ticked packs differ from the ones the current map loaded with. (m_szArmsModel is empty in this game:
-- the sleeves follow the player model, e.g. ctm_gsg9 -> arms/gsg9/v_sleeve_gsg9.mdl.) A loaded model stays cached
-- through a rejoin of the same map: a pack ticked mid-game needs a map change or a game restart.
local pack_status = packs and sdk.model_packs_resolve and add("new_label", "Sleeves: -")
local loaded_with -- ticked packs when the map loaded; nil when the script loaded mid-map (unknown)
client.set_event_callback("level_init", function() loaded_with = packs and table.concat(ui.get(packs), "|") end)
local status_at = 0
local function show_pack_status()
    if not pack_status or not ui.is_menu_open() or globals.realtime() - status_at < 1 then return end
    status_at = globals.realtime()
    local me = entity.get_local_player()
    local player = me and client.get_model_name(entity.get_prop(me, "m_nModelIndex"))
    if not player then return ui.set(pack_status, "Sleeves: not in game") end
    local total, packed = 0, 0
    for i = 1, 1024 do
        local name = client.get_model_name(i)
        if name and name:find("/v_sleeve_", 1, true) then
            total = total + 1
            if sdk.model_packs_resolve(name) then packed = packed + 1 end
        end
    end
    local stale = loaded_with ~= table.concat(ui.get(packs), "|") and "  (change map to apply)" or ""
    ui.set(pack_status, ("Sleeves: %s, %d/%d sleeve models from packs%s"):format(player:match("([^/]+)%.mdl$") or player, packed, total, stale))
end

local size_label = add("new_label", "Glove texture: -")
local size_shown -- the size the label shows
local hd_off_at
if hd then
    ui.set_callback(hd, function() changed_at = globals.realtime() end) -- rebuild at the new size
    client.set_event_callback("player_spawn", function(e)
        if ui.get(hd) and client.userid_to_entindex(e.userid) == entity.get_local_player() then
            changed_at = globals.realtime() + 0.5 -- after the game rebuilds the glove at 512
        end
    end)
end

local function hd_on()
    if not hd or not ui.get(hd) then return end
    local picmip = math.max(0, cvar.mat_picmip:get_int()) -- the game shifts the size down by it
    local err = sdk.glove_hd(math.min(11 + picmip, 13))
    if err then return print("glove color: " .. err) end
    hd_off_at = globals.realtime() + HD_WINDOW
end

client.set_event_callback("net_update_start", function()
    if hd_off_at and globals.realtime() >= hd_off_at then
        hd_off_at = nil
        sdk.glove_hd()
    end
    if changed_at and globals.realtime() - changed_at >= REBUILD_DELAY then
        changed_at = nil
        hd_on()
        if agent_reenable == "pending" then ui.set(agent_changer, false); agent_reenable = true end
        local me = entity.get_local_player()
        if sdk.glove_refresh and me and entity.is_alive(me) then
            -- The game reuses the old first-person glove composite (our colours aren't in its cache key), and a
            -- changer toggle doesn't change that: the DLL invalidates it and rebuilds the viewmodel's glove.
            sdk.glove_refresh(me)
        elseif type(glove_changer) == "number" and ui.get(glove_changer) then
            ui.set(glove_changer, false)
            reenable_at = true
        else
            client.exec("mat_reloadwearablecustommaterials") -- queued; madrillasense unlocks it
        end
    end
end)

client.set_event_callback("net_update_end", function()
    if reenable_at then
        reenable_at = nil
        ui.set(glove_changer, true)
    end
    if agent_reenable == true then
        agent_reenable = false
        ui.set(agent_changer, true)
        -- The agent coming back rebuilds the arms, and the game rebuilds the glove with them at 512 without the
        -- overlay's HD pass: rebuild it once more after that settles.
        changed_at = globals.realtime() + 0.5
    end
end)

-- A code typed or pasted into a hex box sets its picker (which saves and recolours like a drag).
local function read_hex_boxes()
    if not current then return end
    for _, glove in ipairs(GLOVES) do
        if glove.folder == current.folder then
            for _, row in ipairs(glove.rows) do
                local text = ui.get(row.hex)
                if text ~= row.hex_text then
                    local r, g, b = from_hex(text)
                    if r then
                        ui.set(row.picker, r, g, b, 255)
                        row.apply() -- saves, recolours and rewrites the box as #RRGGBB
                    end
                end
            end
        end
    end
end

-- Ctrl+V in the menu types the clipboard into the focused textbox (gamesense ignores Ctrl+V).
local paste_held = false
local function check_paste()
    local held = ui.is_menu_open() and client.key_state(0x11) and client.key_state(0x56)
    if held and not paste_held and sdk.paste_text then sdk.paste_text() end
    paste_held = held
end

client.set_event_callback("paint_ui", function()
    show_pack_status()
    check_paste()
    update_hex_box()
    read_hex_boxes()
    local picked = can_overlay and sdk.glove_browsed_png()
    if picked then set_overlay(picked) end
    if cs2_dirty_at and globals.realtime() - cs2_dirty_at >= REBUILD_DELAY then -- after the slider settles
        cs2_dirty_at = nil
        local o = current and saved[current.skin] and saved[current.skin].overlay
        if o and o.cs2 then
            local err = bake_cs2(current.skin, o)
            if err then print("glove color: " .. err) end
            queue_save()
            changed_at = globals.realtime()
        end
    end
    if save_at and globals.realtime() >= save_at then save_colors() end
    if not reenable_at then show(sdk.glove_current()) end -- keep the pickers while it rebuilds
    local size = select(6, sdk.glove_current()) -- the equipped glove's texture resolution
    if size and size ~= size_shown then
        size_shown = size
        -- what decides the size besides HD gloves: texture detail, and 2048 needs gpu_level/gpu_mem_level > 0
        local function get(name)
            local ok, v = pcall(function() return cvar[name]:get_int() end)
            return ok and tostring(v) or "?"
        end
        ui.set(size_label, ("Glove texture: %s px (picmip %s, gpu %s/%s)"):format(
            size, get("mat_picmip"), get("gpu_level"), get("gpu_mem_level")))
    end
end)

client.set_event_callback("shutdown", function()
    save_colors() -- commit before clearing native overrides or touching shutdown UI
    for skin in pairs(saved) do
        for slot = 1, 8 do sdk.glove_tint(skin, slot) end
        if sdk.glove_overlay then sdk.glove_overlay(skin) end
    end
    if reenable_at then ui.set(glove_changer, true) end -- never leave the glove changer off
    if sdk.glove_hd then sdk.glove_hd() end -- never leave client.dll patched
    if sdk.glove_clean then sdk.glove_clean(0) end
    unmount_packs()
    client.exec("mat_reloadwearablecustommaterials")
end)

-- Apply saved colours on load, then rebuild the equipped glove with them.
for skin, slots in pairs(saved) do
    for slot, c in pairs(slots) do
        if slot == "overlay" and c.cs2 and sdk.glove_cs2_pattern then
            local err = bake_cs2(skin, c) -- its last image was a texture of an earlier session
            if err then print("glove color: " .. err) end
        elseif slot == "overlay" then
            local err = sdk.glove_overlay and sdk.glove_overlay(skin, c.path, c.region, c.repeats, c.rotation, c.opacity, c.whole and 1 or 0,
                c.offset_x / 100, c.offset_y / 100, c.keep_detail and 1 or 0, c.brightness, c.mask, c.repeats_y, c.base, c.normal, c.passes)
            if err then print("glove color: " .. err) end
        else
            sdk.glove_tint(skin, tonumber(slot), c[1], c[2], c[3])
        end
    end
end
if next(saved) then changed_at = globals.realtime() end
