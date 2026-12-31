<?php

require_once('inc/rate-limit.inc');
require_once('inc/internal-service.inc');

define('LOGIN_MAX_FAILURES', 10);
define('LOGIN_WINDOW_SECS', 300);

// In the cloud, a sandbox's own password logs in to any of its roles; the
// passwords in config-roles.inc are shared by every sandbox, so aren't accepted.
function is_correct_role_password($role, $password) {
  if (!is_string($password)) {
    return false;
  }
  if (!empty($_SERVER['DERBYNET_CLOUD_MODE'])) {
    if (is_internal_service_request()) {
      return true;  // Already proved itself with the shared secret
    }
    if ($role['password'] === '') {
      return $password === '';  // Logging out
    }
    $slug = current_tenant_slug();
    return $slug !== null && check_tenant_password($slug, $password);
  }
  return hash_equals((string) $role['password'], $password);
}

if (isset($_POST['name'])) {
  $name = $_POST['name'];
  $password = isset($_POST['password']) ? $_POST['password'] : '';
  // Don't want the password parroted back in the response.
  $_POST['password'] = '...';
 } else {
  $name = '';
  $password = '';
}

$role = is_string($name) && isset($roles[$name]) ? $roles[$name] : false;

if (!$role) {
  json_failure('role', "No such role");
} else if ($password !== '' && rate_limit_exceeded('login', LOGIN_MAX_FAILURES, LOGIN_WINDOW_SECS)) {
  json_failure('login-throttled', "Too many incorrect passwords.  Please wait a few minutes and try again.");
} else if ($name !== '' && $role['password'] === '' &&
           !empty($_SERVER['DERBYNET_CLOUD_MODE']) && !is_internal_service_request()) {
  // The Timer role has no password, which is fine on a private race network.
  // On a public server it would let anyone at all report race results.
  json_failure('login', "This role isn't available here");
} else if (is_correct_role_password($role, $password)) {
  // New privileges get a new session id, so that a session id somebody else
  // might have planted or seen doesn't come along for the ride.
  session_regenerate_id(true);

  $_SESSION['permissions'] = $role['permissions'];
  if (empty($name) && isset($_SESSION['setting_up'])) {
    unset($_SESSION['setting_up']);
  }

  // Some clients are scripts running from RPi's or similar devices that may
  // not have an accurate clock.  The timecheck element allows the device to
  // be set reasonably close to the date.
  json_out('timecheck', date(DATE_ISO8601));

  if ($password) {
    rate_limit_clear('login');
    $_SESSION['role'] = $name;
    json_out('role', $_SESSION['role']);
  } else {
    // Despite the unset, it appears $_SESSION['role'] will appear
    // as an empty string in subsequent accesses.
    unset($_SESSION['role']);
  }
  json_success();
} else {
  rate_limit_record('login', LOGIN_WINDOW_SECS);
  json_failure('login', "Incorrect password");
}
?>
