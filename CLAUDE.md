# madrillasense

## After every change: build and deploy

Whenever you change the project (C++ in `skeet/` or `steam/`), build it yourself right away, without asking:

1. Build `skeet.sln` Release|Win32 with MSBuild
   (`C:\Program Files\Microsoft Visual Studio\18\Insiders\MSBuild\Current\Bin\amd64\MSBuild.exe`).
   The skeet project also rebuilds `steam.exe` (it embeds `skeet.dll`). Output: `Release\skeet.dll`, `Release\steam.exe`.
   Don't pass `/m`: the solution builds steam.exe twice and the parallel builds collide on its PDB (C1041).
   `steam.exe` stays open and injects every CS:GO launch, copying `Release\skeet.dll` (next to it) to %TEMP% each time.
   While it runs, linking steam.exe fails with LNK1104 (exe locked): expected and harmless when only skeet changed.
2. Copy `Release\skeet.dll` over `%TEMP%\skeet.dll` (where `steam.exe` unpacks and CS:GO loads it from).
   While CS:GO has it loaded the file is locked: keep retrying in the background until the copy succeeds
   (the user unloads it / closes the game). Never kill csgo.exe to free it.
3. Lua scripts in `lua\` that changed: copy them into the CS:GO folder
   (`C:\Program Files (x86)\Steam\steamapps\common\Counter-Strike Global Offensive\`), where skeet loads scripts from.

Report build errors with the compiler output. Do not tell the user to rebuild themselves.

## Coding style

`docs/coding_style.md` is the default style for all C++ written or changed here. Read it before writing C++.
Run `.clang-format` on files you change (VS ships clang-format in `VC\Tools\Llvm\x64\bin`). Facts that used to be comments are in
`docs/code_notes.md`; put new reverse-engineering notes in `docs/`, not in the code. `_()` comes from `skCrypter.h`, and
`TextFormat::Format` replaces `std::format` (its format string must be a compile-time literal).
Third-party and generated files keep their own style: `skeet/Binary/`, `skeet/Json/`, `skeet/MinHook/`, `skeet/SkeetSDK/`,
`skeet/VM/`, `skCrypter.h`, `ntstructs.h`, `resource.h`.
