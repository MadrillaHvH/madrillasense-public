# Server-side anti-aim: extended desync and hitbox mismatch (server.dll RE)

Status: in progress. Static RE of legacy CS:GO server.dll 1.38.8.1 (Oct 2023), headless IDA 9.4, image base 0x10000000.
Builds on riptide_desync_beyond_max_re.md (standing LBY approach after clamp, ClampBonesInBBox 0x104A19F0, restore 0x1033B120).
Marks: confirmed = read in disasm/decompile; likely = read but partly inferred; (?) = not verified.

