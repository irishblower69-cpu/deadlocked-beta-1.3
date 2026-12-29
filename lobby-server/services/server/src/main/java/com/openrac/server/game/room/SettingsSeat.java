package com.openrac.server.game.room;

/** One slot of a host's settings, wherever its game keeps the columns. */

public interface SettingsSeat {
    /**
     * @return Whether somebody sits there.
     */

    boolean isTaken();

    /**
     * @return The client of a taken slot.
     */

    int getClient();

    /**
     * @return The team the slot is on. A number past the match's teams counts as none.
     */

    int getTeam();

    /**
     * Judges what the game's layout check leaves to the seats of present members.
     * @return Whether the other columns are in range.
     */

    default boolean isValid() {
        return true;
    }
}
