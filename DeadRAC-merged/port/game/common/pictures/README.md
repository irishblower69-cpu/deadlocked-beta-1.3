# The in-game menu's background

`menu-background.jpg` is the picture behind the desktop's menu (the menu key, `` ` `` by default).
`cmake/Games.cmake` (`deadrac_menu_pictures`) builds it into the game as bytes, and
`debug/menu_window.cpp` draws it. A build without the file shows the game, blurred.

A player's own picture goes in place of it without a build: `menu-background.png` or
`menu-background.jpg` in the folder given with `--dll-mods`.

The picture is promotional art of the game, given by the owner of this copy. It is not under OpenRAC's licence.
