<?php
// Time-limited tokens that let a phone into mobile check-in by scanning a QR
// code, without typing a password.  From upstream cedbe3b7, but with a random
// 32-byte key and a full-strength signature: the token is only as good as the
// difficulty of forging one.

require_once('inc/data.inc');

function mcheckin_token_key() {
  $key = read_raceinfo('mcheckin-token-key');
  if (!$key) {
    $key = bin2hex(random_bytes(32));
    write_raceinfo('mcheckin-token-key', $key);
  }
  return $key;
}

function sign_mcheckin_expiration($expiration) {
  return substr(hash_hmac('sha256', 'mcheckin.'.$expiration, mcheckin_token_key()), 0, 32);
}

function token_for_mcheckin($duration_mins = 60) {
  $expiration = intdiv(time(), 60) + $duration_mins;
  return $expiration.'.'.sign_mcheckin_expiration($expiration);
}

function validate_token_for_mcheckin($tok) {
  if (!is_string($tok) || preg_match('/^(\d{1,12})\.([0-9a-f]{32})$/D', $tok, $m) !== 1) {
    return false;
  }
  return intval($m[1]) > intdiv(time(), 60) &&
      hash_equals(sign_mcheckin_expiration($m[1]), $m[2]);
}
?>
