/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The online files name the game's data as the main program has it. A level is a program of its own
 * that keeps the same things elsewhere, and this port's runtime does not move the main program's
 * addresses (program.c): the online files ask here. */
#ifndef RAC4_MP_HERE_H
#define RAC4_MP_HERE_H

#include "deadrac/guest.h"

/* Returns where the program loaded now keeps what the main program has at `address`. */
gaddr rac4_mp_here(gaddr address);

/* For the files of the online mode, in place of the runtime's own, which answers the main program's. */
#define OPENRAC_DATA(a) rac4_mp_here(a)

#endif
