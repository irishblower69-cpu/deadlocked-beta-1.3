/* SPDX-License-Identifier: GPL-3.0-or-later
 * The port's own rows in the game's menus: online co-op in the title menu, and the port's settings and
 * the enhanced graphics in GAME SETTINGS, in the places of PROGRESSIVE SCAN, which is for a television, and
 * SOUND (stereo or mono). Under it is the enhanced sound, in the second row; what the second row had is
 * now in the sixth, whose WIDESCREEN is the port's own setting (PC SETTINGS).
 *
 * A list (func_004A0040) is given rows of three words: enabled, text, what a press calls. The title's five
 * are at D_003D90B8 and a list has room for eight. The rows and texts made here are in the console's own
 * memory under 0x100000, which the game does not use. */
#include <stdint.h>
#include <string.h>

#include "game_protos.h"
#include "openrac/coop.h"
#include "openrac/guest.h"

#define TITLE_ROWS    0x003D90B8u
#define LIST_CHOICE   0x00307280u /* the row picked in player 1's list (D_00307254 + 0x2C) */
#define LANGUAGE_CALL 0x004A2128u
#define SETTING_ROWS  0x003D9528u /* 0x14 bytes a row: enabled, three texts' places, what changes it */
#define SETTING_IDS   0x002217E0u
#define SETTINGS      0x00171D38u
#define ON_OFF_TEXTS  0x0030A4E0u
#define OURS          0x000F0000u
#define ROW           12u

enum { HOST_ROW = 2, JOIN_ROW = 3, ROWS = 7 };

static gaddr text(unsigned slot, const char* line) {
    const gaddr at = OURS + 0x100u + slot * 0x40u;
    strncpy((char*)G(at), line, 0x3F);
    return at;
}

static void row(int index, gaddr line, gaddr call) {
    GREF(uint32_t, OURS + (gaddr)index * ROW) = 1;
    GREF(uint32_t, OURS + (gaddr)index * ROW + 4u) = line;
    GREF(uint32_t, OURS + (gaddr)index * ROW + 8u) = call;
}

/* Gives a list its rows. */
void func_004A0040__game(int slot, int count, gaddr rows);
void func_004A0040(int slot, int count, gaddr rows) {
    if (rows == TITLE_ROWS && count == 5 && slot == 0 && !openrac_coop_on()) {
        memcpy(G(OURS), G(TITLE_ROWS), 2u * ROW);
        /* Their presses go through the language row's call, which looks at the row picked. */
        row(HOST_ROW, text(0, "HOST ONLINE CO-OP"), LANGUAGE_CALL);
        row(JOIN_ROW, text(1, "JOIN ONLINE CO-OP"), LANGUAGE_CALL);
        memcpy(G(OURS + 4u * ROW), G(TITLE_ROWS + 2u * ROW), 3u * ROW);
        rows = OURS;
        count = ROWS;
    }
    func_004A0040__game(slot, count, rows);
}

/* The title's language row, and ours. */
void func_004A2128__game(void);
void func_004A2128(void) {
    const int picked = GREF(int32_t, LIST_CHOICE);
    if (!openrac_coop_on() && (picked == HOST_ROW || picked == JOIN_ROW)) {
        func_00497980(0xB);
        openrac_coop_menu(picked == HOST_ROW ? OPENRAC_COOP_MENU_HOST : OPENRAC_COOP_MENU_JOIN);
        return;
    }
    func_004A2128__game();
}

/* GAME SETTINGS: its texts, then our rows' names. */
void func_004BA958__game(void);
void func_004BA958(void) {
    func_004BA958__game();
    const int place = GREF(int32_t, SETTING_ROWS + 6u * 0x14u + 8u);
    func_00505238((unsigned)func_004A1A60(SETTING_IDS, place), text(2, "PC SETTINGS"));
    func_00505238((unsigned)func_004A1A60(SETTING_IDS, GREF(int32_t, SETTING_ROWS + 8u)), text(4, "ENHANCED GRAPHICS"));
    func_00505238((unsigned)func_004A1A60(SETTING_IDS, GREF(int32_t, SETTING_ROWS + 0x14u + 8u)), text(8, "ENHANCED SOUND"));
    func_00505238((unsigned)func_004A1A60(SETTING_IDS, GREF(int32_t, SETTING_ROWS + 5u * 0x14u + 8u)), func_0045E038(0x2348));
}

/* The answer to the question below; it was the progressive scan's. */
void func_004BAC90(int yes) {
    func_00497980(yes ? 0xE : 0xC);
    if (yes) {
        openrac_enhanced_switch();
    }
}

/* The first row (stereo or mono): shown with 0, else changed. Online it stays as it is: the texts are in
 * the memory the two games compare, and a start would leave the friend. */
int func_004BA050(int step) {
    static const char question[] =
        "THE GAME STARTS AGAIN TO TURN ON ENHANCED GRAPHICS. PROGRESS YOU HAVE NOT SAVED IS LOST. CONTINUE?";
    int on = openrac_enhanced_on();
    if (step != 0 && !openrac_coop_on()) {
        if (openrac_enhanced_needs_restart()) {
            func_00497980(7);
            memcpy(G(OURS + 0x400u), question, sizeof question);
            func_0049E790(func_00505B20(), OURS + 0x400u, 0x004BAC90u, 3, 0, 0, 0, -1.0f);
        } else {
            func_00497980(0x10);
            openrac_enhanced_switch();
            on = !on;
        }
    }
    const gaddr value = openrac_coop_on() ? text(5, "NOT ONLINE") : on ? text(6, "ON") : text(7, "OFF");
    return func_00505238((unsigned)func_004A1A60(SETTING_IDS, GREF(int32_t, SETTING_ROWS + 0xCu)), value);
}

/* The second row: the enhanced sound, this PC's own, so it can be changed online too (what the row shows
 * is kept the same there). */
int func_004BA0D0(int step) {
    int on = openrac_enhanced_sound();
    if (step != 0) {
        func_00497980(0x10);
        if (!openrac_coop_on() || func_00505B20() == openrac_coop_local_port()) {
            openrac_enhanced_sound_switch();
            on = !on;
        }
    }
    const gaddr value = openrac_coop_on() ? text(9, "THIS PC") : on ? text(6, "ON") : text(7, "OFF");
    return func_00505238((unsigned)func_004A1A60(SETTING_IDS, GREF(int32_t, SETTING_ROWS + 0x14u + 0xCu)), value);
}

/* The sixth row (widescreen): what the second had, the switch at byte 6 of the game's settings. */
int func_004BA338(int step) {
    if (step != 0) {
        GREF(uint8_t, SETTINGS + 6u) = GREF(uint8_t, SETTINGS + 6u) == 0;
        func_00497980(0x10);
    }
    return func_00505238((unsigned)func_004A1A60(SETTING_IDS, GREF(int32_t, SETTING_ROWS + 5u * 0x14u + 0xCu)),
                         ON_OFF_TEXTS + 0x30u * GREF(uint8_t, SETTINGS + 6u));
}

/* The seventh row (progressive scan): shown with 0, else changed. */
int func_004BA3B0(int step) {
    const int place = GREF(int32_t, SETTING_ROWS + 6u * 0x14u + 0xCu);
    if (step != 0) {
        func_00497980(0xB);
        /* Online both PCs run this: the menu opens for the player who pressed. */
        if (!openrac_coop_on() || func_00505B20() == openrac_coop_local_port()) {
            openrac_coop_menu(OPENRAC_COOP_MENU_SETTINGS);
        }
    }
    return func_00505238((unsigned)func_004A1A60(SETTING_IDS, place), text(3, "OPEN"));
}
