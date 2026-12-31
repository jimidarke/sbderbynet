# CLAUDE.md

Guidance for Claude Code when working in this repository.

## Project Overview

SBDerbyNet is a soapbox derby race management system built by extensively modifying DerbyNet (originally for Pinewood Derby). It adds hardware infrastructure (MQTT-coordinated timers, displays, LED signs), elimination tournaments, broadcast messaging, and professional kiosk displays while maintaining full backward compatibility with the original DerbyNet.

**Version**: 1.0.0 | **License**: MIT | **Original**: [DerbyNet](https://derbynet.org)

## Component Map

| Component | Directory | Tech | CLAUDE.md |
|-----------|-----------|------|-----------|
| Web Application | `website/` | PHP, SQLite, jQuery | [website/CLAUDE.md](website/CLAUDE.md) |
| Soapbox Infrastructure | `extras/soapbox/` | Python, MQTT | [extras/soapbox/CLAUDE.md](extras/soapbox/CLAUDE.md) |
| Race Server | `extras/soapbox/infra/server/` | Python, MQTT | [extras/soapbox/infra/server/CLAUDE.md](extras/soapbox/infra/server/CLAUDE.md) |
| Finish Timer | `extras/soapbox/infra/finishtimer/` | Python, GPIO | [extras/soapbox/infra/finishtimer/CLAUDE.md](extras/soapbox/infra/finishtimer/CLAUDE.md) |
| Start Timer | `extras/soapbox/infra/starttimer/` | MicroPython, ESP32 | [extras/soapbox/infra/starttimer/CLAUDE.md](extras/soapbox/infra/starttimer/CLAUDE.md) |
| Derby Display | `extras/soapbox/infra/derbydisplay/` | Python, Chromium | [extras/soapbox/infra/derbydisplay/CLAUDE.md](extras/soapbox/infra/derbydisplay/CLAUDE.md) |
| HLS Video Feed | `extras/soapbox/hlsfeed/` | FFmpeg, Nginx | [extras/soapbox/hlsfeed/CLAUDE.md](extras/soapbox/hlsfeed/CLAUDE.md) |
| LED Signs | `extras/ledsign/` | MicroPython, ESP32 | [extras/ledsign/CLAUDE.md](extras/ledsign/CLAUDE.md) |
| Flutter App | `extras/flutterapp/` | Flutter/Dart | [extras/flutterapp/CLAUDE.md](extras/flutterapp/CLAUDE.md) |
| SaaS Backend | `extras/saasbox/` | FastAPI, Docker | [extras/saasbox/CLAUDE.md](extras/saasbox/CLAUDE.md) |
| Pi Deployment | `extras/derbypi/` | Ansible, Bash | [extras/derbypi/CLAUDE.md](extras/derbypi/CLAUDE.md) |
| Test Suite | `testing/` | Bash, Puppeteer | [testing/CLAUDE.md](testing/CLAUDE.md) |
| Timer (Legacy Java) | `timer/` | Java, Ant | [timer/CLAUDE.md](timer/CLAUDE.md) |

## Architecture

- **Database**: SQLite (single source of truth, WAL mode in production)
- **Messaging**: MQTT via Mosquitto broker (`192.168.100.10:1883`) for all device coordination
- **State Engine**: Race state spans PHP (NowRacingState), Python (Race Server states), and hardware (timer states). See [docs/RACINGSTATEENGINE.md](docs/RACINGSTATEENGINE.md)
- **Network**: Isolated `192.168.100.x` subnet for race-day operations

## Global Conventions

- Round names must start with a number for proper sequencing
- Tournament configurations use JSON files in `website/inc/elimination-configs/`
- All hardware devices use MAC-derived hardware IDs
- MQTT topics follow `derbynet/{category}/{id}/{type}` pattern

## Development

- **Build**: `ant generated` (generates version info)
- **Test**: `cd testing/ && ./test-basic-racing.sh`
- **Docker**: `docker run -p 80:80 -v /data:/var/lib/derbynet jeffpiazza/derbynet_server`
- **Production DB access**: See [docs/PRODUCTION_ACCESS.md](docs/PRODUCTION_ACCESS.md)

## Key Cross-Cutting Docs

- [docs/RACINGSTATEENGINE.md](docs/RACINGSTATEENGINE.md) — State machine across PHP, Python, and hardware
- [docs/COORDINATOR_POLL_API.md](docs/COORDINATOR_POLL_API.md) — Coordinator polling API specification
- [docs/ROUNDSETUP.md](docs/ROUNDSETUP.md) — Round system and database schema
- [docs/CICD.md](docs/CICD.md) — CI/CD pipeline and deployment strategy
- [docs/PULL_FORWARD.md](docs/PULL_FORWARD.md) — Mid-event schedule adjustment system
- [docs/PULL_FORWARD_OPERATOR.md](docs/PULL_FORWARD_OPERATOR.md) — Race-day operator card for pull-forward
- [docs/DRESS_REHEARSAL.md](docs/DRESS_REHEARSAL.md) — Cloud + Pi rehearsal runbook and race-day go/no-go
- [docs/PHONE_USAGE.md](docs/PHONE_USAGE.md) — Phone scope: standard pages only, never a control surface
- [docs/VPS_OPERATIONS.md](docs/VPS_OPERATIONS.md) — Cloud VPS interaction protocol via `scripts/derbyvps.sh`
- [docs/SECURITY.md](docs/SECURITY.md) — Trust model (cloud coordinators are untrusted), public endpoints, pre-event checklist. **Every new ajax handler needs an entry in `website/inc/action-permissions.inc`.**
- [docs/LOGGING.md](docs/LOGGING.md) — Where every server-side log lands; `derbyvps.sh logs --where` prints the live map
- [docs/TESTING.md](docs/TESTING.md) — Test-case proposal: priorities, what each one would catch, where to start
- [docs/KIOSK_DESIGN.md](docs/KIOSK_DESIGN.md) — Kiosk display system: central stylesheet, viewport-discipline rules, per-kiosk file map, follow-ups
- [docs/RACE_SYSTEM_AUDIT_2026-05.md](docs/RACE_SYSTEM_AUDIT_2026-05.md) — Point-in-time health audit of the race-day Pi + core racing system (engine, finishtimers, kiosks, network). Prioritized cleanup plan + 2025–2026 appliance-hardening notes.
- [docs/SD_CARD_RECOVERY.md](docs/SD_CARD_RECOVERY.md) — SD-card image pipeline + race-day operator recovery procedure. Index for `extras/imaging/` and the CI workflow that builds the 3 per-role `.img.xz` files.
- [docs/PUBLIC_STATS.md](docs/PUBLIC_STATS.md) — Spectator-facing static pages served from the cloud-twin (schedule + last 3 results), gated by an obfuscated per-event token. Run via `scripts/derbyvps.sh stats-token rotate`. Updates are event-driven (Pi push on schedule/heat/round/result changes → render-on-DB-change → version-bump browser poll, ~5–12 s), with a 30 s timer backstop; see its "Event-driven freshness" + "Testing" sections.
- [docs/PUBLIC_STATS_TODO.md](docs/PUBLIC_STATS_TODO.md) — Improvement backlog for the spectator pages (multi-pinny following, event-ended state, etc.). Ranked by user-value-per-effort. The 2026-06-15 event-driven rework already landed latency-tightening + push-not-poll (marked superseded there).
- [docs/SIMULATION_REPORT_2026-06.md](docs/SIMULATION_REPORT_2026-06.md) — Pre-race-day simulation validation: 7 elimination-engine bugs found+fixed, campaign results, std-vs-drop-slowest scoring assessment. Simulator lives in `testing/simulator/` (`simctl`).
- [docs/TESTING_DAY_2026-06-13.md](docs/TESTING_DAY_2026-06-13.md) — Session log: git divergence resolved to origin/master, pulled-code validation, Pi brought to code compliance via surgical rsync (image `e07ee621`→`6ece5c7d`), cloud-sync/VPS-access discovery, remaining host-config drift, and local PHP test-harness gotchas (CRLF scripts, `$_SERVER` env shim).
- [docs/ADHOC.md](docs/ADHOC.md) — Ad-hoc "come-as-you-are" racing mode: roster-less, coordinator-driven, isolated `adhoc.sqlite3` via active-db marker, best-single-time per-age-group scoring. Deployed to race-day Pi 2026-06-19; cloud spectator surfacing shipped (1192599a). Candidate to become the practice-day default — see its "Edge cases & hardening backlog" section.
- [docs/ADHOC_TODO.md](docs/ADHOC_TODO.md) — Ranked ad-hoc edge-case & hardening backlog (operator-error catches to land before promoting ad-hoc to the practice-day default). Captured 2026-06-21 after the Friday-practice success.
- [docs/POST_EVENT_STATS_2026-06-19.md](docs/POST_EVENT_STATS_2026-06-19.md) — Post-event snapshot (captured 2026-06-26) of the rain-cancelled St-Albert 2026: Friday-practice ad-hoc results (CSV locations + sanity), audience feedback (timer-accuracy + missing-heat flags), and partial spectator hit stats. Records the Caddy-log-rotation gotcha that lost the Friday peak, plus open follow-ups.
