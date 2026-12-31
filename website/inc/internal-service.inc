<?php
// True if this request comes from one of our own back-end services (e.g., the
// cloud race-server), which prove themselves with a shared secret.  Caddy
// strips the header from outside requests, so the public can't even guess.
function is_internal_service_request() {
  $token = getenv('DERBYNET_INTERNAL_TOKEN') ?: '';
  $header = isset($_SERVER['HTTP_X_DERBYNET_INTERNAL_TOKEN'])
      ? $_SERVER['HTTP_X_DERBYNET_INTERNAL_TOKEN'] : '';
  return $token !== '' && hash_equals($token, $header);
}
?>
