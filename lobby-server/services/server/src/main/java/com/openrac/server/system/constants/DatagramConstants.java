package com.openrac.server.system.constants;

import com.openrac.common.system.Environment;

/**
 * Game state and voice over UDP: when a quiet path is given up, and how often one may move or be
 * probed.
 */

public class DatagramConstants {
    public static final int UDP_TIMEOUT_SECONDS = Environment.getInt("UDP_TIMEOUT_SECONDS", 15); // Quiet UDP falls back to TCP.

    /* Sockets on the UDP port, each with an event loop of its own. Linux keeps every client on one of
       them. Other systems would leave all but one idle, so there it is always one. */
    public static final int UDP_SOCKETS = getSocketCount(System.getProperty("os.name"), Environment.getString("UDP_SOCKETS", "1"),
            Runtime.getRuntime().availableProcessors());

    public static final long BIND_LIFETIME_NANOS = 6_000_000_000L; // An endpoint not bound again by then is stale.
    public static final long PATH_LIFETIME_NANOS = 2_000_000_000L; // A probe echoed by then proves the downlink.
    public static final long TRY_LIFETIME_NANOS = 10_000_000_000L; // Repeated movement still tries a path proven that lately.
    public static final long BIND_INTERVAL_NANOS = 100_000_000L;
    public static final long PROBE_INTERVAL_NANOS = 100_000_000L;

    // What ChaCha20-Poly1305 takes.
    public static final int KEY_BYTES = 32;
    public static final int NONCE_BYTES = 12;

    /**
     * Reads how many sockets to bind. A setting that is no number counts as one.
     * @param system The operating system's name.
     * @param value The configured count.
     * @param processors The processors the server may use.
     * @return At least one, and no more than there are processors.
     */

    static int getSocketCount(String system, String value, int processors) {
        // Only Linux distributes clients across the listeners.
        if (!"Linux".equals(system)) return 1;

        try {
            return Math.clamp(Integer.parseInt(value.strip()), 1, processors);
        } catch (NumberFormatException invalid) {
            // A broken setting should leave the default listener available.
            return 1;
        }
    }
}
