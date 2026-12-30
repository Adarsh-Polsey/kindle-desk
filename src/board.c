#include <stdio.h>
#include <string.h>
#include "board.h"
#include "draw.h"
#include "keys.h"

#define COLS 10
#define ROWS 4
#define LAYERS 3
#define KEYS 5 // on the last row, each two columns wide
#define TEXT_MAX 63

static const char *const LETTERS[LAYERS][ROWS] = {
    { "1234567890", "qwertyuiop", "asdfghjkl:", "zxcvbnm._@" },
    { "1234567890", "QWERTYUIOP", "ASDFGHJKL-", "ZXCVBNM,_;" },
    { "!@#$%^&*()", "-_=+[]{}|~", "/?<>:;,.'`", "0123456789" },
};
static const char *const NEXT[LAYERS] = { "ABC", "#+=", "abc" };

static char s_title[60], s_done[12], s_text[TEXT_MAX + 1];
static int s_x, s_y, s_layer;

void board_title(const char *title)
{
    snprintf(s_title, sizeof(s_title), "%s", title);
}

void board_open(const char *title, const char *done)
{
    board_title(title);
    snprintf(s_done, sizeof(s_done), "%s", done);
    *s_text = 0;
    s_x = s_layer = 0;
    s_y = 1;
}

const char *board_text(void)
{
    return s_text;
}

static board_did_t add(char c)
{
    size_t len = strlen(s_text);
    if (len < TEXT_MAX) {
        s_text[len] = c;
        s_text[len + 1] = 0;
    }
    return BOARD_CHANGED;
}

static board_did_t remove_last(void)
{
    size_t len = strlen(s_text);
    s_text[len ? len - 1 : 0] = 0;
    return BOARD_CHANGED;
}

static board_did_t press(void)
{
    if (s_y < ROWS) {
        return add(LETTERS[s_layer][s_y][s_x]);
    }
    int key = s_x / 2;
    if (key == 0) {
        s_layer = (s_layer + 1) % LAYERS;
        return BOARD_CHANGED;
    }
    return key == 3 ? remove_last() : key == 4 ? (*s_text ? BOARD_DONE : BOARD_STAY) : add(' ');
}

board_did_t board_key(int code)
{
    if (code == KEY_BACK_BUTTON) {
        return BOARD_LEAVE;
    }
    if (code == KEY_PRESS) {
        return press();
    }
    if (code == KEY_UP_ARROW || code == KEY_DOWN_ARROW) {
        s_y = (s_y + (code == KEY_DOWN_ARROW ? 1 : ROWS)) % (ROWS + 1);
        return BOARD_CHANGED;
    }
    if (code == KEY_LEFT_ARROW || code == KEY_RIGHT_ARROW) {
        int step = s_y == ROWS ? 2 : 1, x = s_y == ROWS ? s_x / 2 * 2 : s_x;
        s_x = (x + (code == KEY_RIGHT_ARROW ? step : COLS - step)) % COLS;
        if (s_y == ROWS && s_x / 2 == (code == KEY_RIGHT_ARROW ? 2 : 1)) { // over the space bar in one go
            s_x = (s_x + (code == KEY_RIGHT_ARROW ? 2 : COLS)) % COLS;
        }
        return BOARD_CHANGED;
    }
    if (code == KEY_MENU_BUTTON) {
        s_layer = (s_layer + 1) % LAYERS;
        return BOARD_CHANGED;
    }
    return BOARD_STAY;
}

board_did_t board_type(const char *key)
{
    if (!key[1]) {
        return add(*key);
    }
    return !strcmp(key, "enter") ? (*s_text ? BOARD_DONE : BOARD_STAY) : !strcmp(key, "back") ? remove_last()
         : !strcmp(key, "esc")   ? BOARD_LEAVE
                                 : BOARD_STAY;
}

static void cap(int x, int y, int w, int h, const char *label, bool on)
{
    draw_round(x + 3, y + 3, w - 6, h - 6, 12, on ? 0 : 2, INK);
    draw_text(FONT_TEXT, label, 32, 0, CENTER, x + w / 2, y + h / 2 + 11, w - 12, on ? PAPER : INK);
}

void board_draw(void)
{
    int w = draw_w(), h = draw_h(), cell = (w - 40) / COLS, high = h > w ? 78 : 66, top = h - 24 - high * (ROWS + 1);
    int field = h > w ? 170 : 104;
    draw_text(FONT_BOLD, s_title, 44, 0, LEFT, 40, 66, w - 80, INK);
    draw_round(20, field, w - 40, 72, 20, 3, INK);
    const char *s = s_text;
    while (*s && draw_width(FONT_TEXT, s, 38) > w - 110) {
        s++;
    }
    draw_text(FONT_TEXT, s, 38, 0, LEFT, 44, field + 48, w - 90, INK);
    draw_fill(46 + draw_width(FONT_TEXT, s, 38), field + 17, 3, 38, INK);
    for (int y = 0; y < ROWS; y++) {
        for (int x = 0; x < COLS; x++) {
            cap(20 + x * cell, top + y * high, cell, high, (char[2]) { LETTERS[s_layer][y][x], 0 }, y == s_y && x == s_x);
        }
    }
    const char *const last[KEYS] = { NEXT[s_layer], "space", "space", "delete", s_done };
    for (int i = 0; i < KEYS; i++) {
        if (i == 2) {
            continue; // the space bar is twice as wide
        }
        bool on = s_y == ROWS && (i == 1 ? s_x / 2 == 1 || s_x / 2 == 2 : s_x / 2 == i);
        cap(20 + i * 2 * cell, top + ROWS * high, cell * (i == 1 ? 4 : 2), high, last[i], on);
    }
}
