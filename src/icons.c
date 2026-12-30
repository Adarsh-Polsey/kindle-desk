#include <stdio.h>
#include "draw.h"
#include "icons.h"

void icon_priority(int p, int x, int y, uint8_t ink, uint8_t paper, uint8_t faint)
{
    if (p == 1) {
        draw_round(x, y, 24, 24, 6, 0, ink);
        draw_fill(x + 11, y + 5, 3, 8, paper);
        draw_fill(x + 11, y + 16, 3, 3, paper);
        return;
    }
    for (int i = 0; i < 3; i++) {
        int h = p ? 8 + i * 6 : 3;
        draw_fill(x + 1 + i * 8, p ? y + 22 - h : y + 11, 5, h, !p || i < 5 - p ? ink : faint);
    }
}

void icon_tick(char state, int x, int y, uint8_t ink, uint8_t paper)
{
    if (state == 'd') {
        draw_round(x, y, 30, 30, 15, 0, ink);
        draw_line(x + 8, y + 16, x + 13, y + 21, 4, paper);
        draw_line(x + 13, y + 21, x + 22, y + 10, 4, paper);
        return;
    }
    if (state == 'p') {
        draw_round(x + 5, y + 5, 20, 20, 10, 0, ink);
        draw_fill(x + 5, y + 5, 10, 20, paper);
    }
    draw_round(x, y, 30, 30, 15, 2.5f, ink);
}

void icon_bars(int bars, int x, int y, uint8_t ink, uint8_t faint)
{
    for (int i = 0; i < 4; i++) {
        int h = 7 + i * 7;
        draw_round(x + i * 9, y + 28 - h, 6, h, 3, 0, bars > i || (bars && !i) ? ink : faint);
    }
}

void icon_lock(int x, int y, uint8_t ink)
{
    draw_round(x + 5, y, 14, 22, 7, 3, ink);
    draw_round(x, y + 12, 24, 18, 5, 0, ink);
}

void icon_no_mac(int x, int y, int size, uint8_t ink, uint8_t paper)
{
    int thick = size / 11 < 2 ? 2 : size / 11, high = size * 6 / 10;
    draw_round(x + size / 8, y, size * 3 / 4, high, (float)size / 9, (float)thick, ink);
    draw_line(x + thick, y + high + thick, x + size - thick, y + high + thick, thick, ink);
    int left = x + size / 10, right = x + size * 9 / 10, bottom = y + high + thick * 2;
    draw_line(left, y - thick, right, bottom, thick * 3, paper);
    draw_line(left, y - thick, right, bottom, thick, ink);
}

void icon_bell_small(int x, int y, int size, uint8_t ink)
{
    float u = (float)size / 34;
    int thick = (int)(3.4f * u + 0.5f) < 2 ? 2 : (int)(3.4f * u + 0.5f), fx = x + size / 2;
    draw_round(fx - (int)(10 * u), y + (int)(4 * u), (int)(20 * u), (int)(24 * u), 10 * u, (float)thick, ink);
    draw_line((float)fx, (float)y + 2 * u, (float)fx, (float)y + 5 * u, thick, ink);
    draw_line((float)fx - 14 * u, (float)y + 27 * u, (float)fx + 14 * u, (float)y + 27 * u, thick, ink);
    draw_line((float)fx - 3 * u, (float)y + 33 * u, (float)fx + 3 * u, (float)y + 33 * u, thick, ink);
}

void icon_bell(int x, int y, uint8_t ink)
{
    icon_bell_small(x, y, 34, ink);
}

void icon_row(int y, int high, const char *name, const char *value, bool on)
{
    int w = draw_w(), room = w - 100 - (*value ? 230 : 90);
    char s[80];
    draw_round(20, y + 4, w - 40, high - 8, 18, on ? 0 : 2, INK);
    snprintf(s, sizeof(s), "%s", name);
    draw_cut(on ? FONT_BOLD : FONT_TEXT, s, 34, room);
    draw_text(on ? FONT_BOLD : FONT_TEXT, s, 34, 0, LEFT, 44, y + high / 2 + 12, room, on ? PAPER : INK);
    draw_text(FONT_TEXT, value, 30, 0, RIGHT, w - 44, y + high / 2 + 11, 230, on ? PAPER : MUTED);
}
