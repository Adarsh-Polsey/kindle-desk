#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// The Kindle's e-ink screen, 600 x 800 grey. Only the part that changed is refreshed, so a
// clock tick does not flash the whole screen.

#define W 600
#define H 800

// `path` is /dev/fb0, or a plain file in the tests. Exits when it is not a screen we know.
void fb_open(const char *path);

typedef enum {
    FB_PARTIAL, // no flash
    FB_FULL,    // flashes the whole screen once, which clears ghosts
    FB_FAST,    // the quickest, for a frame of only black and white
} fb_how_t;

// Shows a whole W x H frame (0 = black).
void fb_show(const uint8_t *px, fb_how_t how);

// What the screen holds now, whoever drew it, in 16 greys (0 = black) and packed by runs: the grey
// in the high 4 bits of a byte, the run's length less 1 in the low 4. A low 15 means that 2 bytes
// with the length follow, the low byte first. Returns the count of bytes.
#define FB_SHOT_MAX (W * H + 3)
size_t fb_shot(uint8_t out[FB_SHOT_MAX]);

// What the screen holds now, as a frame. False when it cannot be read.
bool fb_read(uint8_t px[W * H]);

// Puts only this part of the frame on the screen, over whatever another program has there.
void fb_patch(const uint8_t *px, int x, int y, int w, int h, fb_how_t how);

// Another program drew on the screen: the next frame is shown whole.
void fb_forget(void);
