# Deployment

| Target | How | Trigger |
|---|---|---|
| Cloud server | `scripts/derbyvps.sh` copies your working tree and builds there ([VPS_OPERATIONS.md](VPS_OPERATIONS.md)) | By hand |
| Race-day Pi set up with `extras/derbypi/bootstrap.sh` | `ansible-pull` from `master` | Every 30 minutes |
| Race-day Pi from an SD-card image | Rebuild and flash ([SD_CARD_RECOVERY.md](SD_CARD_RECOVERY.md)) | Pushing a `v*` tag builds the images |

**Merging to `master` can update a running Pi**, so don't merge just before or during
an event.

The Pi runs the race. The cloud is for rehearsals, sandboxes and the spectator pages,
and racing never depends on it.

## Local cloud stack

```sh
cd installer/docker-cloud
cp .env.example .env
./scripts/setup-mqtt-auth.sh derbynet yourpassword
docker compose up -d --build        # http://localhost/derbynet/
```

| Service | Purpose |
|---|---|
| `caddy` | HTTPS, `/mqtt`, and the spectator pages |
| `mqtt` | Mosquitto broker |
| `derbynet-web` | PHP app, including browser virtual hardware at `/derbynet/virtual/` |
| `race-server` | Python race server |
| `derbynet-stats-gen` | Renders the spectator pages |
| `derbynet-audience` | Votes and feedback |

There is no test pipeline: run the scripts in `testing/` yourself. The GitHub
workflows only build SD-card images and the desktop timer apps.
