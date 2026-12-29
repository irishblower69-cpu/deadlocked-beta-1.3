/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Opens the project's page in the player's browser. The address is the program's own: nothing a
 * server says can change it. */
#ifndef OPENRAC_WEBSITE_H
#define OPENRAC_WEBSITE_H

#ifdef __cplusplus
extern "C" {
#endif

/* Returns 1, or 0 when no browser could be opened. A hidden test game only logs the address. */
int deadrac_website_open(void);

#ifdef __cplusplus
}
#endif

#endif /* OPENRAC_WEBSITE_H */
