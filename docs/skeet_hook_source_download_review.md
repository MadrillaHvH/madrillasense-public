# Review: `Downloads\SkeetSource_[unknowncheats.me]_\Skeet-hook-source-main` (2026-11-25)

Read-only review. Nothing was built or run, and nothing was ported.

## What it is

The same code as `makavtoJJ1/Skeet-hook-source` at commit **`1bab821`** (2026-11-14, "Add portable source DLL loader"),
moved into a Visual Studio project (`SkeetHook/source/core/...` instead of `src/...`). I compared all 2014 source files
by name against `git archive 1bab821`, ignoring `#include` lines and blank lines: **0 files differ**.

- It is **older** than the clone in `%TEMP%\skeetsrc_clone` (HEAD `972cbaf`, 2026-11-20).
- `docs/skeet_resolver_flaws.md` was written from this exact commit: its line numbers (for example
  `update_history_resolver` at `history_resolver_update.cpp:582`) match `1bab821`, and they don't match HEAD (`:879`).
- **Nothing in the download is newer than what we already had.**

Most of the tree is a reconstruction of skeet's native code, and we already run the real thing (`skeet.bin`). The only
part the author added is the **"Extrapolation rework"** checkbox (config hash `0xD2E84B61`, `rage_other_menu.cpp:64`).
It turns on about 75 changed code paths, all in resolver, lag compensation and extrapolation code. Anti-aim, DT / hide
shots / defensive, prediction and autowall have no author changes in this snapshot.

Paths below are relative to `Skeet-hook-source-main\SkeetHook\`.

## Ported (2026-11-25, not tested in game yet)

- **#1:** `skeet/rage_hooks.cpp`, `InstallResolverFixes`. Two detours in `shot_miss_analyze`
  (0x43386BC0, 0x43386C76). Addresses are in `docs/skeet_resolver_fixes_re.md`.
- **#2:** `skeet/rage_aimbot.cpp`, `ExtrapolationPredictable`, light version. A target whose extrapolation fails the
  check is skipped that tick. Only our own ragebot (`own_rage`) uses it.
- **#3:** `skeet/rage_aimbot.cpp`, `MatricesUsable`. Only our own ragebot uses it.
- **#4:** `skeet/rage_hooks.cpp`. A 6-byte jnz retarget at 0x43348EE7.
- **#5 and #6:** not ported, as recommended below.

## Ranked findings (author additions vs madrillasense)

### 1. Only count a miss against the resolver when the hitbox intersection was verified
- **Download:** `source/core/features/rage/shot_feedback.cpp:407-411`, plus finite-ray guards at `:351-361`.
  - The reworked path returns before setting `correction_active` and advancing the bucket attempt, unless the ray test
    actually hit the recorded hitboxes, the record had valid matrices (`flags & 4`), and the shot has none of
    `flags & 0x1E`.
- **Native skeet:**
  - A shot with no impact data after 0.5 s, or with ray tests disabled, falls through with reason 0. It then counts as
    a resolver miss and advances brute force (`docs/skeet_resolver_flaws.md:298`).
  - The miss write is around `0x43386CB0` (`docs/skeet_resolver_re.md:89`).
- **madrillasense today:** uses skeet's miss analysis as is. Our own aimbot creates skeet shot entries
  (`skeet/rage_aimbot.cpp:922`), and nothing filters the misses.
- **Port?** Yes, this is the best candidate.
  - **Effort:** small to medium. It needs one inline hook or patch in `shot_miss_analyze`, which is inside the CRC
    range, so it must install before `extra()`.
  - **Gain:** fewer brute-force steps wasted on lost or late impacts. That keeps the resolver on the right side after
    a hit or a correct guess.

### 2. Refuse extrapolation when the motion can't be predicted
- **Download:**
  - `source/core/features/movement/extrapolation_model.cpp:104-113` (`accepts`) and `:115-300` (`fit_motion` and
    `fit_extrapolation_motion`).
  - `source/core/features/movement/extrapolation.cpp:65-77, 92-96, 121-122`.
- **What it does:**
  - It fits a wish-heading, wish-speed and turn-rate model to the last 3 record pairs by re-running movement physics.
  - It checks the fit on a holdout: refit on the older records and predict the newest one.
  - It refuses to extrapolate (returns -1, so the record is not used) when the error is more than 4 u in position or
    40 u/s in velocity, the window is more than 0.2 s or 16 ticks, or the estimated uncertainty is more than 8 u.
- **Native skeet:** rebuilds one command from the last velocity and simulates it with no confidence check.
- **madrillasense today:** `skeet/rage_aimbot.cpp:380-388` (`Extrapolate`) calls native `0x43387BCE` whenever
  lagcomp asks for it.
- **Port?** A light version is worth it.
  - **Light version (easy):** it lives in our own code, so the CRC range doesn't matter. Before trusting an
    extrapolated record:
    - require the last 2–3 records to have consistent velocity and heading, no ground-flag or duck change, and
      gaps of 16 ticks or fewer;
    - cap the extrapolation at about 0.2 s;
    - otherwise skip the shot or fall back to the newest record.
  - **Full port (hard):** the fitted command model would replace native `0x43387BCE`'s command reconstruction.

### 3. Hitbox-matrix completeness check
- **Download:** `source/core/systems/lagcomp/history_runtime.cpp:158-163`. A record is only marked "matrices valid"
  (`flags |= 4`) if every hitbox matrix is finite (`complete_hitbox_matrices`).
- **madrillasense today:** `skeet/rage_aimbot.cpp:360` trusts `record_flag::matrices`.
- **Port?** Yes, it's trivial: a finite check on the matrices in `ValidRecords` / `NewestRecord`.
  - **Gain:** guards against NaN aim points and garbage scans. It isn't a known crash for us.

### 4. Freestanding probe: give up when both side samples are inside solid
- **Download:** `source/core/features/resolver_runtime/environment_probe.cpp:103-105`. The rework returns "not
  selected" when both samples are blocked.
- **Native skeet:**
  - Native `0x43348FFC` reuses the local-eye vector as the direction, which is a meaningless side
    (`docs/skeet_resolver_flaws.md:126`).
  - The ±48 u side points are sampled around the local player.
- **madrillasense today:** native, unpatched.
- **Port?** Maybe. It's a small patch inside the CRC range.
  - **Gain:** low to medium. It only fires when the local player is wedged between walls.

### 5. Layer (playback-rate) match rework
- **Download:** `source/core/systems/lagcomp/history_animation_publish.cpp:160-260` plus
  `resolver_runtime::fit_movement_pose`.
- **What it does:**
  - It searches the whole feet-yaw range (`state+0x334`..`+0x338`) instead of the 3 seeds −max / 0 / +max.
  - It cancels playback in the expected-speed formula, so a paused sequence no longer gives 0/0.
  - It adds finite guards.
- **Native skeet:** `0x43414F3C..0x43415F6F` (F10 in `docs/skeet_resolver_flaws.md:240`).
- **Port?** Not now. It would mean rewriting a large native function inside the CRC range that shares state with
  everything around it.
  - **Gain:** unproven. Upstream later moved this behind a separate "experimental animation" switch.

### 6. Choked-tick animation re-sim rework
- **Download:** `source/core/systems/lagcomp/history_resolver_update.cpp:366-560`.
  - It steps exactly `span.count` ticks.
  - It interpolates origin through the choke.
  - It drops jump / land events that fall outside the span.
- **Port?** No. Upstream threw this version away in `400504a` and replaced it with a Hermite / ballistic
  `rebuild_history_animation`, so the download's version isn't the one to copy.

### Not useful
- **Anti-aim, DT / hide shots / defensive, prediction, autowall:** these are reconstructions of native code we already
  run unmodified, with no author changes.
- **Upstream's later "bullet filter" fix (`972cbaf`):** fixes a bug in their own port. We call skeet's native filter
  vtable `0x43470404` directly (`skeet/rage_aimbot.cpp:43`).

## Newer than the download (upstream `1bab821..972cbaf`, skimmed only)

These aren't in the download. Upstream added them on 2026-11-18..20, and we haven't reviewed them in depth:

- **"Jitter fix"** (`0x8C2E9D71`, `src/resolver_runtime/jitter.cpp`).
  - It compares the re-simulated animstate foot yaw against the 3 resolver variants (eye, eye − max, eye + max) and
    picks the closest.
  - It abstains when the top two are within `max(2°, 10% of max)` of each other.
  - It also re-tags older ring records (`correct_jitter_history`).
  - This is the most interesting new resolver idea.
- **"Experimental RAGE":** `rebuild_history_animation` (Hermite interpolation of choked ticks, a ballistic fit for
  jumps) and `extrapolated_pose`. Its damage, hitchance, records and resolver options are declared but not active.
- **Rage changes:** `damage_model.cpp`, `targeting_commit.cpp` (+206 lines), `scanning_refinement.cpp`, `spread.cpp`.
