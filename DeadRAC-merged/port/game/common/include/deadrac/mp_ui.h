/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The native multiplayer screens (port/mpui) as the games' C uses them: a game's binding (its host
 * C) picks the description (its vanilla one, or the server's), fills the tables from the game's
 * memory, opens a screen over one of the game's own, hands it the game's menu events and draws it
 * through a skin of the game's own routines. Implemented in lib/mp_ui.cpp. The binding owns its
 * context (deadrac_mp_ui_create); the game's thread alone calls it. docs/port/MULTIPLAYER_UI.md describes the whole. */
#ifndef OPENRAC_MP_UI_H
#define OPENRAC_MP_UI_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The menu events (mpui::Event): a binding maps its game's to these. */
enum {
    OPENRAC_MP_UI_NONE,
    OPENRAC_MP_UI_UP,
    OPENRAC_MP_UI_DOWN,
    OPENRAC_MP_UI_LEFT,
    OPENRAC_MP_UI_RIGHT,
    OPENRAC_MP_UI_CROSS,
    OPENRAC_MP_UI_CIRCLE,
    OPENRAC_MP_UI_TRIANGLE,
    OPENRAC_MP_UI_SQUARE,
    OPENRAC_MP_UI_L1,
    OPENRAC_MP_UI_R1,
    OPENRAC_MP_UI_START,
    OPENRAC_MP_UI_SELECT,
    OPENRAC_MP_UI_HOME,
    OPENRAC_MP_UI_END,
    OPENRAC_MP_UI_NEXT,
    OPENRAC_MP_UI_PREVIOUS
};

/* The text styles (mpui::TextStyle) a skin draws. */
enum {
    OPENRAC_MP_UI_TITLE,
    OPENRAC_MP_UI_HEADING,
    OPENRAC_MP_UI_NORMAL,
    OPENRAC_MP_UI_FOCUSED,
    OPENRAC_MP_UI_DISABLED,
    OPENRAC_MP_UI_LOCAL
};

/* The menu sounds (mpui::Sound) a skin plays. */
enum {
    OPENRAC_MP_UI_SOUND_MOVE,
    OPENRAC_MP_UI_SOUND_SELECT,
    OPENRAC_MP_UI_SOUND_BACK,
    OPENRAC_MP_UI_SOUND_DENIED
};

/* What an action is (mpui::ActionKind). */
enum {
    OPENRAC_MP_UI_ACTION_NONE,
    OPENRAC_MP_UI_ACTION_BACK,
    OPENRAC_MP_UI_ACTION_OPEN,
    OPENRAC_MP_UI_ACTION_GAME,
    OPENRAC_MP_UI_ACTION_SERVER
};

/* A screen over a game screen (unused events go on to the game), or one alone. */
enum {
    OPENRAC_MP_UI_OVERLAY,
    OPENRAC_MP_UI_MODAL,
    OPENRAC_MP_UI_BASE_OVERLAY /* Local layout when a server layout exceeds the picture. */
};

/* A game's look: its font's measures and its own drawing routines. Positions are in the game's
 * 512 x 448 picture. The binding's; read during deadrac_mp_ui_draw and deadrac_mp_ui_event. */
typedef struct deadrac_mp_ui_skin {
    void* user;
    /* The pitch of a table's rows. */
    float line_height;
    /* A modal screen's panel: its field's colour and its edge's (0xAABBGGRR, 0x80 alpha full). */
    uint32_t panel_rgba;
    uint32_t edge_rgba;
    /* The width of `length` bytes of `text` in `style`. */
    float (*text_width)(void* user, const char* text, size_t length, int style);
    /* The draw layer: `length` bytes of `text` with its top left at (x, y); a rectangle filled
     * with `rgba`; the game's image `sprite` (the binding's own numbering) over a rectangle; the
     * game's highlight bar over a rectangle. A game draws them with its own native 2D path. */
    void (*text)(void* user, float x, float y, const char* text, size_t length, int style);
    void (*rect)(void* user, float x, float y, float w, float h, uint32_t rgba);
    void (*sprite)(void* user, float x, float y, float w, float h, int sprite);
    void (*highlight)(void* user, float x, float y, float w, float h);
    /* A menu sound, OPENRAC_MP_UI_SOUND_*. */
    void (*sound)(void* user, int sound);
    /* Called before each layer is drawn: 0 the screen over the game's, 1 a modal screen over it
     * (a notice, a screen opened with open:), which has no game screen under it. */
    void (*layer)(void* user, int modal);
} deadrac_mp_ui_skin;

/* What one event did (mpui::Outcome). `target` is valid until the next call. */
typedef struct deadrac_mp_ui_outcome {
    int consumed;       /* 1: the game must not see the event */
    int action;         /* OPENRAC_MP_UI_ACTION_* */
    const char* target; /* the action's screen, game action or server key ("" for none) */
    uint32_t row_key;   /* a table's action: the row's key */
    int row;            /* a table's action: the row's index */
    int value;          /* a choice's action: its new value */
} deadrac_mp_ui_outcome;

/* The screens' state: the description, the tables and the screen open. */
typedef struct deadrac_mp_ui deadrac_mp_ui;

/* Frontend input snapshot for disc builds, or NULL in a headless binding. */
struct deadrac_input;
/* The window can supply shared menu input when a seat assignment hides it
 * from the first player's mod API. Returning NULL uses the usual snapshot. */
typedef const struct deadrac_input* (*deadrac_mp_ui_input_source)(void);
void deadrac_mp_ui_set_input_source(deadrac_mp_ui_input_source source);
const struct deadrac_input* deadrac_mp_ui_input(void);

/* One topmost game screen owns a finger until release. The frontend feeds real
 * finger events in picture fractions. A tap commits on release, a swipe never
 * commits. Scroll is positive for a finger moving up. */
enum {
    OPENRAC_MP_UI_DOWN_TOUCH,
    OPENRAC_MP_UI_MOVE_TOUCH,
    OPENRAC_MP_UI_UP_TOUCH,
    OPENRAC_MP_UI_CANCEL_TOUCH
};

typedef struct {
    float x, y, start_x, start_y;
    int pressed, held, tap, rows, back;
} deadrac_mp_ui_contact;

/* Change of screen, overlay, editor or context cancels outstanding input. */
void deadrac_mp_ui_bind(deadrac_mp_ui* ui, int overlay, uint32_t owner, int editing);
int deadrac_mp_ui_touch(int overlay, uint64_t finger, int phase, float x, float y);
int deadrac_mp_ui_contact_read(deadrac_mp_ui* ui, uint32_t owner, deadrac_mp_ui_contact* out);
void deadrac_mp_ui_blur(void);

/* Paste is opt-in on a local editor only. The clipboard never enters a description. */
int deadrac_mp_ui_editing(int overlay);
void deadrac_mp_ui_paste(int overlay, const char* utf8);
int deadrac_mp_ui_take_paste(deadrac_mp_ui* ui, uint32_t owner, char* text, int size);

/* A wheel or swipe scrolls only the table at its starting point. */
int deadrac_mp_ui_scroll(
    deadrac_mp_ui* ui, const deadrac_mp_ui_skin* skin, float x, float y, int rows
);
/* Refuse an override that cannot fit the host's actual font and panel. */
int deadrac_mp_ui_fits(deadrac_mp_ui* ui, const deadrac_mp_ui_skin* skin);

/* Drag a table's scrollbar. Returns 1 when the thumb owns this press or motion.
 * Pass zero for both button states on release, loss of focus or a popup. */
int deadrac_mp_ui_drag(
    deadrac_mp_ui* ui, const deadrac_mp_ui_skin* skin, float x, float y, int pressed, int held
);

/* Focus at picture coordinates. Returns the OPENRAC_MP_UI_* event for a click there.
 * The caller decides whether to send it, so hover can never activate a control. */
int deadrac_mp_ui_point(deadrac_mp_ui* ui, const deadrac_mp_ui_skin* skin, float x, float y);

/* Makes a context with no description (no screen opens until one is set), or NULL without memory. */
deadrac_mp_ui* deadrac_mp_ui_create(void);
/* Frees a context made by deadrac_mp_ui_create (NULL does nothing). */
void deadrac_mp_ui_destroy(deadrac_mp_ui* ui);

/* Installs a base description. On refusal both descriptions and views survive. */
int deadrac_mp_ui_describe(deadrac_mp_ui* ui, const char* json, size_t size);
/* Replaces the entire server override over that base. Returns 0 without changes on refusal. */
int deadrac_mp_ui_describe_over(deadrac_mp_ui* ui, const char* json, size_t size);
/* Whether the current server supplied this screen itself. */
int deadrac_mp_ui_overrides(deadrac_mp_ui* ui, const char* id);
/* The control at a preferred Tab position, or NULL to continue in local order. */
const char* deadrac_mp_ui_navigation(deadrac_mp_ui* ui, const char* surface, int index);
/* The description's lobby texts: 0 its message of the day ("" when it has none), then its
 * announcements in order; NULL past the last. Valid until the next description. */
const char* deadrac_mp_ui_text(deadrac_mp_ui* ui, int n);
/* The players a room holds by the description, or `fallback` when it says nothing. */
int deadrac_mp_ui_max_players(deadrac_mp_ui* ui, int fallback);

/* Opens the description's screen `id` in (x, y, w, h), OPENRAC_MP_UI_OVERLAY or _MODAL, in place of
 * the one open. Returns 1, or 0 when the description has no such screen (nothing is open then). */
int deadrac_mp_ui_open(
    deadrac_mp_ui* ui, const char* id, float x, float y, float w, float h, int mode
);
/* Closes both the screen and its modal, even when only the modal is open. */
void deadrac_mp_ui_close(deadrac_mp_ui* ui);
/* The id of the screen open, or "" for none. */
const char* deadrac_mp_ui_current(deadrac_mp_ui* ui);

/* Where modal screens are drawn: the notices and the screens an `open:` action opens. */
void deadrac_mp_ui_set_modal_area(deadrac_mp_ui* ui, float x, float y, float w, float h);
/* Shows `text` in a modal notice with an OK button, over whatever is open, in place of a modal
 * screen open before. Drawn by the port's own panel: a game with a message box of its own shows
 * its messages there instead (rac3: mp_menu_message_box, host/mp_ui.c), so no game calls this;
 * it stays for tests and for a game without one. */
void deadrac_mp_ui_notice(deadrac_mp_ui* ui, const char* text);
/* 1 while a modal screen is up: it takes every event, and the game sees none. */
int deadrac_mp_ui_modal(deadrac_mp_ui* ui);

/* Local controls supplied by the game binding. All strings are copied by dialog. Zero
 * choices makes a button and a NULL action makes a Back button. */
typedef struct {
    const char* label;
    const char* action;
    const char* const* choices;
    int count;
    int value;
} deadrac_mp_ui_control;

int deadrac_mp_ui_dialog(
    deadrac_mp_ui* ui, const char* title, const deadrac_mp_ui_control* controls, int count
);
void deadrac_mp_ui_dismiss(deadrac_mp_ui* ui);
/* Opens the description's screen `id` modally, as an `open:` action does, for a binding's own
 * dialog. Returns 1, or 0 when the description has no such screen. */
int deadrac_mp_ui_open_modal(deadrac_mp_ui* ui, const char* id);
/* For a game with menus of its own to show the description's extra screens in: with `own` 1, an
 * `open:` action opens no panel of the port's; deadrac_mp_ui_event reports it instead
 * (OPENRAC_MP_UI_ACTION_OPEN, the screen's id as the target), and the binding reads the screen with
 * the calls below and shows it in its game's own forms (rac3: host/mp_ui.c, show_screen). 0, the
 * default, opens it modally on the port's panel. */
void deadrac_mp_ui_own_screens(deadrac_mp_ui* ui, int own);

/* What an item of a screen is (mpui::ItemKind). */
enum {
    OPENRAC_MP_UI_ITEM_TEXT,
    OPENRAC_MP_UI_ITEM_BUTTON,
    OPENRAC_MP_UI_ITEM_CHOICE,
    OPENRAC_MP_UI_ITEM_TABLE
};

/* One item of a described screen. The strings are the description's: valid until the next one. */
typedef struct {
    int kind;           /* OPENRAC_MP_UI_ITEM_* */
    const char* label;  /* its text, or the choice's name */
    int action;         /* OPENRAC_MP_UI_ACTION_* */
    const char* target; /* the action's screen, game action or server key ("" for none) */
    int choices;        /* a choice's values */
    int value;          /* the value a choice shows first */
} deadrac_mp_ui_item;

/* The title of the description's screen `id` ("" for none), or NULL when it has no such screen. */
const char* deadrac_mp_ui_screen_title(deadrac_mp_ui* ui, const char* id);
/* Item `n` of screen `id`, in the screen's order; 0 past its last or with no such screen. */
int deadrac_mp_ui_screen_item(deadrac_mp_ui* ui, const char* id, int n, deadrac_mp_ui_item* out);
/* Value `c` of the choice that is item `n` of screen `id`, or NULL past its last. */
const char* deadrac_mp_ui_screen_choice(deadrac_mp_ui* ui, const char* id, int n, int c);

/* Sets what the choice item `key` shows, and the text of the text item `key`, on the open screen
 * and the modal one: a binding's values (a player's team, a countdown). */
void deadrac_mp_ui_set_value(deadrac_mp_ui* ui, const char* key, int value);
void deadrac_mp_ui_set_text(deadrac_mp_ui* ui, const char* key, const char* text);

/* Fills table `name`: begin, then per row a row and its cells, then end, which replaces the rows. */
void deadrac_mp_ui_table_begin(deadrac_mp_ui* ui, const char* name);
void deadrac_mp_ui_table_row(deadrac_mp_ui* ui, uint32_t key, int enabled);
void deadrac_mp_ui_table_cell(deadrac_mp_ui* ui, const char* field, const char* text);
/* Marks the last row with its team colour and local-player status. */
void deadrac_mp_ui_table_mark(deadrac_mp_ui* ui, uint32_t accent, int local);
/* Fills an omitted heading on the open table. */
void deadrac_mp_ui_heading(deadrac_mp_ui* ui, const char* field, const char* text);
void deadrac_mp_ui_table_end(deadrac_mp_ui* ui);
/* Between begin and end: the most rows the table can hold (a room's player limit), shown as joined/MAX. */
void deadrac_mp_ui_table_capacity(deadrac_mp_ui* ui, int capacity);

/* Hands the screen open one OPENRAC_MP_UI_* event, the modal one first; `out` says what it did
 * (consumed 0 when no screen is open). Back on a modal screen closes it and an `open:` action opens
 * its screen as a modal one, both here: `out` reports them consumed with no action (or, for a
 * binding that shows the screens itself, deadrac_mp_ui_own_screens, the open action). */
void deadrac_mp_ui_event(
    deadrac_mp_ui* ui, const deadrac_mp_ui_skin* skin, int event, deadrac_mp_ui_outcome* out
);
/* Says whether the screen open has the cursor: 0 draws it without its highlight bar and focused
 * colours (the game's cursor is on another of its widgets). A screen opens active. */
void deadrac_mp_ui_set_active(deadrac_mp_ui* ui, int active);
/* Gives the screen open the cursor from the game's widgets: its first item (`from_top` 1) or its
 * last. */
void deadrac_mp_ui_enter(deadrac_mp_ui* ui, int from_top);
/* Select a row by key, including when the original game has fewer widgets than rows. */
int deadrac_mp_ui_select_row(deadrac_mp_ui* ui, uint32_t key);
/* Disable wrap to return Up/Down to the adjacent game controls at the table edges. */
void deadrac_mp_ui_set_wrap(deadrac_mp_ui* ui, int wrap);
/* Prepare the current page before drawing game widgets. Returns the visible row limit and
 * updates deadrac_mp_ui_first_row, including after a membership change. */
int deadrac_mp_ui_prepare(deadrac_mp_ui* ui, const deadrac_mp_ui_skin* skin);
/* Draws the screen open, if any. */
void deadrac_mp_ui_draw(deadrac_mp_ui* ui, const deadrac_mp_ui_skin* skin);
/* The open screen's cursor row and first row shown (both 0 when none is open). */
int deadrac_mp_ui_cursor(deadrac_mp_ui* ui);
int deadrac_mp_ui_first_row(deadrac_mp_ui* ui);

#ifdef __cplusplus
}
#endif

#endif
