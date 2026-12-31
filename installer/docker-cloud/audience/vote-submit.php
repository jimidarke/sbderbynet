<?php
// Audience voting for the public spectator pages.
//
//   GET   issues this device's ballot cookie, and returns its votes so far
//   POST  {"award": 3, "choices": ["0042"]}  records (or replaces) its vote
//
// Runs in the derbynet-audience container, which can't reach the race app or its
// database.  What may be voted for, and whether voting is open, comes from the
// ballot.json that stats-gen publishes; votes go in a SQLite file of our own.
//
// One ballot per cookie.  Clearing cookies earns another ballot, and phones at
// the venue may well share an address, so tally.php reports suspicious addresses
// rather than anything being blocked here.  See docs/PUBLIC_STATS.md.

header('Content-Type: application/json');
header('Cache-Control: no-store');

function respond($status, $body) {
  http_response_code($status);
  echo json_encode($body);
  exit;
}

$data_dir = rtrim(getenv('AUDIENCE_DATA_DIR') ?: '/data', '/');
$ballot_file = getenv('BALLOT_FILE') ?: '/srv/public-stats/current/ballot.json';

// The key that signs ballot cookies, made on first use.
function signing_key($data_dir) {
  $path = $data_dir.'/vote.key';
  $key = @file_get_contents($path);
  if ($key === false || strlen($key) < 64) {
    // Write aside, then link into place: if two requests race, one key wins.
    $tmp = tempnam($data_dir, 'key');
    if ($tmp === false) {
      respond(500, ['error' => 'storage']);
    }
    file_put_contents($tmp, bin2hex(random_bytes(32)));
    @link($tmp, $path);
    unlink($tmp);
    $key = @file_get_contents($path);
    if ($key === false || strlen($key) < 64) {
      respond(500, ['error' => 'storage']);
    }
  }
  return $key;
}

function open_votes($data_dir) {
  $db = new PDO('sqlite:'.$data_dir.'/votes.sqlite3');
  $db->setAttribute(PDO::ATTR_ERRMODE, PDO::ERRMODE_EXCEPTION);
  $db->exec('PRAGMA busy_timeout=5000');
  $db->exec('PRAGMA journal_mode=WAL');
  $db->exec('PRAGMA synchronous=NORMAL');
  $db->exec('CREATE TABLE IF NOT EXISTS votes('
            .' event TEXT NOT NULL, award INTEGER NOT NULL, voter TEXT NOT NULL,'
            .' pinny TEXT NOT NULL, award_name TEXT, ip TEXT, ua TEXT, at INTEGER,'
            .' PRIMARY KEY(event, award, voter, pinny)) WITHOUT ROWID');
  return $db;
}

$key = signing_key($data_dir);
$voter = null;
if (preg_match('/^([0-9a-f]{32})\.([0-9a-f]{64})$/D', (string) ($_COOKIE['ballot'] ?? ''), $m) === 1 &&
    hash_equals(hash_hmac('sha256', $m[1], $key), $m[2])) {
  $voter = $m[1];
}

$ballot = json_decode((string) @file_get_contents($ballot_file), true);
if (!is_array($ballot) || !isset($ballot['event'])) {
  respond(503, ['error' => 'no_ballot']);
}
$event = (string) $ballot['event'];

$method = $_SERVER['REQUEST_METHOD'] ?? '';

if ($method === 'GET') {
  $votes = [];
  if ($voter === null) {
    $voter = bin2hex(random_bytes(16));
  } else {
    try {
      $stmt = open_votes($data_dir)->prepare('SELECT award, pinny FROM votes WHERE event = ? AND voter = ?');
      $stmt->execute([$event, $voter]);
      foreach ($stmt as $row) {
        $votes[$row['award']][] = $row['pinny'];
      }
    } catch (PDOException $e) {
      error_log('vote-submit: '.$e->getMessage());
      respond(500, ['error' => 'storage']);
    }
  }
  setcookie('ballot', $voter.'.'.hash_hmac('sha256', $voter, $key),
            ['expires' => time() + 30 * 86400, 'path' => '/', 'httponly' => true,
             'secure' => getenv('INSECURE_COOKIES') !== '1', 'samesite' => 'Strict']);
  respond(200, ['votes' => (object) $votes]);
}

if ($method !== 'POST') {
  respond(405, ['error' => 'method_not_allowed']);
}
if ($voter === null) {
  respond(403, ['error' => 'no_cookie']);
}
$in = json_decode((string) file_get_contents('php://input', false, null, 0, 8192), true);
if (!is_array($in) || !is_int($in['award'] ?? null) || !is_array($in['choices'] ?? null)) {
  respond(400, ['error' => 'bad_request']);
}
if (empty($ballot['open'])) {
  respond(409, ['error' => 'closed']);
}

$award = null;
foreach ($ballot['awards'] as $a) {
  if ($a['id'] === $in['award']) {
    $award = $a;
  }
}
if ($award === null) {
  respond(400, ['error' => 'no_such_award']);
}
$choices = array_values($in['choices']);
if (count($choices) > $award['max']) {
  respond(400, ['error' => 'too_many']);
}
foreach ($choices as $c) {
  if (!is_string($c) || !in_array($c, $award['choices'], true)) {
    respond(400, ['error' => 'not_eligible']);
  }
}
$choices = array_unique($choices);

try {
  $db = open_votes($data_dir);
  $db->exec('BEGIN IMMEDIATE');
  $db->prepare('DELETE FROM votes WHERE event = ? AND award = ? AND voter = ?')
     ->execute([$event, $award['id'], $voter]);
  $stmt = $db->prepare('INSERT INTO votes(event, award, voter, pinny, award_name, ip, ua, at)'
                       .' VALUES(?, ?, ?, ?, ?, ?, ?, ?)');
  foreach ($choices as $c) {
    $stmt->execute([$event, $award['id'], $voter, $c, $award['name'],
                    $_SERVER['REMOTE_ADDR'] ?? '',
                    substr($_SERVER['HTTP_USER_AGENT'] ?? '', 0, 200), time()]);
  }
  $db->exec('COMMIT');
} catch (PDOException $e) {
  error_log('vote-submit: '.$e->getMessage());
  respond(500, ['error' => 'storage']);
}

respond(200, ['status' => 'ok', 'choices' => $choices]);
