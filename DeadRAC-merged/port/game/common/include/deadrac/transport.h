/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The game thread's nonblocking TCP stream for an OpenRAC service. A stream owns its socket and
 * TLS state. No packet framing or login data belongs here. */
#ifndef OPENRAC_TRANSPORT_H
#define OPENRAC_TRANSPORT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* One stream, used by one game thread until close. */
typedef struct deadrac_transport deadrac_transport;

/* One single-use session ticket in memory for this link's next connection. */
typedef struct deadrac_ticket deadrac_ticket;

/* Establishes TCP within timeout_ms per address. Only an exact private endpoint in plain_server
 * permits clear text. The caller owns ticket, initially NULL, until close. TLS progresses on reads
 * and writes. Returns NULL on failure. */
deadrac_transport* deadrac_transport_connect(
    const char* host,
    const char* port,
    int timeout_ms,
    const char* plain_server,
    deadrac_ticket** ticket
);

/* Require this SHA-256 SPKI fingerprint before any application data or new pin. */
void deadrac_transport_expect_key(deadrac_transport* stream, const char* key);

/* The authenticated peer's TLS public key fingerprint, or NULL without TLS. */
const char* deadrac_transport_peer_key(const deadrac_transport* stream);

/* Erases a link's saved ticket and clears its slot. */
void deadrac_transport_forget(deadrac_ticket** ticket);

/* Reads up to size bytes. Returns a byte count, -1 to retry or 0 to close. */
int deadrac_transport_read(deadrac_transport* stream, uint8_t* data, size_t size);

/* Sends one tick. Returns the accepted prefix length, -1 to retry or 0 to close.
 * Keep the unsent prefix intact for the next call. More bytes may follow it. */
int deadrac_transport_write(deadrac_transport* stream, const uint8_t* data, size_t size);

/* A terminal error for the player, or NULL on an ordinary disconnect. */
const char* deadrac_transport_error(const deadrac_transport* stream);

/* True only after TLS authentication. A legacy TCP link can play as a guest. */
int deadrac_transport_secure(const deadrac_transport* stream);

/* Numeric peer of the authenticated stream. UDP must follow the selected address even
 * when a hostname has several answers, or changes after login. */
typedef struct deadrac_peer {
    uint8_t ip[16];
    int ipv6;
    uint32_t scope;
} deadrac_peer;

int deadrac_transport_peer(const deadrac_transport* stream, deadrac_peer* peer);

/* Returns the negotiated protocol once the peer is authenticated, otherwise NULL. */
const char* deadrac_transport_protocol(const deadrac_transport* stream);

/* Releases the socket and TLS state, including a handshake still in progress. */
void deadrac_transport_close(deadrac_transport* stream);

#ifdef __cplusplus
}
#endif

#endif /* OPENRAC_TRANSPORT_H */
