<?php
// Command line only; run by `scripts/derbyvps.sh tenant-password <slug>`.
// Gives a sandbox a new password and prints it.  Only a hash is kept.
if (PHP_SAPI !== 'cli') { http_response_code(404); exit(1); }
require_once(__DIR__.'/cloud-tenant.inc');
$slug = isset($argv[1]) ? $argv[1] : '';
if (!tenant_exists($slug)) {
  fwrite(STDERR, "No such sandbox: $slug\n");
  exit(1);
}
$password = generate_tenant_password();
if (!set_tenant_password($slug, $password)) {
  fwrite(STDERR, "Couldn't write the password file for $slug\n");
  exit(1);
}
echo $password, "\n";
