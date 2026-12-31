# Pull-Forward System

Handle mid-event driver withdrawals by rolling each lane's queue forward to close the gap.

## Why This Exists

This is a kids' race. Kids get sick, scared, show up late, or just don't want to race anymore. The schedule is generated after check-in with only present racers, but things change between scheduling and racing. An empty lane on a 3-lane track is a wasted run and looks bad. Pull-forward closes the gap a withdrawn kid leaves, so the empty lane ends up at the end of the round instead of in the next heat.

## The Staging Area Decides How It Works

Carts wait in the staging area in lane rows, one queue per lane, packed in with parents and volunteers. A cart rolls straight ahead and has very little steering. It cannot move sideways into another lane's queue, and it cannot get past the cart in front of it.

So pull-forward follows three rules:

1. **A gap is only filled from the same lane.** Nobody changes lanes, ever.
2. **By the nearest cart behind it.** Nobody passes anybody.
3. **If nobody is behind it, the lane stays empty.** Nobody is brought across from another lane.

The result is something a volunteer can say out loud: "Lane 2, roll forward one spot."

## How It Works

When a racer drops out mid-event, the coordinator has two options:

1. **Simple dropout** -- remove the racer, leave empty lanes (existing behavior)
2. **Pull forward** -- remove the racer and close each gap by rolling that lane forward

Bob withdraws. He was due in Heat 5, Lane 2:

```
BEFORE                               AFTER

        Lane 1  Lane 2  Lane 3               Lane 1  Lane 2   Lane 3
Heat 5  John    Bob     Sally        Heat 5  John    Justin   Sally    <-- Justin rolls up
Heat 6  Maria   Justin  Kim          Heat 6  Maria   Alex     Kim      <-- Alex rolls up
Heat 7  Derek   Alex    Lisa         Heat 7  Derek   Tony     Lisa     <-- Tony rolls up
Heat 8  Pat     Tony    Sam          Heat 8  Pat     (empty)  Sam      <-- the gap ends up here
```

Lane 2 rolled forward one spot. Lanes 1 and 3 did not change at all.

What stays true after every pull-forward:

- Every kid keeps the same number of runs.
- Every kid still runs the same lanes as originally scheduled.
- The order of carts within a lane does not change.
- Heat numbers do not change, and racing is not paused (one exception: UC-11).
- The heat at the start line keeps its carts. The only thing that can change in it is the withdrawn kid's own lane.

If the withdrawn kid had a run left in every lane, every lane rolls forward and the last heat of the round is left with nobody in it. That heat is removed and the round ends one heat sooner.

> **Hardware handling of bye lanes (race server v0.9.3+):** A bye is not written
> to `RaceChart`, so the coordinator poll only reports the populated lanes — and
> the empty slot can land in **any** lane (Lane 2 above, not the last lane).
> The race server treats the **physical** lane count
> (`RaceInfo.lane_count`) as the source of truth for the display: it publishes a
> pinny to every physical lane each heat, showing `"----"` on the empty lane so
> the finish timer never displays a stale number from a previous heat. Race
> completion counts only the **populated** lanes, so the heat finishes without
> waiting on the empty lane. See the race server `derbyRace.py` changelog and
> [COORDINATOR_POLL_API.md](COORDINATOR_POLL_API.md) (`race_info.lane_count`).

### What changed from the first version

The first version scored candidates from any lane and then ran `squeeze_out_byes()`. On a recorded 73-heat simulator run, one withdrawal moved 46 kids, 8 of them into a different lane, and the squeeze sent the three kids next to race to the last two heats and paused racing. The preview did not show the squeeze. None of that happens now: pull-forward no longer calls `squeeze_out_byes()` at all.

---

## Use Cases

### UC-1: Mid-Event Dropout (Primary Case)

**Situation:** Racing is underway. A racer scheduled for upcoming heats can no longer race.

**Trigger:** Coordinator taps **Pull Forward…** in the running round's
control block on the coordinator page. This opens a dedicated tablet-friendly
page (`pull-forward.php`).

**Flow:**
1. The page lists racers in the running round who still have unraced heats,
   sorted by car number, with a badge showing remaining heat count.
2. Coordinator taps the dropout racer. The page runs a dry-run pull-forward
   against current chart state and renders the Apply screen inline.
3. The simulation is faithful: the same `pull_forward()` runs again
   on Apply, against current state — so what's previewed is what will commit
   (modulo any heat that completes between preview and Apply, which the
   server handles correctly by re-deriving the moves).
4. Coordinator taps **Apply** or **Apply + Announce** (broadcasts to
   staging area), or **Discard** to abort.
5. On success: schedule updates atomically; coordinator page reloads with
   the **Undo Pull Forward** button briefly highlighted.

**Outcome:** Each lane the kid was due in rolls forward. Those carts race one heat sooner. The empty slot ends up at the end of that lane's queue.

### UC-2: Dropout with Partial Results

**Situation:** Racer completed Heats 1 and 3 but is scheduled for Heats 5 and 7. They can't continue.

**What happens:** Only the unraced heats (5, 7) are affected. Completed results are immutable. The system finds gaps only in heats where `finishtime IS NULL`, closes those, and leaves the completed heats untouched.

### UC-3: Multiple Dropouts

**Situation:** Two kids drop out within a few minutes of each other.

**What happens:** Each pull-forward is a separate operation. The coordinator triggers them sequentially. The second pull-forward sees the already-modified schedule (from the first) and closes gaps accordingly. Note that Undo only covers the most recent one.

### UC-4: Nobody Behind the Gap

**Situation:** A racer drops out and there is no cart behind them in that lane, either because the round is nearly over or because that lane's later slots are already empty.

**What happens:** That lane stays empty in that heat. Nobody is brought across from another lane. The Apply screen lists it under "Empty lanes after this change".

### UC-5: Dropout from Final Heat

**Situation:** Racer drops from the very last heat. No later heats exist.

**What happens:** Nothing can move. The Apply screen says "No racers available to pull forward — all gaps will become empty lanes." The coordinator can still tap Apply to record the withdrawal, or discard and use DNF instead. Apply + Announce sends no kiosk message in this case, because there is nothing for staging to do.

### UC-6: Racer Returns After Dropout

**Situation:** A kid was pulled from the schedule but changes their mind and wants to race.

**If no affected heats have run yet:** Coordinator clicks "Undo Pull Forward" to restore the original schedule exactly as it was.

**If affected heats have already run:** Undo is no longer possible. The racer must be re-added using the existing "Add Latecomer" / reschedule flow (`inject_new_racer`), which finds slots in unraced heats.

### UC-7: Current-Heat Dropout (Start Line Refusal)

**Situation:** Racer is at the start line and refuses to go. The heat is about to run.

**What happens:** Pull-forward is not practical here -- there's no time. Use the existing DNF mechanism. Mark the racer's current heat as DNF. If they have future heats, the coordinator can then trigger pull-forward for those remaining heats.

If the coordinator does run pull-forward while the kid is still in the heat at the start line, the Apply screen says so at the top of the "Heads up" list: "Heat 4 is at the start line now: #0480 rolls up into Lane 1."

### UC-8: Pre-Race Dropout (Before Any Heats Run)

**Situation:** A racer drops out before the first heat is run.

**What happens:** The existing `handle_racer_dropout()` path is cleaner in this case -- it deletes the racer from the chart and triggers a full reschedule with optimal weighting. Pull-forward is designed for mid-event use when a full reschedule would disrupt already-recorded results.

### UC-9: Dropout with Broadcast

**Situation:** Coordinator applies a pull-forward and needs the staging crew to know about the change.

**What happens:** Tapping **Apply + Announce** sends a broadcast that appears on all kiosk displays for 30 seconds. It has one sentence per lane that changes, soonest first:

> Lane 2: roll forward one spot from Heat 5 (#0435 now Heat 5). Lane 3: roll forward one spot from Heat 8 (#0450 now Heat 8).

The message uses pinny numbers only, never names. The Apply screen shows this exact text before the coordinator taps the button. This uses the existing broadcast messaging system.

### UC-10: The Cart Behind Is Already in That Heat

**Situation:** Only possible in very small groups. The cart behind the gap belongs to a kid who is already racing in the gap's heat, in another lane.

**What happens:** A kid cannot be in two lanes of one heat, and nobody passes anybody, so that lane stays empty in that heat and nothing behind it moves. The Apply screen lists it under "Heads up".

### UC-11: The Last Kid in the Heat at the Start Line Withdraws

**Situation:** Small round, near the end. The heat at the start line has one kid left in it, and that kid withdraws.

**What happens:** Nobody is left in that heat, so it is removed, along with any empty heats after it. There is nothing there to race, so applying **stops racing** and leaves the round on its last remaining heat, the same state as at the end of a round. The Apply screen says so under "Heads up" before the coordinator taps Apply. The coordinator then picks what races next on the coordinator page.

---

## The Apply Screen

After the coordinator taps a racer, the page shows the result in the order it is needed:

```
Withdrawing: Carey Craney (#0410) — 2 runs left

TELL STAGING
  LANE 1   no change
  LANE 2   rolls forward one spot from Heat 5
           #0460 is now in Heat 5 · 11 carts race one heat sooner
  LANE 3   rolls forward one spot from Heat 12
           #0455 is now in Heat 12 · 4 carts race one heat sooner
  Nobody changes lanes.

HEADS UP                                 (only shown when there is something)
  #0425 Earnest Evangelista is now in Heat 7, 2 heats after their Heat 5 run
  — may not be back up the hill in time.

NEXT HEATS AFTER THIS CHANGE
  Heat          Lane 1   Lane 2              Lane 3
  4 at the line #0445    #0455               #0470
  5             #0480    #0460 was Heat 6    #0425      <-- changed cells highlighted
  6             #0450    #0430 was Heat 7    #0475
  ...six heats; or one line "No change to Heats 4-9" when none of them change

EMPTY LANES AFTER THIS CHANGE
  Heat 15 runs with Lane 2 empty.
  (or: Heat 16 is removed — nobody is left in it. The round now ends at Heat 15.)

> Every change (15)                      (collapsed kid-by-kid list)

APPLY + ANNOUNCE SHOWS THIS ON EVERY KIOSK
  Lane 2: roll forward one spot from Heat 5 (#0460 now Heat 5). Lane 3: ...

Applying also un-checks inspection for #0410 so they cannot be re-scheduled
by mistake. Undo works until Heat 5 is raced.

[ Apply ]   [ Apply + Announce ]   [ Discard ]
```

The "Heads up" list can hold three kinds of item:

| Item | Meaning |
|---|---|
| Heat N is at the start line now | The change touches the heat that is about to race |
| Heat N is at the start line now and nobody is left in it | That heat is removed and racing stops (UC-11) |
| #pinny is now in Heat A, N heats after their Heat B run | A kid may not be back up the hill in time (see below) |
| Lane L stays empty in Heat N | The cart behind is already in that heat (UC-10) |

---

## Algorithm

`pull_forward_close_lanes()` in `website/inc/pull-forward-lanes.inc`. It is a pure function with no database access, so `testing/test-pull-forward-lanes.php` runs the real code offline.

### Step 1: Take the dropout out
Remove the racer from every heat that is still to race. Each removal is a gap at (heat, lane). Raced heats are never changed.

### Step 2: Close each gap from its own lane
Take the gaps in heat order. For a gap at (Heat H, Lane L), look for the nearest later unraced heat that has a cart in **Lane L**:

- **Nobody behind:** the slot stays empty.
- **That kid is already in Heat H:** the slot stays empty and nothing behind it moves (UC-10).
- **Otherwise:** move that cart up into the gap. Its old slot is now a gap; repeat.

The gap works its way back to the end of that lane's queue.

### Step 3: Drop empty heats at the end
Heats at the end of the round with nobody left in them are removed. A heat in the middle of the round is never removed and heats are never renumbered.

If one of the removed heats is the heat at the start line, the action turns racing off and sets the current heat to the last heat the round still has (UC-11). This is the only case where pull-forward stops racing.

### Step 4: Flag kids who have only just raced
For each kid who moved, measure how many heats separate the new slot from their nearest other run, before and after the move. Raced heats count, so "ran Heat 10, now in Heat 11" is caught. The kid is flagged when both are true:

- the new distance is under the threshold, and
- the move made it worse (a tight pair that already existed and did not get tighter is not flagged).

The threshold is `min(3, Classes.min_heat_gap)`: a kid who raced Heat 10 is flagged if moved into Heat 11 or 12, and not flagged from Heat 13 on. `PULL_FORWARD_MIN_TURNAROUND` in `schedule-adjuster.inc` holds the 3. A class with `min_heat_gap = 0` (not set) is flagged for back-to-back heats only.

A flagged kid is still moved up. The warning is for the coordinator to act on, for example by asking a volunteer to hurry that cart back up the hill.

---

## Fairness

- Race counts stay the same for every racer.
- Lane assignments never change, so every kid still runs each lane exactly as the original schedule gave them.
- Rest between runs can get shorter, by one heat per pull-forward for the carts that roll forward. The Apply screen flags the cases that are tight.
- A withdrawal with two runs left can leave one kid racing with an empty lane beside them at the end of the round, or alone in the last heat of a very small round.

The alternative, a full reschedule, would give better spacing on paper but would move carts between lanes in the staging area, which does not work physically.

---

## Undo

Every pull-forward stores a snapshot of the unraced chart before making changes. The "Undo Pull Forward" button appears in the coordinator UI and restores the original schedule.

**Undo is available** until any affected heat records results (finishtime or finishplace). Affected heats are the heats the withdrawn kid left, both ends of every move, and any heat that was removed. In practice that means: until the first changed heat is raced. The Apply screen names that heat ("Undo works until Heat 5 is raced"), and the response carries it as `undo_until_heat`.

Heats that were not affected can be raced without losing Undo. Undo leaves those raced heats and their results alone and restores only heats that have not raced.

Undo also restores the dropout racer's `passedinspection` flag so they can be rescheduled.

---

## Not Covered

- **Latecomers.** The "Add Latecomer" / reschedule flow still uses `squeeze_out_byes()` and can still relocate a whole heat. It has the same physical problem and has not been changed.
- **The deprecated modal** on `coordinator.php` still renders the old move table. It reads the same response and still works, but it does not show the lane summary, and its warning text calls the 3-heat threshold a "class minimum".

---

## Files

| File | Role |
|---|---|
| `website/inc/pull-forward-lanes.inc` | The lane logic: `pull_forward_close_lanes()`, `pull_forward_lane_summary()`, `pull_forward_announcement()`. Pure functions, no database |
| `website/inc/schedule-adjuster.inc` | `ScheduleAdjuster` class: `pull_forward()` wrapper, snapshot methods, `PULL_FORWARD_MIN_TURNAROUND` |
| `website/ajax/action.schedule.pullforward.inc` | AJAX endpoint: dry-run preview and execute; builds the lane summary, next-heats grid and announcement |
| `website/ajax/action.schedule.pullforward.undo.inc` | AJAX endpoint: undo |
| `website/pull-forward.php` | Dedicated operator page (primary entry) — roster query, layout |
| `website/js/pull-forward.js` | Page logic: `pfSelectRacer()`, `renderProposal()`, `pfApply()`, `pfDiscard()` |
| `website/css/pull-forward.css` | Portrait-tablet styling, sticky action bar |
| `website/coordinator.php` | Deprecated pull-forward modal HTML (one-release fallback) |
| `website/js/coordinator-controls.js` | Deprecated modal helpers + `undoPullForward()` |
| `website/js/coordinator-poll.js` | "Pull Forward…" entry button + Undo button rendering |
| `website/css/coordinator.css` | Entry / undo button styles, post-apply pulse animation |
| `website/inc/events.inc` | `EVENT_PULL_FORWARD` (501), `EVENT_PULL_FORWARD_UNDO` (502) |
| `testing/test-pull-forward-lanes.php` | Offline unit test of the lane logic |
| `testing/test-pull-forward.sh` | Integration test suite (13 scenarios) |
| `testing/puppeteer/pull-forward-test.js` | Puppeteer UI test suite (20 scenarios) |
| `testing/simulator/lib/verifier.py` | Simulator check `pullforward_moves_stay_in_lane` |

## API

### `schedule.pullforward` (POST)

| Parameter | Required | Description |
|---|---|---|
| `roundid` | Yes | Round to operate on |
| `dropout_racerid` | Yes | Racer being removed |
| `dry-run` | No | If truthy, return preview without committing |
| `send_broadcast` | No | If truthy, send staging announcement on execute |
| `trace` | No | If truthy, include algorithm trace in response |

**Response:** a `proposal` object. On execute: `undo_available: true`. A dry run and an execute against the same chart return the same `proposal`.

| Key | Contents |
|---|---|
| `dropout` | `racerid`, `name`, `carnumber`, `gaps_created` (runs the kid had left) |
| `moves[]` | `gap_heat`, `gap_lane`, `pulled_racerid`, `racer_name`, `carnumber`, `source_heat`, `source_lane`. `gap_lane` always equals `source_lane` |
| `trailing_byes[]` | `heat`, `lane`: slots this withdrawal leaves empty |
| `warnings[]` | Kids moved close to another of their runs: `type` (`consecutive` for back-to-back, else `gap-too-tight`), `racerid`, `racer_name`, `carnumber`, `placed_heat`, `other_heat`, `gap`, `heats`, `min_heat_gap` (the threshold that was applied) |
| `heats_affected` | `moves` plus `trailing_byes` count |
| `lanes[]` | One per lane in use: `lane`, `changed`; when changed also `from_heat`, `carts`, `shift_min`, `shift_max`, `next_up` (`racerid`, `racer_name`, `carnumber`, `to_heat`, `from_heat`) |
| `upcoming[]` | The next 6 unraced heats after the change: `heat`, `lanes[]` of `lane`, `racerid` (null if empty), `racer_name`, `carnumber`, `changed`, `was_heat` |
| `current_heat` | The heat at the start line, or null if this round is not the running round |
| `touches_current_heat` | True if the change touches that heat |
| `stops_racing` | True if that heat is itself removed, so applying turns racing off (UC-11) |
| `blocked[]` | `heat`, `lane`, `racerid`, `racer_name`, `carnumber`, `behind_heat` (UC-10) |
| `removed_heats[]` | Heats at the end of the round that were removed |
| `undo_until_heat` | Undo is possible until this heat is raced |
| `announcement` | The exact kiosk text Apply + Announce sends; empty when nothing moves |

### `schedule.pullforward.undo` (POST)

| Parameter | Required | Description |
|---|---|---|
| `roundid` | Yes | Round to restore |

**Fails with `has_results`** if any affected heat has recorded results since the pull-forward.

---

## Test Scenarios

### Unit Test (Lane Logic, Offline)

`testing/test-pull-forward-lanes.php` includes the real `pull-forward-lanes.inc`. It needs only the PHP CLI.

| Scenario | Validates |
|----------|-----------|
| One gap | Every move stays in its lane and goes up one heat; the empty slot ends up at the end of that lane |
| One gap in each lane | The last heat is removed; nobody changes lanes |
| Full-size round (73 heats) | No move changes lanes |
| Nobody behind the gap | The lane stays empty; nobody is taken from another lane |
| Cart behind is already in that heat | The lane stays empty; nothing behind it moves |
| Empty slot behind the gap | The next cart in that lane closes up |
| Just-raced warnings | Flags against a raced heat; none at 3 heats apart; back-to-back only for `min_heat_gap = 0`; none when the move loosens a tight pair |
| Lane summary and announcement | Per-lane rows, masked lanes left out, announcement text |

Each scenario also checks that raced heats are untouched, no kid is twice in a heat, and every kid keeps the same run count and the same lanes.

Run with:
```bash
php testing/test-pull-forward-lanes.php
```

### Integration Tests (Server-Side)

The integration test (`testing/test-pull-forward.sh`) exercises the PHP backend via curl:

| # | Scenario | Validates |
|---|----------|-----------|
| 1 | Dry-run preview | Proposal structure, every move stays in its lane, schedule unchanged |
| 2 | Execute pull-forward | Moves applied, undo data available |
| 3 | Undo | Schedule restored, undo data cleared |
| 4 | Execute with broadcast | The kiosk poll carries the message, and it equals `proposal.announcement` |
| 5 | Already-removed racer | Returns `no_gaps` error |
| 6 | Undo after results recorded | Graceful failure when heats already raced |
| 7 | Multiple sequential dropouts | Two dropouts in a row, schedule stays valid |
| 8 | Minimal racers (3 on 3 lanes) | The dry run succeeds with almost nobody available to move |
| 9 | Permission check | Non-coordinator role gets `notauthorized` |
| 10 | Simulation fidelity | Dry-run proposal equals the execute proposal |
| 11 | The heat that is next up stays put | A three-gap dropout removes the last heat; racing stays on; the current heat keeps its carts |
| 12 | Undo after an untouched heat has raced | That heat keeps one row per lane and its results |
| 13 | The heat at the start line is removed | Preview reports `stops_racing` and changes nothing; Apply turns racing off and leaves the current heat on a heat that exists |

Run with:
```bash
./testing/test-pull-forward.sh http://localhost:8080
```

### UI Tests (Frontend)

The Puppeteer test (`testing/puppeteer/pull-forward-test.js`) uses mocked AJAX responses. Tests 1–11b cover the deprecated modal; Tests 12–20 cover `pull-forward.php`.

| # | Scenario | Validates |
|---|----------|-----------|
| 1 | Modal populates correctly | Dropout info, moves table, trailing byes, and warnings render from proposal data |
| 2 | Empty proposal | "No racers available" message when no candidates exist |
| 3 | Clean proposal | Warnings and trailing byes sections hidden when empty |
| 4 | Cancel button | Modal closes without triggering any AJAX call |
| 5 | Accept button | Sends `schedule.pullforward` with `dry-run: false`, `send_broadcast: 0` |
| 6 | Accept + Announce | Sends `send_broadcast: 1` flag |
| 7 | showPullForwardModal | Sends dry-run AJAX and opens modal with response |
| 8 | Undo button appears | Renders when poll data includes `pull-forward-undo` |
| 9 | Undo button absent | Hidden when poll has no `pull-forward-undo` |
| 10 | Undo button click | Sends `schedule.pullforward.undo` with correct roundid |
| 11 | Modal re-population | Clears stale data when showing a new proposal |
| 11b | `gap-too-tight` warning rendering | Warning text includes the gap and the threshold, and does *not* render as a consecutive warning |
| 12 | Entry button | Coordinator page shows **Pull Forward…** on the running round |
| 13 | Empty state | `pull-forward.php` with no roster |
| 14 | Apply screen | Lane rows, "Nobody changes lanes", heads-up items, next-heats grid with changed cells, empty lanes, collapsed full list, announcement text, undo-until note |
| 15 | Re-select a racer | Preview is replaced; no heads-up block when there is nothing to flag; "No change to Heats 3-4"; removed last heat |
| 15b | Heat at the start line is removed | "No carts need to move"; heads-up says the heat is removed and racing stops |
| 16 | `no_gaps` | Inline message, action bar hidden |
| 17 | Apply | Sends `send_broadcast: 0`, lands on `coordinator.php?pf_committed=1` |
| 18 | Apply + Announce | Sends `send_broadcast: 1` |
| 19 | Discard | Returns to the coordinator page with no AJAX call |
| 20 | Undo pulse | `?pf_committed=1` pulses the Undo button and is stripped from the URL |

Run with:
```bash
node testing/puppeteer/pull-forward-test.js http://localhost/derbynet
```

### Simulator

`testing/simulator/lib/verifier.py` fails a run if any applied pull-forward move changes lanes (check `pullforward_moves_stay_in_lane`). `python3 testing/simulator/selftest.py` covers the check offline.
