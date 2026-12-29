# The 2D layer every game shares

`deadrac/ui.h` (`game/common/include`): what a game's wrapped 2D routines (HUD, text, menus) hand the window in place of
drawing, from the game's own data. The core turns it into native quads (`deadrac/ui_item.h`) and
records them through the frame recorder (`deadrac/frame.h`); no GS word is made or read. A game
says where its data is through an `deadrac_ui_adapter` (its 2D screen, its font pages, its image
tables); the core knows no game. Design: [FRAME_RECORDER.md](../../docs/port/FRAME_RECORDER.md),
section 6.

## Interface

- `deadrac_ui_set_adapter`, `deadrac_ui_screen`: the game's adapter and 2D screen.
- `deadrac_ui_draw_glyph`: a glyph of text from a font page's cell, drawn from the page's distance
  field (sharp at any resolution).
- `deadrac_ui_draw_quad`, `deadrac_ui_draw_rect`: a quad of a game image (or of colour alone), a
  colour a corner, shaded or flat.
- `deadrac_ui_scissor`: the game's own 2D scissor, in its screen pixels.
- `deadrac_ui_image`: an image of one of the game's tables, through its adapter.
- `deadrac_ui_place_begin` / `_end`: nested HUD placement carried as native item data.

## Depends on

`deadrac/frame.h` (the recorder's C API, `game/common/program/game_host.cpp`). Built into
`deadrac_game_common` (`cmake/Games.cmake`), which every game links.

## Games

- Up Your Arsenal: `port/game/rac3-pal/host/ui_adapter.c` (its 2D screen, fonts from the font
  headers; the multiplayer executable's whole screen from its frame block, so what a split-screen
  view draws is placed in the view), `host/ui2d.c` (the prints' glyphs, flat boxes, the scissor).

## Tests

`ui_core_test` compiles the production core with a recorder stand-in, without a window or game.
It checks adapter screen defaults, rejection of invalid dimensions, native texture flags,
flat rectangles, nested HUD placement, recorder failures and full-target scissor requests.
`renderer_gif_test` also checks native HUD-part grouping and displacement directly from recorder
items, including centred/unplaced items and repeated finish, without any graphics packet input.
`rac3_mp_images_test` checks Up Your Arsenal's multiplayer images as its SendImage copies hand them
over and let go with the executable, and its 2D screen, origin and view corner.
