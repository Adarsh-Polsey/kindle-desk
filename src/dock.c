#include <stdio.h>
#include <string.h>
#include "dock.h"
#include "draw.h"
#include "icons.h"
#include "power.h"

#define EDGE 36
#define BATTERY_LOW 20

void dock_day(time_t wall, char *out, size_t size)
{
    char day[8], month[8];
    struct tm t;
    localtime_r(&wall, &t);
    strftime(day, sizeof(day), "%a", &t);
    strftime(month, sizeof(month), "%b", &t);
    snprintf(out, size, "%s %d %s", day, t.tm_mday, month);
}

void dock_draw(time_t wall, bool away, const char *below)
{
    char s[100];
    struct tm t;
    int w = draw_w(), h = draw_h();
    bool upright = h > w;
    localtime_r(&wall, &t);

    int base = upright ? 430 : 350;
    snprintf(s, sizeof(s), "%02d:%02d", t.tm_hour, t.tm_min);
    draw_digits(FONT_BOLD, s, upright ? 226 : 318, w / 2, base, INK);
    dock_day(wall, s, sizeof(s));
    int charge = power_percent();
    if (charge >= 0 && charge <= BATTERY_LOW && !power_charging()) { // only when it matters
        snprintf(s + strlen(s), sizeof(s) - strlen(s), "  \u00B7  %d%%", charge);
    }
    draw_text(FONT_TEXT, s, 32, 0, CENTER, w / 2, base + 56, w - 2 * EDGE, MUTED);
    if (away) {
        icon_no_mac(w / 2 + draw_width(FONT_TEXT, s, 32) / 2 + 16, base + 34, 32, MUTED, PAPER);
    }

    if (below) {
        int line = h - (upright ? 130 : 58), room = w - 2 * EDGE;
        snprintf(s, sizeof(s), "%s", below);
        draw_cut(FONT_TEXT, s, 40, room);
        draw_text(FONT_TEXT, s, 40, 0, CENTER, w / 2, line, room, INK);
    }
}
