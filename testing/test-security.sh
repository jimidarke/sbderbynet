#! /bin/bash
#
# Attacks a DerbyNet server the way an outsider would, and reports which attacks
# work.  Only for a server you own and don't mind resetting: some attacks write
# to the database.
#
#   test-security.sh BASE_URL [COORDINATOR_PASSWORD]
#
# Exits non-zero if any attack succeeds.  See docs/SECURITY.md.

if [ -z "$1" ]; then echo "usage: $0 BASE_URL [COORDINATOR_PASSWORD]"; exit 2; fi
U=${1%/}
PASSWORD=${2:-doyourbest}
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
BAD=0; GOOD=0

safe() { GOOD=$((GOOD + 1)); echo "  safe        $1"; }
vulnerable() { BAD=$((BAD + 1)); echo "  VULNERABLE  $1"; }
check() { if [ "$1" = 1 ]; then vulnerable "$2"; else safe "$2"; fi; }

anon() { rm -f "$W/anon"; curl -s -m 20 -c "$W/anon" -b "$W/anon" "$@"; }
anon_again() { curl -s -m 20 -c "$W/anon" -b "$W/anon" "$@"; }
boss() { curl -s -m 20 -c "$W/boss" -b "$W/boss" "$@"; }
code() { jq -r '.outcome.code // empty' 2>/dev/null; }
has() { grep -qF -- "$1" && echo 1 || echo 0; }

if [ "$(boss "$U/action.php" -d action=role.login -d name=RaceCoordinator \
             --data-urlencode "password=$PASSWORD" | code)" != success ]; then
  echo "Can't log in as RaceCoordinator at $U"; exit 2
fi

printf '<?php echo "PWN"."ED"; ?>' > "$W/evil.php"
base64 -d > "$W/tiny.png" <<< 'iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNk+M9QDwADhgGAWjR9awAAAABJRU5ErkJggg=='
{ cat "$W/tiny.png"; cat "$W/evil.php"; } > "$W/polyglot.php"

echo "Becoming someone you're not"
anon "$U/action.php" -d action=session.write -d session_permissions=-1 -d session_role=RaceCoordinator >/dev/null
r=$(anon_again "$U/action.php" -d action=class.order | code)
check $([ "$r" = notauthorized ] && echo 0 || echo 1) "session.write grants permissions"

boss "$U/action.php" -d action=session.write -d session_role=EvilRole -d session_barcode-action=locate | jq .session > "$W/o"
check "$(has EvilRole < "$W/o")" "session.write writes arbitrary session keys"

anon "$U/mcheckin.php" -o /dev/null
r=$(anon_again "$U/action.php" -d action=racer.pass -d racer=0 -d value=0 | code)
check $([ "$r" = notauthorized ] && echo 0 || echo 1) "mcheckin.php grants check-in permission"

echo "Running code, reading files"
r=$(boss "$U/action.php" -d action=kiosk.assign -d address=sectest -d page=inc/roles.inc | code)
check $([ "$r" = success ] && echo 1 || echo 0) "kiosk.assign accepts a non-kiosk page"

for page in 'inc/roles.inc' '../../../../../../etc/passwd' 'kiosks/../inc/roles.inc' '/etc/passwd'; do
  curl -s -m 20 "$U/kiosk.php" -G --data-urlencode "page=$page" > "$W/o"
  check $(grep -qE 'root:|Fatal' "$W/o" && echo 1 || echo 0) "kiosk.php?page=$page"
done

curl -s -m 20 --path-as-is "$U/photo.php/info/nosuchkey/0/inc/permissions.inc" > "$W/o"
check "$(has DEFINE < "$W/o")" "photo.php/info serves any file"
# The photo directory's depth below the configuration directory varies.
for up in '..%252f' '..%252f..%252f' '..%252f..%252f..%252f'; do
  curl -s -m 20 --path-as-is "$U/photo.php/head/file/original/${up}config-roles.inc/0"
done > "$W/o"
check "$(has password < "$W/o")" "photo.php traverses with an encoded file name"

# Any slides folder beside the database will do, so borrow the photo folder.
dirs=$(boss "$U/action.php?query=settings.list&key=photo-directory,slideshow-directory")
boss "$U/action.php" -d action=settings.write -o /dev/null \
     --data-urlencode "slideshow-dir=$(jq -r '.settings["photo-directory"] // ""' <<< "$dirs")"
curl -s -m 20 --path-as-is "$U/slide.php/..%252fderbynet.sqlite3" | head -c 15 > "$W/o"
boss "$U/action.php" -d action=settings.write -o /dev/null \
     --data-urlencode "slideshow-dir=$(jq -r '.settings["slideshow-directory"] // ""' <<< "$dirs")"
check "$(has 'SQLite format' < "$W/o")" "slide.php serves the race database"

anon "$U/action.php" -F action=video.upload -F "video=@$W/evil.php;type=video/webm;filename=evil.php" > "$W/o"
check $([ "$(code < "$W/o")" = success ] && echo 1 || echo 0) "video.upload stores a PHP file"

boss "$U/action.php" -F action=photo.upload -F barcode=PWDuploadonly \
     -F "photo=@$W/evil.php;type=image/png;filename=evil.php" > "$W/o"
check $([ "$(code < "$W/o")" = success ] && echo 1 || echo 0) "photo.upload trusts the claimed type"
boss "$U/action.php" -F action=photo.upload -F barcode=PWDuploadonly \
     -F "photo=@$W/polyglot.php;type=image/png;filename=poly.php" >/dev/null
boss "$U/photo.php/head/file/original/poly.php/0" > "$W/o"
check "$(has '<?php' < "$W/o")" "photo.upload keeps a .php extension"

echo "Injection"
for kind in racer award; do
  curl -s -m 20 "$U/render-document.php/$kind/%3Cimg%20src=x%20onerror=alert(1)%3E" > "$W/o"
  check "$(has '<img src=x' < "$W/o")" "render-document.php/$kind XSS (CVE-2024-30920)"
done
boss "$U/playlist.php" -G --data-urlencode "back='\"><script>alert(1)</script>" > "$W/o"
check "$(has '"><script>alert(1)' < "$W/o")" "playlist.php back XSS (CVE-2024-30929)"
boss "$U/photo-thumbs.php" -G --data-urlencode "back='><script>alert(1)</script>" > "$W/o"
check "$(has "'><script>alert(1)" < "$W/o")" "photo-thumbs.php back XSS"
curl -s -m 20 -o /dev/null "$U/kiosk.php" -G --data-urlencode 'address="><img src=x onerror=alert(1)>'
boss "$U/action.php?query=poll.kiosk.all" > "$W/o"
check "$(has '<img src=x' < "$W/o")" "kiosk address XSS on the dashboard"
curl -s -m 20 "$U/racer-results.php" -G --data-urlencode "racerid=0 UNION SELECT 1,'x',1,1,1,0,0,1,1,'PWN'||'ED','PWN'||'ED','','',1,roundid FROM Rounds --" > "$W/o"
check "$(has PWNED < "$W/o")" "racer-results.php SQL injection"
# The injected query stays valid only if the ids parameter reaches SQL verbatim.
a=$(curl -s -m 20 -o /dev/null -w '%{http_code}' "$U/render-document.php/award/SimpleAwardDocument?ids=0)%20AND%20nosuchcolumn%3D(1")
b=$(curl -s -m 20 -o /dev/null -w '%{http_code}' "$U/render-document.php/award/SimpleAwardDocument?ids=0")
check $([ "$a" != "$b" ] && echo 1 || echo 0) "award ids SQL injection"

echo "Things only an official should do"
for args in 'roster.new&top=1&roundid=99999' 'playlist.start' 'photo.crop&image_name=x' \
            'timer.test&test-mode=0' 'timer.assign-device&device=x' 'timer.assign-port&port=x' \
            'timer.assign-flag&flag=x&value=y' 'test.setup&slide=x.png' \
            'round.check_complete&roundid=1' 'racer.pass&racer=99999&value=1' \
            'no.such.action' '../inc/roles'; do
  anon "$U/action.php" -d "action=$args" > "$W/o"
  r=$(code < "$W/o")
  check $([ "$r" = notauthorized ] || [ "$r" = unrecognized ] && echo 0 || echo 1) "anonymous ${args%%&*}"
done
r=$(anon -o /dev/null -w '%{http_code}' "$U/post-timer-log.php" --data-binary 'graffiti')
check $([ "$r" = 401 ] && echo 0 || echo 1) "anonymous post-timer-log.php"
r=$(anon -b PHPSESSID=x -o /dev/null -w '%{http_code}' "$U/device-status-api.php" -d '{"devices":[]}')
check $([ "$r" = 401 ] && echo 0 || echo 1) "anonymous device-status-api.php"

echo "Telling strangers too much"
anon "$U/action.php?query=file.directory.nodata&path=/etc" > "$W/o"
check "$(has '"passwd"' < "$W/o")" "file.directory lists the server's disk"
anon "$U/action.php?query=file.stat&path=/etc/passwd" > "$W/o"
check "$(has readable < "$W/o")" "file.stat probes the server's disk"
boss "$U/action.php" -d action=settings.write -d ballot_password=hunter2 >/dev/null
anon "$U/action.php?query=settings.list" > "$W/o"
check "$(has hunter2 < "$W/o")" "settings.list reveals the ballot password"
anon "$U/action.php?query=settings.list" > "$W/o"
check "$(has sqlite: < "$W/o")" "settings.list reveals the database path"
anon "$U/preferences.php" > "$W/o"
check "$(has hunter2 < "$W/o")" "preferences.php reveals the ballot password"
boss "$U/checkin.php" -o /dev/null
anon "$U/action.php?query=stats" > "$W/o"
check "$(grep -qE 'hunter2|mcheckin-token-key' "$W/o" && echo 1 || echo 0)" "stats reveals passwords or signing keys"
boss "$U/action.php?query=stats" > "$W/o"
check "$(has mcheckin-token-key < "$W/o")" "stats shows officials the signing key"
boss "$U/action.php" -d action=settings.write -d ballot_password= >/dev/null
anon "$U/action.php?query=snapshot.get" > "$W/o"
check "$(has 'RegistrationInfo' < "$W/o")" "snapshot.get exports the roster"
for page in debug_timer_status.php test-elimination-debug.php; do
  r=$(anon -o /dev/null -w '%{http_code}' "$U/$page")
  check $([ "$r" = 404 ] && echo 0 || echo 1) "$page is reachable"
done
curl -s -m 20 -D - -o /dev/null "$U/index.php" > "$W/o"
check $(grep -i '^set-cookie:' "$W/o" | grep -qi httponly && echo 0 || echo 1) "session cookie readable by scripts"


# Last, because it gets this client locked out for a few minutes.
r=$(for i in 1 2 3 4 5 6 7 8 9 10 11 12; do
      anon "$U/action.php" -d action=role.login -d name=Photo -d password=wrong$i | code; done | tail -1)
check $([ "$r" = login-throttled ] && echo 0 || echo 1) "unlimited password guessing"

echo
echo "$GOOD safe, $BAD vulnerable"
[ $BAD = 0 ]
