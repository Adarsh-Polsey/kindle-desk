#pragma once

#include <stdbool.h>
#include <stdint.h>

// Dino and Blocks, and the short list to choose between them. E-ink shows about 8 pictures a second in
// its fast black-and-white mode, so everything moves in steps of that size.

typedef enum { GAMES_STAY, GAMES_MOVED, GAMES_CLEAN, GAMES_LEAVE } games_did_t; // CLEAN: flash the ghosts away

// The best scores are kept in this file.
void games_open(const char *scores, uint32_t seed);

// Shows the list again; a game that was running is over.
void games_reset(void);

// `held` says whether a button is still down, for moving a piece along.
games_did_t games_key(int code);
games_did_t games_tick(int64_t now, bool (*held)(int code));

// How long until the next step, or -1 when nothing moves.
int games_wait(int64_t now);

// Something else covers the screen.
void games_pause(void);

// A new session starts, of so many minutes of play; 0 for no limit.
void games_session(int minutes);

// The size of the page they are drawn on. Not in the middle of a game.
void games_page(int w, int h);

// "Dino", "Blocks" or "Games".
const char *games_name(void);

void games_draw(void);
