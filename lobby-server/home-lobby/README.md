# Your own Deadlocked lobby, at home

`Start Lobby.cmd` runs the lobby on this PC. By itself nobody else can reach it: it answers only to
this PC. A **tunnel** (playit.gg) lets players in and stands in front of your address, so they see
the tunnel's address and never yours. No door is opened in your router.

## Setting it up, once

1. Make an account at https://playit.gg. The lobby needs a **Custom TCP + UDP** tunnel, which their
   site lists under Premium (paid).
2. Install their Windows program from https://playit.gg/download/windows, start it, and follow the link
   it shows to connect this PC to your account.
3. On their site, under Tunnels, add a tunnel:
   - type: Custom TCP + UDP, with **1** port
   - local address: `127.0.0.1`, local port: `7770`
   - proxy protocol: **off** (the lobby does not read it)
4. The site then shows the tunnel's public address, a name or number with a port. That is the lobby's
   address. Players get this one, never your own.

## Each time

Start the playit program and `Start Lobby.cmd`. The lobby is there while both run and this PC is on.
Everybody's match uses your upload speed.

## Safety

- Keep the folder `run`, and never share it. It holds the lobby's key. Players' games remember that key
  and refuse the lobby if it changes.
- Do not open ports 7770 or 7177 in the router. That would show your home's address.
- Players never get each other's addresses: matches, chat and voice all pass through the lobby.
- Only encrypted connections are taken, with limits for each player.
- Ban a player by key or device, not by address: behind a tunnel an address may stand for everybody.
- An attack reaches the tunnel company first, not your home. How much they can stop is up to them.
  If it is too much, the lobby is offline for a while, but your address stays hidden.
