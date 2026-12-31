#! /bin/bash
#
# Exercises audience voting through the public spectator URL, including the ways
# somebody might try to cheat.  Records votes: only for a test server.
#
#   test-audience-voting.sh SPECTATOR_URL        e.g. http://live.localhost/TOKEN
#
# The ballot must be open, with at least one award on it.

if [ -z "$1" ]; then echo "usage: $0 SPECTATOR_URL"; exit 2; fi
U=${1%/}; W=$(mktemp -d); trap 'rm -rf "$W"' EXIT; PASS=0; FAIL=0
expect() { if [ "$2" = "$3" ]; then PASS=$((PASS+1)); echo "  PASS: $1"; else FAIL=$((FAIL+1)); echo "  FAIL: $1 (wanted $2, got $3)"; fi; }
# Cookies are Secure; replay them by hand so this works over plain http too.
enroll() { curl -s -m 10 -D - -o /dev/null "$U/vote-submit" | tr -d '\r' | sed -n 's/^[Ss]et-[Cc]ookie: \(ballot=[^;]*\).*/\1/p'; }
vote() { curl -s -m 10 -o "$W/o" -w '%{http_code}' -H "Cookie: $1" -H 'Content-Type: application/json' -d "$2" "$U/vote-submit"; }
mine() { curl -s -m 10 -H "Cookie: $1" "$U/vote-submit" | jq -c ".votes[\"$A\"] // []"; }

curl -s -m 10 "$U/ballot.json" > "$W/ballot"
expect "ballot is open" true "$(jq .open "$W/ballot")"
A=$(jq '.awards[0].id' "$W/ballot"); MAX=$(jq '.awards[0].max' "$W/ballot")
P1=$(jq -r '.awards[0].choices[0]' "$W/ballot"); P2=$(jq -r '.awards[0].choices[1]' "$W/ballot")
expect "vote page is served" 200 "$(curl -s -m 10 -o /dev/null -w '%{http_code}' "$U/vote.html")"

C=$(enroll); D=$(enroll)
expect "each device gets its own ballot" yes "$([ -n "$C" ] && [ "$C" != "$D" ] && echo yes)"
flags=$(curl -s -m 10 -D - -o /dev/null "$U/vote-submit" | grep -i '^set-cookie' | tr 'A-Z' 'a-z')
for f in httponly secure samesite=strict; do expect "cookie is $f" yes "$(echo "$flags" | grep -q "$f" && echo yes)"; done
expect "vote accepted" 200 "$(vote "$C" "{\"award\":$A,\"choices\":[\"$P1\"]}")"
expect "vote remembered" "[\"$P1\"]" "$(mine "$C")"
expect "vote changed" 200 "$(vote "$C" "{\"award\":$A,\"choices\":[\"$P2\"]}")"
expect "change replaces the old vote" "[\"$P2\"]" "$(mine "$C")"
expect "another device doesn't see it" "[]" "$(mine "$D")"
expect "vote withdrawn" 200 "$(vote "$C" "{\"award\":$A,\"choices\":[]}")"
expect "withdrawn vote is gone" "[]" "$(mine "$C")"

expect "no cookie" 403 "$(vote "x=y" "{\"award\":$A,\"choices\":[\"$P1\"]}")"
expect "forged cookie" 403 "$(vote "ballot=$(printf '%032d.%064d' 1 2)" "{\"award\":$A,\"choices\":[\"$P1\"]}")"
expect "too many choices" 400 "$(vote "$C" "{\"award\":$A,\"choices\":[$(for _ in $(seq $((MAX+1))); do printf '"%s",' "$P1"; done | sed 's/,$//')]}")"
expect "unknown pinny" 400 "$(vote "$C" "{\"award\":$A,\"choices\":[\"9999\"]}")"
expect "unknown award" 400 "$(vote "$C" "{\"award\":99999,\"choices\":[\"$P1\"]}")"
expect "SQL in the pinny" 400 "$(vote "$C" "{\"award\":$A,\"choices\":[\"1' OR 1=1--\"]}")"
expect "wrong types" 400 "$(vote "$C" "{\"award\":\"$A\",\"choices\":\"$P1\"}")"
expect "not JSON" 400 "$(vote "$C" "award=$A")"
head -c 20000 /dev/zero | tr '\0' 'x' > "$W/big"
r=$(curl -s -m 10 -o /dev/null -w '%{http_code}' -H "Cookie: $C" --data-binary "@$W/big" "$U/vote-submit")
expect "oversized body refused" yes "$([ "$r" = 413 ] || [ "$r" = 400 ] && echo yes)"
for p in tally tally.php vote-submit.php feedback-submit.php audience/vote.key votes.sqlite3 health.php; do
  expect "$p isn't served" 404 "$(curl -s -m 10 -o /dev/null -w '%{http_code}' "$U/$p")"
done
expect "wrong token" 404 "$(curl -s -m 10 -o /dev/null -w '%{http_code}' "${U%/*}/nope/vote-submit")"
expect "feedback still works" 200 "$(curl -s -m 10 -o /dev/null -w '%{http_code}' -H 'Content-Type: application/json' -d '{"device_id":"test","text":"hello"}' "$U/feedback-submit")"

echo; echo "$PASS passed, $FAIL failed"; [ $FAIL = 0 ]
