package com.openrac.server.net;

/**
 * The units and sizes that the load tools count with.
 */

final class LoadConstants {
    static final long MILLI = 1_000_000L; // Nanoseconds.
    static final long SECOND = 1000 * MILLI;
    static final int SMALL_ROOM = 8; // Slots of the game's own rooms.
    static final int LARGE_ROOM = 24;
    static final int PACKET_HEADERS = 28; // Bytes that UDP and IPv4 put ahead of a datagram.

    private LoadConstants() {}
}
