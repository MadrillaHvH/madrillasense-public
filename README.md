# madrillasense

> **Heads up:** I made this project just for myself, so it's going to be unpolished. If you have a good idea, fork it and open a pull request, and I'll add it to main.

My launcher, Lua scripts and C++ features for CS:GO (the final 2023 build).

**This is source code only and doesn't run by itself.** There is no cheat in this repo and no download for one. Don't open issues asking for it.

## What's here

| Folder | What |
|---|---|
| `launcher/` | A small window that starts CS:GO with `-insecure` and injects the `skeet.dll` you put next to it. |
| `lua/` | Scripts for the gamesense Lua API. Many also use `skeetsdk` functions that aren't in this repo, and print a message or do nothing without them. |
| `features/` | C++ features to read and reuse. They depend on files that aren't here, so they don't build on their own. |
| `tools/` | Python scripts for making glove textures. |

### Features

| Feature | Files |
|---|---|
| Right-click hotkey binds and feature search | `feature_binds` |
| Glove recolouring, overlays and CS2 patterns | `glove_tint`, `cs2_glove_bake` |
| Grenade landing camera | `grenade_camera` |
| Custom weapon models in the skin list | `skin_models` |

## Building the launcher

Open an **x86 Native Tools Command Prompt for Visual Studio** and run:

```
launcher\build.bat
```

## Pull requests

Ideas and fixes are welcome. Only send code you wrote or are allowed to share, and no cheat binaries.
