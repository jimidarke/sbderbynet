<?php
// Simple per-client limits on things worth guessing at or flooding: logins,
// sandbox passwords, and sandbox creation.  Counts live in small files in the
// system temp directory, so they work before any database has been opened.

// In the cloud, every request arrives by way of Caddy, which reports the real
// client as the last X-Forwarded-For entry.  Elsewhere that header could be
// anything the client likes, so it's ignored.
function client_ip() {
  if (!empty($_SERVER['DERBYNET_CLOUD_MODE']) && !empty($_SERVER['HTTP_X_FORWARDED_FOR'])) {
    $hops = explode(',', $_SERVER['HTTP_X_FORWARDED_FOR']);
    return trim(end($hops));
  }
  return isset($_SERVER['REMOTE_ADDR']) ? $_SERVER['REMOTE_ADDR'] : '';
}

// Runs $update on the recent event times recorded for $bucket and this client,
// and stores what it returns.
function with_rate_limit_events($bucket, $window_secs, $update) {
  $path = sys_get_temp_dir().DIRECTORY_SEPARATOR.'derbynet-limit-'
      .hash('sha256', __DIR__.'|'.$bucket.'|'.client_ip());
  $fp = @fopen($path, 'c+');
  if ($fp === false) {
    return array();  // Can't keep count; don't lock everybody out.
  }
  flock($fp, LOCK_EX);
  $events = json_decode((string) stream_get_contents($fp), true);
  $cutoff = time() - $window_secs;
  $events = array_values(array_filter(is_array($events) ? $events : array(),
                                      function($t) use ($cutoff) { return $t > $cutoff; }));
  $events = $update($events);
  ftruncate($fp, 0);
  rewind($fp);
  fwrite($fp, json_encode($events));
  flock($fp, LOCK_UN);
  fclose($fp);
  return $events;
}

function rate_limit_exceeded($bucket, $max, $window_secs) {
  return count(with_rate_limit_events($bucket, $window_secs,
                                      function($events) { return $events; })) >= $max;
}

function rate_limit_record($bucket, $window_secs) {
  with_rate_limit_events($bucket, $window_secs,
                         function($events) { $events[] = time(); return $events; });
}

function rate_limit_clear($bucket) {
  with_rate_limit_events($bucket, 0, function($events) { return array(); });
}
?>
