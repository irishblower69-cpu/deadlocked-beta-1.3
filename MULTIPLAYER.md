# Multiplayer guide

Online matches for up to 8 players, on the 11 multiplayer maps, in Conquest, Capture the Flag, Deathmatch, King of the Hill
and Juggernaut. Everyone plays on their own PC. Players meet in a **lobby**, a small server that passes the match along, so nobody
sees anybody else's address.

## New player: joining

You need your own copy of *Ratchet: Deadlocked* (North America, SCUS-97465).

1. Build the game: follow "Build and play" in the [README](README.md). It takes about 30 minutes, once.
   If you already have an older build, get the new files and run `Build everything.cmd` again. Everyone in a match needs the
   same version.
2. Start `Play Deadlocked.cmd` and choose **MULTIPLAYER**, then the online play.
3. Choose the lobby. There is no public one that is always on yet, so ask whoever runs yours for its address. Choose
   **Add a server...** and type it in: a name or number with a port, such as `example.playit.gg:12345`. The game remembers it.
4. Choose a name. The first time, read the lobby's rules and accept them.
5. Then:
   - **FIND GAME** shows the open games. Pick one to join.
   - **CREATE GAME** makes your own: map, mode, number of players, and a password if it is only for friends.
   - A friend's game can be joined with its **code**, which the host sees in the game's room.
6. In the room, pick a team and a skin, then press **READY**. When everyone is ready the host presses **START GAME**.

Windows may ask about the network on the first start. Allowing private networks is enough. Nothing has to be opened in your router.

## Running your own lobby

One person does this. The others only need the address.

1. Install [Java 25](https://adoptium.net).
2. Start `lobby-server\Build lobby server.cmd` once. It downloads what it needs.
3. Open `lobby-server\home-lobby` and read its `README.md`. In short: make a tunnel at playit.gg to port 7770 of your PC, then
   start `Start Lobby.cmd`.
4. Give your friends the tunnel's address. **Never give out your own.**

The lobby runs while that window is open and your PC is on. Keep the folder `lobby-server\home-lobby\run`: it holds the lobby's
key. Every player's game remembers that key, and refuses the lobby if it changes. Never share the folder.

Playing in the same house? Players on the lobby's own PC can use `127.0.0.1:7770`.

## Safety

- Other players never see your address. Matches and chat pass through the lobby.
- The connection is encrypted. The game remembers each lobby's key and warns if somebody else answers in its place.
- The lobby limits how fast anybody can connect or send, and turns away what does not speak the game's language.
- No small server can stop every attack. A big enough one makes the lobby unreachable for a while; it does not show your address.
- Whoever runs a lobby sees the connections made to it. Join lobbies of people you trust.

## If something goes wrong

| You see | Try |
|---|---|
| The lobby does not answer | Ask its owner whether it is running. Check the address and the port. |
| It asks you to update | Your versions differ. Get the newest files and build again. |
| "Server certificate changed" | The lobby has a new key. Ask its owner. If that is right, delete the line with its address in `%LOCALAPPDATA%\deadrac\tls-pins`. |
| Players jump or stop | The connection of that player, or the upload speed of whoever runs the lobby. |
| Your connection drops during a match | Keep the game open. It tries to get your place back by itself for two minutes. |
| The screen waits after "starting" | One PC is still loading. The match begins when all are in. |
