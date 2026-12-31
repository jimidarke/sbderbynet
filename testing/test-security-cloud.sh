#! /bin/bash
#
# Attacks the public (DERBYNET_CLOUD_MODE) server as somebody with a sandbox of
# their own, trying to get at other sandboxes and at the server itself.  Creates
# two sandboxes.  Only for a throwaway server you own.
#
#   test-security-cloud.sh BASE_URL [INTERNAL_TOKEN]
#
# INTERNAL_TOKEN is the server's DERBYNET_INTERNAL_TOKEN; with it, also checks
# that the race server can still get in.  Exits non-zero if any attack succeeds.

if [ -z "$1" ]; then echo "usage: $0 BASE_URL [INTERNAL_TOKEN]"; exit 2; fi
U=${1%/}; TOKEN=$2
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
BAD=0; GOOD=0
check() { if [ "$1" = 1 ]; then BAD=$((BAD + 1)); echo "  VULNERABLE  $2"; else GOOD=$((GOOD + 1)); echo "  safe        $2"; fi; }
works() { if [ "$1" = 1 ]; then GOOD=$((GOOD + 1)); echo "  works       $2"; else BAD=$((BAD + 1)); echo "  BROKEN      $2"; fi; }
as() { local who=$1; shift; curl -s -m 20 -c "$W/$who" -b "$W/$who" "$@"; }
code() { jq -r '.outcome.code // empty' 2>/dev/null; }
ok() { [ "$(code)" = success ] && echo 1 || echo 0; }
VICTIM=v$RANDOM$RANDOM; MINE=a$RANDOM$RANDOM

echo "Sandboxes"
as victim "$U/action.php" -d action=tenant-create.nodata -d slug=$VICTIM > "$W/o"
VPW=$(jq -r '.password // empty' "$W/o" 2>/dev/null)
works $([ -n "$VPW" ] && echo 1 || echo 0) "creating a sandbox gives a password"
works "$(as victim "$U/action.php" -d action=role.login -d name=RaceCoordinator -d "password=$VPW" | ok)" "sandbox password logs in as coordinator"
works "$(as victim "$U/action.php" -d action=settings.write -d n-lanes=3 | ok)" "sandbox coordinator can change settings"
check "$(as x1 "$U/action.php" -d action=tenant-select.nodata -d slug=$VICTIM | ok)" "open somebody else's sandbox, no password"
check "$(as x1 "$U/action.php" -d action=tenant-select.nodata -d slug=$VICTIM -d password=derbynet | ok)" "open it with the old published password"
works "$(as friend "$U/action.php" -d action=tenant-select.nodata -d slug=$VICTIM -d "password=$VPW" | ok)" "open it with the right password"
forged=$(curl -s -m 20 -H "X-DerbyNet-Tenant: $VICTIM" -H "X-DerbyNet-Internal-Token: guess" "$U/action.php?query=class.list")
check $(echo "$forged" | grep -q '"classes"' && echo 1 || echo 0) "forged internal headers"

echo "Roles"
as me "$U/action.php" -d action=tenant-create.nodata -d slug=$MINE > "$W/o"; MPW=$(jq -r '.password // empty' "$W/o" 2>/dev/null)
for pw in derbynet doyourbest ''; do
  check "$(as me "$U/action.php" -d action=role.login -d name=RaceCoordinator -d "password=$pw" | ok)" "coordinator with password '$pw'"
done
check "$(as me "$U/action.php" -d action=role.login -d name=Timer -d password= | ok)" "Timer role with no password"
as me "$U/action.php" -d action=role.login -d name= -d password= >/dev/null
check $([ "$(as me "$U/action.php" -d action=class.add -d name=x | code)" = notauthorized ] && echo 0 || echo 1) "anonymous visitor can change a sandbox"
as me "$U/kiosk.php" -o /dev/null
check $([ "$(as me "$U/action.php" -d action=award.present -d key= -d reveal=0 | code)" = notauthorized ] && echo 0 || echo 1) "kiosk.php grants award permission"

echo "The server, as a coordinator of my own sandbox"
as me "$U/action.php" -d action=role.login -d name=RaceCoordinator -d "password=$MPW" >/dev/null
for a in 'settings.write&photo-dir=/etc' 'settings.write&video-dir=/tmp' 'settings.write&slideshow-dir=/etc' \
         'settings.write&log-dir=/tmp' 'settings.write&images-dir=../inc' 'database.execute&script=balloting' \
         'simulate-race' 'setup.nodata&ez-new=x' 'snapshot.put' 'file.directory.new.nodata&path=/tmp/x' \
         'elimination.config.save&filename=x.json' 'preferences.upload' 'kiosk.assign&address=k&page=inc/roles.inc'; do
  check "$(as me "$U/action.php" -d "action=$a" | ok)" "${a}"
done
for q in 'file.directory.nodata&path=/etc' 'file.stat&path=/etc/passwd' \
         'elimination.config.detail&file=../../inc/roles.inc'; do
  check "$(as me "$U/action.php?query=$q" | grep -qE 'passwd"|readable|unlimited' && echo 1 || echo 0)" "query $q"
done
check "$(as me "$U/action.php?query=settings.list" | grep -q 'sqlite:' && echo 1 || echo 0)" "settings.list shows the database path"

echo "Race server"
if [ -n "$TOKEN" ]; then
  svc() { curl -s -m 20 -H "X-DerbyNet-Tenant: $VICTIM" -H "X-DerbyNet-Internal-Token: $TOKEN" "$@"; }
  svc -D "$W/h" "$U/action.php" -d action=role.login -d name=Timer -d password= > "$W/o"
  works "$(ok < "$W/o")" "race server logs in with the internal token"
  works $([ "$(grep -ci '^set-cookie: PHPSESSID' "$W/h")" = 1 ] && echo 1 || echo 0) "login sends exactly one session cookie"
  C=$(grep -i '^set-cookie: PHPSESSID' "$W/h" | sed 's/^[^:]*: //; s/;.*//')
  works $([ "$(svc -b "$C" -o /dev/null -w '%{http_code}' "$U/action.php" -d action=timer-message -d message=HEARTBEAT)" = 200 ] && echo 1 || echo 0) "race server can send timer messages"
fi

echo "Flooding"
r=$(for i in 1 2 3 4 5 6; do as x$i "$U/action.php" -d action=tenant-create.nodata -d slug=f$RANDOM$RANDOM | code; done | tail -1)
check $([ "$r" = create-throttled ] && echo 0 || echo 1) "unlimited sandbox creation"
r=$(for i in 1 2 3 4 5 6 7 8 9 10 11; do as x "$U/action.php" -d action=tenant-select.nodata -d slug=$VICTIM -d password=no$i | code; done | tail -1)
check $([ "$r" = login-throttled ] && echo 0 || echo 1) "unlimited sandbox password guessing"

echo; echo "$GOOD good, $BAD bad"; [ $BAD = 0 ]
