#include <stdio.h>
#include <string.h>
#include "draw.h"
#include "icons.h"
#include "keys.h"
#include "task.h"

enum { MINUTES, HOURS, DAYS, PROGRESS, MOVE, NONE, ROWS };

static char s_title[80];
static time_t s_at;
static bool s_task, s_in_progress;
static int s_row, s_value[3];
static const int MOST[3] = { 55, 23, 30 }, STEP[3] = { 5, 1, 1 };

void task_open(const char *title, time_t at, bool task, bool in_progress)
{
    snprintf(s_title, sizeof(s_title), "%s", title);
    s_at = at;
    s_task = task;
    s_in_progress = in_progress;
    s_row = MINUTES;
    s_value[0] = 30;
    s_value[1] = s_value[2] = 0;
}

int task_minutes(void)
{
    return s_row == NONE ? 0 : s_value[0] + s_value[1] * 60 + s_value[2] * 24 * 60;
}

static bool there(int row)
{
    return row < PROGRESS || ((row == PROGRESS || row == MOVE) && s_task) || (row == NONE && s_at && s_task);
}

task_did_t task_key(int code)
{
    if (code == KEY_BACK_BUTTON || code == KEY_MENU_BUTTON) {
        return TASK_LEAVE;
    }
    if (code == KEY_UP_ARROW || code == KEY_DOWN_ARROW) {
        int to = s_row;
        do {
            to += code == KEY_DOWN_ARROW ? 1 : -1;
        } while (to >= 0 && to < ROWS && !there(to));
        if (to < 0 || to >= ROWS) {
            return TASK_STAY;
        }
        s_row = to;
        return TASK_CHANGED;
    }
    if ((code == KEY_LEFT_ARROW || code == KEY_RIGHT_ARROW) && s_row < 3) {
        int count = MOST[s_row] / STEP[s_row] + 1, at = s_value[s_row] / STEP[s_row];
        s_value[s_row] = (at + (code == KEY_RIGHT_ARROW ? 1 : count - 1)) % count * STEP[s_row];
        return TASK_CHANGED;
    }
    if (code != KEY_PRESS) {
        return TASK_STAY;
    }
    return s_row == PROGRESS ? TASK_PROGRESS : s_row == MOVE ? TASK_MOVE : s_row == NONE || task_minutes() ? TASK_TIME : TASK_STAY;
}

void task_draw(time_t wall)
{
    static const char *const NAMES[3] = { "Minutes", "Hours", "Days" };
    char s[90], v[24];
    int w = draw_w(), h = draw_h(), high = h > w ? 88 : 60, y = 172; // the edge above the title is for the pills
    struct tm t, today;
    snprintf(s, sizeof(s), "%s", s_title);
    draw_cut(FONT_BOLD, s, 46, w - 80);
    draw_text(FONT_BOLD, s, 46, 0, LEFT, 40, 98, w - 80, INK);

    localtime_r(&wall, &today);
    time_t at = s_row < 3 && task_minutes() ? wall + task_minutes() * 60 : s_at;
    localtime_r(&at, &t);
    strftime(v, sizeof(v), t.tm_yday == today.tm_yday ? "%H:%M" : "%a %H:%M", &t);
    snprintf(s, sizeof(s), s_row < 3 ? "Remind me at %s, in" : at ? "Reminder at %s" : "No reminder", v);
    draw_text(FONT_TEXT, s, 32, 0, LEFT, 40, 144, w - 80, MUTED);

    for (int i = 0; i < ROWS; i++) {
        if (!there(i)) {
            continue;
        }
        *v = 0;
        if (i < 3) {
            snprintf(v, sizeof(v), "%d", s_value[i]);
        } else if (i == PROGRESS) {
            snprintf(v, sizeof(v), "%s", s_in_progress ? "yes" : "no");
        }
        icon_row(y, high, i < 3 ? NAMES[i] : i == PROGRESS ? "In progress" : i == MOVE ? "Move up or down" : "No reminder", v, i == s_row);
        y += high;
    }
    draw_text(FONT_TEXT, s_row < 3 ? "Left, right: change     Press: set" : "Press: choose", 28, 0, CENTER, w / 2, h - 28, w - 60, MUTED);
}
