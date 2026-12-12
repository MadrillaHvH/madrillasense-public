-- Skin preview: the weapon you are holding, skinned the way the skin changer set it (the weapon's
-- fallback paint kit), shown from the side in the SKINS tab's "Weapon preview" container.
--
-- The model is the game's own ItemPreviewPanel (what the inventory inspect uses), fed a faux item
-- for that weapon + paint kit. madrillasense copies the panel into a menu texture and draws it with
-- the "weapon * skin" caption in the menu font (menu_anim.cpp); skeetsdk.preview_rect(weapon, skin)
-- asks for that and returns where the model goes. Other builds get it docked beside the menu.

local SIZE_W, SIZE_H = 280, 210 -- fallback window size in screen pixels
local GAP = 8                   -- fallback distance from the menu's right edge
local YAW = 0                   -- side view
local SPIN = 45                 -- degrees per second; 0 = still
local ZOOM = 1.6                -- model size; the inspect camera frames it small

local source = [[
    var MANIFEST = 'resource/ui/econ/ItemModelPanelCharWeaponInspect.res';
    var ID = 'MadrillaSkinPreview';
    var BACKGROUND = '#171717'; // skeet's container fill
    var root = $.GetContextPanel();
    var frame = null, model = null, key = '';

    function make() {
        if (frame && frame.IsValid()) return;
        frame = $.CreatePanel('Panel', root, ID, {});
        frame.style.backgroundColor = BACKGROUND;
        frame.style.overflow = 'clip';
        // Above every other HUD panel: whatever Panorama draws over it would be copied into the menu.
        frame.style.zIndex = '10000';
        // No composition layer: otherwise the 3D view replaces what is behind it (see-through).
        model = $.CreatePanel('ItemPreviewPanel', frame, ID + 'Model',
            { manifest: MANIFEST, item: '', mouse_rotate: 'false', hittest: 'false',
              'force-no-composition-layer': 'true' });
        model.style.backgroundColor = BACKGROUND;
        key = '';
    }

    return {
        // "SSG 08 | Bloodshot" for the caption, without the knife star / StatTrak prefix
        name: function(def, paint) {
            var id = InventoryAPI.GetFauxItemIDFromDefAndPaintIndex(def, paint);
            return InventoryAPI.GetItemName(id).replace(/^★\s*/, '').replace(/^StatTrak™\s*/, '');
        },
        // x, y, w, h in screen pixels
        update: function(visible, x, y, w, h, def, paint, yaw, zoom) {
            if (!visible) { if (frame && frame.IsValid()) frame.visible = false; return; }
            make();
            var s = root.actualuiscale_y || 1;
            frame.style.position = (x / s) + 'px ' + (y / s) + 'px 0px';
            frame.style.width = (w / s) + 'px';
            frame.style.height = (h / s) + 'px';
            // Oversized and centred, the frame crops it: a closer camera without touching the scene.
            model.style.width = (w * zoom / s) + 'px';
            model.style.height = (h * zoom / s) + 'px';
            model.style.position = (-w * (zoom - 1) / 2 / s) + 'px ' + (-h * (zoom - 1) / 2 / s) + 'px 0px';
            frame.visible = true;
            var k = def + ':' + paint;
            if (k !== key) {
                key = k;
                var id = InventoryAPI.GetFauxItemIDFromDefAndPaintIndex(def, paint);
                InventoryAPI.PrecacheCustomMaterials(id);
                model.SetScene(MANIFEST, 'img://inventory_' + id, false);
            }
            model.SetSceneAngles(0, yaw, 0, true);
        },
        destroy: function() {
            if (frame && frame.IsValid()) frame.DeleteAsync(0);
            frame = null;
        }
    };
]]

-- The HUD context is what is on screen in a match (the only place there is a held weapon).
local hud = panorama.loadstring(source, "CSGOHud")()

local yaw = YAW
local names = {} -- "def:paint" -> { weapon, skin }

local function held_skin()
    local me = entity.get_local_player()
    local weapon = me and entity.get_player_weapon(me)
    if not weapon then return end
    local def = bit.band(entity.get_prop(weapon, "m_iItemDefinitionIndex") or 0, 0xFFFF)
    local paint = entity.get_prop(weapon, "m_nFallbackPaintKit") or 0
    if def > 0 and paint > 0 then return def, paint end
end

local function caption(def, paint)
    local key = def .. ":" .. paint
    if not names[key] then
        local full = tostring(hud.name(def, paint) or "")
        local weapon, skin = full:match("^(.-) | (.+)$")
        names[key] = { weapon or full, skin or "" }
    end
    return names[key][1], names[key][2]
end

client.set_event_callback("paint_ui", function()
    local def, paint = held_skin()
    if not def then return hud.update(false) end

    local x, y, w, h
    local sdk = skeetsdk
    if sdk and sdk.preview_rect then
        -- Asking is what makes madrillasense draw it; it answers while the SKINS tab is shown,
        -- including while the menu fades out, so the preview closes together with the menu.
        x, y, w, h = sdk.preview_rect(caption(def, paint))
        if not x then return hud.update(false) end
    else
        if not ui.is_menu_open() then return hud.update(false) end
        local mx, my = ui.menu_position()
        local mw, mh = ui.menu_size()
        x, y, w, h = mx + mw + GAP, my + mh - SIZE_H, SIZE_W, SIZE_H
    end

    yaw = (yaw + SPIN * globals.absoluteframetime()) % 360
    hud.update(true, x, y, w, h, def, paint, yaw, ZOOM)
end)

client.set_event_callback("shutdown", function() hud.destroy() end)
