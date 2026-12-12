# 64 or 256 spread seeds in the hitchance check

Script: `tools/hitchance_seeds_sim.py` (numpy, fixed random seed, about 20 s). Its full output is the appendix.
"Points" are percentage points of hitchance. The setting is the menu's minimum hit chance, T.

## Verdict

1. **256 seeds give the exact hit probability, 64 give an estimate.** Proven in section 2 (given the pose, the predicted
   inaccuracy and the trace are right).
2. **"You miss more with 64 because of the 192 other seeds" is not true for this code.** Skeet's 64 read about 3 to 6
   points too *low* at 40 to 80%. At the same setting they fire *less*, and the shots they do fire hit slightly more
   often (setting 60%: 93.5% against 92.4%). What they cost is good shots held back and later shots, not extra misses.
3. **"A subset changes the noise of the calculation, not the accuracy" is not true either.** Skeet's subset is fixed, so
   its error is not noise: the same situation gives the same wrong number every tick, and the errors lean one way. With
   really random subsets the estimate is unbiased, but the gate still gets worse: it fires below the setting, and
   re-checking every tick makes that much more frequent.
4. **The practical effect on hit rate is tiny.** If both modes fire the same number of shots, 256 hits 0.02 to 0.03
   points more often than skeet's 64, and about 0.1 more than random 64. At the same setting 256 lands about 2 to 3.5% more
   hits in total, because it fires shots that 64 refuses.

## 1. Facts from the code

| question | answer | evidence |
|---|---|---|
| How does the server pick the seed? | `seed = server_random_seed & 255`, then `RandomSeed(seed + 1)` | server.dll FX_FireBullets 0x104c4650 |
| What is `server_random_seed`? | First 4 bytes of SHA1 over {server `Plat_FloatTime()`, server `RandomInt`, 0}, new for every command, no client data | server.dll ProcessUsercmds 0x1032ae50; cvar `sv_usercmd_custom_random_seed`, default 1 |
| Exactly 256 bullets? | Yes: 256 seeds, all with different offsets | the script asserts it |
| Draw order | r0, theta0, theta1, r1 with the default `weapon_accuracy_shotgun_spread_patterns 1` | server.dll, same as `SeedDraws` in `rage_aimbot.cpp` |
| Skeet's 64 seeds | Entries 0, 2, ..., 126 of a fixed list of 128 seeds (`0x4346FC50`). All are game seeds: a **fixed subset without replacement**, not its own random table | bytes compared with `skeet/Binary/skeet.bin` at 0x15FC50 |
| The 256 path | `ExactHitchance`: 4 calls of 64 through skeet's own test, stops when the answer is certain or clear after the first 64 (section 5) | `rage_aimbot.cpp` |

Full server notes: `server_spread_seed_re.md` in the session group's shared notes folder.

So we cannot predict the seed of the real shot, and each of the 256 is equally likely (treating SHA1 output as uniform).

**Exception:** with `sv_usercmd_custom_random_seed 0` the server uses `MD5_PseudoRandom(command_number)`, which the client
knows. The shot is then a certain hit or a certain miss, and neither 64 nor 256 seeds is the right test. Nothing in the
code checks for this cvar, and it is not replicated, so the client can't read it.

## 2. Proof

Fix the situation: eye, aim point, target pose, inaccuracy, spread, walls. Seed `s` gives one fixed bullet. Let
`h(s) = 1` if it hits for enough damage, else 0. Let `K` be the number of the 256 seeds that hit.

**256 seeds are exact.** The server's seed S is uniform and independent of everything we choose, so

    P(hit) = sum over s of P(S = s) h(s) = (1/256) sum h(s) = K / 256 = p.

`ExactHitchance` computes this sum. There is no sampling, so there is no sampling error. QED.

**64 seeds are an estimate.** Let A be the subset and `q = (1/64) * (sum of h(s) for s in A)`. In general `q != p`. The
only guarantee is that the hits in A lie between `max(0, K - 192)` and `min(64, K)`. For example, with p = 25% the subset
could read anything from 0 to 100%.

**Variance, if A were a random 64 of the 256.** The hit count in A is hypergeometric. With `h` values having variance
`p(1-p)` and, for s != t, `Cov(1[s in A], 1[t in A]) = -(64 * 192) / (256^2 * 255)`:

    E[q] = p
    Var(q) = p(1-p)/64 * (256-64)/(256-1) = p(1-p)/64 * 0.753

The last factor is the finite population correction. It applies because the subset is drawn without replacement. At n = 256 it
is 0, which is the exactness result again. Standard errors:

| p | 32 seeds | 64 | 128 | 256 |
|---|---|---|---|---|
| 50% | 8.3 points | 5.4 | 3.1 | 0 |
| 70% | 7.6 | 5.0 | 2.9 | 0 |
| 90% | 5.0 | 3.3 | 1.9 | 0 |
| 100% | 0 | 0 | 0 | 0 |

(An independent table with replacement would lack the factor: 6.3 points for 64 at 50%. Skeet does not do that.)

**But skeet's A is fixed.** For a given situation `q - p` is one number, with no randomness in it. The formula only
predicts its typical *size* if the subset is as good as a random one. Measured over 200,000 situations:

| exact p | mean error of skeet's 64 | RMS error | formula |
|---|---|---|---|
| 40-50% | **-5.9** | 6.2 | 5.4 |
| 50-60% | **-5.9** | 6.5 | 5.4 |
| 60-70% | **-4.5** | 5.2 | 5.2 |
| 70-80% | **-3.2** | 3.8 | 4.7 |
| 80-90% | **-2.2** | 3.0 | 3.8 |
| 90-100% | -0.7 | 1.5 | 2.2 |

The size matches the formula. The sign does not average out, because the 64 hold too few bullets near the centre:
44% of them land in the inner half of the inaccuracy circle, against 51% of all 256 (within the inner tenth: 6% against
14%). That is 1.4 standard deviations from a random pick, so it may just be luck of the list, not a design. The worst
single error seen was 16.4 points.

**No gate beats ranking by the true p.** Suppose a gate fires N of the situations it meets. Its expected hits are the sum
of p over those N. Swapping any fired situation for an unfired one with higher p raises the sum, so the maximum is reached by
firing the N with the highest p, which is the 256-seed gate. A 64-seed gate with the same number of shots can tie but never
win. This settles the direction of the "accuracy" argument. The size is in section 3.

## 3. What it does to decisions

**Near the setting, with a random 64** (exact hypergeometric numbers):

| setting | true p 10 below | 5 below | 2 below | 2 above | 5 above | 10 above |
|---|---|---|---|---|---|---|
| 50% | fires 4% | fires 21% | fires 41% | holds 31% | holds 14% | holds 2% |
| 60% | fires 3% | fires 17% | fires 33% | holds 35% | holds 18% | holds 3% |
| 70% | fires 4% | fires 18% | fires 38% | holds 31% | holds 12% | holds 1% |
| 80% | fires 1% | fires 12% | fires 30% | holds 35% | holds 11% | holds 0% |
| 90% | fires 1% | fires 11% | fires 30% | holds 21% | holds 2% | 0% |

**Same 200,000 situations through each gate** (a mix I made up: SSG 08, AWP, Deagle; head and body; 200 to 2500 units;
gun stopped up to 12x its stopped inaccuracy). Each shot was then simulated with one uniform seed:

| setting | gate | hit rate of its shots (simulated) | shots below the setting | good shots held | hits per 1000 situations | hit rate at 256's shot count: 256 / this gate |
|---|---|---|---|---|---|---|
| 60% | 256 | 92.48% | 0 | 0 | 639 | |
| 60% | skeet's 64 | **93.56%** | 0.01% | 3.5% | 624 | 92.43 / 92.40 |
| 60% | fresh random 64 | 92.42% | 1.5% | 1.6% | 638 | 92.43 / 92.32 |
| 80% | 256 | 96.73% | 0 | 0 | 560 | |
| 80% | skeet's 64 | **97.35%** | 0.06% | 4.1% | 541 | 96.71 / 96.69 |
| 80% | fresh random 64 | 96.72% | 1.7% | 2.3% | 557 | 96.71 / 96.60 |

Why the effect is small: a wrong decision happens only when p is close to the setting, so a wrongly fired shot is only
slightly worse than an allowed one (skeet's 64 at a setting of 60%: 59% true chance). The held shots are also the worst of the good ones (63% at a setting of 60%).

Where the check has something to decide (exact p between 40 and 95%), skeet's 64 hold 8 to 25% of the allowed shots,
depending on the setting.

**Re-checking every tick.** This is the winner's curse: the tick that passes is the tick with the luckiest error.
Attempts where the true p stays up to 10 points below the setting on all 16 ticks:

| setting | skeet's 64 fire within 16 ticks | fresh random 64: 1 / 4 / 16 ticks | true p of those random shots | reported |
|---|---|---|---|---|
| 50% | 0% | 8 / 35 / 72% | 44.0% | 52.3% |
| 60% | 0% | 10 / 30 / 64% | 53.7% | 62.8% |
| 70% | 0% | 14 / 41 / 74% | 64.1% | 72.5% |
| 80% | 1% | 5 / 20 / 52% | 74.5% | 82.7% |

With real noise this would be the strongest argument for 256. Skeet's fixed, low-reading 64 avoid it: the errors repeat
from tick to tick and lean towards not firing. Their price is delay. While an SSG slows down over 32 ticks, skeet's 64 allow the
shot 0.2 to 1.3 ticks later on average, and at 80 to 90% settings 2 to 3% of the attempts never pass.

**Best of several points.** Picking the best of 16 by a random 64 reports 74.4% where the truth is 67.0%. Skeet's 64
report 66.3% for a true 68.0%. Picking by 256 gets 68.8%, so at most about 1 to 2 points are lost. Our ragebot does not choose
points with the final check: `Pick` ranks them with `ScanEstimate`, which uses **32 seeds in both modes**, and only the winner
gets the 64 or 256 check.

## 4. When it matters

| situation | advantage of 256 |
|---|---|
| Stopped SSG / AWP, head to about 1000 units, body to 2000 | **none**: every seed hits, both read 100% |
| Stopped Deagle, head at 1000 | none (98.4% for both) |
| Stopped Deagle, head at 2000 | 59.0% exact, 64 read 53.1% |
| Gun still slowing down (4x stopped), SSG head at 1000 | 46.5% exact, 64 read 42.2% |
| Same, Deagle head at 500 | 62.9% exact, 64 read 54.7% |
| True p more than about 16 points from the setting | none, same decision |
| Quick stop's "hittable once stopped" check | larger: 64 mode uses 32 seeds there, with a typical error of 9 to 12 points at 40 to 70%, mostly low (example: 55.8% for a true 64.5%) |

In the mix above, skeet's 64 and the 256 disagree on 1.6 to 2.9% of situations where any seed can hit.

**What 256 cannot fix.** The proof is conditional on the situation being right. A wrong resolver angle, a wrong lag record,
a wrong predicted inaccuracy or a wrong hitbox shape changes h(s) itself, and 256 seeds then compute the exact answer to
the wrong question. A resolver that is right 70% of the time turns "90%" into about 63% (if a wrong angle always misses),
a 27-point error next to the 2 to 6 points discussed here.

**It can't be seen in a hit log.** Even with no resolver misses, telling 92.4% from 93.5% takes about 9,000 shots per mode.
Logs from before the 2026-12-01 offset fix prove nothing either way.

## 5. Cost, and cheaper rules

Earlier measurement in game (not repeated here): about 1.1 ms on average and up to 5.9 ms per 256-seed check.
`lua/hitchance_seeds.lua` quotes an older 196 us against 78 us for 64.

**A limit for any exact rule:** to allow a shot it must see at least `ceil(256 T)` hits, and to refuse one at least
`256 - ceil(256 T) + 1` misses. Otherwise the untested seeds could still change the answer. So an exact "yes" at 70% costs at
least 180 rays, whatever the order.

Rays per check in the simulated mix (situations where at least one seed hits):

| rule | setting 50% | 70% | 90% | wrong decisions |
|---|---|---|---|---|
| skeet's 64 | 64 | 64 | 64 | 1.6 to 2.9% |
| skeet's whole list of 128 | 128 | 128 | 128 | 1.4 to 1.9% |
| 256, exit checked every 64 (the code before 2026-12-02) | 182 | 194 | 180 | 0 |
| 256, exit checked every 32 | 169 | 185 | 175 | 0 |
| 256, exit checked every ray | 159 | 171 | 156 | 0 |
| skeet's 64 first, the other 192 only within 2 standard errors of the setting (7 to 11 points) | 84 | 85 | 88 | at most 0.03% |
| same, within 3 standard errors (10 to 16 points) | 98 | 96 | 100 | 0.00% |

- That early exit is exact and saves about 25 to 30%. Checking more often adds little.
- 128 is a poor middle: twice the rays of 64 for little improvement.
- **The good middle is two stages:** run skeet's 64, and run the other 192 only when the result is within about 16 points
  of the setting. That roughly halves the rays. It is not proven exact (the theoretical worst case is much larger),
  but it matched the 256 decision to within 0.00% here.
  **Implemented 2026-12-02** in `ExactHitchance`: margin 3 standard errors, scaled with the setting. Checked at every
  setting from 1 to 100%: no wrong decision in 200,000 situations, about 75 to 100 rays up to 90%, 155 at 95%. A close
  call still costs up to 256. The time in game is not measured yet.

## 6. Limits of the simulation

- Real: the random generator (compared with the game's `vstdlib.dll` on all 256 seeds, largest difference 5e-7), the seed
  list, the spread formula, weapon values from `items_game.txt`, capsules from `tm_phoenix.mdl`.
- Simplified: bind pose, hitboxes projected flat, no walls, no minimum damage, no arms, no recoil. Both gates saw the same rays, so
  the comparison holds, but the absolute hit rates are not predictions for a match.
- The mix of situations is invented. Percentages over the whole mix move with it. The proof, the hypergeometric table and
  the per-situation numbers don't depend on it.

## Appendix: full script output


### 1. One situation each: gun stopped or slowing, centre aim, target facing us

| gun | inaccuracy | target | distance | exact (256) | 64 seeds | error (points) | formula SE | RMS error over all yaws |
|---|---|---|---|---|---|---|---|---|
| SSG 08 scoped | stopped | head | 500 | 100 | 100.0 | +0.0 | 0 | 0.0 |
| SSG 08 scoped | stopped | head | 1000 | 100 | 100.0 | +0.0 | 0 | 0.0 |
| SSG 08 scoped | stopped | head | 2000 | 85.5 | 85.9 | +0.4 | 3.8 | 1.8 |
| SSG 08 scoped | stopped | body | 500 | 100 | 100.0 | +0.0 | 0 | 0.0 |
| SSG 08 scoped | stopped | body | 1000 | 100 | 100.0 | +0.0 | 0 | 0.0 |
| SSG 08 scoped | stopped | body | 2000 | 100 | 100.0 | +0.0 | 0 | 0.0 |
| SSG 08 scoped | 4x stopped | head | 500 | 86.3 | 87.5 | +1.2 | 3.7 | 2.1 |
| SSG 08 scoped | 4x stopped | head | 1000 | 46.5 | 42.2 | -4.3 | 5.4 | 6.1 |
| SSG 08 scoped | 4x stopped | head | 2000 | 24.6 | 18.8 | -5.9 | 4.7 | 6.4 |
| SSG 08 scoped | 4x stopped | body | 500 | 100 | 100.0 | +0.0 | 0 | 0.0 |
| SSG 08 scoped | 4x stopped | body | 1000 | 92.2 | 90.6 | -1.6 | 2.9 | 2.8 |
| SSG 08 scoped | 4x stopped | body | 2000 | 55.5 | 50.0 | -5.5 | 5.4 | 7.8 |
| AWP scoped | stopped | head | 500 | 100 | 100.0 | +0.0 | 0 | 0.0 |
| AWP scoped | stopped | head | 1000 | 100 | 100.0 | +0.0 | 0 | 0.0 |
| AWP scoped | stopped | head | 2000 | 100 | 100.0 | +0.0 | 0 | 0.0 |
| AWP scoped | stopped | body | 500 | 100 | 100.0 | +0.0 | 0 | 0.0 |
| AWP scoped | stopped | body | 1000 | 100 | 100.0 | +0.0 | 0 | 0.0 |
| AWP scoped | stopped | body | 2000 | 100 | 100.0 | +0.0 | 0 | 0.0 |
| AWP scoped | 4x stopped | head | 500 | 100 | 100.0 | +0.0 | 0 | 0.0 |
| AWP scoped | 4x stopped | head | 1000 | 66.0 | 62.5 | -3.5 | 5.1 | 6.2 |
| AWP scoped | 4x stopped | head | 2000 | 34.8 | 29.7 | -5.1 | 5.2 | 4.8 |
| AWP scoped | 4x stopped | body | 500 | 100 | 100.0 | +0.0 | 0 | 0.0 |
| AWP scoped | 4x stopped | body | 1000 | 100 | 100.0 | +0.0 | 0 | 1.3 |
| AWP scoped | 4x stopped | body | 2000 | 82.4 | 79.7 | -2.7 | 4.1 | 3.2 |
| Deagle | stopped | head | 500 | 100 | 100.0 | +0.0 | 0 | 0.0 |
| Deagle | stopped | head | 1000 | 98.4 | 98.4 | +0.0 | 1.3 | 1.2 |
| Deagle | stopped | head | 2000 | 59.0 | 53.1 | -5.9 | 5.3 | 5.9 |
| Deagle | stopped | body | 500 | 100 | 100.0 | +0.0 | 0 | 0.0 |
| Deagle | stopped | body | 1000 | 100 | 100.0 | +0.0 | 0 | 0.0 |
| Deagle | stopped | body | 2000 | 98.4 | 100.0 | +1.6 | 1.3 | 1.7 |
| Deagle | 4x stopped | head | 500 | 62.9 | 54.7 | -8.2 | 5.2 | 8.1 |
| Deagle | 4x stopped | head | 1000 | 32.4 | 25.0 | -7.4 | 5.1 | 7.8 |
| Deagle | 4x stopped | head | 2000 | 18.4 | 12.5 | -5.9 | 4.2 | 5.6 |
| Deagle | 4x stopped | body | 500 | 100 | 100.0 | +0.0 | 0 | 1.0 |
| Deagle | 4x stopped | body | 1000 | 80.1 | 75.0 | -5.1 | 4.3 | 3.9 |
| Deagle | 4x stopped | body | 2000 | 41.4 | 32.8 | -8.6 | 5.3 | 7.6 |

### 0. Where the bullets of each seed set land (r0: 0 = on the aim line, 1 = edge of the inaccuracy circle)

| seeds | mean r0 | r0 <= 0.1 | 0.25 | 0.5 | 0.75 | 0.9 |
|---|---|---|---|---|---|---|
| all 256 | 0.485 | 14% | 28% | 51% | 75% | 93% |
| skeet's 128 | 0.506 | 10% | 28% | 48% | 74% | 92% |
| skeet's 64 | 0.531 | 6% | 22% | 44% | 73% | 94% |
| skeet's 32 | 0.582 | 0% | 19% | 34% | 69% | 94% |

### 2. 200000 mixed situations: error of skeet's fixed subset against the formula

exact hitchance is 0 or 100%: 35.2% of situations; 64 seeds exactly right: 37.1%

| exact p | share | mean error 64 | RMS error 64 | formula SE 64 | worst 64 | RMS 128 | formula 128 | RMS 32 | formula 32 |
|---|---|---|---|---|---|---|---|---|---|
| 10-20% | 4.9% | -6.0 | 6.1 | 4.0 | 10.5 | 2.8 | 2.3 | 10.5 | 6.0 |
| 20-30% | 7.2% | -6.1 | 6.3 | 4.7 | 11.7 | 2.0 | 2.7 | 9.3 | 7.2 |
| 30-40% | 6.9% | -5.6 | 6.0 | 5.2 | 14.5 | 2.1 | 3.0 | 8.8 | 7.9 |
| 40-50% | 6.1% | -5.9 | 6.2 | 5.4 | 15.6 | 3.1 | 3.1 | 11.4 | 8.2 |
| 50-60% | 5.4% | -5.9 | 6.5 | 5.4 | 16.4 | 3.5 | 3.1 | 11.7 | 8.2 |
| 60-70% | 5.4% | -4.5 | 5.2 | 5.2 | 16.0 | 3.4 | 3.0 | 9.2 | 7.9 |
| 70-80% | 5.8% | -3.2 | 3.8 | 4.7 | 11.3 | 2.8 | 2.7 | 7.4 | 7.1 |
| 80-90% | 8.7% | -2.2 | 3.0 | 3.8 | 9.8 | 2.3 | 2.2 | 6.6 | 5.8 |
| 90-100% | 14.0% | -0.7 | 1.5 | 2.2 | 9.4 | 1.5 | 1.3 | 3.4 | 3.4 |

### 3. Wrong decisions, formula: subset of n drawn at random from the 256 (hypergeometric)

| setting | true p = setting -10 | -5 | -2 | +2 | +5 | +10 |
|---|---|---|---|---|---|---|
| 50% | fires 4% | fires 21% | fires 41% | holds 31% | holds 14% | holds 2% |
| 60% | fires 3% | fires 17% | fires 33% | holds 35% | holds 18% | holds 3% |
| 70% | fires 4% | fires 18% | fires 38% | holds 31% | holds 12% | holds 1% |
| 80% | fires 1% | fires 12% | fires 30% | holds 35% | holds 11% | holds 0% |
| 90% | fires 1% | fires 11% | fires 30% | holds 21% | holds 2% | 0% |

### 4. Both gates on the same situations, then one real bullet each (uniform seed)

| setting | gate | shots | average true p of the shots | simulated hit rate | shots below the setting | good shots held | true p of the held ones | hits per 1000 situations | 64 gate matched to 256's shot count: hit rate 256 / 64 |
|---|---|---|---|---|---|---|---|---|---|
| 50% | 256 | 149122 | 89.71% | 89.74% | 0.00% | 0.00% | 0.0% | 669 | - |
| 50% | skeet's 64 | 143434 | 91.16% | 91.21% | 0.01% | 3.82% | 53.0% | 654 | 89.71 / 89.68 |
| 50% | 64, fresh random | 150038 | 89.35% | 89.43% | 1.96% | 1.36% | 53.0% | 670 | 89.71 / 89.59 |
| 60% | 256 | 138352 | 92.43% | 92.48% | 0.00% | 0.00% | 0.0% | 639 | - |
| 60% | skeet's 64 | 133576 | 93.49% | 93.56% | 0.01% | 3.46% | 62.8% | 624 | 92.43 / 92.40 |
| 60% | 64, fresh random | 138235 | 92.35% | 92.42% | 1.52% | 1.61% | 63.2% | 638 | 92.43 / 92.32 |
| 70% | 256 | 127569 | 94.74% | 94.80% | 0.00% | 0.00% | 0.0% | 604 | - |
| 70% | skeet's 64 | 124458 | 95.30% | 95.35% | 0.06% | 2.50% | 72.1% | 593 | 94.74 / 94.72 |
| 70% | 64, fresh random | 128294 | 94.49% | 94.53% | 2.02% | 1.46% | 73.0% | 606 | 94.74 / 94.63 |
| 80% | 256 | 115870 | 96.71% | 96.73% | 0.00% | 0.00% | 0.0% | 560 | - |
| 80% | skeet's 64 | 111242 | 97.32% | 97.35% | 0.06% | 4.05% | 82.0% | 541 | 96.71 / 96.69 |
| 80% | 64, fresh random | 115171 | 96.70% | 96.72% | 1.74% | 2.34% | 82.5% | 557 | 96.71 / 96.60 |
| 90% | 256 | 98502 | 98.71% | 98.73% | 0.00% | 0.00% | 0.0% | 486 | - |
| 90% | skeet's 64 | 95819 | 98.92% | 98.95% | 0.47% | 3.18% | 91.1% | 474 | 98.71 / 98.69 |
| 90% | 64, fresh random | 99268 | 98.53% | 98.58% | 3.12% | 2.37% | 91.7% | 489 | 98.71 / 98.60 |

Only situations with exact p between 40 and 95% (where the check has something to decide):

| setting | hit rate of shots, 256 | 64 | shots below the setting, 64 | true p of those | good shots held, 64 |
|---|---|---|---|---|---|
| 50% | 76.2% | 78.5% | 0.0% | 49.1% | 9.1% |
| 60% | 80.6% | 82.4% | 0.0% | 59.4% | 9.2% |
| 70% | 84.6% | 85.7% | 0.2% | 69.3% | 7.7% |
| 80% | 88.4% | 89.5% | 0.3% | 79.2% | 15.8% |
| 90% | 92.6% | 93.0% | 4.6% | 89.1% | 25.4% |

### 5. Re-check every tick until it passes, and best of several points

SSG scoped, head, target turning at random each tick, aim point redrawn within 60% of the radius.
16 ticks; inaccuracy and distance fixed per attempt.

Attempts whose true p stays below the setting on all 16 ticks (best tick within 10 points of it): fires anyway?

| setting | attempts | skeet's 64 fires within 1 / 4 / 16 ticks | fresh random 64, within 1 / 4 / 16 ticks | true p of the random-64 shots | what it reported |
|---|---|---|---|---|---|
| 50% | 417 | 0% / 0% / 0% | 8% / 35% / 72% | 44.0% | 52.3% |
| 60% | 316 | 0% / 0% / 0% | 10% / 30% / 64% | 53.7% | 62.8% |
| 70% | 309 | 0% / 0% / 0% | 14% / 41% / 74% | 64.1% | 72.5% |
| 80% | 187 | 0% / 1% / 1% | 5% / 20% / 52% | 74.5% | 82.7% |

Stopping: SSG scoped, head, inaccuracy falls from 12x to 1x its stopped value over 32 ticks, yaw and aim point fixed.
First tick each gate allows the shot:

| setting | attempts that start below and reach it | skeet's 64 later | same tick | earlier | mean delay | more than 3 ticks late | never in 32 ticks |
|---|---|---|---|---|---|---|---|
| 50% | 4000 | 82% | 18% | 0% | +1.32 ticks | 0.4% | 0.0% |
| 60% | 4000 | 76% | 24% | 0% | +0.92 ticks | 0.0% | 0.0% |
| 70% | 4000 | 59% | 40% | 1% | +0.65 ticks | 0.0% | 0.0% |
| 80% | 3914 | 62% | 38% | 0% | +0.73 ticks | 0.0% | 3.0% |
| 90% | 3423 | 27% | 63% | 10% | +0.21 ticks | 0.0% | 2.2% |

Best of M points by each count (a point whose count is highest is also the luckiest):

| points compared | reported by 32 | its true p | reported by skeet's 64 | its true p | reported by a fresh random 64 | its true p | 256: reported = true |
|---|---|---|---|---|---|---|---|
| 1 | 55.8% | 64.5% | 60.4% | 64.5% | 64.5% | 64.5% | 64.5% |
| 4 | 60.8% | 66.0% | 64.0% | 66.7% | 70.4% | 66.0% | 67.3% |
| 16 | 64.3% | 67.0% | 66.3% | 68.0% | 74.4% | 67.0% | 68.8% |

### 6. Cost: rays traced per check, and cheaper rules

Counted on situations with p > 0. Wrong = decision differs from all 256 seeds.

| setting | rule | rays (mean) | wrong, all | wrong, 40-95% only |
|---|---|---|---|---|
| 50% | 64 fixed | 64 | 2.85% | 7.6% |
| 50% | 128 fixed (skeet's whole list) | 128 | 1.72% | 4.6% |
| 50% | 256, exact early exit every 64 (code before 2026-12-02) | 182 | 0.00% | 0.0% |
| 50% | 256, exact early exit every 32 | 169 | 0.00% | 0.0% |
| 50% | 256, exact early exit every 1 | 159 | 0.00% | 0.0% |
| 50% | 64 first, all 256 only when within 11 points | 84 | 0.03% | 0.1% |
| 50% | 64 first, all 256 only when within 16 points | 98 | 0.00% | 0.0% |
| 70% | 64 fixed | 64 | 1.63% | 4.3% |
| 70% | 128 fixed (skeet's whole list) | 128 | 1.35% | 3.6% |
| 70% | 256, exact early exit every 64 (code before 2026-12-02) | 194 | 0.00% | 0.0% |
| 70% | 256, exact early exit every 32 | 185 | 0.00% | 0.0% |
| 70% | 256, exact early exit every 1 | 171 | 0.00% | 0.0% |
| 70% | 64 first, all 256 only when within 10 points | 85 | 0.00% | 0.0% |
| 70% | 64 first, all 256 only when within 15 points | 96 | 0.00% | 0.0% |
| 90% | 64 fixed | 64 | 1.79% | 4.8% |
| 90% | 128 fixed (skeet's whole list) | 128 | 1.89% | 5.0% |
| 90% | 256, exact early exit every 64 (code before 2026-12-02) | 180 | 0.00% | 0.0% |
| 90% | 256, exact early exit every 32 | 175 | 0.00% | 0.0% |
| 90% | 256, exact early exit every 1 | 156 | 0.00% | 0.0% |
| 90% | 64 first, all 256 only when within 7 points | 88 | 0.00% | 0.0% |
| 90% | 64 first, all 256 only when within 10 points | 100 | 0.00% | 0.0% |

### 7. Shots needed to see the difference in a hit log

setting 60%: 92.43% vs 93.49%: about 9153 shots per mode for 80% power
