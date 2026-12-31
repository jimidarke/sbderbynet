<?php
// action=tenant-create.nodata — provision a new sandbox SQLite database
// and bind it to the current session.

require_once('inc/cloud-tenant.inc');
require_once('inc/rate-limit.inc');

define('TENANT_CREATE_MAX', 5);
define('TENANT_CREATE_WINDOW_SECS', 3600);

if (($_SERVER['DERBYNET_CLOUD_MODE'] ?? '') === '') {
  json_failure('not-cloud', 'Tenant creation is only available in cloud mode.');
  return true;
}

$slug = isset($_POST['slug']) ? trim($_POST['slug']) : '';

if (!valid_tenant_slug($slug)) {
  json_failure('invalid-slug',
               'Sandbox name must be 1–32 chars: lowercase letters, digits, hyphens; first char alphanumeric.');
  return true;
}

if (tenant_count() >= TENANT_MAX) {
  json_failure('cap-reached',
               'This server is at the ' . TENANT_MAX . '-sandbox cap. Ask an admin to remove an idle sandbox.');
  return true;
}

if (rate_limit_exceeded('tenant-create', TENANT_CREATE_MAX, TENANT_CREATE_WINDOW_SECS)) {
  json_failure('create-throttled', 'Too many new sandboxes from your network. Please try again in an hour.');
  return true;
}

if (is_dir(tenant_dir($slug))) {
  json_failure('already-exists', 'A sandbox named "' . htmlspecialchars($slug) . '" already exists.');
  return true;
}

rate_limit_record('tenant-create', TENANT_CREATE_WINDOW_SECS);

$password = generate_tenant_password();
try {
  create_tenant($slug);
  if (!set_tenant_password($slug, $password)) {
    throw new RuntimeException('Could not save the sandbox password.');
  }
} catch (PDOException $p) {
  json_failure('schema', 'Database setup failed: ' . $p->getMessage());
  return true;
} catch (RuntimeException $r) {
  json_failure('create', $r->getMessage());
  return true;
}

if (!adopt_tenant_in_session($slug)) {
  json_failure('select-failed', 'Created the sandbox but could not bind it to your session.');
  return true;
}

// Shown once: only a hash is kept.
json_out('password', $password);
json_success();
?>
