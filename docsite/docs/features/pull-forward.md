# Pull-Forward

Handle mid-event driver withdrawals by rolling each lane's queue forward to close the gap.

=== "Operator quick-card"

    ## When to use it

    Whenever a kid won't race their remaining heats. An empty lane on a 3-lane track is a wasted run.

    ## What it does

    Each lane the kid was due in **rolls forward one spot**. The carts behind the gap in that lane move up one heat, and the empty spot ends up at the end of that lane's queue.

    - **Nobody changes lanes.** Carts only roll straight ahead.
    - **Nobody passes anybody.** The order within each lane stays the same.
    - Lanes the kid was not due in do not change at all.
    - Heat numbers do not change and racing is not paused. (One exception: if the heat at the start line ends up with nobody in it, see "Heads up".)

    ## Trigger it

    1. On the **coordinator page**, in the running round's control block, tap **Pull Forward…**. This opens the dedicated `pull-forward.php` page.
    2. The page lists racers in the running round who still have unraced heats, sorted by car number, with a badge showing how many heats each racer still has.
    3. Tap the row of the racer who is dropping out. Server-side simulation (dry-run) runs and renders inline below the roster.
    4. Review, then tap an action button.

    ![Pull-forward operator page — TODO screenshot](../images/placeholder-pullforward-operator.png)

    ## The Apply screen

    Read it top to bottom:

    - **Withdrawing**: the kid's name and pinny, and how many runs they had left.
    - **Tell staging**: one row per lane. Either "no change", or "rolls forward one spot from Heat N" with the first cart that moves and how many carts move. This is what you say to the staging volunteers.
    - **Heads up** (only when there is something to flag):
        - *Heat N is at the start line now* — the change touches the heat that is about to race.
        - *#pinny is now in Heat A, N heats after their Heat B run* — that kid may not be back up the hill in time. They are still moved up; ask a volunteer to hurry that cart back, or hold the heat for them.
        - *Lane L stays empty in Heat N* — the cart behind is already in that heat, so it cannot move up.
        - *Heat N is at the start line now and nobody is left in it* — the last kid in that heat is withdrawing. The heat is removed and **racing stops**. After Apply, pick what races next on the coordinator page.
    - **Next heats after this change**: the next six heats, one column per lane, with every changed spot highlighted and marked "was Heat N". If none of them change it says so in one line.
    - **Empty lanes after this change**: where the empty spots end up. If the kid had a run left in every lane, the last heat is removed and the round ends one heat sooner.
    - **Every change**: tap to open the full kid-by-kid list.
    - **Apply + Announce shows this on every kiosk**: the exact announcement.
    - A note: applying un-checks inspection for the withdrawn kid, so they can't be rescheduled by mistake, and which heat Undo works until.

    Tap a different racer at any time to re-simulate; nothing commits until **Apply**.

    Three sticky buttons:

    - **Apply** — commit and return to coordinator page.
    - **Apply + Announce** — commit *and* show the announcement on all kiosk displays for 30 s, for example *"Lane 2: roll forward one spot from Heat 5 (#0435 now Heat 5)."* Pinny numbers only, never names.
    - **Discard** — return without changes.

    After Apply, the coordinator page briefly highlights **Undo Pull Forward** so you can verify and revert if surprised.

    ## Undo

    Available until the first changed heat is raced; the Apply screen names that heat ("Undo works until Heat 5 is raced"). Heats before it can be raced without losing Undo. Once a changed heat is raced, the button **disappears silently**. After that, use the **Add Latecomer / reschedule** flow (`inject_new_racer`) if a kid changes their mind.

    ## When pull-forward isn't the right tool

    | Situation | Use instead |
    |---|---|
    | Racer at the start line, refuses to go, heat about to run | **DNF** the heat, then pull-forward their *future* heats |
    | Pre-event dropout (no heats run) | Standard `racer.dropout` — full reschedule is cleaner |
    | Last heat of the round | Nothing can move; tap Apply to record the withdrawal, or use DNF |
    | Pull-forward page errors / unreachable | DevTools on coordinator.php → call `showPullForwardModal(<racerid>, <roundid>)` — deprecated modal retained one release as fallback |

    ## Pre-event quick checks

    - Open the coordinator page on the operator tablet in **portrait**. Confirm **Pull Forward…** appears in the running round's control block once a heat has been raced.
    - Tap it. Confirm `pull-forward.php` loads, lists the roster sorted by car number, and tap targets are large enough for one-thumb operation.
    - Pick a test racer; confirm the Apply screen renders inline and every changed lane says "rolls forward". Tap **Apply + Announce** and confirm: you land back on the coordinator page, the schedule reflects the move, **Undo Pull Forward** pulses briefly, the staging kiosk shows the same words the Apply screen showed.
    - Race the heat the Apply screen named for Undo; confirm the undo button disappears.

    ## If something goes wrong

    1. **Pull Forward… button missing** — round isn't the running round, or all heats raced. Select round, ensure at least one unraced heat remains.
    2. **"No active round"** — set a round on the coordinator page first.
    3. **"No remaining heats" inline message** — selected racer has no unraced heats. Pick a different one.
    4. **Apply error banner** — schedule was NOT changed. Retry. Persists ⇒ deprecated-modal fallback (devtools).
    5. **Undo failed with `has_results`** — at least one changed heat already raced; can't undo. Treat the new schedule as authoritative.
    6. **Broadcast didn't appear on kiosks** — kiosk poller stalled. Re-trigger via broadcast tool or announce verbally. The schedule change itself is applied. (If nothing could move, no announcement is sent.)

=== "Technical reference"

    ## Why this exists

    This is a kids' race. Kids get sick, scared, show up late, or just don't want to race. The schedule is generated after check-in with only present racers, but things change between scheduling and racing. An empty lane on a 3-lane track is a wasted run and looks bad. Pull-forward closes the gap a withdrawn kid leaves, so the empty lane ends up at the end of the round instead of in the next heat.

    ## The staging area decides how it works

    Carts wait in the staging area in lane rows, one queue per lane, packed in with parents and volunteers. A cart rolls straight ahead and has very little steering. It cannot move sideways into another lane's queue, and it cannot get past the cart in front of it. So:

    1. **A gap is only filled from the same lane.** Nobody changes lanes, ever.
    2. **By the nearest cart behind it.** Nobody passes anybody.
    3. **If nobody is behind it, the lane stays empty.** Nobody is brought across from another lane.

    ## How it works

    Bob withdraws. He was due in Heat 5, Lane 2:

    ```
    BEFORE                               AFTER

            Lane 1  Lane 2  Lane 3               Lane 1  Lane 2   Lane 3
    Heat 5  John    Bob     Sally        Heat 5  John    Justin   Sally    <-- Justin rolls up
    Heat 6  Maria   Justin  Kim          Heat 6  Maria   Alex     Kim      <-- Alex rolls up
    Heat 7  Derek   Alex    Lisa         Heat 7  Derek   Tony     Lisa     <-- Tony rolls up
    Heat 8  Pat     Tony    Sam          Heat 8  Pat     (empty)  Sam      <-- the gap ends up here
    ```

    Lane 2 rolled forward one spot. Lanes 1 and 3 did not change. Every kid keeps the same number of runs and the same lanes. Heat numbers do not change and racing is not paused (except UC-11). If the kid had a run left in every lane, the last heat is left empty and is removed.

    ## Algorithm (4 steps)

    `pull_forward_close_lanes()` in `website/inc/pull-forward-lanes.inc`: pure functions, no database.

    1. **Take the dropout out** of every heat still to race. Each removal is a gap at (heat, lane). Raced heats are never changed.
    2. **Close each gap from its own lane**, soonest first. For a gap at `(Heat H, Lane L)`, find the nearest later unraced heat with a cart in Lane L:
        - nobody behind: the slot stays empty;
        - that kid is already in Heat H: the slot stays empty and nothing behind it moves;
        - otherwise move that cart up; its old slot is the next gap.
    3. **Drop empty heats at the end** of the round. Heats in the middle are never removed and heats are never renumbered. `squeeze_out_byes()` is not called.
    4. **Flag kids who have only just raced.** For each moved kid, compare the distance to their nearest other run before and after (raced heats count). Flag when the new distance is under `min(3, Classes.min_heat_gap)` and the move made it worse. A class with `min_heat_gap = 0` is flagged for back-to-back only. Flagged kids are still moved.

    ## Use cases

    - **UC-1 Mid-event dropout** (primary): each lane the kid was due in rolls forward; the empty slot ends up at the end of that lane.
    - **UC-2 Dropout with partial results**: only unraced heats affected. Completed results immutable.
    - **UC-3 Multiple dropouts**: each pull-forward is a separate operation; the second sees the first's modified state. Undo covers the most recent one.
    - **UC-4 Nobody behind the gap**: that lane stays empty in that heat; nobody is brought across from another lane.
    - **UC-5 Final-heat dropout**: nothing can move; Apply records the withdrawal and no announcement is sent.
    - **UC-6 Racer returns**: undo if no affected heat ran yet; otherwise use Add Latecomer.
    - **UC-7 Start-line refusal**: not practical to pull-forward in seconds — DNF the heat, then pull-forward future heats. If the change does touch the heat at the start line, the Apply screen says so.
    - **UC-8 Pre-event dropout**: prefer `handle_racer_dropout()` (full reschedule with optimal weighting). Pull-forward is for mid-event.
    - **UC-9 Dropout with broadcast**: **Apply + Announce** sends a 30-second kiosk broadcast, one sentence per changed lane, pinny numbers only.
    - **UC-10 Cart behind is already in that heat** (tiny groups): the lane stays empty in that heat and nothing behind it moves.
    - **UC-11 Last kid in the heat at the start line withdraws**: that heat is removed, racing is turned off, and the current heat is left on the last heat the round still has (`stops_racing` in the response).

    ## Fairness

    - Race counts stay the same for every racer.
    - Lane assignments never change, so every kid still runs each lane exactly as scheduled.
    - Rest between runs can get one heat shorter for the carts that roll forward. The Apply screen flags the tight cases.
    - A full reschedule would give better spacing on paper, but would move carts between lanes in the staging area, which does not work physically.

    ## Undo

    Every pull-forward stores a snapshot of the unraced chart before changes. The Undo button restores the original schedule. Available **until** any affected heat records results (`finishtime` or `finishplace`): in practice, until the first changed heat is raced (`undo_until_heat` in the response). Heats that were not affected can be raced without losing Undo, and Undo leaves them and their results alone. Undo also restores the dropout racer's `passedinspection` flag.

    ## Not covered

    - The **Add Latecomer / reschedule** flow still uses `squeeze_out_byes()` and can still relocate a whole heat.
    - The **deprecated modal** on `coordinator.php` still shows the old move table, without the lane summary.

    ## Files

    | File | Role |
    |---|---|
    | `website/inc/pull-forward-lanes.inc` | The lane logic: `pull_forward_close_lanes()`, lane summary, announcement. Pure functions |
    | `website/inc/schedule-adjuster.inc` | `ScheduleAdjuster` class: `pull_forward()` wrapper, snapshot |
    | `website/ajax/action.schedule.pullforward.inc` | AJAX: dry-run preview and execute |
    | `website/ajax/action.schedule.pullforward.undo.inc` | AJAX: undo |
    | `website/pull-forward.php` | Dedicated operator page (primary entry) |
    | `website/js/pull-forward.js` | Page logic |
    | `website/css/pull-forward.css` | Portrait-tablet styling, sticky action bar |
    | `website/coordinator.php` | Deprecated modal HTML (one-release fallback) |
    | `website/js/coordinator-controls.js` | Deprecated modal helpers + `undoPullForward()` |
    | `website/js/coordinator-poll.js` | Entry + Undo button rendering |
    | `website/inc/events.inc` | `EVENT_PULL_FORWARD` (501), `EVENT_PULL_FORWARD_UNDO` (502) |
    | `testing/test-pull-forward-lanes.php` | Offline unit test of the lane logic |
    | `testing/test-pull-forward.sh` | Integration test suite (13 scenarios) |
    | `testing/puppeteer/pull-forward-test.js` | Puppeteer UI test suite (20 scenarios) |

    ## API

    ### `schedule.pullforward` (POST)

    | Parameter | Required | Description |
    |---|---|---|
    | `roundid` | yes | Round to operate on |
    | `dropout_racerid` | yes | Racer being removed |
    | `dry-run` | no | If truthy, return preview without committing |
    | `send_broadcast` | no | If truthy, send staging announcement on execute |
    | `trace` | no | If truthy, include algorithm trace |

    Response: `proposal` with `dropout`, `moves[]` (`gap_lane` always equals `source_lane`), `trailing_byes[]`, `warnings[]`, `heats_affected`, plus `lanes[]` (per-lane summary), `upcoming[]` (next 6 heats after the change), `current_heat`, `touches_current_heat`, `stops_racing`, `blocked[]`, `removed_heats[]`, `undo_until_heat`, and `announcement` (the exact kiosk text). On execute, `undo_available: true`. A dry run and an execute against the same chart return the same `proposal`.

    ### `schedule.pullforward.undo` (POST)

    | Parameter | Required | Description |
    |---|---|---|
    | `roundid` | yes | Round to restore |

    Fails with `has_results` if any affected heat recorded results since the pull-forward.

    ## Test scenarios

    **Unit** (`testing/test-pull-forward-lanes.php`): the real lane logic, offline — one gap, one gap per lane (last heat removed), a 73-heat round with no lane changes, nobody behind, cart behind already in that heat, empty slot behind, just-raced warnings, lane summary, announcement.

    **Integration** (`testing/test-pull-forward.sh`): 13 scenarios — dry-run preview (every move stays in its lane), execute, undo, broadcast equals the previewed announcement, already-removed, undo-after-results, sequential dropouts, minimal racers, permission check, dry-run equals execute, next-up heat stays put, undo after an untouched heat raced, heat at the start line removed (racing stops).

    **UI** (`testing/puppeteer/pull-forward-test.js`): 20 scenarios — 1–11b the deprecated modal; 12–20 the page (entry button, empty state, Apply screen, re-select, `no_gaps`, Apply, Apply + Announce, Discard, undo pulse).

    **Simulator** (`testing/simulator/lib/verifier.py`): a run fails if any applied move changes lanes.

    Run:

    ```bash
    php testing/test-pull-forward-lanes.php
    ./testing/test-pull-forward.sh http://localhost:8080
    node testing/puppeteer/pull-forward-test.js http://localhost/derbynet
    ```
