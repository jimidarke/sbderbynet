<?php
// $_GET['key'], optional: comma-separated list of settings wanted

// RaceInfo holds the ballot password, file locations and secrets alongside
// innocuous settings, so callers without set-up permission only get these:
$public_settings = array('balloting');
// ... and nobody gets these:
require_once('inc/token.inc');
$secret_settings = secret_settings();

$all_settings_visible = have_permission(SET_UP_PERMISSION);

$settings = array();
if ($all_settings_visible && !is_cloud_mode()) {
  $settings['db-connection'] = $db_connection_string;
}

$visible = function($key) use ($all_settings_visible, $public_settings, $secret_settings) {
  return !in_array($key, $secret_settings) &&
      ($all_settings_visible || in_array($key, $public_settings));
};

if (isset($_GET['key'])) {
  $stmt = $db->prepare('SELECT itemvalue FROM RaceInfo WHERE itemkey = :key');
  foreach (explode(',', $_GET['key']) as $key) {
    if ($visible($key)) {
      $stmt->execute(array(':key' => $key));
      $row = $stmt->fetch(PDO::FETCH_NUM);
      $settings[$key] = $row ? $row[0] : null;
    }
  }
} else {
  $stmt = $db->prepare('SELECT itemkey, itemvalue FROM RaceInfo');
  $stmt->execute(array());
  foreach ($stmt as $row) {
    if ($visible($row['itemkey'])) {
      $settings[$row['itemkey']] = $row['itemvalue'];
    }
  }
}

json_out('settings', empty($settings) ? new stdClass() : $settings);

?>
