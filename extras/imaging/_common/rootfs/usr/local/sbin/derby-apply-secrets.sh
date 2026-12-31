#!/bin/bash
# derby-apply-secrets.sh — moves secrets from the card's boot partition into
# place. Images are published, so they contain none; the operator adds them
# after flashing. Runs at every boot (derby-apply-secrets.service).
#
#   derby-secrets.txt   WIFI_SSID, WIFI_PASSWORD, CONSOLE_PASSWORD
#   cloud-sync-key      SSH private key for cloud sync (derbypi only)
#
# Applied values are blanked in the file. Invalid ones are left there to fix.
# Never logs a value, and never stops the Pi from booting.

set -uo pipefail
ROOT=${DERBY_ROOT:-}      # set only by testing/test-image-secrets.sh
BOOT=$ROOT/boot/firmware
FILE=$BOOT/derby-secrets.txt
KEY_IN=$BOOT/cloud-sync-key
WPA=$ROOT/etc/wpa_supplicant/wpa_supplicant-wlan0.conf
KEY_OUT=$ROOT/etc/derbynet/cloud-sync-key
ROLE=$(cat "$ROOT/etc/derby-role" 2>/dev/null)
umask 077
export LC_ALL=C

log() { echo "[derby-secrets] $*"; }

# Everything after the first "=", without Notepad's CRs or byte-order mark.
value() { sed -e '1s/^\xEF\xBB\xBF//' -e 's/\r$//' "$FILE" | sed -n "s/^$1=//p" | tail -n1; }
blank() { sed -i "s/^\(\xEF\xBB\xBF\)\?$1=.*/$1=/" "$FILE"; }

apply_wifi() {
    local ssid pass net
    ssid=$(value WIFI_SSID); pass=$(value WIFI_PASSWORD)
    [[ -n $ssid || -n $pass ]] || return 0
    if [[ $ROLE == derbypi ]]; then
        log "Wi-Fi isn't used on this Pi; ignoring it"
        blank WIFI_SSID; blank WIFI_PASSWORD
        return 0
    fi
    # The password goes in on stdin, so it never shows in the process list.
    # Comment lines are dropped: one of them is the plain password.
    net=$(printf '%s\n' "$pass" | wpa_passphrase "$ssid" 2>/dev/null | grep -v '^[[:space:]]*#')
    if ! grep -qE '^[[:space:]]*ssid=.+' <<<"$net" ||
       ! grep -qE '^[[:space:]]*psk=[0-9a-f]{64}$' <<<"$net"; then
        log "ERROR: Wi-Fi not changed: needs a name, and a password of 8 to 63 characters"
        return 0
    fi
    # The name must end in -wlan0: wpa_supplicant@wlan0.service reads that file.
    if printf '%s\n' "country=CA" "ctrl_interface=DIR=/var/run/wpa_supplicant GROUP=netdev" \
            "update_config=1" "" "$net" > "$WPA.new" && mv "$WPA.new" "$WPA"; then
        blank WIFI_SSID; blank WIFI_PASSWORD
        log "Wi-Fi set"
    else
        log "ERROR: couldn't write the Wi-Fi settings"
    fi
}

apply_console() {
    local pass hash
    pass=$(value CONSOLE_PASSWORD)
    [[ -n $pass ]] || return 0
    hash=$(printf '%s' "$pass" | openssl passwd -6 -stdin)
    if [[ $hash == \$6\$* ]] && echo "derbynet:$hash" | chpasswd -e; then
        blank CONSOLE_PASSWORD
        log "console password set"
    else
        log "ERROR: console password not changed"
    fi
}

apply_cloud_key() {
    if [[ $ROLE != derbypi ]]; then
        rm -f "$KEY_IN"
        log "cloud-sync-key isn't used on this Pi; removed it"
        return 0
    fi
    { tr -d '\r' < "$KEY_IN"; echo; } | sed '/^$/d' > "$KEY_OUT.new"
    if ssh-keygen -y -P '' -f "$KEY_OUT.new" >/dev/null 2>&1 &&
       chown derbynet:derbynet "$KEY_OUT.new" && mv "$KEY_OUT.new" "$KEY_OUT"; then
        rm -f "$KEY_IN"
        log "cloud sync key installed"
    else
        rm -f "$KEY_OUT.new"
        log "ERROR: cloud-sync-key isn't a usable private key without a passphrase; left it in place"
    fi
}

if [[ -f $FILE ]]; then apply_wifi; apply_console; fi
if [[ -f $KEY_IN ]]; then apply_cloud_key; fi
sync
exit 0
