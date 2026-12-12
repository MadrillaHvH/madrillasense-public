# Changelog (12 Dec 2026)

What madrillasense adds to, changes in and fixes compared with base skeet (the original gamesense cheat) for the final 2023 CS:GO build.

madrillasense is built on [skeet-debug](https://github.com/igortabi/skeet-debug), merged up to its commit `4605f75`. It adds its own C++ features, Lua functions, Lua scripts and launcher. Features in `lua/` only work while that script is loaded.

Where each item comes from:

- **[own]**: made for madrillasense.
- **[skeet-debug]**: inherited from the skeet-debug base.
- **[port: name]**: a port of someone else's work. "Community build" is the skeet build shared on the hackvshack forum, "Persistence" is a Neverlose script.

## New features

### Ragebot and resolver

- **C++ ragebot** [own]: an optional replacement for skeet's ragebot, off by default. It does its own targeting, multipoint, backtrack, safe point and quick stop, and still uses skeet's autowall and final hitchance check. `rage_aimbot.cpp`, `rage_hooks.cpp`, `rage_engine.cpp`
- **Ragebot switch** [own]: a menu checkbox to swap between skeet's ragebot and the C++ one, with a status line. `rage_mode.lua`
- **Hitchance seeds** [own]: the C++ ragebot can check 64 spread seeds (like skeet), all 256, or pick by your FPS. `rage_aimbot.cpp`, `hitchance_seeds.lua`
- **Predictive quick stop** [own]: the C++ ragebot starts braking before an enemy is hittable, so a peek arrives slow enough to shoot. `rage_aimbot.cpp`
- **Discharge quick stop** [own]: the C++ ragebot can spend the double tap charge to stop almost at once. `rage_aimbot.cpp`
- **Shot memory** [own, idea from Neverlose]: the C++ ragebot remembers which resolver guesses hit or missed a player in a similar situation. `rage_aimbot.cpp`
- **Double tap shot ticks** [own]: limits how much of the charge a double tap shot uses, per weapon. `rage_aimbot.cpp`, `dt_shot_ticks.lua`
- **Offensive double tap while targeting** [own]: uses Defensive mode until the ragebot has a target, then Offensive. `dt_mode_switch.lua`
- **Manual fire** [own, Divinity style]: clicking fires at the best target right away, ignoring hitchance and minimum damage. Automatic fire keeps working. `rage_hooks.cpp`, `manual_fire.lua`
- **Auto scope on hitchance fail** [own]: shoots unscoped when that is accurate enough and only scopes when it isn't. `rage_hooks.cpp`, `autoscope_hitchance.lua`
- **Head hidden: body aim** [own]: when only an enemy's body is hittable, forces body aim and lowers the minimum damage for that player. Not tested in game against a real target. `head_hidden_baim.lua`
- **Force shot, Hide shots priority and Jumpscout** [port: Persistence]. `persistence_features.lua`
- **Fake latency** [own]: a ping spike timed in milliseconds instead of ticks, to use instead of skeet's own. `rage_hooks.cpp`, `fake_latency.lua`

### Anti-aim and movement

- **Duck peek** [own]: stays crouched, stands up only as far as the shot needs, shoots and crouches again. `duck_peek.lua`
- **Fake duck bypass** [port: Primordial's fake duck]: a fake duck for servers that block the usual duck trick. `anti_fakeduck_bypass.lua`
- **Fake duck shoot position** [port: Primordial's method]: recalculates where you shoot from on every command, for shots in the middle of a fake duck. `rage_hooks.cpp`
- **Massive fake** [port: jago-yaw's exploit]: chokes to the limit and makes your fake angle look much wider to others. `rage_hooks.cpp`, `massive_fake.lua`
- **Fakewalk** [port: supreme]: lets you cover ground while others see you standing or crawling. `rage_hooks.cpp`, `desync_fakewalk.lua`
- **Fake lag on peek** [own]: chokes one full burst just before you come out of cover. `peek_lag.lua`
- **Persistence AA** [port: Persistence]: its anti-aim builder, working through skeet's own anti-aim settings. `persistence_aa.lua`
- **Anti skeet** [own]: anti-aim made to confuse skeet's resolver. Not tested against real skeet users. `anti_skeet.lua`
- **Anti Neverlose** [own]: changes your anti-aim while you and a Neverlose user can hit each other. Not tested in game. `anti_neverlose.lua`
- **No fall damage** [port: Persistence]. `persistence_features.lua`

### Grenades

- **Grenade camera** [own]: a small live view of where your grenade will land, with its path. Needs skeet's grenade trajectory turned on. `grenade_camera.cpp`, `grenade_camera.lua`
- **Grenade auto release** [own]: saves landing spots per map and throws when the grenade would land on one. `grenade_camera.lua`
- **Grenade aim lock** [own, Helper V3 style]: lines up your aim and throws from a saved position. `grenade_camera.lua`

### Visuals and ESP

- **ESP styles** [port: community build]: corner boxes, filled boxes, gradients, health bar position and number, ammo styles, uppercase names, distance in feet or metres, and outlines for the skeleton and arrows. `esp_styles.cpp`, `esp_styles.lua`
- **Extra chams materials** [port: community build]: 13 more materials in skeet's own dropdowns, such as Gold, Glass, Crystal and Rainbow glow. `chams_extra.cpp`, `chams_extra.lua`
- **Glow styles** [port: community build]: rim glow, edge highlight, pulsing edge and full bloom. `esp_styles.cpp`, `esp_extras.lua`
- **Visible glow colour** [own]: a different glow colour for players you can see. `esp_styles.cpp`, `esp_extras.lua`
- **Custom hit marker and hit sounds** [port: community build]: marker size and gap, built-in sounds or your own files. `esp_extras.lua`
- **ESP flag filter** [own]: choose which of skeet's built-in ESP flags are drawn. `esp_styles.cpp`, `esp_flag_filter.lua`
- **Resolver confidence flag** [port: layout from Divinity]: an ESP flag that estimates how sure the resolver is, from VLOW to FULL. `resolver_flags.lua`
- **Cheat revealer** [skeet-debug, port: Cheat_revealer.lua]: shows which cheat other players use, as an ESP flag, scoreboard icon and player list entry. It works with no script loaded. `cheat_revealer.cpp`
- **World changes** [port: a C++ world modulation feature, source not named]: wall, prop and sky colours, bloom, exposure, fog, sunset shadows and skybox. `world.lua`, `glove_tint.cpp`
- **Viewmodel** [own]: field of view and position past the game's limits. `viewmodel.lua`
- **Smooth scope, Custom scope and Model brightness** [port: Persistence]. `persistence_features.lua`
- **Glass HUD and indicators** [port: Persistence]: rounded glass panels that blur and bend the game behind them. `renderer_blur.cpp`, `glass_hud.lua`
- **Custom HUD and net graph** [own]: replaces the game's HUD and shows loss, choke and packet rates. `custom_hud.lua`
- **Info windows** [port: community build]: keybind list, spectator list and watermark. `info_windows.lua`
- **Christmas mode** [own]: snow, menu decorations, Santa hats, festive colours, gifts on kills and an optional killsay. `renderer_blur.cpp`, `christmas.lua`

### Skins, gloves and models

- **Inventory changer** [own]: shows fake items in the CS:GO inventory and loadout, including skins, stickers, StatTrak, name tags, music kits and agents. Only you see them. `inventory.cpp`
- **Glove colours** [own]: recolours each part of a glove skin and keeps its pattern. `glove_tint.cpp`, `glove_color.lua`
- **Glove images** [own]: puts your own PNG on one part of the glove or on all of it. `glove_tint.cpp`, `glove_color.lua`
- **CS2 glove patterns** [own, with patterns converted from CS2]: the pattern can be moved and rotated. `glove_tint.cpp`, `cs2_glove_bake.hpp`
- **HD and clean gloves** [own]: sharper glove textures, and gloves without dirt or wear. `glove_tint.cpp`
- **Weapon models** [port: FamilyHook's model changer]: custom weapon models, listed at the bottom of skeet's Weapon skin list. `skin_models.cpp`, `model_changer.lua`
- **Sleeve models** [port: FamilyHook's model changer]: custom sleeves and arms. `model_changer.lua`
- **Model packs** [own]: loads model folders from `madrilla_packs`. Five Golex sleeve packs are included. `glove_tint.cpp`, `lua/madrilla_packs`
- **Sleeves on every agent** [own]: a loaded sleeve pack also applies after changing agent. Still needs an in-game check. `glove_tint.cpp`

### Menu

- **Right-click binds** [own]: put a hotkey on any checkbox, slider, combobox or multiselect. `feature_binds.cpp`
- **Feature search** [own]: a search box above the menu (Ctrl+F) that opens the right tab and highlights the setting. `feature_binds.cpp`
- **Tooltips** [own, Divinity style]: scripts can add hover text to menu items. `feature_binds.cpp`
- **Tab animations** [own, Divinity style]: tabs fade and slide, with a moving accent bar. `menu_anim.cpp`
- **Player preview** [port: Oversee's model drawing, with community build ESP samples]: a model beside the menu that shows your chams, glow and ESP. `player_preview.cpp`, `player_preview.lua`
- **Weapon preview** [own]: shows your skinned weapon in the SKINS tab. `menu_anim.cpp`, `skin_preview.lua`
- **Configs remember scripts** [skeet-debug]: saving a config also saves which scripts are loaded. `config_scripts.cpp`
- **Configs as files** [skeet-debug]: each config is a file in `skeet\configs` that you can copy, share or delete. `config_files.cpp`

### Lua API

- **Script tabs and containers** [skeet-debug]: scripts can add their own tabs and hide or show existing ones. `ui_tabs.cpp`
- **Menu images** [skeet-debug]: `ui.new_texture` puts an image in the menu. `ui_texture.cpp`
- **Fitted listboxes** [skeet-debug]: a listbox can be exactly as tall as its items. `ui_listbox.cpp`
- **Font Awesome icons** [skeet-debug]: `skeetsdk.get_icon` gives an icon for any menu text. `fontawesome.cpp`
- **Voice messages** [skeet-debug, port: uwukson4800/voice_message]: scripts can send data to each other through voice packets. `voice_message.cpp`
- **`voice_packet` event** [skeet-debug]: gives scripts every voice packet, already decoded. `voice_message.cpp`
- **Scoreboard icons** [skeet-debug, port: Cheat_revealer.lua]: `entity.set_icon` puts a picture next to a player. `entity_icon.cpp`
- **Script storage** [skeet-debug]: `skeetsdk.persist` keeps values when scripts reload, until the game closes. `persist.cpp`
- **Build info** [skeet-debug]: `skeetsdk.build` tells a script which build it runs on. `lua_loadstring_guard.cpp`
- **Built-ins without scripts** [skeet-debug]: the built-in Lua features keep running when no script is loaded. `lua_loadstring_guard.cpp`
- **Ragebot functions** [own]: switch ragebots, override minimum damage (also per player) and hitchance, and read the last shot and resolver state. `rage_hooks.cpp`
- **Exploit and network functions** [own]: read double tap charge, loss, choke and server frame time. `rage_hooks.cpp`
- **Grenade functions** [own]: landing point, camera, path and nearest corner. `grenade_camera.cpp`
- **Glove, inventory and model functions** [own]: everything the skin scripts use is open to other scripts. `glove_tint.cpp`, `inventory.cpp`, `skin_models.cpp`
- **Drawing functions** [own]: glass panels, snow and text in any installed font. `renderer_blur.cpp`
- **Menu functions** [own]: open tab, active binds, tooltips, moving an item and checking for an open colour picker. `ui_tabs.cpp`, `feature_binds.cpp`, `esp_styles.cpp`
- **Shared ESP sender** [own]: sends a player's position in skeet's own shared ESP format. `voice_message.cpp`, `shared_esp.hpp`

### Other Lua scripts

- **Auto buy** [port: community build]: buys your chosen weapons and gear at the start of each round. `auto_buy.lua`
- **Discord status** [port: Persistence]. `persistence_features.lua`
- **Player list reset** [own]: undoes player list changes left behind by resolver scripts. `plist_reset.lua`
- **Shot logger** [own]: writes every ragebot shot and its result to a file. `shot_logger.lua`
- **Server hitboxes** [own]: draws the server's hitboxes. Only works offline or on your own local server. `server_hitboxes.lua`
- **Shared ESP test** [own]: a test sender for the shared ESP function. `shared_esp_test.lua`
- **Debug script** [own]: runs Lua from outside the game and logs the console to a file. `madrilla_debug.lua`

### Launcher

- **Launcher window** [own]: a small skeet-style window with a Launch button, status, progress and build date. `steam/launcher.cpp`
- **Changelogs tab** [own]: shows this changelog and its date. `steam/launcher.cpp`
- **One-click launch** [own]: starts CS:GO with `-insecure` and injects by itself. `steam/steam.cpp`
- **Stays open** [own]: injects again on every game launch, always with the newest `skeet.dll`. `steam/steam.cpp`

### Tools

- **Debug server** [own]: lets tools on the same PC read and write game memory and run Lua. `debug_server.cpp`
- **Freeze and crash log** [own]: logs what every thread was doing when the game froze, crashed or was closed. `hang_watch.cpp`
- **Crash details box** [skeet-debug]: the crash message also shows where the crash happened. `crash_report.cpp`
- **Glove and pack tools** [own]: scripts that convert CS2 gloves, build glove masks and prepare model packs. `tools/`
- **Lua and menu tests** [skeet-debug]: test scripts for the added Lua and menu functions. `tools/`

## Changed from base skeet

- **DPI scale** [skeet-debug]: now only scales the menu. The ESP has its own "ESP DPI scale", which starts at 100%. `esp_dpi.cpp`
- **`renderer.blur`** [skeet-debug]: works everywhere, including the main menu, and draws over the game's own menus and console. `renderer_blur.cpp`
- **Loading a config** [skeet-debug]: the Load button also loads that config's scripts and unloads the others. Older configs leave your scripts alone. `config_scripts.cpp`
- **`ui.set_visible`** [skeet-debug]: also accepts tab and container names. `ui_tabs.cpp`
- **SKINS tab** [own]: the left column is shorter to make room for the weapon preview. `ui_tabs.cpp`
- **SKINS tab choices** [own]: also appear as items in the CS:GO inventory. `inventory.cpp`
- **Server item messages** [own]: "player found an item" chat lines no longer show, because they can be used to crash you. `security_patches.cpp`
- **Server redirects** [own]: a server can no longer send you to another address. It shows as a normal rejection. `security_patches.cpp`
- **`plugin_load`** [own]: no longer works. `security_patches.cpp`

## Fixes

### Bugs in skeet itself

- **Blur crash** [skeet-debug]: `renderer.blur` used outside a match piled up until the game crashed. `renderer_blur.cpp`
- **Dead menu items** [skeet-debug]: items after the 1024th in one container could not be clicked or were not drawn. `ui_children.cpp`
- **Stale script list** [skeet-debug]: added, deleted or renamed scripts now show up without switching tabs. `config_scripts.cpp`
- **Missing `jit` parts** [skeet-debug]: version info and `jit.opt` are back. `jit_lib.cpp`
- **Missing `debug` library** [skeet-debug]: the standard Lua `debug` functions work again. `lua_loadstring_guard.cpp`
- **Slow scripts** [own]: one script calling `jit.off` on a function no longer slows down every other script. `jit_lib.cpp`
- **Grenades thrown at your feet** [own]: anti-aim no longer changes the angle after release, which could happen with Faster grenade toss and auto release. `rage_hooks.cpp`
- **Ping spike accuracy** [own]: skeet's version is wrong when the server sends fewer packets than ticks. Fake latency measures real time instead. `rage_hooks.cpp`, `fake_latency.lua`
- **Tab icons outside the menu** [own]: icons that don't fit a short menu are hidden instead of drawn below it. `ui_tabs.cpp`

### Bugs in the skeet-debug base

- **Corrupt settings crash** [own]: a damaged saved settings value could overwrite menu memory at startup. `saver.cpp`
- **Bad settings never removed** [own]: an invalid saved settings value was deleted from the wrong place. `saver.cpp`
- **Configs overwriting each other** [own]: names that differ only in upper and lower case (like "HvH" and "hvh") now get separate files. `config_files.cpp`
- **Wrong cheat shown** [own]: the cheat revealer now forgets old data when you change server or a new player takes a slot. `cheat_revealer.cpp`
- **Failed startup kept going** [own]: loading now stops cleanly when a step fails. `dllmain.cpp`, `skeet.cpp`
- **Startup CPU use** [own]: waiting for the game no longer keeps a CPU core busy. `dllmain.cpp`
- **Unsafe startup stack** [own]: setup now runs on the thread's own stack, because the old way could make Windows close the game. `skeet.cpp`
- **Garbled loader message** [own]: the result text could be cut off or unreadable. `steam/steam.cpp`
- **Wrong game injected** [own]: only the Steam CS:GO install is used now. Other CS:GO versions crashed. `steam/steam.cpp`

### Security and crash fixes for the game

- **Malicious models** [port: patch shared on the hackvshack forum]: a server's broken model file can no longer write outside its memory. `security_patches.cpp`
- **Plugin loading** [port: patch shared on the hackvshack forum]: blocked, because attacks use it to run code. `security_patches.cpp`
- **Forced redirects** [own version of a patch shared on the hackvshack forum]: blocked. The shared patch would have crashed this game version. `security_patches.cpp`
- **Voice codec** [port: community CELT patch]: a server can no longer send a bad voice quality value to run code. `security_patches.cpp`
- **Item message crash** [own, for a bug reported on the hackvshack forum]: the message that crashed the game is ignored. `security_patches.cpp`
- **Server commands** [own]: servers can't run risky commands such as `exec`, `bind`, `connect`, `quit` or `writecfg` on your game. `security_patches.cpp`
- **Join freeze** [own]: stops the freeze when joining a server that has been running for about three days or more. Not tested on a real one yet. `rage_hooks.cpp`

### Bugs in madrillasense's own features, fixed later

Ragebot:

- **5 FPS drop**: the C++ ragebot tested too many points per enemy. `rage_aimbot.cpp`
- **Slow ticks after a shot**: it ran the full hitchance check while the gun could not fire yet. `rage_aimbot.cpp`
- **Wrong headshot damage**: damage now uses the body part that was aimed at. `rage_aimbot.cpp`
- **0% hitchance on a visible head**: the damage check stopped just short of the player. `rage_aimbot.cpp`
- **Same wrong resolver guess repeated**: misses now move the resolver on to the next guess. `rage_aimbot.cpp`
- **Safe body shots skipped**: unsafe head points could crowd them out. `rage_aimbot.cpp`
- **Scoping with the wrong guns**: auto scope now only affects snipers, the AUG and the SG 553. `rage_aimbot.cpp`
- **Grenade throws stopped**: the aimbot visualisation could quick-stop you with a grenade out. `rage_hooks.cpp`
- **Wasted double tap charge**: a failed discharge stop could throw away the whole charge on the next tick. `rage_aimbot.cpp`
- **Shot tick limit applied too widely**: it also shortened hide shots and Defensive. `rage_aimbot.cpp`
- **Double tap mode stuck or not restored**: the script could stay on Offensive after a reconnect. `dt_mode_switch.lua`
- **Body aim setting on the wrong player**: it could carry over when someone left and another player took the slot. `head_hidden_baim.lua`

Visuals, skins and menu:

- **Red square on wounded players**: no longer shows with the full bloom glow. `esp_styles.cpp`
- **Chams in the preview**: the Scanline material crashed the player preview. `chams_extra.cpp`
- **Preview errors spreading**: a crash inside the player preview no longer leaves the game's drawing in a bad state. `player_preview.cpp`
- **Old picture in the preview**: leaving the tab and coming back could briefly show menu pixels. `player_preview.cpp`
- **Mixed-up previews**: the weapon preview could show the player model. `player_preview.cpp`, `menu_anim.cpp`
- **Config load crash**: the inventory changer no longer reads settings while skeet is still loading them. `inventory.cpp`
- **Script hook crash**: scripts that hook the game's frame function no longer close the game through the inventory changer. `inventory.cpp`
- **Glove rebuild crash**: gloves are now rebuilt outside the script call. `glove_tint.cpp`
- **Long stall with CS2 gloves**: finished patterns are saved and reused. `glove_tint.cpp`

Everything else:

- **Menu and ESP missing**: one security fix was installed too early and stopped skeet from starting up. `security_patches.cpp`
- **False "not found" in the log**: a protection the game already has is now logged as handled. `security_patches.cpp`
- **Grenades with massive fake**: they could fly sideways or land at your feet. `rage_hooks.cpp`
- **Scripts opening any program**: `open_path` and `list_files` are now limited to the CS:GO folder. `esp_styles.cpp`
- **Debug server getting stuck**: a silent connection no longer blocks it, and late answers no longer go to the wrong request. `debug_server.cpp`
- **Freeze log freezing the game**: it no longer writes a full memory dump during a freeze. `hang_watch.cpp`
- **Shot logger**: double tap impacts go to the right shot, and it no longer rewrites the whole file on every shot. `shot_logger.lua`

## Known issues

### Not working properly

- **Fake duck**: you stand up when you shoot.
- **Discharge quick stop**: in the logged session about 9% of attempts did not shift, so you got a normal stop. The cause is still unknown. `rage_aimbot.cpp`
- **Debug server**: it is on by default and has no password, so any program on the PC can use it. Turn it off in builds you share. `debug_server.cpp`
- **Config files**: if a config differs between the folder and skeet's own save at startup, the folder's copy wins, even if it is older. This is on purpose. `config_files.cpp`
- **Glove image picker**: unloading the cheat while its window is open crashes the game when you close it. `glove_tint.cpp`

### Not tested in game, or only partly

- **Anti skeet and Anti Neverlose**: not tested against real users of those cheats.
- **Head hidden: body aim**: not tested against a real target.
- **Join freeze fix**: not tested on a real long-running server.
- **Double tap charge reading**: `exploit_state` is not fully checked in game.
- **Glove back plate colours**: still being tested.
- **Sleeves after changing agent**: still needs a check.
- **Community build ESP options**: when they were ported, only the Gold and Rainbow glow chams were noted as checked in game.

### Left out of ports

- **Community build**: 3D boxes, weapon icon size and line of sight length.
- **Persistence**: the On peek state, the defensive extras and extended yaw.
