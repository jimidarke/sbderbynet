---
name: derbyVPS
description: |
  Operational reference for the SBDerbyNet cloud server. Use when the user asks
  to check, deploy to, troubleshoot, or restart the cloud twin. Routes the work
  through scripts/derbyvps.sh.
---

# Cloud twin operations

**No server is running as of December 2026**: the last one was retired. Until the user
says there's a new one, don't try to connect.

Use `scripts/derbyvps.sh` for everything; `docs/VPS_OPERATIONS.md` has the commands,
first-deploy steps and server layout. The host is set in `scripts/derbyvps.config`.

## Rules

- Deploying, rolling back and shutting down each need the user's go-ahead.
- Never show or copy the contents of the server's `.env`.
- The Pi is the source of truth. The race database on the server is a copy that the
  next sync overwrites, so don't edit it.

## Why it's like this

- **Copying with rsync, not CI or `git pull`:** the wrapper backs up, checks and rolls
  back, and deploys stay deliberate.
- **`B_*` devices are listed one by one in `mosquitto/acl`:** MQTT doesn't allow `+`
  inside a name. Add a line for each new virtual device.
- **A few seconds of downtime per deploy is fine:** racing doesn't depend on it.
