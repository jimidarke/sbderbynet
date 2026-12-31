<?php
// Central authorization table for action.php.
//
// Every ajax/action.*.inc and ajax/query.*.inc must be listed here, or
// action.php refuses to run it (testing/test-action-permissions.php checks
// that nothing's missing).  Handlers keep their own, often finer-grained,
// have_permission() tests; this table is the backstop for a handler that
// forgets.
//
// Values:
//   ACTION_PUBLIC   anyone, logged in or not
//   ACTION_LAN_ONLY anyone on a local (Pi) deployment, where kiosks and replay
//                   stations don't log in; CONTROL_RACE_PERMISSION in the cloud
//   ACTION_LOCAL    SET_UP_PERMISSION on a local deployment; nobody in the
//                   cloud, where a sandbox's coordinator is an untrusted member
//                   of the public and must not reach the server itself
//   a permission mask: caller must hold at least one of the permissions
//
// See docs/SECURITY.md.

require_once('inc/permissions.inc');

define('ACTION_PUBLIC', 'public');
define('ACTION_LAN_ONLY', 'lan-only');
define('ACTION_LOCAL', 'local');

function action_permission_table() {
  $checkin = CHECK_IN_RACERS_PERMISSION | REVERT_CHECK_IN_PERMISSION;
  return array(
    'adhoc.heat' => CONTROL_RACE_PERMISSION,
    'adhoc.mode' => CONTROL_RACE_PERMISSION,
    'award.adhoc' => JUDGING_PERMISSION,
    'award.calc-rule' => PRESENT_AWARDS_PERMISSION,
    'award.delete' => EDIT_AWARDS_PERMISSION,
    'award.edit' => EDIT_AWARDS_PERMISSION,
    'award.import' => SET_UP_PERMISSION,
    'award.order' => EDIT_AWARDS_PERMISSION,
    'award.present' => PRESENT_AWARDS_PERMISSION,
    'award.winner' => JUDGING_PERMISSION,
    'award.xbs' => CHECK_IN_RACERS_PERMISSION,
    'ballot.open' => JUDGING_PERMISSION,
    'broadcast.clear' => CONTROL_RACE_PERMISSION,
    'broadcast.message' => CONTROL_RACE_PERMISSION,
    'class.add' => SET_UP_PERMISSION,
    'class.delete' => SET_UP_PERMISSION,
    'class.edit' => SET_UP_PERMISSION,
    'class.order' => SET_UP_PERMISSION,
    'database.execute' => SET_UP_PERMISSION,
    'database.purge' => SET_UP_PERMISSION,
    'database.refresh' => SET_UP_PERMISSION,
    'database.status' => SET_UP_PERMISSION,
    'device-status-api' => SET_UP_PERMISSION,
    'elimination.config.clone' => ACTION_LOCAL,
    'elimination.config.delete' => ACTION_LOCAL,
    'elimination.config.save' => ACTION_LOCAL,
    'elimination.config.template' => CONTROL_RACE_PERMISSION,
    'elimination.tournament.advance' => CONTROL_RACE_PERMISSION,
    'elimination.tournament.initialize' => SET_UP_PERMISSION,
    'emergency.broadcast' => CONTROL_RACE_PERMISSION,
    'emergency.clear' => CONTROL_RACE_PERMISSION,
    'file.directory.new.nodata' => ACTION_LOCAL,
    'heat.reinstate' => CONTROL_RACE_PERMISSION,
    'heat.rerun' => CONTROL_RACE_PERMISSION,
    'heat.select' => CONTROL_RACE_PERMISSION,
    'kiosk.assign' => CONTROL_RACE_PERMISSION,
    'kiosk.public' => CONTROL_RACE_PERMISSION,
    'kiosk.reload' => CONTROL_RACE_PERMISSION,
    'ledsign.assign' => SET_UP_PERMISSION,
    'login' => ACTION_PUBLIC,  // Just an error message for old derby-timer.jar
    'message.retrieve' => ACTION_LAN_ONLY,
    'message.send' => ACTION_LAN_ONLY,
    'partition.add' => CONTROL_RACE_PERMISSION,
    'partition.apply-rule' => CONTROL_RACE_PERMISSION,
    'partition.delete' => SET_UP_PERMISSION,
    'partition.edit' => SET_UP_PERMISSION,
    'partition.move' => CONTROL_RACE_PERMISSION,
    'partition.order' => SET_UP_PERMISSION,
    'photo.assign' => ASSIGN_RACER_IMAGE_PERMISSION,
    'photo.crop' => ASSIGN_RACER_IMAGE_PERMISSION,
    'photo.delete' => ASSIGN_RACER_IMAGE_PERMISSION,
    'photo.rotate' => ASSIGN_RACER_IMAGE_PERMISSION,
    'photo.upload' => PHOTO_UPLOAD_PERMISSION,
    'playlist.add' => SET_UP_PERMISSION,
    'playlist.delete' => SET_UP_PERMISSION,
    'playlist.edit' => SET_UP_PERMISSION,
    'playlist.order' => SET_UP_PERMISSION,
    'playlist.start' => CONTROL_RACE_PERMISSION,
    'preferences.upload' => ACTION_LOCAL,
    'racer.add' => REGISTER_NEW_RACER_PERMISSION,
    'racer.bulk' => EDIT_RACER_PERMISSION,
    'racer.delete' => EDIT_RACER_PERMISSION,
    'racer.dnf' => CONTROL_RACE_PERMISSION,
    'racer.dropout' => CONTROL_RACE_PERMISSION,
    'racer.edit' => EDIT_RACER_PERMISSION,
    'racer.fake' => SET_UP_PERMISSION,
    'racer.import' => SET_UP_PERMISSION,
    // The photo scripts (extras/scripts) check racers in using the Photo role.
    'racer.pass' => $checkin | PHOTO_UPLOAD_PERMISSION,
    'racer.register' => $checkin,
    'rank.add' => SET_UP_PERMISSION,
    'rank.delete' => SET_UP_PERMISSION,
    'rank.edit' => SET_UP_PERMISSION,
    'rank.move' => SET_UP_PERMISSION,
    'rank.order' => SET_UP_PERMISSION,
    'replay.message' => ACTION_LAN_ONLY,
    'replay.test' => CONTROL_RACE_PERMISSION,
    'replay.trigger' => CONTROL_RACE_PERMISSION,
    'result.delete' => CONTROL_RACE_PERMISSION,
    'result.import' => SET_UP_PERMISSION,
    'result.write' => CONTROL_RACE_PERMISSION,
    'role.login' => ACTION_PUBLIC,
    'roster.delete' => CONTROL_RACE_PERMISSION,
    'roster.new' => CONTROL_RACE_PERMISSION,
    'round.check_complete' => CONTROL_RACE_PERMISSION,
    'scene.add' => SET_UP_PERMISSION,
    'scene.apply' => CONTROL_RACE_PERMISSION,
    'scene.delete' => SET_UP_PERMISSION,
    'scene.setkiosk' => SET_UP_PERMISSION,
    'schedule.generate' => CONTROL_RACE_PERMISSION,
    'schedule.pullforward' => CONTROL_RACE_PERMISSION,
    'schedule.pullforward.undo' => CONTROL_RACE_PERMISSION,
    'schedule.reschedule' => CONTROL_RACE_PERMISSION,
    'schedule.unschedule' => CONTROL_RACE_PERMISSION,
    'session.write' => $checkin,
    'settings.write' => SET_UP_PERMISSION,
    'setup.nodata' => ACTION_LOCAL,
    'simulate-race' => ACTION_LOCAL,
    'simulation-state' => TIMER_MESSAGE_PERMISSION,
    'snapshot.put' => ACTION_LOCAL,
    'standings.reveal' => PRESENT_AWARDS_PERMISSION,
    'tenant-create.nodata' => ACTION_PUBLIC,  // Cloud only; rate-limited
    'tenant-select.nodata' => ACTION_PUBLIC,  // Cloud only; needs sandbox password
    'test.setup' => ACTION_LOCAL,
    'timer-message' => TIMER_MESSAGE_PERMISSION,
    'timer.assign-device' => CONTROL_RACE_PERMISSION,
    'timer.assign-flag' => CONTROL_RACE_PERMISSION,
    'timer.assign-port' => CONTROL_RACE_PERMISSION,
    'timer.remote-start' => CONTROL_RACE_PERMISSION,
    'timer.test' => CONTROL_RACE_PERMISSION,
    'video.upload' => ACTION_LAN_ONLY,  // Replay stations don't log in
    'virtual-mqtt-creds' => CONTROL_RACE_PERMISSION,
    'vote.cast' => ACTION_LAN_ONLY,  // Cloud voting is a separate service
  );
}

function query_permission_table() {
  return array(
    'award.current' => ACTION_PUBLIC,
    'award.list' => ACTION_PUBLIC,
    'ballot.get' => ACTION_LAN_ONLY,
    'ballot.results' => JUDGING_PERMISSION,
    'class.list' => ACTION_PUBLIC,
    'database.check' => ACTION_PUBLIC,
    'elimination.config.age-groups' => SET_UP_PERMISSION,
    'elimination.config.detail' => SET_UP_PERMISSION,
    'elimination.config.list' => SET_UP_PERMISSION,
    'elimination.templates' => CONTROL_RACE_PERMISSION,
    'elimination.tournament.all-status' => VIEW_RACE_RESULTS_PERMISSION,
    'elimination.tournament.status' => VIEW_RACE_RESULTS_PERMISSION,
    'file.directory.nodata' => ACTION_LOCAL,
    'file.stat' => ACTION_LOCAL,
    'poll' => ACTION_PUBLIC,
    'poll.coordinator' => ACTION_PUBLIC,
    'poll.kiosk' => ACTION_PUBLIC,
    'poll.kiosk.all' => ACTION_PUBLIC,
    'poll.ledsign' => ACTION_PUBLIC,
    'poll.ledsign.all' => ACTION_PUBLIC,
    'poll.results' => ACTION_PUBLIC,
    'poll.timer.test' => ACTION_PUBLIC,
    'racer.list' => ACTION_PUBLIC,
    'role.list' => ACTION_PUBLIC,
    'roles' => ACTION_PUBLIC,
    'scene.list' => ACTION_PUBLIC,
    'settings.list' => ACTION_PUBLIC,  // Filters what an anonymous caller sees
    'slide.next' => ACTION_PUBLIC,
    'snapshot.get' => SET_UP_PERMISSION,
    'standings.reveal' => ACTION_PUBLIC,
    'stats' => SET_UP_PERMISSION,
    'tenant-list.nodata' => ACTION_PUBLIC,
    'timer.log' => SET_UP_PERMISSION,
    'timer.settings' => ACTION_PUBLIC,
  );
}

// Returns true if allowed, false if denied, null if there's no such handler.
function check_action_permission($is_action, $name) {
  if (!is_string($name) || preg_match('/^[a-z0-9_-]+(\.[a-z0-9_-]+)*$/D', $name) !== 1) {
    return null;
  }
  $table = $is_action ? action_permission_table() : query_permission_table();
  if (!isset($table[$name])) {
    return null;
  }
  $need = $table[$name];
  $cloud = !empty($_SERVER['DERBYNET_CLOUD_MODE']);
  if ($need === ACTION_PUBLIC) return true;
  if ($need === ACTION_LAN_ONLY) {
    return !$cloud || have_permission(CONTROL_RACE_PERMISSION);
  }
  if ($need === ACTION_LOCAL) {
    return !$cloud && have_permission(SET_UP_PERMISSION);
  }
  return have_permission($need);
}
?>
