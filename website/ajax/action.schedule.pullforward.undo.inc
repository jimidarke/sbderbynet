<?php

require_once('inc/schedule-adjuster.inc');
require_once('inc/events.inc');

// NOTE: this file MUST NOT use a bare `return;` at file scope. See the
// matching note in action.schedule.pullforward.inc — `@include` returning
// NULL gets misinterpreted by the dispatcher as "unrecognized action".

$roundid = isset($_POST['roundid']) ? intval($_POST['roundid']) : 0;

if (!have_permission(CONTROL_RACE_PERMISSION)) {
  json_not_authorized();
} else if (!$roundid) {
  json_failure('missing_params', 'Missing required parameter: roundid');
} else {
  // Read stored undo data
  $undo_json = read_raceinfo('pull_forward_undo');
  $undo_data = $undo_json !== false ? json_decode($undo_json, true) : null;

  if ($undo_json === false) {
    json_failure('no_undo', 'No pull-forward undo data available');
  } else if (!$undo_data || $undo_data['roundid'] != $roundid) {
    json_failure('wrong_round', 'Undo data does not match the requested round');
  } else {
    // Check that no affected heats have recorded results since the pull-forward
    $affected_heats = $undo_data['affected_heats'];
    $results_count  = 0;
    if (!empty($affected_heats)) {
      $placeholders = implode(',', array_fill(0, count($affected_heats), '?'));
      $params = array_merge([$roundid], $affected_heats);
      $results_count = read_single_value(
        "SELECT COUNT(*) FROM RaceChart"
        . " WHERE roundid = ?"
        . " AND heat IN ($placeholders)"
        . " AND (finishtime IS NOT NULL OR finishplace IS NOT NULL)",
        $params
      );
    }

    if ($results_count > 0) {
      json_failure('has_results', 'Cannot undo: some affected heats have already recorded results');
    } else {
      // Restore the original chart by:
      // 1. Delete the entries of every heat that has not raced
      // 2. Re-insert the snapshot entries for those same heats
      //
      // Heats that have raced since the pull-forward are left exactly as they
      // are.  (They were untouched by it, or the check above would have
      // refused.)  The snapshot still lists them, because they had not raced
      // when it was taken; re-inserting those rows would give a raced heat a
      // second, result-less copy of every lane.
      global $db;

      $stmt = $db->prepare(
        'SELECT DISTINCT heat FROM RaceChart WHERE roundid = :roundid'
        . ' AND (finishtime IS NOT NULL OR finishplace IS NOT NULL)');
      $stmt->execute(array(':roundid' => $roundid));
      $raced_heats = array();
      foreach ($stmt->fetchAll(PDO::FETCH_COLUMN, 0) as $raced_heat) {
        $raced_heats[intval($raced_heat)] = true;
      }

      try {
        $db->beginTransaction();

        // Delete the entries of heats that have not raced
        $delete_sql = 'DELETE FROM RaceChart WHERE roundid = ?'
          . ' AND finishtime IS NULL AND finishplace IS NULL';
        if (!empty($raced_heats)) {
          $delete_sql .= ' AND heat NOT IN ('
            . implode(',', array_fill(0, count($raced_heats), '?')) . ')';
        }
        $db->prepare($delete_sql)
           ->execute(array_merge(array($roundid), array_keys($raced_heats)));

        // Get classid
        $classid = read_single_value(
          'SELECT classid FROM Rounds WHERE roundid = :roundid',
          array(':roundid' => $roundid)
        );

        // Re-insert original snapshot
        $stmt = $db->prepare(
          'INSERT INTO RaceChart(roundid, heat, lane, racerid, classid)'
          . ' VALUES(:roundid, :heat, :lane, :racerid, :classid)'
        );

        foreach ($undo_data['snapshot_before'] as $entry) {
          if ($entry['racerid'] !== null && !isset($raced_heats[intval($entry['heat'])])) {
            $stmt->execute(array(
              ':roundid' => $roundid,
              ':heat'    => $entry['heat'],
              ':lane'    => $entry['lane'],
              ':racerid' => $entry['racerid'],
              ':classid' => $classid
            ));
          }
        }

        // Clear undo data
        delete_from_raceinfo('pull_forward_undo');

        // Restore the dropout racer's passedinspection if it was cleared
        if (isset($undo_data['dropout_racerid'])) {
          $db->prepare(
            'UPDATE RegistrationInfo SET passedinspection = 1 WHERE racerid = :racerid'
          )->execute(array(':racerid' => $undo_data['dropout_racerid']));
        }

        $db->commit();

        record_event(EVENT_PULL_FORWARD_UNDO, array(
          'roundid' => $roundid,
          'racerid' => $undo_data['dropout_racerid']
        ));

        assign_master_heats();
        json_success();
        mark_all_kiosks_for_reload();
        require('ajax/query.poll.coordinator.inc');

      } catch (Exception $e) {
        $db->rollBack();
        json_failure('undo_failed', 'Failed to undo pull-forward: ' . $e->getMessage());
      }
    }
  }
}
