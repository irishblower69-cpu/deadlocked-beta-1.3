# Multiplayer guide

Online matches for up to 8 players, on the 11 multiplayer maps, in Conquest, Capture the Flag, Deathmatch, King of the Hill
and Juggernaut. Everyone plays on their own PC. Players meet in a **lobby**, a small server that passes the match along, so nobody
sees anybody else's address.

## New player: joining

You need your own copy of *Ratchet: Deadlocked* (North America, SCUS-97465).

1. Build the game: follow "Build and play" in the [README](README.md). It takes about 30 minutes, once.
   If you already have an older build, get the new files and run `Build everything.cmd` again. Everyone in a match needs the
   same version.
2. Get the lobby's address from whoever runs it. It looks like `example.playit.gg:12345`: a name or number, a colon, and a port.
3. Connect to it: see the next section.

## How to connect to the server

**The first time**

1. Start `Play Deadlocked.cmd`.
2. In the main menu choose **MULTIPLAYER**, then **ONLINE PLAY**. The list of servers opens.
3. Go down to **Add a server...** and press Enter.
4. Type the address with its port, then choose **OK**. The game connects right away and keeps the server in your list.
5. The server's rules open. Read them and choose **ACCEPT**.
6. You are connected when the server's name stands at the top left, with a green dot, and the lobby's menu is on the left.

**After that**

Choose **MULTIPLAYER**, **ONLINE PLAY**, pick the server in the list and press Enter.

**Choose your name**

1. In the lobby's menu choose **SETTINGS**. The first tab, **PLAYER**, has the row **NAME**.
2. Press Enter on it, type up to 10 plain letters, numbers and signs, and choose **OK**.

The game connects again so that the others see it. They see "Guest" before it, because this version has no player accounts: nothing
stops two players from using the same name. The name is kept on your PC. In a game's room, a new name counts from the next time you
connect.

**Into a match**

- **QUICK MATCH** puts you into an open game, or starts one when there is none.
- **FIND GAME** shows the open games. Pick one to join.
- **CREATE GAME** makes your own: map, mode, number of players, and a password if it is only for friends.
- A friend's game can be joined with its **code**, which the host sees in the game's room.

In the room, pick a team and a skin, then press **READY**. When everyone is ready the host presses **START GAME**.

**Keys in the list of servers**

| Key | Does |
|---|---|
| Enter | connect, or go back to the lobby's menu if you are on that server already |
| F | give the server a star, or take it off (kept on your PC) |
| G | remove a server you added; on others, read the rules |
| R | look again which servers are there |
| Q, E | the tabs: all, favourites, recent, friends |
| Esc | back |

With a controller, the bottom of the screen shows the buttons.

**What the list tells you**

- A number under PING: the server is there. Smaller is better.
- **away**: it does not answer. It is off, or the address is wrong. Without the port at the end, the game tries 7770.
- "Guest Player" is you, until you choose a name.

**The DeadRAC USA server** has no public address yet. It will be written here once it has one.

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
