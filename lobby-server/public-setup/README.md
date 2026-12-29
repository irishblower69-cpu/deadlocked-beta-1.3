# The public Deadlocked lobby

For a **rented** server with network flood (DDoS) protection that covers game traffic, TCP and UDP.
Not for a home PC: players must be told the lobby's address, so a lobby at home gives away the home's.

1. Rent a small server: Ubuntu 24.04, 2 processor cores, 4 GB of memory.
2. Copy the whole `mp-server` folder to it.
3. In `mp-server/public-setup`: `sudo ./setup.sh ADDRESS REGION "LOBBY NAME"`.

What keeps it safe:

- Every match runs through the server. A game never gets another player's address, voice included.
- Encrypted connections only (TLS 1.3 and secure datagrams).
- Three open doors: TCP 7177, TCP and UDP 7770. The database and the admin page answer only inside the machine.
- Limits per address in the firewall, then again in the server for each kind of message.
- The server runs without rights of its own on a read-only disk, and Ubuntu's security updates install themselves.

What it cannot do: a flood bigger than the server's own line has to be stopped by the provider before
it arrives. No setting on the machine can replace that.

Look: `docker compose -f compose.yml logs -f lobby`. Stop: `docker compose -f compose.yml down`.
