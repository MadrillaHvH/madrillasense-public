# Skeet (gamesense CS:GO) resolver: fallback / predictable-side audit

Source: the reconstruction at `%TEMP%\skeetsrc_clone` (paths below are relative to it). By the user's choice, nothing here was checked against the dump or in IDA. **Every finding is from the reconstruction only and has not been verified.** Addresses come from the reconstruction's own comments where it has them (written without `0x`, e.g. `//43411CBD`). Where the reconstruction gives none, the address is taken from `docs/skeet_resolver_re.md`, an earlier dump pass, and is marked "(re.md)". Code paths gated by the reconstruction's `reworked()` / `resolver_rework` switch are its own additions. This audit follows the original (`!reworked`) arm only.

## Overview of the flow

Entry: `HistoryRecordingRuntime::record_players`, `src/lagcomp/history_runtime.cpp:203`. It is the per-frame player loop at native `4340C971` (named in `include/skeet/lagcomp/history_resolver_update.hpp:21`). For each player 1..maxclients:

1. Skip anyone who is null, not alive, or dormant. The packet ring is cleared but **all resolver state is kept** (`history_runtime.cpp:227-232`).
2. `flags` bit 1 (reset): EF_NOINTERP, the reset tick, or a byte netvar mismatch (`:241-244`). Bit 4: the weapon fired inside the choke window, with the shot tick saved (`:250-274`).
3. Enemies with a new simtime run **detection**, `update_resolver_detection` (`src/lagcomp/resolver_detection.cpp:25`, native `4340D65E..4340D89F`). It sets plist byte +6, "correction". Then comes the first wall-trace pass (`update_history_environment`, `4340D89F..4340E58B`). (`history_runtime.cpp:304-342`)
4. `publish_history_eye_angles` sets `resolver_index` (R+0xA1) = 0, and pitch and yaw = the networked values (`src/lagcomp/packet_capture.cpp:41-51`, `4340E58B..E6A1`).
5. Jitter-phase tracker `update_history_yaw_side` (`src/lagcomp/history_yaw_side.cpp:33`, `4340E854`/`4340EAA1` (re.md)) flips R.flags bit 4.
6. `update_history_resolver` (`src/lagcomp/history_resolver_update.cpp:582`, native `43411A37..43414F3C`), which calls `choose_resolver_yaw` (`:215`):
   - plist force-body-yaw wins outright (`:223-224`);
   - otherwise only when correction (table[6]) is on: the pitch fix, then the **side**, then round start and **freestanding** (`update_inline_feedback`, `:162`, `43411CBD..434138D9`), then **apply**, which writes animstate+0x80 goal feet and pushes eye yaw by ±120;
   - then a per-tick re-sim of the choked ticks (`step_history_animation`, `:360`).
7. `publish_history_animation`, which can run the **layer (playback-rate) match**: `movement_eligible` / `resolve_movement`, `src/lagcomp/history_animation_publish.cpp:92/154`, `43414F3C..43415F6F` with the cold tail `434161F4..43416370`.
8. The record is stamped with side R+0xA1, mode `bucket[side]`, and source R+0xA0.
9. Shot feedback:
   - fire-time pre-advance: `src/rage/pending_shot_publication.cpp:184-230`, `rage_record_shot` `4341D449` (re.md);
   - miss and hit handling: `src/rage/shot_feedback.cpp:346-451` and `:162-177`;
   - next mode: `choose_next_attempt`, `src/resolver_runtime/next_attempt.cpp:21`, native `4337CB8A`.

Side, chosen in `choose_resolver_yaw:244-247`:
- 0 = not choking: nothing applied;
- 1 / 2 = jitter phase from R.flags bit 4;
- 3 = this update contains a shot, and shot angles are on (`43468D7C`).

Mode table per side, cycled `% 3`:

| side | mode 0 | mode 1 | mode 2 |
|---|---|---|---|
| 1 / 2 | feet = eye | feet = eye − maxd (eye pushed −120) | feet = eye + maxd (eye pushed +120) |
| 3 | follow the sign of `eye − stock_goal_feet` | the opposite | feet = eye |

What the resolver does **not** have (you won't find these conditions anywhere in the reconstructed path):
- no LBY-update timer or flick prediction (LBY is used only in detection);
- no standing-versus-moving yaw logic, except that the layer match needs the player to be moving;
- no pitch window other than detection's pitch > 70;
- no bot or `IsFakeClient` test;
- no ladder or noclip test (movetype is never read on this path).

## Findings, ranked by how easy they are to exploit

### F1. Detection gate: with correction off the resolver does nothing and trusts the networked eye angles (this is skeet's "family hook pitch" case)

**Condition.** plist byte +6 (correction) is 0. It starts at 0 for every slot and turns on only when one of these happens:
- (a) The newest packet's sim tick is more than 1 tick behind its arrival tick (`newest_packet_timing_discontinuity`, `resolver_detection.cpp:18-24`, native `4334D33C`).
- (b) `|norm(LBY − eye_yaw)| > 40` is sustained for more than 1.2 s (`:33-39,46`).
- (c) Pitch > 70 is sustained for more than 1.2 s (`:40-43,46`).
- (d) Any shot gets classified as a resolver miss (`shot_feedback.cpp:413-414`).

The (b) and (c) timers only add time on updates with `simulation_ticks > 1`. **Any update with `simulation_ticks <= 1` (an unchoked send) resets both timers to 0** (`:44-45`). The (a) check reads only the newest packet. The function is called with the networked pitch (`history_runtime.cpp:324-327`).

**Behaviour.** `choose_resolver_yaw` skips the whole resolver block (`history_resolver_update.cpp:226`, `if (table[6])`). Nothing gets written to goal feet. R+0xA1 stays at the 0 that `publish_history_eye_angles` wrote (`packet_capture.cpp:44`). The choke re-sim still runs, driven by the **networked** eye yaw and LBY. The result is the stock client animstate fed with the networked angles. Records are stamped side 0, and side 0 is also excluded from the fire-time pre-advance (`pending_shot_publication.cpp:192`).

Even once detection fires, a slot first enabled through (a) or (d) still has every bucket at mode 0. `R` is zero-filled and only written by detection path (b)/(c). Mode 0 on side 1/2 means **feet = eye**, i.e. a zero-desync guess (`history_resolver_update.cpp:255-261`). Also, a miss on a side-0 record advances `resolver_slots[0]`, not buckets 1/2 (`shot_feedback.cpp:418-430`). So when detection came from a miss, the first resolved shot still assumes zero desync.

**Exploit.**
- Keep pitch at 70 or below (anything from 0 to 70 works; you don't need "down").
- Keep `|LBY − eye| <= 40`. A micro-movement desync does this, because LBY follows eye whenever velocity > 0.1. So does moving desync.
- Alternatively, send one unchoked packet (choke 0) at least every 1.2 s so both timers reset.
- Don't let your simtime fall behind arrival (no tickbase lag or shift), so (a) never fires.

skeet then never resolves you until it records a resolver miss. Its first shots aim at a stock-animstate model, and after that at a zero-desync model. Correction never clears again on its own (it is cleared only when the slot's player_info identity changes, `4337E5DC` (re.md)). So the window lasts until the first resolver miss, per player slot, for the whole connection.

**Evidence.** `src/lagcomp/resolver_detection.cpp:25-57`, `include/skeet/lagcomp/resolver_detection.hpp:23-26` (`4340D65E..4340D89F`, `4334D33C`). `src/lagcomp/history_runtime.cpp:314-334`. `src/lagcomp/history_resolver_update.cpp:226`. The constants 40 / 70 / 1.2 match re.md's stack table (0x45C=40, 0x460=70, 0x464=1.2).

### F2. A hit locks in the mode that hit, and that memory survives death, rounds and dormancy

**Condition.** Any confirmed hit (player_hurt match or health drop).

**Behaviour.**
- `confirm_target_hit` writes `resolver_slots[mode].attempt = <the shot record's mode>`, which undoes any pre-advance. It clears that mode's miss time and does R+0xA4++ (`src/rage/shot_feedback.cpp:162-177`).
- Nothing ever resets the buckets.
  - The dormant / invalid branch only calls `clear_packets` (`history_runtime.cpp:227-232`).
  - A death clears only the ring. R+0xA0 / A1 / A2 / A3, bucket modes, refs R+0x3C/0x60, the jitter phase bit 4 and correction all stay.
  - The only reset found is `HistoryOwnerRuntime::on_event` (`src/lagcomp/history_owner.cpp:155-168`). It runs when an event's userid is the **local** player (most likely local spawn) and clears only `probe_count` (R+0xB8) and `resolver_status` (R+0xA0) for all 64 slots.
- Combined with F7, the jitter phase bit also carries over, so the next life starts with the same side **and** the same mode.

**Exploit.**
- After every death, or every hit you take, switch your desync side (or invert your jitter phase), and do it again at round start.
- skeet's first guess in the new life is the exact pose that hit you last time. You have to make it miss once before it moves on (and F3 tells you where it goes next).
- Taking a non-lethal hit while you hold one side, then flipping, has the same effect.

**Evidence.** `src/rage/shot_feedback.cpp:162-177`. `src/lagcomp/history_runtime.cpp:227-232`. `src/lagcomp/history_owner.cpp:155-168`. re.md: hit handlers `0x43324A0E` / `0x43324D46`. R is never freed (`get_player_state` `0x433B8A2B`), and death clears only the rings (`0x4341695A`).

### F3. Brute force is a fixed one-step cycle, and the geometric skip almost never runs

**Condition.** A resolver-classified miss on a side 1/2/3 record. Or a lethal-looking shot at fire time.

**Behaviour.**
- **Step.** `increment = (~shot_flags) & 1` (`next_attempt.cpp:26`), so a shot whose best point has flag bit 1 (safe point (re.md)) **does not advance** at all. Otherwise next = old + 1, and the counter is used `% 3`. Side 1/2 runs mode 1 → 2 → 0 → 1, i.e. feet −maxd → +maxd → eye → −maxd. Side 3 runs 0 → 1 → 2. The bucket byte wraps at 256 (`next_attempt.cpp:64`).
- **Geometric skip.** It adds a second step when the missed ray crosses the next hypothesis's 19 hitboxes (`:41-59`). It needs all of:
  - `geometry_enabled` (anti-aim correction, `byte_4346754C`);
  - `!(shot_flags & 0x28)`;
  - `!(prefix_flags & 0x1E)`;
  - and **`!(record.flags & 0x80)`**.

  0x80 means "variants were built", so the skip only runs on records that have no variant matrices, and then it tests `alternatives[index]` that were never filled. On records with variants (every aimbot target, F4) it never runs. In practice the order is plain +1. Inverted gate, as in re.md G2.
- **Side-3 jump.** `previous % 3 == 1` and more than 10 s since R+0x88 → +2, i.e. back to mode 0 (`:61-63`).
- **Fire-time pre-advance.** `pending_shot_publication.cpp:192-229` runs when the best point has flag 4, the record side != 0, hit chance > 0.9, damage >= health, and there is no fake duck (`scheduler_flags & 0x40`). It moves the bucket to next **at fire time**, tags 0x40 and sets R+0xA0 = 0. The later miss then does not advance again (`shot_feedback.cpp:423`).
- **Retag.** `lagcomp_restore` retags (flags & 0xC0) == 0xC0 records to **mode + 1**, whatever the bucket now holds (`src/resolver_runtime/attempts.cpp:235-240`).

**Exploit.** This is the classic anti-brute-force. Watch for skeet's shots (impact / weapon_fire from that player). After each miss, move your real to the pose skeet **just tested**. It always goes to +1 next and needs two more misses to come back. Feet = eye (no desync) is one of the three poses, so it is also a valid place to hide. If you know which side it tested last (from F2 / F5), you can predict its whole sequence.

**Evidence.** `src/resolver_runtime/next_attempt.cpp:21-65` (native `4337CB8A`, `include/skeet/resolver_runtime/next_attempt.hpp:66`). `src/rage/shot_feedback.cpp:418-433`. `src/rage/pending_shot_publication.cpp:184-230`. `src/resolver_runtime/attempts.cpp:235-240`. `g_resolver_mode_to_variant` {1,2,0} = `order[]` at `next_attempt.cpp:53`.

### F4. Freestanding assumes the head is hidden behind the wall, ties go to a fixed variant, and it overwrites brute force on every update

**Condition.** Checked in order (`update_inline_feedback`, `history_resolver_update.cpp:180-214`):
- R+0xA0 != 3 (no round-start lock) and no reset flag;
- the player **is the current aimbot target** (`selected_entity`, `4346DB1C`);
- `span.count > 1`, or the two newest records are more than 1 tick apart;
- no pending lethal-mismatch shot at this player;
- side is 1 or 2;
- not (same round marker and (R+0xB8 >= 2 misses, or less than 5 s since the last freestanding miss R+0xB4));
- not (layer match active, same round, and within 100 u of its origin);
- the newest record has variants (0x80).

The probe (`src/resolver_runtime/environment_probe.cpp:50-148`) then requires:
- the direct eye-to-eye trace to be **blocked**;
- the local view to face the target;
- of the two hull-traced points at target ±48 u (`:81`), **exactly one** to take 0 damage from the local eye, probing laterally at 0 / 32 / 64 u;
- or both local side samples inside solid (the both-blocked branch).

**Behaviour.**
- It scores variants 0 and 2: head (hitbox 0) and stomach (hitbox 3) exposure projected on the wall normal. It **keeps the lower score**, i.e. the one with the head behind the wall (`environment_score.cpp:80-115`).
- The comparison is strict `>`, so on **equal scores variant 0 wins** by enumeration order. The reconstruction's strict mode adds a tie reject (`:117-121`); the original has none.
- The winner's body yaw becomes the mode via `classify_winning_pose`: < −20 → 2, > 20 → 1, otherwise 0 (`attempts.cpp:229-233`).
- It writes **both** jitter buckets (`history_resolver_update.cpp:144,151-154`) and sets R+0xA0 = 1. Because the gates are re-checked on every update, any brute-force progress gets overwritten until a freestanding-sourced miss locks it out for 5 s, or two misses lock it out for the round.

**Exploit.**
- Inverted ("anti-") freestanding: put the real head on the **exposed** side of cover. skeet resolves you to the hidden side on the first shot, and again every 5 s after a miss, up to two misses per round. In other words, skeet misses its first shot in every 5 s window, twice per round, for free.
- Peek so that the eye-to-eye line is clear: freestanding is then skipped entirely and brute force decides.
- Stand so that both ±48 u points are equally penetrable or equally blocked: the probe is not selected.
- Only the current aim target gets freestanding. Other players never do.

**Evidence.** `src/lagcomp/history_resolver_update.cpp:81-160` (`43412A95..434137FE`) and `:162-214` (`43411CBD..434138D9`). `src/resolver_runtime/environment_probe.cpp:50-148` (comment `43348FFC`). `src/resolver_runtime/environment_score.cpp:59-124`. `src/resolver_runtime/attempts.cpp:229-233`. re.md section 3.2 (`0x43411DBD..0x434138A1`).

### F5. The first guess after detection comes straight from the LBY sign

**Condition.** Detection fires through the LBY or pitch timer (F1 b/c). The word R+0xA6 must be 0, and it always is: the reconstruction only reads it, and re.md found no writer.

**Behaviour.** With `d = norm(LBY − eye)`, it sets `bucket[1] = bucket[2] = (d < −30) ? 2 : 1` and R+0xA0 = 0 (`resolver_detection.cpp:49-54`). So:
- if the pitch timer triggered with LBY near eye (|d| <= 30), it **always starts with mode 1**, feet = eye − maxd;
- if LBY is broken more than 30° to the negative side, mode 2, feet = eye + maxd. Otherwise mode 1.

**Exploit.**
- Pitch-down desync with LBY tracking eye: put the real on **eye + maxd**. skeet's first resolved shot goes to −maxd, its second to +maxd (F3), so flip after the first miss.
- With an LBY breaker, break the LBY to the side **opposite** your real. skeet reads the LBY side as the real side (d < −30 → feet + maxd).

**Evidence.** `src/lagcomp/resolver_detection.cpp:46-55`. `include/skeet/lagcomp/resolver_detection.hpp:23-26` (`4340D65E..4340D89F`). re.md 4.2.

### F6. Updates that span one tick ("side 0") are left unresolved but stamped with the old side

**Condition.** `span.count <= 1` on this update **and** `R+0xA3 <= 1`, where R+0xA3 is the previous update's tick span. In other words, two updates in a row that each advanced simtime by exactly one tick (`history_resolver_update.cpp:244`). The span is the simtime-tick delta, clamped to 16.

**Behaviour.**
- `mode = input.previous_resolver_index` (the side from before) and `attempt = R+0xA2` (`:249-251`).
- **Nothing is written to goal feet.** The stock animstate runs on the networked eye, and the per-tick re-sim is skipped as well, because it needs `span.count > 1` (`:599`).
- `resolver_index = old side` (`:297`), so the record is published as if it had been resolved with that side and mode (re.md G3).
- A miss on such a record is charged to the old side's bucket and advances it.
- If the record really was side 0, `choose_next_attempt` instead **mirrors the live goal feet** once (feet += 2·body-yaw pose) when the miss came within 0.5 s of R+0x1A0 (`next_attempt.cpp:27-39`). `shot_feedback` sets R+0x1A0 = now right before that call (`shot_feedback.cpp:416`), so the mirror always fires.

**Exploit.**
- Use a choke pattern such as choke 1, send, send (or alternate unchoked bursts). Every third update is then unresolved, while it looks resolved in skeet's records.
- skeet's misses on those records push the old side's brute-force counter along without telling it anything, which desyncs its cycle from the side you actually use.
- Desync still needs some choking, so this costs some fake-lag strength.

**Evidence.** `src/lagcomp/history_resolver_update.cpp:243-251,295-297,599`. `src/resolver_runtime/next_attempt.cpp:27-39`. `src/lagcomp/history_runtime.cpp:239,442` (old_index passed as `previous_resolver_index`). re.md 2.2 / G3 / G11 (`0x43411C75`, `0x43413A9F`).

### F7. The jitter-phase tracker ignores small deltas, freezes on shots, and only toggles on large ones

**Condition.** The tracker runs only for an enemy, with `transition_enabled` (anti-aim correction `4346754C`), no reset flag, and at least one record (`history_yaw_side.cpp:35`). It compares the current eye yaw with the newest record's eye yaw.

**Behaviour.** The side 1/2 split comes only from R.flags bit 4:
- If this update contains a shot, `current = previous`, so the phase is **frozen** (`:41-42`).
- If the newest record had a shot, it compares with the second-newest instead, and needs at least 2 records (`:43-47`).
- An exact float `previous == current` exits (`:49-50`).
- Within 15° of ref1 (the shot eye) it sets side 1. Within 15° of ref2 (shot eye + 180) it sets side 2 (`:52-62`, constants at `4346FF70` / `43472C88` / `4346EEB0` / `4347222C`).
- Otherwise, with `d = wrap(current − previous)`:
  - |d| > 165 → **XOR** the phase;
  - d > 20 → side 1;
  - d < −20 → side 2;
  - **|d| <= 20 → no change** (`:76-82`, `4340EAA1..EAAA`).
- Freestanding writes the same mode into both buckets (F4).

**Exploit.**
- **Small jitter** (yaw delta at or below 20° between received updates) combined with switching the desync side: skeet never changes phase, so both of your desync states share one bucket and one brute-force counter.
- **Even-flip jitter inside a choke**: two 180° flips between two received updates show up as no change. Odd and even counts drift with the choke length, and XOR loses track of the real phase for good.
- **3-way or random jitter**, with steps between 20° and 165° in an arbitrary direction: the sign of the delta sets the phase, not the actual desync side.
- **On-shot**: the phase is frozen on the shot update, so flip your desync side on the tick you fire.
- **Ref poisoning**: after skeet shoots at you, keep both jitter phases within 15° of the yaw you had at its shot. The phase is then forced to side 1 permanently.

**Evidence.** `src/lagcomp/history_yaw_side.cpp:33-82`. Called from `src/lagcomp/history_runtime.cpp:359`. Refs written at fire time: `pending_shot_publication.cpp:187` (`write_mode_yaw`), `rage_record_shot` `0x4341D6A1` (re.md). re.md 2.1 / G8 / G9.

### F8. On-shot (side 3) trusts the animstate when the shot lands on the first tick, and otherwise follows the stock feet side

**Condition.** The weapon's `m_fLastShotTime` tick falls in (oldsim, sim] for a firearm (`history_runtime.cpp:257-270`, flag 4). Shot angles must be enabled (`shot_angles_active`, `43468D7C`), and the side gate must pass (`span > 1` or `R+0xA3 > 1`).

**Behaviour** (`history_resolver_update.cpp:272-294`):
- **Retain center, i.e. nothing applied** (the networked eye and stock feet are trusted) when `span.count == 1`, or `shot_tick == first + 1` (the shot is on the first tick of the choke), **and** `|norm(eye − R+0x114)| < 120`, where R+0x114 is the previous update's eye yaw (`:274-279`).
- Otherwise, with mode = R+0x7C % 3 and `delta = eye − stock_goal_feet` (R+0x180):
  - mode 0 puts the feet on the side the **stock** goal feet points to;
  - mode 1 the opposite side;
  - mode 2 feet = eye.
- The 10 s rule in F3 sends mode 1 back to 0.
- During the re-sim, ticks from the shot tick onward use the raw networked eye and LBY (`:532-535`).
- Without shot angles enabled, a shot update becomes side 1/2, but with the jitter phase frozen (F7).

**Exploit.**
- Fire on the **first tick after a send**, or send the shot packet unchoked after a choked one. Keep yaw within 120° of the previous update (so no 180° flip on the shot). skeet then leaves the shot record at the stock pose, which is your fake.
- When it does resolve, the default guess follows the stock client feet. An on-shot side inversion (desync to the side opposite where the stock goal-feet math points) beats the first on-shot guess.

**Evidence.** `src/lagcomp/history_resolver_update.cpp:244-247,272-294,414-419,532-550`. `src/lagcomp/history_runtime.cpp:250-274`. re.md 3.3 (side 3, `0x434138D9`).

### F9. Only three poses are ever tried, so a low or medium desync falls between them

**Condition.** Always.

**Behaviour.**
- Every source picks from {feet = eye, eye − maxd, eye + maxd}:
  - apply (`history_resolver_update.cpp:255-271`);
  - variants 0/1/2 (`order[] = {1,2,0}`);
  - freestanding scores only variants 0 and 2;
  - the layer-match seeds are {−max, 0, +max} (`history_animation_publish.cpp:242`).
- maxd = `animstate_desync_range` (`433EAEEB`), or 58 without an animstate (`include/skeet/lagcomp/history_resolver_update.hpp:16`). It is always the **maximum** for the current speed and duck.
- The body yaw from freestanding / round start maps |by| <= 20 → mode 0 (`attempts.cpp:229-233`).
- Nothing models an intermediate desync amount.

**Exploit.**
- A fixed intermediate desync (about 25–35°), or one whose amount changes over time, sits between hypotheses. The closest pose is still off by about half the range, which is enough to shift the head hitbox several units.
- A low desync (≤20°) on the side skeet guesses as ±max gets resolved about 40° the wrong way.
- These weaken the safe-point logic too, since safe-point misses do not advance (F3/F12).

**Evidence.** `src/lagcomp/history_resolver_update.cpp:255-271,281-292`. `src/lagcomp/history_animation_publish.cpp:242-306`. `src/resolver_runtime/attempts.cpp:229-233`. `src/resolver_runtime/environment_score.cpp:80`.

### F10. The layer (playback-rate) match only runs for steady ground movement, ties go to the first candidate, and it keeps the previous winner

**Condition.** `movement_eligible` (`history_animation_publish.cpp:92-153`) needs all of:
- the resolver on, correction on, records present, side 1..3;
- the same movement sequence as at the last update;
- move-layer weight > 0.0001;
- no active layer at R+0x4F4 with weight (jump / land);
- not within 5 s of a layer-sourced miss in the same round;
- **on the ground now and in the newest record**;
- playback rate > 0.0005 and no reset flag (unless R+0x1DC == receive tick). Standing or zero playback rate fails here.

On choked updates, when R+0x1DC is not the receive tick and the move blend is not in (0, 1), it further needs:
- the old-simtime tick == sim tick;
- weight drift within 2 ticks;
- `|len(prev vel) − len(vel)| < 2000·interval`;
- when R+0x5C4 > 0.01: |Δspeed| <= 5 and the direction within about 2° (`dot >= 0.99939`).

**Behaviour.** The original (non-reworked) arm, `:272-306`:
- Candidates are seeds {−max, 0, +max}, each with 1 or 4 move-yaw offsets when strafing at an angle (cos < 0.99027).
- The score is `|seq linear velocity − speed implied by playback rate|`. The best below 10 wins.
- The comparison is strict `<`, so on **equal error the first seed (−max pose, feet = eye + max) wins**.
- When R+0xA0 == 2 and the previous winning ordinal R+0xE8 scores < 3, it is **kept straight away**, without testing the others (`:299-304`).
- The winner writes goal feet, poses 7/11, `bucket[R+0xA1]` (side 3 included, re.md G6) and R+0xA0 = 2. It also blocks freestanding while you stay within 100 u (F4).

**Exploit.**
- Keep varying speed by more than 5 u/s or direction by more than about 2° per update (strafe wiggle, accel/decel). Or stay airborne or stand still. The match never runs.
- Run straight forward or back: the ±max candidates give a near-identical linear velocity, so the first seed wins every time and the guess is predictable (feet = eye + max). Desync the other way.
- Once it has locked a side, switch desync while moving. The kept winner (error < 3) holds the old answer.

**Evidence.** `src/lagcomp/history_animation_publish.cpp:92-153,154-330,378-381` (`43414F3C..43415F6F`, cold tail `434161F4..43416370`, `43347018->433E065C` displacement, `candidate_attempts` `434745E0`). re.md 3.4.

### F11. Reset / teleport / defensive updates and returns from dormancy skip the adaptive parts

**Condition.** Any of:
- `flags & 1`: R+0x1A4 == receive tick, `m_fEffects & EF_NOINTERP` (8), or byte netvars 043FA575 / 334B460C differ (`history_runtime.cpp:241-244`);
- simtime went backwards relative to arrival and the newest record, which sets R.flags 0x200 and R+0x1D8 (`:305-313`);
- returning from dormancy or invalid state (`:227-232`).

**Behaviour.**
- On a reset update:
  - the packet ring is cleared (`:285-286`);
  - jitter tracking returns early (`history_yaw_side.cpp:35`);
  - freestanding returns early (`history_resolver_update.cpp:180`);
  - the choke re-sim is skipped (`:599`) and only one stock animstate update runs;
  - the layer match is rejected unless R+0x1DC is the receive tick (`history_animation_publish.cpp:119-121`).
- Apply still runs with whatever the bucket holds.
- Records carry 0x200, which stops the propagate / tag walks (`attempts.cpp:255`, `shot_feedback.cpp:447`).
- Dormancy clears only packets. Records age out after 1 s, so the tracker (which needs `history.count`) and freestanding (which needs a record with variants) stay idle until fresh records exist. Meanwhile the stale bucket / side from before dormancy is applied (F2).

**Exploit.**
- Defensive / simtime-shift peeks, or anything that sets EF_NOINTERP, freeze phase tracking and freestanding for that update. Flip the desync side on those updates.
- Coming out of dormancy (around corners, smoke), use the opposite side from the last one skeet saw.

**Evidence.** `src/lagcomp/history_runtime.cpp:227-232,241-247,285-286,305-313`. `src/lagcomp/history_yaw_side.cpp:35`. `src/lagcomp/history_resolver_update.cpp:180,599`. `src/lagcomp/history_animation_publish.cpp:118-121`. re.md 4.5.

### F12. Miss classification: safe-point misses don't advance, and timeouts count as resolver misses

**Condition and behaviour.**
- A shot still pending after 0.5 s is classified with no impact data. Its reason is 0, a "resolver" miss (`shot_feedback.cpp:468-474` → `:346-451`). That sets correction = 1 and advances the bucket.
- When impact data exists and the ray misses the record's own 19 matrices, the reason is 1 (spread) and **nothing advances** (`:386-407`).
- A miss whose best point had flag 1 (safe point) gets step 0 (`next_attempt.cpp:26`).

**Exploit (limited).**
- Combined with F9: when skeet takes a safe-point shot that its three-pose model says hits in every pose, and it misses because your real is between poses, the bucket stays where it is. That miss teaches skeet nothing.
- A spread-classified miss also leaves the resolver unchanged. Brute force only moves on misses that pass through its own model.

**Evidence.** `src/rage/shot_feedback.cpp:346-451,468-474`. `src/resolver_runtime/next_attempt.cpp:26`. re.md 3.7 / G1.

### F13. Player-list overrides, round start and minor fallbacks

- **plist force body yaw** (table[5]): goal feet = eye − value. It replaces all resolver logic, including the layer match (`history_resolver_update.cpp:223-224`, `history_animation_publish.cpp:339-343`). **plist force pitch** (table[4], value at +0xC): replaces pitch and skips the pitch fix (`packet_capture.cpp:45-50`, `history_resolver_update.cpp:227`). The user can also reset correction (table[6]) from the plist, which puts that player back in F1.
- **Round start** (`history_resolver_update.cpp:170-178`): runs once per round marker, when `!(flags & 0x40)` and R+4 == the round marker. If |eye − R+8| < 60, it forces side 1/2 from the phase bit **even for a player who isn't choking**, picks the mode from the ±20 delta classification, and sets R+0xA0 = 3. R+0xA0 = 3 then blocks freestanding until something resets it, which happens on a miss, a pre-advance or local spawn (`history_owner.cpp:167`). Exploit: hold your round-start yaw at least 60° away from R+8, or put the real opposite to the ±20 classification. Because the writer of R+4 / R+8 is unknown (re.md 3.1), this source's reach is unclear.
- **Fake-pitch fix** (`history_resolver_update.cpp:227-241`): only for `|norm(recoil_pitch + pitch − 180)| < 0.1`, i.e. an exact ±180 fake pitch. The result is −180, or the pitch of the last record that was hit, or 180 when `R+0xA6 % 11 == 10`. R+0xA6 is never written, so this effectively always gives −180. Any other out-of-range pitch is passed through.
- **Enemies only**: teammates are never tracked or resolved (`history_runtime.cpp:294,304,343`). This follows `mp_teammates_are_enemies` and Danger Zone teams.
- **Missing-animstate fallback**: maxd = 58 when there is no animstate (`history_resolver_update.hpp:16`). The no-animstate branch runs a plain client anim update with no resolver (`history_runtime.cpp:380-389`).

## Ranked summary

None of these were checked against the dump; all come from the reconstruction only.

| # | condition | skeet does | exploit |
|---|---|---|---|
| F1 | correction off: pitch <= 70, \|LBY−eye\| <= 40, or an unchoked send at least every 1.2 s, and no simtime lag | no resolver at all: stock animstate on networked eye / LBY; after detection by a miss, the first guess is still feet = eye | micro-move or moving desync at pitch <= 70 gets free first shots until skeet's first resolver miss |
| F2 | any hit; death, round or dormancy | the bucket is locked to the mode that hit and kept forever | flip desync side every life and after every hit |
| F3 | resolver miss | +1 step through −max → +max → eye; geometric skip effectively dead; lethal shots pre-advance at fire time | anti-brute: after each miss, move to the pose skeet just tested |
| F4 | aim target behind cover, exactly one side point open | head-hidden variant, re-chosen on every update; tie → variant 0; off for 5 s after a miss, for the round after 2 | inverted freestanding wins the first shot in every 5 s window |
| F5 | detection by LBY or pitch timer | first mode = LBY sign (d < −30 → +max, else −max) | pitch-down with LBY on eye → real on +max; or break LBY opposite to the real |
| F6 | two one-tick updates in a row | nothing applied, record stamped with the old side and mode | choke-send-send pattern poisons brute force |
| F7 | yaw delta <= 20, shot update, exact-equal yaw | jitter phase unchanged; >165 → XOR | small or 3-way jitter, even flips inside a choke, flipping on the shot tick |
| F8 | shot on the first tick, or a one-tick span, with yaw within 120° of the last update | on-shot record left at stock (fake) pose; otherwise follows the stock feet side | fire right after a send; invert on-shot desync |
| F9 | always | only {0, ±maxd}; \|by\| <= 20 → 0 | intermediate (25–35°) or varying desync amount |
| F10 | steady ground movement only | playback match; tie → feet = eye + max; keeps the old winner if error < 3 | strafe-wiggle or vary speed; run straight → predictable; switch after lock |
| F11 | reset or defensive update, dormancy | no tracking or freestanding; stale bucket used | flip on defensive or teleport ticks and after dormancy |
| F12 | safe-point or spread-classified miss | no advance | combine with F9 |
| F13 | plist force yaw or pitch, round start, ±180 fake pitch, teammates | override, once-per-round guess, fixed −180 | round-start yaw at least 60° off the reference |

## Safe point

Source: same reconstruction, read only. **IDA check:** the coordinator asked to verify these against `skeet.bin.i64`, but this session's permission check refused the ida-pro-mcp calls (decompiling `433FAC08` failed, and the function lookup was denied). So **every item below is "reconstruction only"**. Addresses come from the reconstruction's own comments.

### SP-A. How the three variant matrices are built (reconstruction only)

**When they exist.**
- Record flag `0x80` = "has hypotheses". They are built only when `hypotheses_enabled` is true (`src/lagcomp/history_runtime.cpp:118-140`). That needs one of these:
  - correction/resolver on;
  - plist safe-point = 2 (player table `+0x14`);
  - the force-safe-point hotkey;
  - target-hitbox mask & active-mode mask;
  - physical override.
- The deferred job copy has the same gate: `src/lagcomp/history_build.cpp:7-28`.
- Without `0x80`, the safe mask is zeroed (`src/rage_policy.cpp:42-43`). Force safe point then has nothing to shoot.

**Solver.** `solve_hypotheses` (`src/resolver_runtime/hypotheses.cpp:46-116`, native `433FAC08`, per `include/skeet/resolver_runtime/hypotheses.hpp:37`). It is a copy of the stock `CCSGOPlayerAnimState` feet-yaw step, run twice per variant.
- Iteration 1 puts eye = eye + seed, with seeds {+118, 0, −118}.
- The clamp to [min·m, max·m] then pins feet to the far limit.
- Iteration 2 uses the real eye.
- Each iteration then steps feet toward a goal:
  - goal = eye when moving, else LBY;
  - step = (speed·20+30)·interval when moving, else 100·interval, which is about 0.5–1.6° per iteration.
- Result: {eye − max·m, eye (nudged toward LBY when standing), eye + |min|·m}. Each feet yaw also gives pose 11 (body_yaw) and pose 7 (move_yaw) (`:105-113`).

**Max desync, the modifier `m`** (`hypotheses.cpp:47-55`). This is the stock `GetMaxDesync` formula:
- `m = 1 + (0.8 − 0.3·speed_frac − 1)·clamp(running_frac)`;
- `if duck > 0: m += duck·clamp(ducking_frac)·(0.5 − m)`;
- `max = animstate+0x338 · m`, `min = animstate+0x334 · m`.

Inputs (`src/lagcomp/extrapolated_record.cpp:123-147`):
- `speed_frac` = the `fraction` returned by `update_history_resolver` (`history_runtime.cpp:355,444`), with animstate `+0x11C` as fallback;
- `running_frac` `+0xF8`, `ducking_frac` `+0xFC`, `duck` `+0xA4`, start feet `+0x84`, move yaw `+0x88/+0x8C`, and the "moving" byte `+0x108` all come from skeet's **own re-simulated animstate**;
- velocity = the entity velocity skeet reconstructed (not networked; `capture_history_velocity`);
- LBY = networked;
- eye yaw = `owner.native.reference_yaw` (+0x1AC), the **networked** eye yaw (`packet_capture.cpp:47`), not the ±120 resolver push.

So max desync depends on speed and duck, using skeet's own velocity and duck estimate.

**Bone build** (`src/resolver_runtime/live_build.cpp:44-68`, `src/animation/bones.cpp:137-146`, `bone_runtime.cpp:305-313`):
- Root angles are `{0, feet_yaw, 0}`: pitch 0 and **roll 0** (`bones.cpp:142`). Origin is the record / bone origin.
- Only pose 11 and pose 7 are swapped. `RestorePoses` puts the other 22 back, so pitch (body_pitch), lean_yaw, speed, stand, jump/fall and the others **all come from the one primary animation update**. The same goes for every anim layer, the duck amount and the origin.
- Layer 12 (lean) weight is forced to 0 during every build:
  - `LastLayerRestore` writes 0 to `layers + 0x2C0`, which is layer 12 `+0x20` weight (`history_runtime.cpp:61-76`, wrapped around capture + build at `:186-193`);
  - `build_bone_matrices` also does it when the layer count is > 12 (`bones.cpp:93-94`).

**Consequence.** The three variants differ **only in feet yaw**. Everything else that moves a hitbox is shared by all three and by the primary record. If skeet gets any of those shared inputs wrong, all four poses are wrong in the same direction. The "safe" test then has no protection at all.

### SP-B. The safe-point test (reconstruction only)

**Point generation.** This is per hitbox, scan order `{3,4,0,6,8,7,10,9,17,15,18,16,11,12}` (`src/rage/scanning.cpp:18-71`). It runs only for hitboxes in the safe mask.
- `build_safe_point_bounds` (`src/rage_safe_points.cpp:43-81`, native `433FD9B7` non-head branch per `include/skeet/rage_safe_points.hpp:271`):
  - transforms the hitbox capsule by each variant matrix, at **full model radius** with no scale;
  - projects each capsule's support points onto the shooter's **horizontal side axis** only;
  - keeps the intersection [max lower, min upper]. An empty intersection means no safe point for that hitbox.
- `finish_safe_points` (`:83-107`):
  - emits the midpoint of the two bound points, flag 1;
  - adds multipoints scaled toward that midpoint only if multipoint is on for the group, flag 3.
- Limbs 7/8 are clamped into each capsule (`:120-124`).
- Head (`src/rage_head_points.cpp:243-265`):
  - if a bound point is hidden behind the hitbox-6 (upper chest) capsule in any variant, it runs a 15-step angular search (`search_head_points`, step 6°);
  - the search wants points inside all three head capsules and not hidden by the chest.

**Acceptance** (`scanning.cpp:183-196`). A point with flag 1:
- must first project onto the **primary** (resolved) matrices and hit the same hitgroup;
- then must pass `rage_point_safe` (`src/rage_safety.cpp:5-46`):
  - **body**: in **each** of the 3 variants, the ray must pass within the radius of **some** hitbox whose damage multiplier ≥ the multiplier needed for lethal / min damage. It does not have to be the same hitbox.
  - **head** (hitgroup 1): in each variant the ray must clip the head hitbox, and no chest/stomach (hitgroup 2/3) capsule may be hit before it.

So safe = hits in 4 poses: the primary plus the 3 variants. It is tested **per point**, by an exact capsule test with **no margin**. The midpoint of a narrow overlap can be within a few tenths of a unit of a capsule edge.

**Hit chance** for safe points (`src/rage/scanning_chance.cpp:5-27`): the fraction of 32 spread samples that pass the same 3-variant test.

**Modes** (`src/rage_policy.cpp:8-27`, `src/rage/single_target.cpp:236-247`):
- **Prefer safe point**: safe mask = regular mask. Both point kinds are generated, and selection prefers flag-1 points (`candidate.prefer_safe`). Unsafe points can still be shot.
- **Force safe point** (hotkey, or plist safe-point = 2): every hitbox moves to the safe mask, and regular = 0. Only flag-1 points can be shot.
- **Avoid unsafe hitboxes**: per-hitbox move to safe.
- Body-aim disabler bit 8 adds stomach (2) to safe.
- An odd prefer-safe special case clears multipoint bit 8 when all of these hold: target is T, duck ≥ 0.8, on ground, and `native+0x51C < 0.5` (`single_target.cpp:242-247`).
- Safe-point misses do not advance the resolver (F12).

**Optional nine-set path** (`src/rage/scan_hypotheses.cpp:80-108`). It runs only with delay shot, and when the mean yaw change over the last 6 records is > 30° (jitter). It copies the same 3 variant matrices three times, with eye yaw at −60/0/+60, and only re-runs attachment updates (mask 0x300). It does **not** rebuild the bones with new feet yaws, so it adds little real coverage.

**Interpolated / backtrack records** (`src/lagcomp/record_selection.cpp:134-150`). For a tick between two records, every variant is the **older** record's matrices, rigidly rotated and translated to the interpolated yaw and origin. Pose, duck and pitch stay those of the older record. If either record lacks `0x80`, safe points are dropped.

### SP-1. Roll is not in any variant, the primary record or the resolver (reconstruction only)

- **Why safe point misses.**
  - Every hypothesis bone build uses root angles `{0, feet_yaw, 0}` (`src/animation/bones.cpp:142`, `bone_runtime.cpp:309`, `live_build.cpp:59`).
  - The primary record uses the same builder (`history_runtime.cpp:160`).
  - There is no roll term anywhere in `src/lagcomp`, `src/resolver_runtime` or `src/rage`. The only roll reads there are in skeet's own outgoing command.
  - So a server model rolled by up to ±45° is off by the same tilt in all 4 poses. The "safe" midpoint is safe only for an unrolled player. The head moves furthest, since roll pivots near the origin.
- **Skeet knows roll exists.**
  - Its own AA has a Roll slider: `anti_aim/config.hpp:30` `roll` +0x104, applied at `src/anti_aim/precalculation.cpp:111-113` unless IN_ATTACK/IN_USE `0x801` is held.
  - It is clamped to ±45 in `sanitize_command` (`src/client/command_transform.cpp:155-156`), or ±50 on the Lua path (`commands_script_state.cpp:62`).
  - It is zeroed when `command_roll_blocked`: a game-rules byte (`rule_bf567619`, `src/client/commands.cpp:61-66`; most likely the Valve-DS flag, not confirmed).
- **Conditions / server caveat.**
  - It works only where the server applies the command's roll to the player, i.e. community servers without the roll clamp.
  - Skeet itself turns roll off when that game-rules flag is set, so on Valve servers there is nothing to exploit.
  - This needs no luck with skeet's estimates. It defeats prefer *and* force safe point every time.
  - **Most practical on a normal community HvH server.**

### SP-2. Desync beyond skeet's max estimate, when its speed estimate is too high (reconstruction only)

- **Why safe point misses.**
  - The outer variants sit at eye ± `58·m`, where `m` comes from skeet's own re-simulated animstate (`hypotheses.cpp:47-55`, inputs at `extrapolated_record.cpp:130-146`). The inputs are speed fraction (`fraction` from `update_history_resolver`), running fraction `+0xF8`, ducking fraction `+0xFC` and duck `+0xA4`.
  - The velocity behind them is skeet's reconstruction from origin deltas across the choke (`capture_history_velocity`, `history_runtime.cpp:415`), not the server's speed on the last tick.
  - The server clamps feet against `m` for its *current* tick.
  - If skeet sees more speed than the server had on the send tick, skeet's `m` is smaller than the server's. Examples: fake walk or slow walk that moves early in the choke and stands still for the last ticks, or deceleration or stopping just before the send.
  - Standing, `m` = 1. At full run with zero duck it drops to about 0.5, i.e. 29° instead of 58°.
  - So the real feet yaw can sit up to about 29° *outside* the outer variant. The narrow head overlap then misses, and so do the edges of the body multipoints.
- **Ducking.**
  - `m` blends toward 0.5 by `duck·ducking_frac`.
  - If skeet's duck fraction or speed is off while the duck amount changes (crouch-peek, landing crouch), the same gap opens, but only while moving.
- **Conditions.**
  - It needs moving desync, plus a send-tick speed below the choke-average speed.
  - It works on any server, Valve included: nothing illegal is sent.
  - Body safe points survive more often, since body acceptance takes any lethal hitbox in each variant.
  - Head safe points are the ones that break.

### SP-3. Pitch is shared by all variants, and only an exact ±180 fake pitch is fixed (reconstruction only)

- **Why safe point misses.**
  - Body_pitch and every other pose except 11 and 7 come back from the primary animation update (`resolver_runtime/build.cpp:9-18,42-43`, `live_build.cpp:32,53-54`).
  - That update used the networked pitch, changed only by the exact-±180 fix (`history_resolver_update.cpp:227-241`, F13). Any other out-of-range value is passed straight through.
  - If skeet's decoded pitch differs from the pitch the server animated, the head (and upper chest) is shifted vertically in all 4 poses. The safe test checks nothing vertically against other hypotheses (`build_safe_point_bounds` intersects only the side axis), so it accepts a point that misses.
  - Skeet's own fix maps ±180 to −180 (or a remembered pitch). A fake pitch that skeet maps to the wrong half has the same effect.
- **Conditions / server caveat.**
  - It needs untrusted angles. Skeet clamps its own pitch to ±89 unless "unrestricted" (`command_transform.cpp:153`).
  - It only works on community servers that accept out-of-range pitch. Valve servers clamp or kick, so it is not usable there.
  - Whether a given value (e.g. 540, 991, ±89.x) decodes differently on client and server cannot be told from this source. It is a test target, not a confirmed bypass.

### SP-4. Extrapolated and interpolated records carry one shared pose error (reconstruction only)

- **Extrapolation** (`src/lagcomp/extrapolated_record.cpp:150-178,186-209`).
  - The three hypotheses are rebuilt at the extrapolated origin, but the solver input is the live animstate (`capture_record_hypothesis_input`).
  - The extrapolated origin is a guess, and the server never extrapolates. A direction change, stop or jump inside the predicted window moves all 4 poses together.
  - Condition: skeet must be extrapolating (break-LC / large choke with `movement.rework`).
- **Interpolation between two records** (`src/lagcomp/record_selection.cpp:103-152`).
  - Each variant is the older record's matrices, rigidly re-posed to the interpolated yaw and origin.
  - Pitch, duck and layers are not blended. The server's lag compensation does blend them.
  - Alternating big pose changes between consecutive sends (pitch up/down, duck 0/1) leaves the in-between safe points on the old pose.
  - When skeet picks an in-between tick (`history_interpolation_source`) is not clear from this source.
- **Server caveat:** none. This is legal on Valve servers. It is less reliable than SP-1/SP-2.

### SP-5. Lean layer 12 is forced to zero weight (reconstruction only, effect unconfirmed)

- Every hypothesis and primary build zeroes layer 12 `+0x20` (weight) (`history_runtime.cpp:61-76`, `bones.cpp:93-94`).
- If the server's lag-comp bones keep the lean weight, every pose is off by the lean offset. Lean grows with acceleration and strafe changes.
- The offset is small (a few units on the upper body), and this source can't show whether the server also drops layer 12. Low priority. Test it before relying on it.

### SP-6. Not real holes: intermediate desync, leg / slide layers, fake duck (reconstruction only)

- **Intermediate desync (F9).** The safe region is the *intersection* of the −max / 0 / +max capsules. A pose between them generally contains that intersection too, because the head sweeps roughly monotonically across the side axis. So F9 weakens the *resolver*, not safe point. Misses happen only at the overlap edges (no margin, SP-B).
- **Leg movement / slide.** Pose 7 (move_yaw) is recomputed per variant from velocity (`hypotheses.cpp:86-103`) and only moves legs. Head and chest safe points are unaffected.
- **Fake duck.** The duck amount is the networked value of the send tick (`refresh_record_attachments` uses `cached_duck_amount`, `record_selection.cpp:169-170`). That matches the server's lag-comp record for that tick. Duck only hurts through SP-2 (the `m` blend) or SP-4 (interpolated ticks).
- **Origin / abs-angle tricks.** Abs yaw is rebuilt from feet yaw for each variant, and the origin is the record origin. Nothing networked can feed a fake abs angle. The only origin lever is extrapolation (SP-4).

### Safe point ranking (community HvH server)

| # | trick | why safe point misses | conditions / server |
|---|---|---|---|
| SP-1 | roll AA (±45) | root roll = 0 in every variant and the primary; no roll anywhere in resolver or lagcomp | community servers without the roll clamp; skeet blocks its own roll when the game-rules flag is set (Valve) |
| SP-2 | moving desync with a slow send tick (fake walk / stop / decel before send, duck change while moving) | outer variants at 58·m, with m from skeet's choke-average speed; real feet can be up to about 29° outside | legal anywhere; head safe points break, body ones mostly survive |
| SP-3 | fake pitch other than exactly ±180 | pitch is shared by all 4 poses, the side-axis-only intersection doesn't notice, fix is ±180 only | untrusted-angle community servers only; value-dependent, needs testing |
| SP-4 | big pose change against extrapolation / interpolated ticks | extrapolated origin guess, or older pose rigidly re-posed, is shared by all variants | legal; timing-dependent |
| SP-5 | heavy lean (strafe acceleration) | layer 12 weight is forced to 0 | only if the server keeps lean; unconfirmed |
| SP-6 | intermediate desync, slide, fake duck | mostly covered by the intersection or the networked duck | not a real hole |
