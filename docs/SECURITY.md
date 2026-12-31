# Security

What's exposed, who is trusted, and how to check it still holds.

## Who is trusted

| | Race-day Pi | Cloud VPS |
|---|---|---|
| Network | Private `192.168.100.x` | The whole internet |
| Anonymous visitor | Trusted a little: kiosks and replay stations don't log in | Not at all |
| Coordinator | Trusted: it's you | **Not trusted.** Anybody can create a sandbox and be its coordinator |
| Race server | Logs in as `Timer`, no password | Must also send `DERBYNET_INTERNAL_TOKEN`; Caddy strips that header from outside requests |

"Cloud" means `DERBYNET_CLOUD_MODE` is set.

## How it's enforced

- **Every ajax handler is listed in `website/inc/action-permissions.inc`** with the
  permission it needs, checked by `action.php` before anything else happens. A
  handler that isn't listed is refused, so a new one needs a new line there.
  `ACTION_LAN_ONLY` means anyone on the Pi but a coordinator in the cloud;
  `ACTION_LOCAL` means a coordinator on the Pi and nobody in the cloud.
- **Kiosk pages** run as PHP, so `resolve_kiosk_page()` only accepts `.kiosk` files
  inside the kiosks directories, when a page is assigned and again when it's loaded.
- **Uploads** are identified by content and always stored with a matching extension
  (`inc/upload-checks.inc`). nginx runs only top-level and `virtual/` pages, so even
  a stray `.php` file elsewhere wouldn't run.
- **Logins**: ten wrong passwords from one address locks it out for five minutes.
- **Mobile check-in** needs a login, or the QR code from the Check-In page. The code
  works for an hour from when that page was loaded; reload the page for a fresh one.
- **Sandboxes** each have a password, generated and shown once at creation. It opens
  the sandbox and logs in to its roles. One without a password stays locked until
  `scripts/derbyvps.sh tenant-password <name>`.
- **Containers**: the web app and race server can't see the Pi-synced race database.
  Votes and feedback go to `derbynet-audience`, which shares a network only with
  Caddy. Breaking into any one of them doesn't change the spectator pages.

## What the public can reach

| Where | What |
|---|---|
| `live.…/<token>/*` | Static spectator pages: pinny and age group, never names |
| `live.…/<token>/vote-submit`, `feedback-submit` | The `derbynet-audience` container |
| The app host | Sandbox picker, creation (5 an hour per address, 50 in all), and whatever is in a sandbox you have the password for |
| `/mqtt` | Browser virtual devices, confined by the broker ACL to `derbynet/t/…` |

## Known limits

- The browser MQTT login is shared by all sandboxes. A sandbox coordinator can send
  fake timer messages to another sandbox if they know its name. It can't reach the
  Pi or the spectator pages.
- One phone can vote again by clearing its cookies. `derbyvps.sh votes` points out
  addresses with many ballots; venue Wi-Fi will show up there too, so use judgment.
- The Pi serves plain HTTP. Anybody on the race network could watch passwords go by,
  so keep that Wi-Fi's password to officials.

## Before each event

1. Change the Pi's role passwords in `local/config-roles.inc`. The ones DerbyNet
   ships with are public, and so is the RaceCrew password in this repository
   (`extras/soapbox/infra/starttimer/src/main.py`). The start timer needs the new one.
2. `scripts/derbyvps.sh stats-token rotate`, then print the new QR code. Never put
   the token in this repository, which is public.
3. Run the checks below.

## Checking

Run these against a server you own and don't mind writing to:

```
php testing/test-action-permissions.php                        # every handler listed?
testing/test-security.sh http://localhost/derbynet PASSWORD    # attacks on a Pi-style server
testing/test-security-cloud.sh http://localhost/derbynet       # attacks on the cloud server
testing/test-audience-voting.sh http://live.localhost/TOKEN    # voting, with an open ballot
```

Against the code from before December 2026, most of the first script's 47 attacks worked.
