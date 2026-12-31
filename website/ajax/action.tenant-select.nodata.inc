<?php
// action=tenant-select.nodata — bind a sandbox slug to the current session.
// $_POST: slug, password
//
// Slug arrives via $_POST and is validated; once accepted it lives in
// $_SESSION['tenant_slug'] and is the *only* trusted source thereafter.

require_once('inc/cloud-tenant.inc');
require_once('inc/rate-limit.inc');

define('TENANT_PASSWORD_MAX_FAILURES', 10);
define('TENANT_PASSWORD_WINDOW_SECS', 300);

if (($_SERVER['DERBYNET_CLOUD_MODE'] ?? '') === '') {
  json_failure('not-cloud', 'Sandbox selection is only available in cloud mode.');
  return true;
}

$slug = isset($_POST['slug']) ? $_POST['slug'] : '';
$password = isset($_POST['password']) && is_string($_POST['password']) ? trim($_POST['password']) : '';
$_POST['password'] = '...';  // Don't parrot it back

if (!valid_tenant_slug($slug)) {
  json_failure('invalid-slug', 'Sandbox name has invalid characters.');
  return true;
}
if (!tenant_exists($slug)) {
  json_failure('no-such-tenant', 'No sandbox named "' . htmlspecialchars($slug) . '".');
  return true;
}
if (rate_limit_exceeded('tenant-password', TENANT_PASSWORD_MAX_FAILURES, TENANT_PASSWORD_WINDOW_SECS)) {
  json_failure('login-throttled', 'Too many incorrect passwords. Please wait a few minutes and try again.');
  return true;
}
if (!tenant_has_password($slug)) {
  json_failure('locked', 'This sandbox is locked until the site operator gives it a password.');
  return true;
}
if (!check_tenant_password($slug, $password)) {
  rate_limit_record('tenant-password', TENANT_PASSWORD_WINDOW_SECS);
  json_failure('password', 'Incorrect password for this sandbox.');
  return true;
}
rate_limit_clear('tenant-password');

if (!adopt_tenant_in_session($slug)) {
  json_failure('select-failed', 'Could not bind sandbox to session.');
  return true;
}

json_success();
?>
