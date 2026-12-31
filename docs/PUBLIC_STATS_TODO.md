# Spectator Pages — Ideas

Unbuilt, most useful for the effort first. The pages stay static and pinny-only: no
per-visitor queries, never names. How they work now: [PUBLIC_STATS.md](PUBLIC_STATS.md).

**Do first**
1. Remember the last pinny on My Races, with one tap to return.
2. Show the data's age ("updated 4 s ago"), and a warning once it's 2 minutes old.
3. "Final Results" heading once the event ends.

**My Races**
- Follow several pinnies, for siblings.
- "Your next race: heat 13 (about 9 min)".
- Share button.
- Say so on the keypad if a pinny isn't racing.

**Later**
- Render every racer page from one query, for events over about 80 racers.
- Swap page folders atomically; there's a brief 404 window now.
- Memorable short address that redirects to the current token.
- Heat previews and standings across rounds.
- `derbyvps.sh restart [service]`.
- Page-view counts. Copy Caddy's logs off the server soon after an event: rotation
  lost the busiest day of 2026.
