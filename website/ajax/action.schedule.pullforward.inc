<?php

require_once('inc/schedule-adjuster.inc');
require_once('inc/events.inc');

// NOTE: this file MUST NOT use a bare `return;` at file scope. The dispatcher
// (`action.php:143`) does `if (!@include 'ajax/...') { json_failure('unrecognized', …) }`,
// and PHP's `include` returns NULL on a bare `return;` — `!NULL === true`,
// so the dispatcher overwrites our outcome with "unrecognized". Fall through
// to end-of-file via if/else-if/else instead.

// How many upcoming heats the Apply screen shows: roughly what is lined up in
// the staging area at any one time.
define('PULL_FORWARD_UPCOMING_HEATS', 6);

$roundid          = isset($_POST['roundid'])         ? intval($_POST['roundid'])         : 0;
$dropout_racerid  = isset($_POST['dropout_racerid']) ? intval($_POST['dropout_racerid']) : 0;
$dry_run          = isset($_POST['dry-run'])         && $_POST['dry-run'];
$send_broadcast   = isset($_POST['send_broadcast'])  && $_POST['send_broadcast'];
$trace            = isset($_POST['trace'])           && $_POST['trace'];

if (!have_permission(CONTROL_RACE_PERMISSION)) {
  json_not_authorized();
} else if (!$roundid || !$dropout_racerid) {
  json_failure('missing_params', 'Missing required parameters: roundid and dropout_racerid');
} else {
  // Check that the dropout racer actually has unraced heats in this round
  $unraced_count = read_single_value(
    'SELECT COUNT(*) FROM RaceChart'
    . ' WHERE roundid = :roundid AND racerid = :racerid'
    . ' AND finishtime IS NULL AND finishplace IS NULL',
    array(':roundid' => $roundid, ':racerid' => $dropout_racerid)
  );

  if ($unraced_count == 0) {
    json_failure('no_gaps', 'Racer has no unraced heats in this round to fill');
  } else {
    $adj = new ScheduleAdjuster($roundid, $trace);

    // Take a snapshot before changes for undo capability
    $snapshot_before = $adj->snapshot_unraced_chart();

    // Close the gaps: each lane's queue rolls forward.  There is no
    // squeeze_out_byes() here on purpose -- it dissolves the next heat to race
    // and sends those racers to the back.  See inc/pull-forward-lanes.inc.
    $adj->pull_forward($dropout_racerid);

    $moves         = $adj->get_pull_forward_moves();
    $trailing_byes = $adj->get_pull_forward_trailing_byes();
    $warnings      = $adj->get_pull_forward_warnings();
    $blocked       = $adj->get_pull_forward_blocked();
    $removed_heats = $adj->get_pull_forward_removed_heats();
    $gap_heats     = $adj->get_pull_forward_gap_heats();

    // Everybody in the round, looked up once.  (The dropout's rows are still in
    // RaceChart at this point, so the dropout is included.)
    $racers = array();
    $pinnies = array();
    $stmt = $db->prepare(
      'SELECT racerid, firstname, lastname, carnumber FROM RegistrationInfo'
      . ' WHERE racerid IN (SELECT racerid FROM RaceChart WHERE roundid = :roundid)');
    $stmt->execute(array(':roundid' => $roundid));
    foreach ($stmt as $row) {
      $racers[intval($row['racerid'])] = array(
        'racer_name' => $row['firstname'] . ' ' . $row['lastname'],
        'carnumber'  => $row['carnumber']);
      $pinnies[intval($row['racerid'])] = pinny_display($row['carnumber']);
    }
    $unknown_racer = array('racer_name' => 'Unknown', 'carnumber' => 0);
    $with_racer = function($entry, $racerid) use (&$racers, $unknown_racer) {
      return array_merge($entry, isset($racers[$racerid]) ? $racers[$racerid] : $unknown_racer);
    };

    $enriched_moves = array();
    foreach ($moves as $move) {
      $enriched_moves[] = $with_racer($move, $move['pulled_racerid']);
    }
    $enriched_warnings = array();
    foreach ($warnings as $warning) {
      $enriched_warnings[] = $with_racer($warning, $warning['racerid']);
    }
    $enriched_blocked = array();
    foreach ($blocked as $b) {
      $enriched_blocked[] = $with_racer($b, $b['racerid']);
    }

    // Per-lane summary: what the coordinator reads out to staging.
    $lanes = pull_forward_lane_summary(
      $moves, intval(get_lane_count()), intval(read_raceinfo('unused-lane-mask', 0)));
    foreach ($lanes as &$lane_entry) {
      if ($lane_entry['changed']) {
        $lane_entry['next_up'] = $with_racer($lane_entry['next_up'],
                                            $lane_entry['next_up']['racerid']);
      }
    }
    unset($lane_entry);

    // The kiosk announcement.  Built once here so the text on the Apply screen
    // is word for word what Apply + Announce broadcasts.
    $announcement = pull_forward_announcement($lanes, $pinnies);

    // The next few heats as they will be lined up after the change.
    $running = get_running_round();
    $current_heat = (isset($running['roundid']) && $running['roundid'] == $roundid)
        ? intval($running['heat']) : null;
    $moved_from = array();  // "heat:lane" => the heat that racer came from
    foreach ($moves as $move) {
      $moved_from[$move['gap_heat'] . ':' . $move['gap_lane']] = $move['source_heat'];
    }
    $now_empty = array();   // "heat:lane" => true
    foreach ($trailing_byes as $bye) {
      $now_empty[$bye['heat'] . ':' . $bye['lane']] = true;
    }
    // If the heat at the start line is itself removed (everyone left in it has
    // withdrawn), there is nothing there to race: applying stops racing.
    $stops_racing = $current_heat !== null && in_array($current_heat, $removed_heats);

    $upcoming = array();
    $chart_after = $adj->unraced_chart();
    for ($h = ($current_heat === null ? 0 : max(0, $current_heat - 1));
         $h < count($chart_after) && count($upcoming) < PULL_FORWARD_UPCOMING_HEATS;
         ++$h) {
      if ($chart_after[$h] === null) {
        continue;  // already raced
      }
      $cells = array();
      foreach ($lanes as $lane_entry) {
        $lane = $lane_entry['lane'];
        $racerid = $chart_after[$h][$lane - 1];
        $key = ($h + 1) . ':' . $lane;
        if ($racerid === null) {
          $cells[] = array('lane' => $lane, 'racerid' => null,
                           'changed' => isset($now_empty[$key]));
        } else {
          $cells[] = $with_racer(
            array('lane' => $lane, 'racerid' => $racerid,
                  'changed' => isset($moved_from[$key]),
                  'was_heat' => isset($moved_from[$key]) ? $moved_from[$key] : null),
            $racerid);
        }
      }
      $upcoming[] = array('heat' => $h + 1, 'lanes' => $cells);
    }

    json_out('proposal', array(
      'dropout' => array(
        'racerid'      => $dropout_racerid,
        'name'         => isset($racers[$dropout_racerid])
                          ? $racers[$dropout_racerid]['racer_name'] : 'Unknown',
        'carnumber'    => isset($racers[$dropout_racerid])
                          ? $racers[$dropout_racerid]['carnumber'] : 0,
        'gaps_created' => $unraced_count
      ),
      'moves'          => $enriched_moves,
      'trailing_byes'  => $trailing_byes,
      'warnings'       => $enriched_warnings,
      'heats_affected' => count($enriched_moves) + count($trailing_byes),
      'lanes'          => $lanes,
      'upcoming'       => $upcoming,
      'current_heat'   => $current_heat,
      'touches_current_heat' => $current_heat !== null && in_array($current_heat, $gap_heats),
      'stops_racing'   => $stops_racing,
      'blocked'        => $enriched_blocked,
      'removed_heats'  => $removed_heats,
      // Undo stays possible until the first changed heat is raced.
      'undo_until_heat' => empty($gap_heats) ? null : min($gap_heats),
      'announcement'   => $announcement
    ));

    if ($trace) {
      json_out('adjuster', $adj->to_json());
    }

    if ($dry_run) {
      json_success();
    } else {
      // Execute: write the modified chart to the database
      $new_chart = $adj->updated_race_chart();
      if ($new_chart === null) {
        json_failure('no_changes', 'Pull-forward produced no schedule changes');
      } else {
        // Store undo data before committing.  Every heat this touched counts:
        // the heats the dropout left, both ends of every move, and any heat
        // that was removed.
        write_raceinfo('pull_forward_undo', json_encode(array(
          'roundid'          => $roundid,
          'dropout_racerid'  => $dropout_racerid,
          'timestamp'        => time(),
          'snapshot_before'  => $snapshot_before,
          'affected_heats'   => array_values(array_unique(array_merge(
            $gap_heats,
            array_column($moves, 'gap_heat'),
            array_column($moves, 'source_heat'),
            $removed_heats
          )))
        )));

        // Mark the dropout racer as not passed inspection (prevents re-scheduling)
        $db->prepare('UPDATE RegistrationInfo SET passedinspection = 0 WHERE racerid = :racerid')
           ->execute(array(':racerid' => $dropout_racerid));

        $renumbering_map = $adj->renumbering_map();
        update_race_chart($roundid, $new_chart, $renumbering_map);
        assign_master_heats();

        // Never leave racing switched on for a heat that no longer exists.
        // Park on the last heat the round still has, as at the end of a round.
        if ($stops_racing) {
          set_racing_state(false);
          $last_heat = read_single_value(
            'SELECT MAX(heat) FROM RaceChart WHERE roundid = :roundid',
            array(':roundid' => $roundid));
          if ($last_heat) {
            set_current_heat($roundid, intval($last_heat));
          }
        }

        record_event(EVENT_PULL_FORWARD, array(
          'roundid' => $roundid,
          'racerid' => $dropout_racerid
        ));

        // Tell the staging area, if asked and if anything actually moves.
        if ($send_broadcast && $announcement !== '') {
          write_raceinfo('broadcast-message', json_encode(array(
            'message'   => $announcement,
            'duration'  => 30,
            'timestamp' => time(),
            'expires'   => time() + 30
          )));
        }

        json_out('undo_available', true);
        json_success();
        mark_all_kiosks_for_reload();
        require('ajax/query.poll.coordinator.inc');
      }
    }
  }
}
