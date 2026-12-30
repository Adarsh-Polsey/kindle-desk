#pragma once

#include <stdbool.h>

// A keyboard on the screen, for the pad. A real keyboard works on it too.

typedef enum { BOARD_STAY, BOARD_CHANGED, BOARD_DONE, BOARD_LEAVE } board_did_t;

// `done` is the word on the last key.
void board_open(const char *title, const char *done);
void board_title(const char *title); // another one, over the same text
board_did_t board_key(int code);
board_did_t board_type(const char *key);
const char *board_text(void);
void board_draw(void);
