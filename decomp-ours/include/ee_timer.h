#ifndef EE_TIMER_H
#define EE_TIMER_H

/* EE timer 1's counter register. The game counts scan lines with it to time a frame. */
#define T1_COUNT (*(volatile u32 *)0x10000800)

#endif
