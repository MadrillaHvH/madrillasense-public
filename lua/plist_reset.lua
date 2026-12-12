-- One-shot player list cleanup after a resolver script: Force body yaw off, Correction active (skeet's resolver) on,
-- for every player slot. Load it once, then unload it. jazzyaw's resolver toggle leaves Force body yaw on when unticked,
-- and its shutdown turns Correction active OFF for everyone.
for i = 1, 64 do
    pcall(plist.set, i, "Force body yaw", false)
    pcall(plist.set, i, "Force body yaw value", 0)
    pcall(plist.set, i, "Correction active", true)
end
print("plist reset: Force body yaw off, Correction active on (players 1-64)")
