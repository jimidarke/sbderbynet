#!/bin/bash
# Last step of an image build: images are public, so fail if this one holds
# credentials. DERBY_ROOT is set only by testing/test-image-secrets.sh.
set -uo pipefail
ROOT=${DERBY_ROOT:-}
bad=0
fail() { echo "[check-no-secrets] FATAL: $*"; bad=1; }

grep -rqsE '^[[:space:]]*(psk|password)=' "$ROOT/etc/wpa_supplicant" "$ROOT/etc/NetworkManager/system-connections" \
    && fail "Wi-Fi credentials in the image"
grep -qsE '^[A-Z_]+=[[:space:]]*[^[:space:]]' "$ROOT/boot/firmware/derby-secrets.txt" \
    && fail "derby-secrets.txt is filled in"
[[ -s $ROOT/etc/derbynet/cloud-sync-key || -e $ROOT/boot/firmware/cloud-sync-key ]] \
    && fail "cloud sync key in the image"
grep -E '^[^:]+:!?\$' "$ROOT/etc/shadow" | cut -d: -f1 | grep -q . \
    && fail "an account has a password"
grep -rlIsE -- '-----BEGIN ([A-Z]+ )?PRIVATE KEY-----' "$ROOT/etc/derbynet" "$ROOT/home" "$ROOT/root" \
    "$ROOT/boot/firmware" "$ROOT/opt/derbynet" "$ROOT/var/lib/infra" "$ROOT/var/www" | grep . \
    && fail "private key in the image"
compgen -G "$ROOT/etc/ssh/ssh_host_*" >/dev/null && fail "SSH host keys in the image"
find "$ROOT/var/www" "$ROOT/var/lib/derbynet" -name '*.sqlite3' ! -name skeleton.sqlite3 2>/dev/null | grep . \
    && fail "race database in the image"

[[ $bad == 0 ]] && echo "[check-no-secrets] OK"
exit $bad
