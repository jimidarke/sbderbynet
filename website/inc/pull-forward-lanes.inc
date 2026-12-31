<?php
// Pull-forward lane logic: close the gap a withdrawn racer leaves.
//
// Carts wait in the staging area in lane rows, packed in with parents and
// volunteers, and can only roll straight ahead.  So a gap is closed by that
// lane's own queue rolling forward:
//
//   - a gap is only ever filled from the SAME lane;
//   - by the nearest cart behind it (nobody passes anybody);
//   - if nobody is behind it, the lane stays empty.
//
// These are pure functions: no database, no includes.  ScheduleAdjuster wraps
// them, and testing/test-pull-forward-lanes.php exercises them directly.
// See docs/PULL_FORWARD.md.

// Close up the lanes after $dropout_racerid withdraws.
//
//   $chart            every heat of the round, raced ones included, each an
//                     array of one racerid (or null for an empty slot) per lane
//   $raced            one boolean per heat: true if it already has results.
//                     Raced heats are never changed, but they are read when
//                     checking whether a kid has only just raced.
//   $min_turnaround   a moved kid is flagged when the move leaves them fewer
//                     than this many heats from another of their runs
//
// Returns an array.  Heats and lanes in it are 1-based:
//   chart          the new chart (heats at the end that became empty are gone)
//   moves          gap_heat, gap_lane, pulled_racerid, source_heat, source_lane
//   empty          heat, lane: slots this withdrawal leaves empty
//   blocked        heat, lane, racerid, behind_heat: the cart behind could not
//                  move up because that racer is already in the gap's heat
//   removed_heats  heats at the end of the round that are now completely empty
//   warnings       kids moved too close to another of their runs
//   gap_heats      the heats the dropout was taken out of
function pull_forward_close_lanes($chart, $raced, $dropout_racerid, $min_turnaround) {
  $before = $chart;
  $nheats = count($chart);
  $moves = array();
  $empty = array();
  $blocked = array();
  $gap_heats = array();

  // 1. Take the dropout out of every heat that is still to race.
  $queue = array();
  for ($h = 0; $h < $nheats; ++$h) {
    if ($raced[$h]) continue;
    foreach ($chart[$h] as $lane => $racer) {
      if ($racer !== null && $racer == $dropout_racerid) {
        $chart[$h][$lane] = null;
        $queue[] = array($h, $lane);
        $gap_heats[] = $h + 1;
      }
    }
  }
  $gap_heats = array_values(array_unique($gap_heats));

  // 2. Close each gap from the same lane, soonest gap first.  The slot a cart
  //    leaves becomes the next gap, so the lane rolls forward to its end.
  while (!empty($queue)) {
    usort($queue, function($a, $b) {
      return $a[0] != $b[0] ? $a[0] - $b[0] : $a[1] - $b[1];
    });
    list($h, $lane) = array_shift($queue);

    $behind = null;
    for ($k = $h + 1; $k < $nheats; ++$k) {
      if (!$raced[$k] && $chart[$k][$lane] !== null) {
        $behind = $k;
        break;
      }
    }

    if ($behind === null) {
      $empty[] = array('heat' => $h + 1, 'lane' => $lane + 1);
      continue;
    }

    $racer = $chart[$behind][$lane];
    if (in_array($racer, $chart[$h], true)) {
      // They cannot race two lanes at once, and nobody goes around them.
      $blocked[] = array('heat' => $h + 1, 'lane' => $lane + 1,
                         'racerid' => $racer, 'behind_heat' => $behind + 1);
      $empty[] = array('heat' => $h + 1, 'lane' => $lane + 1);
      continue;
    }

    $chart[$h][$lane] = $racer;
    $chart[$behind][$lane] = null;
    $moves[] = array('gap_heat' => $h + 1, 'gap_lane' => $lane + 1,
                     'pulled_racerid' => $racer,
                     'source_heat' => $behind + 1, 'source_lane' => $lane + 1);
    $queue[] = array($behind, $lane);
  }

  // 3. Heats at the end of the round with nobody left in them just go away.
  $removed_heats = array();
  while ($nheats > 0 && !$raced[$nheats - 1]
         && count(array_filter($chart[$nheats - 1], function($r) { return $r !== null; })) == 0) {
    array_pop($chart);
    $removed_heats[] = $nheats;
    --$nheats;
  }
  sort($removed_heats);
  $empty = array_values(array_filter($empty, function($e) use ($nheats) {
    return $e['heat'] <= $nheats;
  }));
  usort($empty, function($a, $b) {
    return $a['heat'] != $b['heat'] ? $a['heat'] - $b['heat'] : $a['lane'] - $b['lane'];
  });

  // 4. Flag kids the move leaves too close to another of their runs: they may
  //    not be back up the hill in time.  Only when the move made it worse.
  $warnings = array();
  $seen = array();
  foreach ($moves as $m) {
    $racer = $m['pulled_racerid'];
    $lane = $m['gap_lane'] - 1;
    $placed = $m['gap_heat'] - 1;
    $after = pull_forward_nearest_other_run($chart, $racer, $placed, $lane);
    if ($after === null || $after['distance'] >= $min_turnaround) continue;
    $was = pull_forward_nearest_other_run($before, $racer, $m['source_heat'] - 1, $lane);
    if ($was !== null && $after['distance'] >= $was['distance']) continue;

    $first = min($placed, $after['heat']) + 1;
    $second = max($placed, $after['heat']) + 1;
    $key = "$racer:$first:$second";
    if (isset($seen[$key])) continue;
    $seen[$key] = true;

    $warnings[] = array(
      'type' => $after['distance'] == 1 ? 'consecutive' : 'gap-too-tight',
      'racerid' => $racer,
      'heats' => array($first, $second),
      'gap' => $after['distance'],
      'min_heat_gap' => $min_turnaround,
      'placed_heat' => $placed + 1,
      'other_heat' => $after['heat'] + 1);
  }

  return array('chart' => $chart,
               'moves' => $moves,
               'empty' => $empty,
               'blocked' => $blocked,
               'removed_heats' => $removed_heats,
               'warnings' => $warnings,
               'gap_heats' => $gap_heats);
}

// The racer's nearest run other than the one at ($heat, $lane), 0-based, as
// array('distance' => heats apart, 'heat' => 0-based heat), or null if that is
// their only run.  On a tie the earlier heat wins: that is the run they are
// coming back from.
function pull_forward_nearest_other_run($chart, $racerid, $heat, $lane) {
  $best = null;
  foreach ($chart as $h => $slots) {
    foreach ($slots as $l => $racer) {
      if ($racer !== $racerid) continue;
      if ($h == $heat && $l == $lane) continue;
      $distance = abs($h - $heat);
      if ($best === null || $distance < $best['distance']) {
        $best = array('distance' => $distance, 'heat' => $h);
      }
    }
  }
  return $best;
}

// One entry per lane in use, for the coordinator's Apply screen:
//   lane, changed
// and when changed:
//   from_heat   the first heat in that lane that changes
//   carts       how many carts roll forward
//   shift_min, shift_max   how many heats they move up (normally 1 and 1)
//   next_up     racerid, to_heat, from_heat: the first cart that moves
// $lane_mask has a bit set for each lane that is switched off.
function pull_forward_lane_summary($moves, $nlanes, $lane_mask) {
  $by_lane = array();
  foreach ($moves as $m) {
    $by_lane[$m['gap_lane']][] = $m;
  }

  $summary = array();
  for ($lane = 1; $lane <= $nlanes; ++$lane) {
    if (($lane_mask & (1 << ($lane - 1))) != 0) continue;
    if (empty($by_lane[$lane])) {
      $summary[] = array('lane' => $lane, 'changed' => false);
      continue;
    }

    $first = null;
    $shift_min = null;
    $shift_max = null;
    foreach ($by_lane[$lane] as $m) {
      $shift = $m['source_heat'] - $m['gap_heat'];
      if ($shift_min === null || $shift < $shift_min) $shift_min = $shift;
      if ($shift_max === null || $shift > $shift_max) $shift_max = $shift;
      if ($first === null || $m['gap_heat'] < $first['gap_heat']) $first = $m;
    }

    $summary[] = array(
      'lane' => $lane,
      'changed' => true,
      'from_heat' => $first['gap_heat'],
      'carts' => count($by_lane[$lane]),
      'shift_min' => $shift_min,
      'shift_max' => $shift_max,
      'next_up' => array('racerid' => $first['pulled_racerid'],
                         'to_heat' => $first['gap_heat'],
                         'from_heat' => $first['source_heat']));
  }
  return $summary;
}

// The staging announcement shown on the kiosks: one sentence per changed lane,
// soonest first.  Pinny numbers only, never names.  $pinny_by_racerid maps a
// racerid to the pinny as it should be displayed.  Empty string if no lane
// changed.
function pull_forward_announcement($lane_summary, $pinny_by_racerid) {
  $changed = array_values(array_filter($lane_summary, function($s) {
    return $s['changed'];
  }));
  usort($changed, function($a, $b) {
    return $a['from_heat'] != $b['from_heat']
        ? $a['from_heat'] - $b['from_heat'] : $a['lane'] - $b['lane'];
  });

  $sentences = array();
  foreach ($changed as $s) {
    $text = 'Lane ' . $s['lane'] . ': '
          . ($s['shift_max'] == 1 ? 'roll forward one spot' : 'roll forward')
          . ' from Heat ' . $s['from_heat'];
    $racerid = $s['next_up']['racerid'];
    if (isset($pinny_by_racerid[$racerid])) {
      $text .= ' (#' . $pinny_by_racerid[$racerid]
             . ' now Heat ' . $s['next_up']['to_heat'] . ')';
    }
    $sentences[] = $text . '.';
  }
  return implode(' ', $sentences);
}
