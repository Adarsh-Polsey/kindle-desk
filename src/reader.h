#pragma once

#include <stdbool.h>

// KOReader, which owns the screen and the buttons while it runs.

// Starts the `script` with this file.
// `turn` is how many quarters to the left the Kindle is turned.
bool reader_start(const char *script, const char *book, int turn);

// Ends it at once, so the last page may not be saved; reader_poll() then tells. Home is the gentle way.
void reader_stop(void);

// How it was turned in the book's menu since the last call, in quarters to the left; -1 when it was not.
int reader_turned(void);

// -1 while it runs; its exit code once, when it has ended.
int reader_poll(void);
