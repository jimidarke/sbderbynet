# Race-Day Pi Database Access

The Pi is `derbynet@192.168.100.10`, reachable only from the race network. Its key is
in `SECURE/`, which is never committed.

```sh
# SSH refuses keys on a filesystem without Unix permissions, so copy it first.
install -D -m 600 SECURE/keys/derby/derby_fleet_ed25519 ~/.ssh/derbynet/derby_fleet_ed25519

mkdir -p /tmp/derbynet
sftp -i ~/.ssh/derbynet/derby_fleet_ed25519 \
  derbynet@192.168.100.10:/var/lib/derbynet/<year>/<event>/derbynet.sqlite3 /tmp/derbynet/
sqlite3 /tmp/derbynet/derbynet.sqlite3 .tables
```

Each event's folder holds the database plus `cars/`, `racers/`, `imagery/`, `logs/`,
`slides/` and `videos/`. The database is in WAL mode, so a copy taken while racing may
miss the latest results. Changes to a copy never go back to the Pi.

It contains racers' names: delete copies you no longer need.
