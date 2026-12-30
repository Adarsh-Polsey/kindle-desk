#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "fb.h"

// Drawing into one W x H grey picture, `draw_px`, which fb_show() then puts on the screen.

#define INK 0x00
#define MUTED 0x60
#define PAPER 0xFF

typedef enum { FONT_BOLD, FONT_TEXT, FONT_MONO } font_t;
typedef enum { LEFT, CENTER, RIGHT } align_t;

extern uint8_t draw_px[W * H];

void draw_init(void);
void draw_clear(void);
void draw_fill(int x, int y, int w, int h, uint8_t color);

// A rounded box: only its outline, `border` px wide, or filled when `border` is 0.
void draw_round(int x, int y, int w, int h, float r, float border, uint8_t color);

// A ring around (cx, cy), `wide` px thick. Only this part of it, clockwise from the top: 0 to 1.
void draw_ring(int cx, int cy, int r, int wide, float part, uint8_t color);

// A line with round ends, `wide` px thick.
void draw_line(float x0, float y0, float x1, float y1, int wide, uint8_t color);

// One line of UTF-8, its baseline at y and x at its left, centre or right. Made smaller when it
// is wider than max_w.
void draw_text(font_t font, const char *s, float size, int spacing, align_t align, int x, int y, int max_w,
               uint8_t color);

// Shortens `s` in place, ending in "...", until it fits in max_w at this size.
void draw_cut(font_t font, char *s, float size, int max_w);

// From now on everything is drawn for a Kindle that was turned this many quarters to the left: 1 has
// its right edge up, 2 its bottom edge, 3 its left edge.
void draw_turn(int quarters);

// The size of that page.
int draw_w(void);
int draw_h(void);

// Where a part of that page is on the screen.
void draw_place(int *x, int *y, int *w, int *h);

// `len` bytes of UTF-8 in terminal cells of 10 x 20 px, the first cell's top left at (x, y).
void draw_cells(const char *s, size_t len, int x, int y, uint8_t color);

// Centred on cx, with every digit in a cell of the same width, so the time does not shift.
void draw_digits(font_t font, const char *s, float size, int cx, int y, uint8_t color);

// How wide draw_text would make it.
int draw_width(font_t font, const char *s, float size);
