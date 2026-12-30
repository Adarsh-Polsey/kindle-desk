#pragma once

#include <stdbool.h>
#include <stdint.h>

// Small signs that more than one screen draws, with their top left corner at (x, y).

// 30 px: an empty circle ('o'), half full for in progress ('p'), or ticked ('d').
void icon_tick(char state, int x, int y, uint8_t ink, uint8_t paper);

// 24 px: three bars, a filled box with "!" for urgent (1), or three dashes for none (0).
void icon_priority(int priority, int x, int y, uint8_t ink, uint8_t paper, uint8_t faint);

// 34 px: how strong a network is, 0 to 5.
void icon_bars(int bars, int x, int y, uint8_t ink, uint8_t faint);

// 24 x 30 px.
void icon_lock(int x, int y, uint8_t ink);

// `size` px wide: a laptop with a line through it. The Mac is not there.
void icon_no_mac(int x, int y, int size, uint8_t ink, uint8_t paper);

// 34 px: a reminder.
void icon_bell(int x, int y, uint8_t ink);

// A rounded box as wide as the page, with a name and what it is set to.
void icon_row(int y, int high, const char *name, const char *value, bool on);

// The same bell in any size, a little bolder.
void icon_bell_small(int x, int y, int size, uint8_t ink);
