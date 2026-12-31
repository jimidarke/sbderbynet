# Pull-Forward — Race-Day Operator Card

A one-page reference for the coordinator. For mechanics and edge cases see
[PULL_FORWARD.md](PULL_FORWARD.md).

## When to use it

Use pull-forward whenever a kid won't race their remaining heats. An empty
lane on a 3-lane track is a wasted run.

## What it does

Each lane the kid was due in **rolls forward one spot**. The carts behind the
gap in that lane move up one heat, and the empty spot ends up at the end of
that lane's queue.

- **Nobody changes lanes.** Carts only roll straight ahead.
- **Nobody passes anybody.** The order within each lane stays the same.
- Lanes the kid was not due in do not change at all.
- Heat numbers do not change and racing is not paused. (One exception: if
  the heat at the start line ends up with nobody in it, see "Heads up".)

## How to trigger it

1. On the **coordinator page**, in the running round's control block, tap
   **Pull Forward…**. This opens the dedicated `pull-forward.php` page.
2. The page shows the **roster of racers with unraced heats remaining** in
   the running round, sorted by car number, with a badge showing how many
   heats each racer still has.
3. Tap the row of the racer who is dropping out. The page runs a server-side
   simulation (dry-run) and renders the result inline below the roster.
4. Review the simulation, then tap one of the action buttons at the bottom.

## The Apply screen

Read it top to bottom:

- **Withdrawing**: the kid's name and pinny, and how many runs they had left.
- **Tell staging**: one row per lane. Either "no change", or "rolls forward
  one spot from Heat N" with the first cart that moves and how many carts
  move. This is what you say to the staging volunteers.
- **Heads up** (only when there is something to flag):
    - *Heat N is at the start line now* — the change touches the heat that is
      about to race. Make sure the start crew knows.
    - *#pinny is now in Heat A, N heats after their Heat B run* — that kid may
      not be back up the hill in time. They are still moved up; ask a
      volunteer to hurry that cart back, or hold the heat for them.
    - *Lane L stays empty in Heat N* — the cart behind is already in that
      heat, so it cannot move up.
    - *Heat N is at the start line now and nobody is left in it* — the last
      kid in that heat is withdrawing. The heat is removed and **racing
      stops**. After Apply, pick what races next on the coordinator page.
- **Next heats after this change**: the next six heats, one column per lane,
  with every changed spot highlighted and marked "was Heat N". If none of
  them change it says so in one line, and staging has nothing to do yet.
- **Empty lanes after this change**: where the empty spots end up. If the
  kid had a run left in every lane, the last heat is removed and the round
  ends one heat sooner.
- **Every change**: tap to open the full kid-by-kid list.
- **Apply + Announce shows this on every kiosk**: the exact announcement.
- A note: applying un-checks inspection for the withdrawn kid, so they cannot
  be re-scheduled by mistake, and which heat Undo works until.

These are not blocking. You decide whether to apply.

You can tap a different racer at any time to re-simulate; nothing is
committed until you tap Apply.

Three buttons at the bottom (large, sticky):
- **Apply** — commits the changes and returns you to the coordinator page.
- **Apply + Announce** — commits *and* shows the announcement on all kiosk
  displays for 30 seconds, for example "Lane 2: roll forward one spot from
  Heat 5 (#0435 now Heat 5)." It uses pinny numbers only, never names.
- **Discard** — returns to the coordinator page without changes.

After Apply, the coordinator page briefly highlights the **Undo Pull
Forward** button so you can verify and revert if surprised.

## Undo

After Apply, an **Undo Pull Forward** button appears in the round controls.

**Undo is available** until the first changed heat is raced. The Apply
screen tells you which heat that is ("Undo works until Heat 5 is raced").
Heats before it can be raced without losing Undo. Once a changed heat is
raced, the button **disappears silently** — undo is no longer possible.
Hovering shows the same rule.

If a kid changes their mind after the undo window has closed, use the existing
**Add Latecomer / reschedule** flow (`inject_new_racer`) instead.

## When pull-forward isn't the right tool

| Situation | Use instead |
|---|---|
| Racer is at the start line, refuses to go, heat is about to run | **DNF** the heat, then pull-forward their *future* heats |
| Pre-event dropout (no heats run yet) | Standard `racer.dropout` — full reschedule is cleaner |
| Last heat of the round | Nothing can move; tap Apply to record the withdrawal, or use DNF |
| Pull-forward page errors / unreachable | Open browser devtools on coordinator.php and call `showPullForwardModal(<racerid>, <roundid>)` — the deprecated modal is retained one release as a fallback. |

## Quick checks before the event

- Open the coordinator page on the operator tablet in **portrait** orientation.
  Confirm the **Pull Forward…** button appears in the running round's control
  block once a heat has been raced.
- Tap it. Confirm `pull-forward.php` loads, lists the roster sorted by car
  number, and tap targets are large enough for one-thumb operation.
- Pick a test racer; confirm the Apply screen renders inline and every
  changed lane says "rolls forward". Tap **Apply + Announce** and confirm:
  (a) you land back on the coordinator page, (b) the schedule reflects the
  move, (c) the **Undo Pull Forward** button pulses briefly, (d) the staging
  kiosk shows the same words the Apply screen showed.
- Race the heat the Apply screen named for Undo; confirm the undo button
  disappears.

## If something goes wrong mid-event

1. **Pull Forward… button missing on coordinator** — the round may not be the
   running round, or all heats have already raced. Confirm the round is
   selected and at least one unraced heat remains.
2. **Page shows "No active round"** — set a round on the coordinator page
   first.
3. **"No remaining heats" inline message** — the selected racer has no unraced
   heats. Pick a different racer or hit the back button.
4. **Apply error banner** — schedule was NOT changed. Re-tap the racer and
   try Apply again. If it persists, fall back to the deprecated modal via
   devtools (see table above).
5. **Undo failed with "has_results"** — at least one changed heat already
   raced. You can't undo. Treat the new schedule as authoritative.
6. **Broadcast didn't appear on kiosks** — kiosk poller may be stalled.
   Re-trigger via the broadcast tool or just re-announce verbally. The
   schedule change itself is already applied. (If nothing could move, no
   announcement is sent: there is nothing for staging to do.)

## Files behind this (for the technical lead)

- `website/inc/pull-forward-lanes.inc` — the lane logic (same lane only)
- `website/inc/schedule-adjuster.inc` — `ScheduleAdjuster` wrapper and snapshots
- `website/ajax/action.schedule.pullforward.inc` — AJAX endpoint (dry-run + execute)
- `website/ajax/action.schedule.pullforward.undo.inc` — undo endpoint
- `website/pull-forward.php` — dedicated operator page (primary entry)
- `website/js/pull-forward.js` — page logic (selection, simulation, apply)
- `website/css/pull-forward.css` — portrait-tablet styling
- `website/js/coordinator-poll.js` — entry button render + undo button render
- `website/js/coordinator-controls.js` — deprecated modal helpers (one-release fallback)
- `testing/test-pull-forward-lanes.php` — offline unit test of the lane logic
- `testing/test-pull-forward.sh` — server tests (13 scenarios; Test 4 asserts the kiosk poll carries the same announcement the Apply screen showed, Test 10 asserts the preview equals what Apply does)
- `testing/puppeteer/pull-forward-test.js` — UI tests (20 scenarios; Tests 12–20 cover this page)
