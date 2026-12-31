<?php
// Offline unit test for the pull-forward lane logic.
//
// Exercises the REAL website/inc/pull-forward-lanes.inc (pure functions, no
// database), so there is no hand-copied logic to drift out of step.
//
//   Run:  php testing/test-pull-forward-lanes.php
//   Exit: 0 = all checks pass, 1 = a check failed.
//
// The rule under test: a gap left by a withdrawn racer is closed by that
// lane's queue rolling forward.  Nobody changes lanes and nobody passes
// anybody.  See docs/PULL_FORWARD.md.

error_reporting(E_ALL);

$inc = dirname(__DIR__) . '/website/inc/pull-forward-lanes.inc';
if (!is_file($inc)) {
  echo "  FAIL  website/inc/pull-forward-lanes.inc does not exist\n";
  exit(1);
}
require_once($inc);

$pass = 0;
$fail = 0;

function check($cond, $label) {
  global $pass, $fail;
  if ($cond) { echo "  PASS  $label\n"; ++$pass; }
  else       { echo "  FAIL  $label\n"; ++$fail; }
}

// A rotation chart: $n racers (ids 1..$n) on 3 lanes, $n heats, each racer
// running each lane once.  Heat $h (0-based) is
//   [ h+1, ((h+$a) % n)+1, ((h+$b) % n)+1 ].
function rotation_chart($n, $a, $b) {
  $chart = array();
  for ($h = 0; $h < $n; ++$h) {
    $chart[] = array($h + 1, (($h + $a) % $n) + 1, (($h + $b) % $n) + 1);
  }
  return $chart;
}

// $raced_count leading heats have results.
function raced_flags($nheats, $raced_count) {
  $raced = array();
  for ($h = 0; $h < $nheats; ++$h) {
    $raced[] = $h < $raced_count;
  }
  return $raced;
}

// For each racer: the sorted list of lanes (1-based) they run in.
function lanes_by_racer($chart) {
  $out = array();
  foreach ($chart as $heat) {
    foreach ($heat as $lane => $racer) {
      if ($racer === null) continue;
      $out[$racer][] = $lane + 1;
    }
  }
  foreach ($out as &$lanes) { sort($lanes); }
  ksort($out);
  return $out;
}

// Checks that hold for every pull-forward, whatever the chart.
function check_invariants($label, $before, $raced, $dropout, $result) {
  $after = $result['chart'];

  $raced_same = true;
  foreach ($raced as $h => $was_raced) {
    if ($was_raced && $after[$h] !== $before[$h]) $raced_same = false;
  }
  check($raced_same, "$label: heats that already raced are untouched");

  $no_dup = true;
  foreach ($after as $heat) {
    $present = array_values(array_filter($heat, function($r) { return $r !== null; }));
    if (count($present) != count(array_unique($present))) $no_dup = false;
  }
  check($no_dup, "$label: no racer appears twice in a heat");

  $same_lane = true;
  foreach ($result['moves'] as $m) {
    if ($m['gap_lane'] != $m['source_lane']) $same_lane = false;
  }
  check($same_lane, "$label: every move stays in its own lane");

  $forward = true;
  foreach ($result['moves'] as $m) {
    if ($m['source_heat'] <= $m['gap_heat']) $forward = false;
  }
  check($forward, "$label: every move is to an earlier heat");

  // Everyone but the dropout keeps exactly the lanes they were scheduled in.
  $lanes_before = lanes_by_racer($before);
  $lanes_after  = lanes_by_racer($after);
  $dropout_unraced_gone = true;
  foreach ($after as $h => $heat) {
    if (!$raced[$h] && in_array($dropout, $heat, true)) $dropout_unraced_gone = false;
  }
  check($dropout_unraced_gone, "$label: the dropout is out of every unraced heat");
  unset($lanes_before[$dropout], $lanes_after[$dropout]);
  check($lanes_before === $lanes_after,
        "$label: every other racer keeps the same run count and the same lanes");
}

// ---------------------------------------------------------------------------
echo "--- one gap: the lane rolls forward one heat ---\n";
// 12 racers.  Racer 1 runs heat 1 lane 1, heat 5 lane 3, heat 9 lane 2.
// Heats 1-5 have raced, so only the heat 9 lane 2 run is left.
$chart = rotation_chart(12, 4, 8);
$raced = raced_flags(12, 5);
$r = pull_forward_close_lanes($chart, $raced, 1, 3);
check_invariants('one gap', $chart, $raced, 1, $r);
check($r['moves'] === array(
        array('gap_heat' => 9,  'gap_lane' => 2, 'pulled_racerid' => 2, 'source_heat' => 10, 'source_lane' => 2),
        array('gap_heat' => 10, 'gap_lane' => 2, 'pulled_racerid' => 3, 'source_heat' => 11, 'source_lane' => 2),
        array('gap_heat' => 11, 'gap_lane' => 2, 'pulled_racerid' => 4, 'source_heat' => 12, 'source_lane' => 2),
      ), 'one gap: the three carts behind each move up one heat, in order');
check($r['empty'] === array(array('heat' => 12, 'lane' => 2)),
      'one gap: the empty slot ends up at the back of that lane');
check($r['removed_heats'] === array(), 'one gap: no heat is removed');
check($r['blocked'] === array(), 'one gap: nothing is blocked');
check($r['warnings'] === array(), 'one gap: no warning when everyone stays 3+ heats apart');
check($r['gap_heats'] === array(9), 'one gap: reports the heat the dropout left');
check($r['chart'][8] === array(9, 2, 5), 'one gap: heat 9 keeps lanes 1 and 3 as they were');

// ---------------------------------------------------------------------------
echo "\n--- one gap in each lane: the last heat disappears ---\n";
// Racer 7 runs heat 3 lane 2, heat 7 lane 1, heat 11 lane 3.  Heats 1-2 raced.
$chart = rotation_chart(12, 4, 8);
$raced = raced_flags(12, 2);
$r = pull_forward_close_lanes($chart, $raced, 7, 3);
check_invariants('three gaps', $chart, $raced, 7, $r);
check($r['removed_heats'] === array(12), 'three gaps: the now-empty last heat is removed');
check(count($r['chart']) == 11, 'three gaps: the round is one heat shorter');
check($r['empty'] === array(), 'three gaps: no empty lane is left behind');
$all_full = true;
foreach ($r['chart'] as $heat) {
  if (in_array(null, $heat, true)) $all_full = false;
}
check($all_full, 'three gaps: every remaining heat is full');
check($r['gap_heats'] === array(3, 7, 11), 'three gaps: reports all three heats the dropout left');
// The heat that is next to race keeps its line-up: nobody is sent to the back.
check($r['chart'][2][0] === 3 && $r['chart'][2][2] === 11,
      'three gaps: the next heat to race keeps its other two carts');

// ---------------------------------------------------------------------------
echo "\n--- a full-size round: nobody changes lanes ---\n";
// Shaped like the recorded simulator run: 73 heats, 36 raced, and a racer
// with two runs left.  The old algorithm moved 8 kids across lanes here.
$chart = rotation_chart(73, 24, 49);
$raced = raced_flags(73, 36);
// Racer 60: lane 1 heat 60, lane 2 heat 36 (raced), lane 3 heat 11 (raced)...
// pick a racer by inspection so that exactly two runs are still to come.
$dropout = null;
for ($cand = 1; $cand <= 73 && $dropout === null; ++$cand) {
  $left = 0;
  for ($h = 36; $h < 73; ++$h) {
    if (in_array($cand, $chart[$h], true)) ++$left;
  }
  if ($left == 2) $dropout = $cand;
}
$r = pull_forward_close_lanes($chart, $raced, $dropout, 3);
check($dropout !== null, 'full-size: found a racer with two runs left');
check_invariants('full-size', $chart, $raced, $dropout, $r);
$one_heat = true;
foreach ($r['moves'] as $m) {
  if ($m['source_heat'] - $m['gap_heat'] != 1) $one_heat = false;
}
check($one_heat, 'full-size: every cart moves up exactly one heat');
check(count($r['moves']) > 20, 'full-size: the gaps roll all the way to the end of the round');
check(count($r['empty']) == 2, 'full-size: two runs withdrawn leave two empty slots');
$at_the_back = true;
foreach ($r['empty'] as $e) {
  if ($e['heat'] != 73) $at_the_back = false;
}
check($at_the_back, 'full-size: both empty slots are in the last heat');

// ---------------------------------------------------------------------------
echo "\n--- nobody behind the gap: the lane stays empty ---\n";
// Heats 1-11 raced.  Heat 12 is [12, 4, 8]; racer 4 withdraws.
$chart = rotation_chart(12, 4, 8);
$raced = raced_flags(12, 11);
$r = pull_forward_close_lanes($chart, $raced, 4, 3);
check_invariants('nobody behind', $chart, $raced, 4, $r);
check($r['moves'] === array(), 'nobody behind: nobody is moved');
check($r['empty'] === array(array('heat' => 12, 'lane' => 2)),
      'nobody behind: the slot is reported empty');
check($r['chart'][11] === array(12, null, 8),
      'nobody behind: no cart is brought over from another lane');

// A gap with carts later in OTHER lanes only: still no sideways pull.
$chart = array(
  array(1, 2, 3),      // heat 1 (raced)
  array(4, 5, 6),      // heat 2  <- racer 6 withdraws from lane 3
  array(7, 8, null),   // heat 3: lanes 1 and 2 have carts, lane 3 has none
);
$raced = array(true, false, false);
$r = pull_forward_close_lanes($chart, $raced, 6, 3);
check($r['moves'] === array() && $r['chart'][2] === array(7, 8, null),
      'nobody behind: carts in other lanes of later heats are left alone');

// ---------------------------------------------------------------------------
echo "\n--- the cart behind is already in that heat: lane stays empty ---\n";
$chart = array(
  array(1, 2, 3),    // heat 1 (raced)
  array(4, 5, 9),    // heat 2  <- racer 9 withdraws from lane 3
  array(6, 7, 4),    // heat 3: lane 3 is racer 4, who is already in heat 2
  array(8, 1, 2),    // heat 4
);
$raced = array(true, false, false, false);
$r = pull_forward_close_lanes($chart, $raced, 9, 3);
check_invariants('blocked', $chart, $raced, 9, $r);
check($r['moves'] === array(), 'blocked: nobody is moved');
check($r['blocked'] === array(
        array('heat' => 2, 'lane' => 3, 'racerid' => 4, 'behind_heat' => 3)),
      'blocked: reports who is in the way and where');
check($r['empty'] === array(array('heat' => 2, 'lane' => 3)),
      'blocked: the slot is reported empty');
check($r['chart'][2] === array(6, 7, 4) && $r['chart'][3] === array(8, 1, 2),
      'blocked: nobody goes around; the heats behind are unchanged');

// ---------------------------------------------------------------------------
echo "\n--- an empty slot behind the gap: the next cart closes up ---\n";
$chart = array(
  array(1, 2, 3),       // heat 1 (raced)
  array(4, 5, 6),       // heat 2  <- racer 6 withdraws from lane 3
  array(7, 8, null),    // heat 3: lane 3 already empty
  array(9, 10, 11),     // heat 4
);
$raced = array(true, false, false, false);
$r = pull_forward_close_lanes($chart, $raced, 6, 3);
check_invariants('empty slot behind', $chart, $raced, 6, $r);
check($r['moves'] === array(
        array('gap_heat' => 2, 'gap_lane' => 3, 'pulled_racerid' => 11, 'source_heat' => 4, 'source_lane' => 3)),
      'empty slot behind: the next cart in the lane moves up two heats');
check($r['empty'] === array(array('heat' => 4, 'lane' => 3)),
      'empty slot behind: the slot it left is reported empty');

// ---------------------------------------------------------------------------
echo "\n--- just-raced warnings ---\n";
// Racer 5 raced heat 2.  Closing lane 3 moves them from heat 4 into heat 3:
// back-to-back with a heat that has ALREADY RACED.
$chart = array(
  array(1, 2, 3),      // heat 1 (raced)
  array(4, 5, 6),      // heat 2 (raced)
  array(7, 8, 9),      // heat 3  <- racer 9 withdraws from lane 3
  array(10, 11, 5),    // heat 4
  array(12, 13, 14),   // heat 5
);
$raced = array(true, true, false, false, false);
$r = pull_forward_close_lanes($chart, $raced, 9, 3);
check(count($r['moves']) == 2 && $r['moves'][0]['pulled_racerid'] === 5,
      'just raced: the kid is still moved up');
check(count($r['warnings']) == 1
      && $r['warnings'][0]['type'] === 'consecutive'
      && $r['warnings'][0]['racerid'] === 5
      && $r['warnings'][0]['heats'] === array(2, 3)
      && $r['warnings'][0]['placed_heat'] === 3
      && $r['warnings'][0]['other_heat'] === 2,
      'just raced: back-to-back with an already-raced heat is flagged');

// Two heats apart is still inside the 3-heat rule.
$chart = array(
  array(1, 5, 3),      // heat 1 (raced) - racer 5 ran here
  array(4, 2, 6),      // heat 2 (raced)
  array(7, 8, 9),      // heat 3  <- racer 9 withdraws from lane 3
  array(10, 11, 5),    // heat 4
);
$raced = array(true, true, false, false);
$r = pull_forward_close_lanes($chart, $raced, 9, 3);
check(count($r['warnings']) == 1
      && $r['warnings'][0]['type'] === 'gap-too-tight'
      && $r['warnings'][0]['gap'] === 2
      && $r['warnings'][0]['min_heat_gap'] === 3
      && $r['warnings'][0]['heats'] === array(1, 3),
      'just raced: two heats apart is flagged as too tight');

// The same chart for a class that only cares about back-to-back.
$r = pull_forward_close_lanes($chart, $raced, 9, 2);
check($r['warnings'] === array(),
      'just raced: a 2-heat rule does not flag two heats apart');

// Three heats apart is fine.
$chart = array(
  array(1, 5, 3),      // heat 1 (raced) - racer 5 ran here
  array(4, 2, 6),      // heat 2 (raced)
  array(12, 13, 14),   // heat 3
  array(7, 8, 9),      // heat 4  <- racer 9 withdraws from lane 3
  array(10, 11, 5),    // heat 5
);
$raced = array(true, true, false, false, false);
$r = pull_forward_close_lanes($chart, $raced, 9, 3);
check($r['warnings'] === array(), 'just raced: three heats apart is not flagged');

// A pair that was already back-to-back and gets LOOSER is not flagged.
$chart = array(
  array(1, 2, 3),      // heat 1 (raced)
  array(4, 5, 6),      // heat 2  <- racer 6 withdraws from lane 3
  array(7, 8, 30),     // heat 3: racer 30 lane 3 ...
  array(30, 9, 10),    // heat 4: ... and again lane 1, back-to-back as scheduled
);
$raced = array(true, false, false, false);
$r = pull_forward_close_lanes($chart, $raced, 6, 3);
check($r['chart'][1] === array(4, 5, 30), 'loosened pair: racer 30 moves up to heat 2');
check($r['warnings'] === array(),
      'loosened pair: no warning when the move gives the kid more room, not less');

// ---------------------------------------------------------------------------
echo "\n--- lane summary ---\n";
$moves = array(
  array('gap_heat' => 39, 'gap_lane' => 3, 'pulled_racerid' => 28, 'source_heat' => 40, 'source_lane' => 3),
  array('gap_heat' => 40, 'gap_lane' => 3, 'pulled_racerid' => 31, 'source_heat' => 41, 'source_lane' => 3),
  array('gap_heat' => 61, 'gap_lane' => 2, 'pulled_racerid' => 65, 'source_heat' => 62, 'source_lane' => 2),
);
$summary = pull_forward_lane_summary($moves, 3, 0);
check(count($summary) == 3, 'summary: one entry per lane');
check($summary[0] === array('lane' => 1, 'changed' => false),
      'summary: an untouched lane says so');
check($summary[2] === array(
        'lane' => 3, 'changed' => true, 'from_heat' => 39, 'carts' => 2,
        'shift_min' => 1, 'shift_max' => 1,
        'next_up' => array('racerid' => 28, 'to_heat' => 39, 'from_heat' => 40)),
      'summary: a changed lane gives the first heat, the cart count and who is next up');
check($summary[1]['from_heat'] === 61 && $summary[1]['carts'] === 1,
      'summary: each lane is summarised on its own');

// Lane 2 is switched off (mask bit 1): it is not listed at all.
$summary_masked = pull_forward_lane_summary($moves, 3, 2);
check(count($summary_masked) == 2
      && $summary_masked[0]['lane'] === 1 && $summary_masked[1]['lane'] === 3,
      'summary: a lane that is switched off is left out');

// ---------------------------------------------------------------------------
echo "\n--- kiosk announcement ---\n";
$pinny = array(28 => '0128', 65 => '0165');
check(pull_forward_announcement($summary, $pinny)
      === 'Lane 3: roll forward one spot from Heat 39 (#0128 now Heat 39). '
        . 'Lane 2: roll forward one spot from Heat 61 (#0165 now Heat 61).',
      'announcement: one sentence per changed lane, soonest first, pinny only');
check(pull_forward_announcement(pull_forward_lane_summary(array(), 3, 0), $pinny) === '',
      'announcement: nothing to say when nobody moves');
$two_up = pull_forward_lane_summary(array(
  array('gap_heat' => 2, 'gap_lane' => 3, 'pulled_racerid' => 28, 'source_heat' => 4, 'source_lane' => 3),
), 3, 0);
check(pull_forward_announcement($two_up, $pinny)
      === 'Lane 3: roll forward from Heat 2 (#0128 now Heat 2).',
      'announcement: does not say "one spot" when a cart moves further');

echo "\n$pass passed, $fail failed\n";
exit($fail > 0 ? 1 : 0);
