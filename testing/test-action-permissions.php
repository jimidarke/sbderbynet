<?php
// Every ajax handler must have an entry in inc/action-permissions.inc, and every
// entry a handler.  Needs no server:   php testing/test-action-permissions.php
chdir(__DIR__.'/../website');
require('inc/action-permissions.inc');
$bad = 0;
foreach (array('action' => action_permission_table(),
               'query' => query_permission_table()) as $kind => $table) {
  $files = array_map(function($f) use ($kind) { return substr(basename($f), strlen($kind) + 1, -4); },
                     glob("ajax/$kind.*.inc"));
  foreach (array_diff($files, array_keys($table)) as $f) { echo "$kind $f: no permission listed\n"; ++$bad; }
  foreach (array_diff(array_keys($table), $files) as $f) { echo "$kind $f: listed, but no such handler\n"; ++$bad; }
}
echo $bad ? "$bad problem(s)\n" : "All handlers have permissions listed\n";
exit($bad ? 1 : 0);
