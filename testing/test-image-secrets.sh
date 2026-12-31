#!/bin/bash
# SD-card images are public: the build must not use secrets, and the Pi must pick
# them up from the card instead. Needs no Pi, root or network.
cd "$(dirname "$0")/.." || exit 2
APPLY=$PWD/extras/imaging/_common/rootfs/usr/local/sbin/derby-apply-secrets.sh
CHECK=$PWD/extras/imaging/_common/check-no-secrets.sh
SHIPPED=$PWD/extras/imaging/_common/rootfs/boot/firmware/derby-secrets.txt
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
pass=0; fail=0
ok() { if eval "$2"; then pass=$((pass+1)); else fail=$((fail+1)); echo "FAIL: $1"; fi; }

# Stand-ins for commands that need root, or may not be installed here
mkdir "$T/bin"
printf '#!/bin/sh\ncat > "$DERBY_ROOT/chpasswd"\n' > "$T/bin/chpasswd"
printf '#!/bin/sh\necho "$1" > "$DERBY_ROOT/chown"\n' > "$T/bin/chown"
command -v wpa_passphrase >/dev/null || cat > "$T/bin/wpa_passphrase" <<'PY'
#!/usr/bin/env python3
import hashlib, sys
print("# reading passphrase from stdin")
p = sys.stdin.readline().rstrip("\n")
if not 8 <= len(p) <= 63: print("Passphrase must be 8..63 characters"); sys.exit(1)
k = hashlib.pbkdf2_hmac("sha1", p.encode(), sys.argv[1].encode(), 4096, 32).hex()
print('network={\n\tssid="%s"\n\t#psk="%s"\n\tpsk=%s\n}' % (sys.argv[1], p, k))
PY
chmod +x "$T"/bin/*; export PATH=$T/bin:$PATH

new() {  # new <role>: a Pi that has just been flashed
    export DERBY_ROOT=$T/$RANDOM$RANDOM
    mkdir -p "$DERBY_ROOT"/{boot/firmware,etc/wpa_supplicant,etc/derbynet,etc/ssh,home,root,var/www,var/lib/derbynet}
    echo "$1" > "$DERBY_ROOT/etc/derby-role"
    cp "$SHIPPED" "$DERBY_ROOT/boot/firmware/"; : > "$DERBY_ROOT/etc/derbynet/cloud-sync-key"
    echo 'derbynet:*:20000:0:99999:7:::' > "$DERBY_ROOT/etc/shadow"
    F=$DERBY_ROOT/boot/firmware/derby-secrets.txt; W=$DERBY_ROOT/etc/wpa_supplicant/wpa_supplicant-wlan0.conf
    K=$DERBY_ROOT/etc/derbynet/cloud-sync-key; KI=$DERBY_ROOT/boot/firmware/cloud-sync-key
}
fill() { python3 - "$F" "$@" <<'PY'
import sys
t = open(sys.argv[1], newline='').read()
for a in sys.argv[2:]:
    k, v = a.split('=', 1); t = t.replace('\n%s=\n' % k, '\n%s=%s\n' % (k, v))
open(sys.argv[1], 'w', newline='').write(t)
PY
}
run() { OUT=$(bash "$APPLY" 2>&1); RC=$?; }

# --- the build
ok "workflow uses no secrets" '! grep -nE "\{\{[^}]*secrets|secrets: *inherit" .github/workflows/build-images.yml'
ok "workflow runs the check" 'grep -q check-no-secrets.sh .github/workflows/build-images.yml'
ok "build scripts take no secrets" '! grep -nE "\\$\{?(WIFI_|CONSOLE_PASSWORD|CLOUD_SYNC_PRIVATE)" extras/imaging/*/customize.sh'
new finishtimer; bash "$CHECK" >/dev/null; ok "clean image passes the check" "[ $? = 0 ]"
leak() { bash "$CHECK" >/dev/null 2>&1; ok "check catches: $1" "[ $? != 0 ]"; new finishtimer; }
printf 'network={\n\tpsk=abc\n}\n' > "$W"; leak "Wi-Fi settings"
fill WIFI_PASSWORD=x; leak "filled-in secrets file"
echo key > "$K"; leak "cloud key"
echo 'derbynet:$6$a$b:1::::::' > "$DERBY_ROOT/etc/shadow"; leak "console password"
touch "$DERBY_ROOT/etc/ssh/ssh_host_rsa_key"; leak "SSH host key"
touch "$DERBY_ROOT/var/www/derbynet.sqlite3"; leak "race database"

# --- Wi-Fi and console password, with awkward characters
PW='p&s\w|"$(x)=# y'
new finishtimer; fill "WIFI_SSID=Race Net & Co" "WIFI_PASSWORD=$PW" "CONSOLE_PASSWORD=-$PW"; run
want=$(python3 -c 'import hashlib,sys;print(hashlib.pbkdf2_hmac("sha1",sys.argv[1].encode(),b"Race Net & Co",4096,32).hex())' "$PW")
ok "Wi-Fi name written" 'grep -qF "ssid=\"Race Net & Co\"" "$W"'
ok "Wi-Fi key correct" 'grep -q "psk=$want" "$W"'
ok "plain password not in the settings" '! grep -qF "$PW" "$W"'
ok "settings private" '[ "$(stat -c %a "$W")" = 600 ]'
h=$(cut -d: -f2 "$DERBY_ROOT/chpasswd"); ok "console password correct" '[ "$(printf %s "-$PW" | openssl passwd -6 -salt "$(cut -d\$ -f3 <<<"$h")" -stdin)" = "$h" ]'
ok "file is blank again" 'cmp -s "$F" "$SHIPPED"'
ok "nothing logged" '! grep -qF "$PW" <<<"$OUT" && ! grep -q Race <<<"$OUT"'
cp "$W" "$T/w"; run; ok "next boot changes nothing" 'cmp -s "$W" "$T/w" && [ $RC = 0 ] && [ -z "$OUT" ]'
fill "WIFI_SSID=Other" "WIFI_PASSWORD=newpassword"; run; ok "password can be changed later" 'grep -q "Other" "$W" && ! grep -q "Race Net" "$W"'

# --- saved by Windows Notepad
new derbydisplay; fill WIFI_SSID=Net WIFI_PASSWORD=password1; { printf '\xef\xbb\xbf'; sed 's/$/\r/' "$F"; } > "$F.w"; mv "$F.w" "$F"; run
ok "Windows file works" 'grep -q "ssid=\"Net\"" "$W" && ! grep -q $'"'\r'"' "$W"'
ok "Windows file blanked" '! grep -qE "password1|SSID=Net" "$F"'
new finishtimer; { printf '\xef\xbb\xbf'; printf 'WIFI_SSID=Net\r\nWIFI_PASSWORD=password1'; } > "$F"; run
ok "bare file with a byte-order mark works" 'grep -q "ssid=\"Net\"" "$W" && ! grep -qE "password1|=Net" "$F"'

# --- mistakes
new finishtimer; echo old > "$W"; fill WIFI_SSID=Net WIFI_PASSWORD=short; run
ok "bad password: old settings kept, boot continues" '[ "$(cat "$W")" = old ] && [ $RC = 0 ]'
ok "bad password: left to fix, with a message" 'grep -q "WIFI_PASSWORD=short" "$F" && grep -q ERROR <<<"$OUT" && ! grep -q short <<<"$OUT"'
new finishtimer; rm "$F"; run; ok "no file: boot continues" '[ $RC = 0 ]'
new derbypi; fill WIFI_SSID=Net WIFI_PASSWORD=password1; run; ok "central Pi ignores Wi-Fi" '[ ! -e "$W" ] && ! grep -q password1 "$F"'

# --- cloud sync key
ssh-keygen -q -t ed25519 -N '' -f "$T/k"; ssh-keygen -q -t ed25519 -N secret -f "$T/kp"
new derbypi; sed 's/$/\r/' "$T/k" > "$KI"; run
ok "key installed" 'cmp -s "$K" "$T/k" && [ "$(stat -c %a "$K")" = 600 ] && [ "$(cat "$DERBY_ROOT/chown")" = derbynet:derbynet ]'
ok "key removed from the boot drive" '[ ! -e "$KI" ]'
echo junk > "$KI"; run; ok "bad key: old one kept" 'cmp -s "$K" "$T/k" && [ -e "$KI" ] && [ $RC = 0 ]'
cp "$T/kp" "$KI"; run; ok "key with a passphrase refused" 'cmp -s "$K" "$T/k"'
new finishtimer; cp "$T/k" "$KI"; run; ok "other Pis don't keep the key" '[ ! -s "$K" ] && [ ! -e "$KI" ]'

echo "image secrets tests: $pass passed, $fail failed"
[ $fail = 0 ]
