<?php
// Time-limited tokens that let a phone into mobile check-in by scanning a QR
// code, without typing a password.  From upstream cedbe3b7, but with a random
// 32-byte key and a full-strength signature: the token is only as good as the
// difficulty of forging one.

require_once('inc/data.inc');

// RaceInfo entries that no query should return, whoever's asking.
function secret_settings() {
  return array('mcheckin-token-key');
}

define('MCHECKIN_TOKEN_MINUTES', 60);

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

function token_for_mcheckin() {
  $expiration = intdiv(time(), 60) + MCHECKIN_TOKEN_MINUTES;
  return $expiration.'.'.sign_mcheckin_expiration($expiration);
}

function validate_token_for_mcheckin($tok) {
  if (!is_string($tok) || preg_match('/^(\d{1,12})\.([0-9a-f]{32})$/D', $tok, $m) !== 1) {
    return false;
  }
  $minutes_left = intval($m[1]) - intdiv(time(), 60);
  return $minutes_left > 0 && $minutes_left <= MCHECKIN_TOKEN_MINUTES &&
      hash_equals(sign_mcheckin_expiration($m[1]), $m[2]);
}
?>
