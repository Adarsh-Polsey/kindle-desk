#include <stdio.h>
#include <string.h>
#include "board.h"
#include "config.h"
#include "draw.h"
#include "files.h"
#include "focus.h"
#include "icons.h"
#include "keys.h"
#include "settings.h"
#include "wifi.h"

typedef enum { LIST, WIFI, PASSWORD } page_t;
enum { TURN, NET, DOCK, OFF, FOCUS, PLAY, SLEEP, QUIT, ROWS };

static const char *const NAMES[ROWS] = { "Turn the screen", "Wi-Fi", "Dock after", "Sleep on battery", "Focus", "Game session", "Sleep now", "Kindle's own reader" };
static const char *const SIDES[4] = { "upright", "left side", "upside down", "right side" };
static const int DOCKS[] = { 1, 2, 5, 10, 30, 0 };
static const int OFFS[] = { 15, 30, 60, 120, 0 };
static const int PLAYS[] = { 5, 10, 15, 30, 60, 0 };
#define COUNT(a) (int)(sizeof(a) / sizeof(a[0]))

static page_t s_page;
static int s_row, s_net; // the choice on each page; on Wi-Fi 0 is the switch
static int s_first;      // the first network in sight
static char s_joining[36];
static bool s_forget;    // Menu was pressed once on a network it knows
static int s_quit;       // how often the last row was pressed

void settings_open(void)
{
    s_page = LIST;
    s_row = s_net = s_first = 0;
    s_forget = false;
    s_quit = 0;
    wifi_look();
}

bool settings_writes(void)
{
    return s_page == PASSWORD;
}

// The next choice in a list of minutes, or the one before.
static void step(const char *name, const int *list, int count, int fallback, int by)
{
    int now = config_get(name, fallback), at = 0;
    while (at < count - 1 && list[at] != now) {
        at++;
    }
    config_set(name, list[(at + by + count) % count]);
}

static set_did_t change(int by)
{
    if (s_row == TURN) {
        return SET_TURN;
    }
    if (s_row == DOCK) {
        step("dock", DOCKS, COUNT(DOCKS), DOCK_AFTER, by);
    } else if (s_row == OFF) {
        step("off", OFFS, COUNT(OFFS), OFF_AFTER, by);
    } else if (s_row == PLAY) {
        step("play", PLAYS, COUNT(PLAYS), PLAY_FOR, by);
    } else if (s_row == FOCUS) {
        focus_key(by > 0 ? KEY_UP_ARROW : KEY_DOWN_ARROW);
    } else {
        return SET_STAY;
    }
    return SET_CHANGED;
}

static set_did_t list_key(int code)
{
    if (code == KEY_BACK_BUTTON || code == KEY_MENU_BUTTON) {
        return SET_LEAVE;
    }
    if (code == KEY_UP_ARROW || code == KEY_DOWN_ARROW) {
        int to = s_row + (code == KEY_DOWN_ARROW ? 1 : -1);
        if (to < 0 || to >= ROWS) {
            return SET_STAY;
        }
        s_row = to;
        s_quit = 0;
        return SET_CHANGED;
    }
    if (code == KEY_PRESS && s_row == QUIT) {
        return ++s_quit == 1 ? SET_CHANGED : s_quit == 2 ? SET_QUIT : SET_STAY;
    }
    if (code == KEY_PRESS && s_row == NET) {
        s_page = WIFI;
        s_net = s_first = 0;
        wifi_look();
        return SET_CLEAN;
    }
    if (code == KEY_PRESS && s_row == SLEEP) {
        return SET_SLEEP;
    }
    return code == KEY_PRESS || code == KEY_RIGHT_ARROW ? change(1) : code == KEY_LEFT_ARROW ? change(-1) : SET_STAY;
}

static set_did_t wifi_key(int code)
{
    bool forget = s_forget;
    s_forget = false;
    if (code == KEY_BACK_BUTTON) {
        s_page = LIST;
        return SET_CLEAN;
    }
    if (code == KEY_UP_ARROW || code == KEY_DOWN_ARROW) {
        int to = s_net + (code == KEY_DOWN_ARROW ? 1 : -1);
        if (to < 0 || to > wifi_count()) {
            return forget ? SET_CHANGED : SET_STAY;
        }
        s_net = to;
        return SET_CHANGED;
    }
    if (s_net == 0 || s_net > wifi_count()) {
        if (code == KEY_PRESS) {
            wifi_switch(!wifi_on());
            return SET_CHANGED;
        }
        return SET_STAY;
    }
    const net_t *n = wifi_at(s_net - 1);
    if (code == KEY_MENU_BUTTON && n->known) {
        if (forget) {
            wifi_forget(n);
        } else {
            s_forget = true;
        }
        return SET_CHANGED;
    }
    if (code != KEY_PRESS || n->joined || wifi_busy()) {
        return forget ? SET_CHANGED : SET_STAY;
    }
    if (n->known || !n->locked) {
        wifi_join(n, NULL);
        return SET_CHANGED;
    }
    snprintf(s_joining, sizeof(s_joining), "%s", n->name);
    char title[60];
    snprintf(title, sizeof(title), "Password for %s", n->name);
    board_open(title, "join");
    s_page = PASSWORD;
    return SET_CLEAN;
}

static set_did_t written(board_did_t did)
{
    if (did == BOARD_LEAVE) {
        s_page = WIFI;
        return SET_CLEAN;
    }
    if (did == BOARD_DONE) {
        net_t n = { .locked = true };
        snprintf(n.name, sizeof(n.name), "%s", s_joining);
        wifi_join(&n, board_text());
        s_page = WIFI;
        return SET_CLEAN;
    }
    return did == BOARD_STAY ? SET_STAY : SET_CHANGED;
}

set_did_t settings_key(int code)
{
    return s_page == LIST ? list_key(code) : s_page == WIFI ? wifi_key(code) : written(board_key(code));
}

set_did_t settings_type(const char *key)
{
    return s_page == PASSWORD ? written(board_type(key)) : SET_STAY;
}

static void time_words(char *out, size_t size, int minutes)
{
    if (minutes == 0) {
        snprintf(out, size, "never");
    } else if (minutes % 60 == 0) {
        snprintf(out, size, minutes == 60 ? "1 hour" : "%d hours", minutes / 60);
    } else {
        snprintf(out, size, minutes == 1 ? "1 minute" : "%d minutes", minutes);
    }
}

static void title(const char *s)
{
    draw_text(FONT_BOLD, s, 66, 0, LEFT, 40, 84, 400, INK);
}

static void list_draw(int turn, const char *address)
{
    char v[60];
    int w = draw_w(), h = draw_h(), high = (h - 116 - 60) / ROWS;
    title("Settings");
    for (int i = 0; i < ROWS; i++) {
        *v = 0;
        if (i == TURN) {
            snprintf(v, sizeof(v), "%s", SIDES[turn & 3]);
        } else if (i == NET) {
            snprintf(v, sizeof(v), "%s", !wifi_on() ? "off" : "not joined");
            for (int k = 0; k < wifi_count(); k++) {
                if (wifi_at(k)->joined) {
                    snprintf(v, sizeof(v), "%s", wifi_at(k)->name);
                }
            }
            if (wifi_on() && !wifi_count() && wifi_busy()) {
                snprintf(v, sizeof(v), "looking");
            }
        } else if (i == DOCK) {
            time_words(v, sizeof(v), config_get("dock", DOCK_AFTER));
        } else if (i == OFF) {
            time_words(v, sizeof(v), config_get("off", OFF_AFTER));
        } else if (i == PLAY && !config_get("play", PLAY_FOR)) {
            snprintf(v, sizeof(v), "no limit");
        } else if (i == PLAY) {
            time_words(v, sizeof(v), config_get("play", PLAY_FOR));
        } else if (i == FOCUS && !focus_on()) {
            time_words(v, sizeof(v), focus_minutes());
        } else if (i == FOCUS) {
            snprintf(v, sizeof(v), "running");
        } else if (i == QUIT && s_quit) {
            snprintf(v, sizeof(v), s_quit == 1 ? "press again" : "opening");
        }
        icon_row(116 + i * high, high, NAMES[i], v, i == s_row);
    }
    int free_mb = files_free_mb();
    snprintf(v, sizeof(v), "%s%s%d.%d GB free", address, *address ? "  \u00B7  " : "", free_mb / 1024, free_mb % 1024 * 10 / 1024);
    draw_text(FONT_TEXT, v, 26, 0, CENTER, w / 2, h - 26, w - 80, MUTED);
}

static void wifi_draw(void)
{
    int w = draw_w(), h = draw_h(), high = h > w ? 84 : 72, room = (h - 116 - 60) / high;
    title("Wi-Fi");
    s_net = s_net > wifi_count() ? wifi_count() : s_net;
    int at = s_net < 1 ? 0 : s_net - 1, seen = room - 1;
    s_first = at < s_first ? at : at >= s_first + seen ? at - seen + 1 : s_first;
    icon_row(116, high, "Wi-Fi", wifi_on() ? "on" : "off", s_net == 0);
    for (int i = 0; i < seen && s_first + i < wifi_count(); i++) {
        const net_t *n = wifi_at(s_first + i);
        bool on = s_net == s_first + i + 1;
        int y = 116 + (i + 1) * high + high / 2;
        uint8_t ink = on ? PAPER : INK;
        icon_row(116 + (i + 1) * high, high, n->name, "", on);
        icon_bars(n->bars, w - 78, y - 14, ink, on ? MUTED : 0xC8);
        if (n->joined) {
            icon_tick('d', w - 126, y - 15, ink, on ? INK : PAPER);
        } else if (n->locked && !n->known) {
            icon_lock(w - 118, y - 15, ink);
        }
    }
    const net_t *n = s_net ? wifi_at(s_net - 1) : NULL;
    const char *hint = s_forget          ? "Menu again: forget this network"
                     : *wifi_says()      ? wifi_says()
                     : !n                ? "Press: switch it on or off"
                     : n->joined         ? "Joined     Menu: forget"
                     : n->known          ? "Press: join     Menu: forget"
                                         : "Press: join";
    draw_text(FONT_TEXT, hint, 28, 0, CENTER, w / 2, h - 26, w - 60, MUTED);
}

void settings_draw(int turn, const char *address)
{
    if (s_page == LIST) {
        list_draw(turn, address);
    } else if (s_page == WIFI) {
        wifi_draw();
    } else {
        board_draw();
    }
}
