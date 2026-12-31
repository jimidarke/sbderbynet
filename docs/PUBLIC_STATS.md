# Public Spectator Pages

Phone pages for the audience, opened from a QR code. They're static files rendered
from the copy of the race database that the Pi pushes to the cloud server.

| Page | Shows |
|---|---|
| `schedule.html` | Current and upcoming heats, and the last two finished |
| `recent.html` | The last 10 results |
| `myraces.html` → `me/<pinny>.html` | One racer's heats for the whole event |
| `vote.html` | Audience voting, while it's open |
| `feedback.html` | A 150-character note to the organizers |

All are under `https://<spectator host>/<token>/`. Anything else is a plain 404.

**Never put names or other personal details on these pages**: pinny number, age group
and times only.

**The token is a secret and this repository is public**, so never write it here.
`./scripts/derbyvps.sh stats-token show` prints it.

## Race day

```sh
./scripts/derbyvps.sh stats-token rotate                # new token, before printing
./scripts/derbyvps.sh stats-token qr --out derby-qr.png
```

Scan the QR on a phone using cellular data. The schedule should appear, and changing a
character of the token should give a 404. Don't rotate during the event: it breaks the
printed codes and restarts the vote count.

**Before racing starts**, a splash page can stand in for the schedule and results:

```sh
./scripts/derbyvps.sh splash on "Doors open at 9am"     # also: off, status
```

## Voting

Set it up on the Pi's Judging page: choose how many votes each award gets, then open
the voting. A button appears on the spectator pages within seconds, and goes away when
you close it. The Pi's ballot password doesn't apply here.

```sh
./scripts/derbyvps.sh votes      # the tally, and addresses with many ballots
```

Votes aren't copied to the Pi: read the tally, then assign the awards yourself. Each
phone gets one ballot, held by a signed cookie, and can change it until voting closes.
Clearing cookies allows another vote.

## Feedback

```sh
./scripts/derbyvps.sh feedback show            # count and last 5
./scripts/derbyvps.sh feedback dump [file]     # all of it, as JSON lines
```

Every submission is kept, with its device id and IP address so you can spot spam.
Those are personal data: don't publish the file.

## How updates reach a phone (5–12 seconds)

1. A schedule, heat or result change on the Pi touches
   `/run/derbynet-cloud-sync.trigger`, which starts `cloud-sync.sh`. A 30-second timer
   catches anything missed.
2. `cloud-sync.sh` copies the database to the server and swaps it into place. Only one
   copy runs at a time.
3. `derbynet-stats-gen` notices the change and renders the pages and `version.txt`.
4. Phones check `version.txt` every 4 seconds, and reload when it changes.

In [ad-hoc mode](ADHOC.md) the same pages show recent races and a leaderboard.

## Connecting the Pi

The Pi's image has cloud sync turned off until you do this for a new server:

1. Make a key pair: `ssh-keygen -t ed25519 -f cloud-sync-key -N "" -C derbypi-fleet-sync`
2. Copy the private key, named `cloud-sync-key`, to the boot drive of the Pi's card, then
   restart the Pi. It moves the key into place. Never put it in the repository or an image.
3. On the server, add the public key to the sync user's `~/.ssh/authorized_keys`. The
   prefix limits it to pushing the database:
   ```
   command="/opt/sbderbynet/installer/docker-cloud/scripts/cloud-sync-recv.sh",restrict ssh-ed25519 AAAA…
   ```
4. Under `extras/imaging/derbypi/rootfs/etc/`, set `CLOUD_HOST` in
   `default/derbynet-cloud-sync` and the server's host keys in
   `derbynet/cloud-sync-known_hosts`. Rebuild the image, or edit the same files on
   the Pi.
5. Check it with `journalctl -u derbynet-cloud-sync -n 50`.

To replace a leaked key, repeat steps 1–3 and remove the old line on the server.

## Troubleshooting

| Problem | Check |
|---|---|
| "Awaiting race start" during a race | Last sync time in `derbyvps.sh audit`; then the Pi's `journalctl -u derbynet-cloud-sync` |
| "SSH key not readable" on the Pi | No key installed: do step 2 above |
| "scp DB failed" on the Pi | No signal, or the key isn't in `authorized_keys` |
| Pages are old but the sync works | `derbyvps.sh logs derbynet-stats-gen` |
| 404 on a good link | `derbyvps.sh logs caddy` |

## Code

| | |
|---|---|
| Rendering and templates | `installer/docker-cloud/stats-gen/` |
| Voting and feedback | `installer/docker-cloud/audience/` |
| Routes and headers | `installer/docker-cloud/Caddyfile` |
| Push from the Pi | `extras/soapbox/infra/server/cloud-sync.sh` |
| Tests | `testing/test-{stats-render,stats-render-loop,cloud-sync-trigger,cloud-push-integration,audience-voting}.sh` |
