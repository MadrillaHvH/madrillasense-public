# Agent sleeve override

Verified in IDA against skeet.bin and against the running final-2023 client.dll.

- skeet agent changer calls through `0x4346D64C` at `0x433467CA`.
- The pointer resolves to client.dll+0x4364D0, the agent arm-configuration lookup.
- The returned row contains five pointers: agent name, skin, glove model, sleeve model, alternate sleeve model.
- skeet preloads +8 and +0xC through `0x43331B0C` before assigning the agent model index.
- The game lookup searches 77 rows at client.dll+0xDB76A0, stride 20 (loop size 0x604).
- Most rows use sleeve +0xC; tm_anarchist uses alternate sleeve +0x10. zombie_ghost is the last row.

`glove_tint.cpp::ApplySleeveOverrideLocked` replaces only the sleeve pointers in this shared table while a mounted pack supplies the canonical anarchist sleeve. In a MIGI launch it also detects the installed Golex addon. This covers the agent changer and the subsequent game rebuild, including agents with no stock sleeve. Original pointers are retained and restored when no sleeve replacement is active. Agent names, skins and glove paths are untouched.

The client lookup prologue, readable table and known agent prefixes are checked before writing. No model-cache flush or material reload is used. Changing pack textures/geometry still requires a new map or restart because cached models retain their existing resources.

Validation: all 77 live agent names and the client lookup signature matched; Release x86 skeet.dll builds. The running loader prevents relinking steam.exe (LNK1104); it loads the separate updated Release/skeet.dll on subsequent launches. Agent-switch rendering still needs an in-game check after deployment.
