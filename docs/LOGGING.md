# Server-Side Logging Map

Where every log line ends up on the SBDerbyNet cloud twin, and how to find
it fast. For the on-track (race-day) side jump to
[Race-day (on-Pi) logging map](#race-day-on-pi-logging-map) below; for the
unified framework itself see `extras/soapbox/infra/server/LOGGING.md`.

## TL;DR

```sh
./scripts/derbyvps.sh logs --where        # prints the live map
./scripts/derbyvps.sh logs                # tail all services
./scripts/derbyvps.sh logs derbynet-web   # tail one service
```

## The map

### Container stdout (rotated automatically)

Every service writes its main log stream to the container's stdout. Docker's
json-file driver captures it. We've configured rotation in
`installer/docker-cloud/docker-compose.yml`: **max 10 MB × 3 files per
service** (so up to ~30 MB per container, no disk-fill risk).

| Service | What's in stdout | How to read |
|---|---|---|
| `derbynet-caddy` | HTTP access log + LE cert events + redirect/proxy decisions | `derbyvps.sh logs caddy` |
| `derbynet-mqtt` | broker startup + connect/disconnect events + ACL denials | `derbyvps.sh logs mqtt` |
| `derbynet-web` | nginx access log + PHP-FPM startup + PHP application errors | `derbyvps.sh logs derbynet-web` |
| `derbynet-race-server` | derbylogger.py output (set `DERBY_CONSOLE_LOG=true` in `.env`) | `derbyvps.sh logs race-server` |
| `derbynet-stats-gen` | render loop ticks + SQLITE_BUSY retries + WARN render failed | `derbyvps.sh logs derbynet-stats-gen` |
| `derbynet-audience` | vote and feedback errors | `derbyvps.sh logs derbynet-audience` |

Direct access without the wrapper:

```sh
ssh ... 'sudo docker logs derbynet-caddy --tail=200'
ssh ... 'sudo docker logs -f derbynet-mqtt'
```

### Persistent volume-backed files

Volumes survive container recreates (deploys, restarts, image updates).
None of these are size-capped at the volume level — keep an eye via
`sudo du -sh /var/lib/docker/volumes/*/_data`. They're typically tiny.

| File (inside container) | Volume name | What's in it |
|---|---|---|
| `/var/log/nginx/access.log` | `derbynet_web_nginx_logs` | request-by-request access log with timing (no request bodies) |
| `/var/log/nginx/error.log`  | `derbynet_web_nginx_logs` | nginx-level errors (502s, timeouts, syntax) |
| `/var/log/php83/error.log`  | `derbynet_web_php_logs` | PHP application errors and warnings (`error_log = /var/log/php83/error.log` set in `99-sbderbynet-logging.ini`) |
| `/var/log/derbynet.log`     | `derbynet_logs` | derbylogger.py text format (only when `DERBY_CONSOLE_LOG=false`) |
| `/var/log/derbynet.jsonl`   | `derbynet_logs` | derbylogger.py JSON format |
| `/mosquitto/log/mosquitto.log` | `mqtt_log` | broker file log (in addition to stdout) |

Quick way to peek a volume without exec'ing into the container:

```sh
ssh ... 'sudo docker run --rm -v derbynet_web_nginx_logs:/v alpine \
         tail -50 /v/access.log'
```

### Wrapper deploy trail

Every SSH call `derbyvps.sh` makes is logged to two places, with timestamps:

| Path | Lifetime |
|---|---|
| `scripts/.derbyvps-deploy.log` (dev box) | unbounded; gitignored |
| `/var/log/sbderbynet-deploy.log` (VPS) | rotated weekly, keep 4 (`/etc/logrotate.d/sbderbynet`) |

Tail the remote one in real time during a deploy:

```sh
ssh ... 'sudo tail -f /var/log/sbderbynet-deploy.log'
```

### Host-level systemd journal

`journalctl` captures system-level events (kernel, sshd, docker daemon
itself, cloud-init). Useful for:

- `sudo journalctl -u docker` — docker daemon issues
- `sudo journalctl -u ssh -p err` — SSH errors and brute-force attempts
- `sudo journalctl --since "1 hour ago"` — recent everything

## What goes where for common questions

> **"Did Caddy serve my request?"** → `derbyvps.sh logs caddy` (every request
> appears with status code, response time, and which backend served it)

> **"Why is `/derbynet/foo.php` 500-ing?"** → first look at
> `derbyvps.sh logs derbynet-web` for the PHP error; for persistent records
> read `/var/log/php83/error.log` from the `derbynet_web_php_logs` volume

> **"Did a virtual device connect to the broker?"** → `derbyvps.sh logs mqtt`
> shows connect/disconnect events; `/mosquitto/log/mosquitto.log` has the
> same content but persists across container recreates

> **"What did the race server do during heat 5?"** → currently `docker logs
> derbynet-race-server` (we have `DERBY_CONSOLE_LOG=true`). To get the file
> form with correlation IDs, flip `DERBY_CONSOLE_LOG=false` in `.env` and
> deploy; the race-server then writes `/var/log/derbynet.log` and
> `/var/log/derbynet.jsonl` (visible via `derbynet_logs` volume).

> **"What changed on the VPS in the last week?"** →
> `sudo less /var/log/sbderbynet-deploy.log`. Every deploy lists tag,
> timestamp, deployer, and full SSH commands.

> **"The page only says something failed"** → repeat the request with `docker exec
> derbynet-web curl …`: the browser hides PHP errors that the raw reply shows

## Things this map deliberately does NOT cover

- **Off-host log shipping.** No Loki, no Splunk, no journald-remote. If you
  ever scale beyond one VPS, this is where to add it. For one cloud twin,
  `docker logs` + the volume files are enough.
- **Audit logs for race-server actions.** The race-server writes results
  directly to SQLite — to reconstruct race history use the `RaceChart` and
  `Events` tables, not log files.
- **HTTP access log shipping.** Nginx access log stays on the VPS. If you
  ever want analytics, point a tool at `derbynet_web_nginx_logs` volume.

## Disk usage sanity check

Run `derbyvps.sh audit` at any time. The "RESOURCES" section reports
`df -h /`. As a rough budget for race day:

- Containers: ≤ 180 MB total log (6 services × 30 MB cap)
- Volumes: typically < 50 MB total unless something's wrong
- Race DB: small (few MB even for a full event)

If `df` shows < 4 GB free, the wrapper's preflight will refuse to deploy.

## Race-day (on-Pi) logging map

The on-track stack is more distributed than the cloud twin: there's no
Docker, the network is isolated (`192.168.100.0/24`), and four classes of
device write logs (race-server Pi, finishtimer Pis, ESP32 start timer,
derby displays). All of them converge on **one file on the race-server Pi**
via rsyslog UDP.

### One file to rule them all

`/var/log/derbynet.jsonl` on the race-server Pi (192.168.100.10) is the
single canonical timeline. Every component — local Python, PHP, finishtimer
Pis over rsyslog UDP 514, ESP32 over rsyslog UDP 514 — ends up in this file
with a consistent JSONL schema:

```json
{"ts":"2026-05-20T09:00:01.523-06:00","level":"INFO","device":"FINISH2",
 "component":"finishtimer","msg":"Toggle Changed to: False",
 "corr_id":"heat-3-7-1716230400123","seq":42}
```

The `corr_id` field is the heat correlation_id (see
`extras/soapbox/infra/server/LOGGING.md#heat-correlation-ids`); it lets you
filter every component's events for a single heat with one tool.

### Per-component map

| Component | Local file | Forwarded? | Persistence | NTP source |
|---|---|---|---|---|
| Race-server Pi | `/var/log/derbynet.{log,jsonl}` | n/a (this *is* the destination) | DS3231 RTC + chrony; daily gz archives under `/var/lib/derbynet/logs/archive/` | chrony with public NTP + RTC fallback |
| Finishtimer Pi (each lane) | `/var/log/derbynet.log` + systemd-journald (20 MB ring) | rsyslog UDP → race-server | journald survives reboot; rsyslog forwarding is the primary durable path | systemd-timesyncd → `192.168.100.10` |
| ESP32 start timer | — (no persistent storage) | UDP syslog → race-server:514 | ephemeral on device; race-server file is the only record | `ntptime.settime()` against `192.168.100.10`; publishes a retained `ntp-synced` anchor event after sync |
| Derby display | journald + rsyslog UDP → race-server | yes | journald local; race-server canonical | systemd-timesyncd → `192.168.100.10` |
| Mosquitto broker | `/mosquitto/log/mosquitto.log` + syslog | yes | broker keeps connects/disconnects | n/a |

**Where the forwarding is wired up** (baked into every freshly-flashed satellite):

| Side | File |
|---|---|
| Central listener (imudp UDP 514) | `extras/imaging/derbypi/rootfs/etc/rsyslog.d/10-derbynet.conf` |
| Finishtimer outbound `*.* @192.168.100.10:514` | `extras/imaging/finishtimer/rootfs/etc/rsyslog.d/30-forward-derbynet.conf` |
| Derbydisplay outbound `*.* @192.168.100.10:514` | `extras/imaging/derbydisplay/rootfs/etc/rsyslog.d/30-forward-derbynet.conf` |
| journald→syslog bridge (all roles) | `extras/imaging/_common/rootfs/etc/systemd/journald.conf.d/99-volatile.conf` (`ForwardToSyslog=yes`) |

UDP is best-effort. Race-timing-critical events carry GPIO-edge timestamps in their MQTT payload (TCP, retained) and are written to `/var/log/derbynet.jsonl` by the race server's own derbylogger — not by the rsyslog path. So packet loss on the syslog stream degrades the debug log but never the chronology.

### Time discipline

- **Race-server Pi**: DS3231 hardware RTC (Ansible role `extras/derbypi/ansible/roles/rtc/`) plus chrony with `refclock PHC /dev/ptp0` as fallback. Serves NTP to `192.168.100.0/24`.
- **Finishtimer Pis**: `systemd-timesyncd` with `NTP=192.168.100.10` set by `extras/soapbox/infra/finishtimer/setup.sh`.
- **ESP32**: blocking `ntptime.settime()` against `192.168.100.10` at boot; emits a retained `ntp-synced` MQTT event after success so the chronology tool knows when its clock became trustworthy.
- **Race-day go/no-go check** (cross-reference `docs/DRESS_REHEARSAL.md`): `chronyc tracking` on race-server and `timedatectl show-timesync` on each finishtimer Pi should show offsets under 10 ms after 5 minutes of network uptime. Expected chronology resolution: ±100 ms.

### Event payload precision

Race events carry timestamps captured at the **GPIO edge**, not at MQTT publish time, with **0.1 s** precision:

| Source | Topic | Fields |
|---|---|---|
| Finishtimer toggle | `derbynet/device/{hwid}/state` | `timestamp` (GPIO edge), `publish_ts`, `seq`, `correlation_id` |
| Start timer | `derbynet/device/starttimer/state` | `timestamp` (GPIO edge), `publish_ts`, `ntp_sync_ts`, `correlation_id` |
| Start timer NTP anchor | `derbynet/device/starttimer/status` | retained `{"status":"ntp-synced","timestamp":...}` |

The race server (`derbyRace.py`) uses the device-supplied start timestamp as the canonical race start, *not* its own wall-clock at receipt, and logs both so the offset is auditable.

### Reconstructing a heat

```sh
# Round 3, heat 7 — full timeline, all components
derby-chronology --heat 3/7

# Same but pull rotated archives if the live file has been rolled
derby-chronology --heat 3/7 --include-archives

# Include broker connect/disconnect anchors
derby-chronology --heat 3/7 --mqtt-log

# Markdown report for an incident write-up
derby-chronology --heat 3/7 --format md > incident-heat-3-7.md
```

The header block reports per-device entry counts, NTP-sync anchors, the start-event device/server offset, and the per-lane GPIO-edge→publish latency distribution.

### Things on-Pi logging deliberately does NOT do

- **No off-host shipping for race-day operations.** All ingest happens locally so the race is independent of internet. The separate `logsync.py` ships `/var/log/derbynet.jsonl` to the cloud only after the race (or in background on a 5-minute timer) — see `extras/saasbox/CLAUDE.md`.
- **No live log query UI on race day.** `derby-chronology` is the post-hoc tool. If you want live, tail `/var/log/derbynet.log`.
