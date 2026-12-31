# Cloud Server Operations

`scripts/derbyvps.sh` does everything. `--help` lists every command.

> **No server is running** (December 2026): the last one was retired, and only a
> backup of it remains. The next deploy is a first deploy.

## First deploy

You need a Linux server with Docker, a user with password-less sudo, ports 80 and 443
open, and DNS for the app host (`CADDY_HOST` in `.env`) and the spectator host
(`LIVE_STATS_HOST`).

```sh
cp scripts/derbyvps.config.example scripts/derbyvps.config   # set VPS_HOST
./scripts/derbyvps.sh audit        # look before touching anything
./scripts/derbyvps.sh bootstrap    # folders, passwords and tokens, build, start
./scripts/derbyvps.sh status       # expect 6 services and /health = 200
```

Then set up the Pi's push: [PUBLIC_STATS.md](PUBLIC_STATS.md#connecting-the-pi).

**Don't restore the old server's app or `.env`.** That code has a login hole (see
[SECURITY.md](SECURITY.md)). Copy only the data you need.

## Everyday commands

```sh
./scripts/derbyvps.sh deploy --dry-run         # what would change
./scripts/derbyvps.sh deploy                   # backup, copy, build, check
./scripts/derbyvps.sh status
./scripts/derbyvps.sh logs [service]           # --where shows where logs live
./scripts/derbyvps.sh backup [tag]
./scripts/derbyvps.sh rollback <tag>
./scripts/derbyvps.sh shutdown                 # stops it, keeps the data
./scripts/derbyvps.sh tenant-password <name>   # new password for a sandbox
./scripts/derbyvps.sh stats-token rotate       # spectator pages: PUBLIC_STATS.md
./scripts/derbyvps.sh votes
```

`deploy` refuses to start if SSH fails, less than 4 GB is free, or something other
than Docker holds port 80, 443 or 1883. If the new version doesn't come up healthy, it
rolls back to the backup it just made. A rollback doesn't restore votes or feedback.

The last 10 backups are kept in `/opt/sbderbynet-backups` on the server. Copy any you
want to keep somewhere else.

## Where things are on the server

| | |
|---|---|
| `/opt/sbderbynet/` | The code. `installer/docker-cloud/.env` holds the secrets |
| `/opt/derbynet/production/data/` | Race database from the Pi, and `tenants/` |
| `/opt/derbynet/production/web/` | The web app's config |
| `/opt/derbynet/production/audience/` | Votes and feedback |
| `/opt/derbynet/production/public-stats/` | Rendered spectator pages |
| `/var/log/sbderbynet-deploy.log` | Deploy log; also `scripts/.derbyvps-deploy.log` locally |
