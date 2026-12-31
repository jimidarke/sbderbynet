<?php
// Command line only; run by `scripts/derbyvps.sh votes`.  Prints the audience
// vote count, and any address with enough ballots to be worth a look.
if (PHP_SAPI !== 'cli') { http_response_code(404); exit(1); }

define('SUSPICIOUS_BALLOTS', 10);

$path = rtrim(getenv('AUDIENCE_DATA_DIR') ?: '/data', '/').'/votes.sqlite3';
if (!is_file($path)) {
  echo "(no votes yet)\n";
  exit;
}
$db = new PDO('sqlite:'.$path);
$db->setAttribute(PDO::ATTR_ERRMODE, PDO::ERRMODE_EXCEPTION);

// Newest event first.  An event lasts as long as its spectator token.
foreach ($db->query('SELECT event, MIN(at) AS first, MAX(at) AS last, COUNT(DISTINCT voter) AS ballots'
                    .' FROM votes GROUP BY event ORDER BY last DESC')->fetchAll(PDO::FETCH_ASSOC) as $e) {
  printf("Event %s: %d ballots, %s to %s UTC\n", $e['event'], $e['ballots'],
         gmdate('Y-m-d H:i', $e['first']), gmdate('Y-m-d H:i', $e['last']));
  $stmt = $db->prepare('SELECT award, MAX(award_name) AS name, pinny, COUNT(*) AS n FROM votes'
                       .' WHERE event = ? GROUP BY award, pinny ORDER BY award, n DESC, pinny');
  $stmt->execute([$e['event']]);
  $award = null;
  foreach ($stmt as $row) {
    if ($row['award'] !== $award) {
      $award = $row['award'];
      echo "\n  ", preg_replace('/[\x00-\x1F\x7F]/', ' ', $row['name']), "\n";
    }
    printf("    %5d  pinny %s\n", $row['n'], $row['pinny']);
  }
  $stmt = $db->prepare('SELECT ip, COUNT(DISTINCT voter) AS ballots, COUNT(DISTINCT ua) AS browsers,'
                       .' MIN(at) AS first, MAX(at) AS last FROM votes WHERE event = ?'
                       .' GROUP BY ip HAVING ballots >= '.SUSPICIOUS_BALLOTS.' ORDER BY ballots DESC');
  $stmt->execute([$e['event']]);
  $flagged = $stmt->fetchAll(PDO::FETCH_ASSOC);
  if ($flagged) {
    echo "\n  Many ballots from one address.  Venue Wi-Fi looks like this too, but with\n",
         "  many kinds of browser; few browsers and a short time suggest stuffing.\n";
    foreach ($flagged as $f) {
      printf("    %-39s %5d ballots  %4d browsers  %d min\n", $f['ip'], $f['ballots'],
             $f['browsers'], ceil(($f['last'] - $f['first']) / 60));
    }
  }
  echo "\n";
}
