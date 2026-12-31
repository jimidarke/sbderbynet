<?php
// Remembers a few user-interface choices in the session.
//
// Only the keys listed here may be written.  $_SESSION also holds the caller's
// role and permissions, so copying arbitrary keys from the request would let
// anyone make themselves the race coordinator.

$allowed = array('barcode-action');

$written = array();
foreach ($allowed as $key) {
  if (isset($_POST['session_'.$key]) && is_string($_POST['session_'.$key])) {
    $_SESSION[$key] = $_POST['session_'.$key];
    $written[$key] = $_SESSION[$key];
  }
}

json_out('session', $written);

json_success();

?>
