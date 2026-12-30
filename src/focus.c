#include <stdio.h>
#include <string.h>
#include "draw.h"
#include "focus.h"
#include "keep.h"
#include "keys.h"
#include "todo.h"

#define MINUTE 60000
#define BREAK_MIN 5
#define LONG_MIN 15
#define ROUNDS 4
#define STEP_MIN 5
#define MOST_MIN 90
#define TRACK 0xC8

typedef enum { OFF, WORK, BREAK, READY } phase_t;

static phase_t s_phase;
static bool s_paused;
static int64_t s_now, s_end, s_left; // when it ends, or what was left at the pause
static int64_t s_long;               // the length of this phase
static int s_work_min = 25;
static int s_rounds; // done today
static int s_day;
static char s_path[128];
static int s_shown;
static time_t s_wall;
static bool s_shown_grown;

static int day_of(time_t wall)
{
    struct tm t;
    localtime_r(&wall, &t);
    return (t.tm_year + 1900) * 1000 + t.tm_yday;
}

static void save(void)
{
    FILE *f = keep_open(s_path);
    if (f) {
        long long end = (long long)s_wall + (s_end - s_now) / 1000;
        fprintf(f, "%d %d %d %d %d %lld %lld %lld\n", s_work_min, s_day, s_rounds, s_phase, s_paused, end, (long long)s_long,
                (long long)s_left);
        keep_close(f, s_path);
    }
}

void focus_open(const char *path, int64_t now, time_t wall)
{
    int min, day, rounds, phase = OFF, paused = 0;
    long long end = 0, whole = 0, rest = 0;
    s_now = now;
    s_wall = wall;
    snprintf(s_path, sizeof(s_path), "%s", path ? path : "");
    s_phase = OFF;
    s_paused = false;
    s_work_min = 25;
    s_rounds = 0;
    s_day = day_of(wall);
    FILE *f = *s_path ? fopen(s_path, "r") : NULL;
    if (f) {
        int got = fscanf(f, "%d %d %d %d %d %lld %lld %lld", &min, &day, &rounds, &phase, &paused, &end, &whole, &rest);
        if (got >= 3 && min >= STEP_MIN && min <= MOST_MIN && rounds >= 0) {
            s_work_min = min;
            s_rounds = day == s_day ? rounds : 0;
        }
        int64_t ahead = paused ? rest : (end - (long long)wall) * 1000;
        if (got == 8 && (phase == WORK || phase == BREAK) && whole > 0 && ahead > 0 && ahead <= whole) {
            s_phase = (phase_t)phase; // it ran, or stood still, when the program ended
            s_paused = paused == 1;
            s_long = whole;
            s_left = ahead;
            s_end = now + ahead;
        }
        fclose(f);
    }
}

static int64_t left(void)
{
    int64_t ms = s_paused ? s_left : s_end - s_now;
    return s_phase == OFF || s_phase == READY || ms < 0 ? 0 : ms;
}

int focus_minutes(void)
{
    return s_phase == OFF ? s_work_min : (int)((left() + MINUTE - 1) / MINUTE);
}

int focus_seconds(void)
{
    int64_t ms = left();
    return ms > 0 && ms < MINUTE ? (int)((ms + 999) / 1000) : 0;
}

static void begin(phase_t phase, int minutes)
{
    s_phase = phase;
    s_paused = false;
    s_long = (int64_t)minutes * MINUTE;
    s_end = s_now + s_long;
    printf("focus: %s\n", focus_state());
    save();
}

bool focus_on(void)
{
    return s_phase != OFF;
}

bool focus_waits(void)
{
    return s_phase == READY;
}

bool focus_grown(void)
{
    return s_phase == READY || (s_phase == BREAK && !s_paused && s_long - left() < MINUTE);
}

const char *focus_state(void)
{
    return s_phase == OFF ? "off" : s_phase == READY ? "ready" : s_paused ? "paused" : s_phase == WORK ? "work" : "break";
}

void focus_toggle(void)
{
    if (s_phase == OFF || s_phase == READY) {
        begin(WORK, s_work_min);
    } else if (s_paused) {
        s_paused = false;
        s_end = s_now + s_left;
    } else {
        s_left = left();
        s_paused = true;
    }
    save();
}

void focus_stop(void)
{
    s_phase = OFF;
    s_paused = false;
    save();
}

static void next(void)
{
    if (s_phase == WORK) {
        s_rounds++;
        begin(BREAK, s_rounds % ROUNDS ? BREAK_MIN : LONG_MIN);
    } else {
        s_phase = READY;
        printf("focus: ready\n");
        save();
    }
}

bool focus_tick(int64_t now, time_t wall)
{
    s_now = now;
    s_wall = wall;
    int day = day_of(wall);
    bool changed = false;
    if (day != s_day) {
        s_day = day;
        s_rounds = 0;
        changed = true;
    }
    if ((s_phase == WORK || s_phase == BREAK) && !s_paused && now >= s_end) {
        next();
        changed = true;
    }
    int shows = focus_minutes() * 100 + focus_seconds();
    changed |= s_shown != shows || s_shown_grown != focus_grown();
    s_shown = shows;
    s_shown_grown = focus_grown();
    return changed;
}

bool focus_key(int code)
{
    if (code == KEY_PRESS) {
        focus_toggle();
    } else if (code == KEY_MENU_BUTTON && s_phase != OFF) {
        focus_stop();
    } else if (code == KEY_RIGHT_ARROW && (s_phase == WORK || s_phase == BREAK)) {
        next();
    } else if ((code == KEY_UP_ARROW || code == KEY_DOWN_ARROW) && s_phase == OFF) {
        int to = s_work_min + (code == KEY_UP_ARROW ? STEP_MIN : -STEP_MIN);
        if (to < STEP_MIN || to > MOST_MIN) {
            return false;
        }
        s_work_min = to;
        save();
    } else {
        return false;
    }
    return true;
}

static float part_left(void)
{
    return s_phase == OFF ? 1 : s_long > 0 ? (float)left() / (float)s_long : 0;
}

void focus_draw(void)
{
    char s[100];
    int w = draw_w(), h = draw_h(), cx = w / 2;
    bool upright = h > w;
    int r = upright ? 190 : 168, cy = upright ? 290 : 208, y = upright ? 570 : 440;

    draw_ring(cx, cy, r, 16, 1, TRACK);
    draw_ring(cx, cy, r, 16, part_left(), INK);
    if (s_phase == READY) {
        draw_text(FONT_BOLD, "Ready?", 84, 0, CENTER, cx, cy + 24, 2 * r - 70, INK);
    } else {
        int seconds = focus_seconds();
        snprintf(s, sizeof(s), "%d", seconds ? seconds : focus_minutes());
        draw_text(FONT_BOLD, s, 170, 0, CENTER, cx, cy + 44, 2 * r - 60, INK);
        draw_text(FONT_TEXT, s_paused ? "paused" : seconds ? "seconds" : s_phase == BREAK ? "break" : "minutes", 34, 0, CENTER, cx, cy + 96, 200, MUTED);
    }

    const todo_t *task = todo_next();
    if (task && s_phase != BREAK) {
        snprintf(s, sizeof(s), "%s", task->title);
        draw_cut(FONT_TEXT, s, 36, w - 80);
        draw_text(FONT_TEXT, s, 36, 0, CENTER, cx, y, w - 80, INK);
    } else if (s_phase == BREAK) {
        draw_text(FONT_TEXT, "Look away, stand up, drink some water", 36, 0, CENTER, cx, y, w - 72, INK);
    }

    // The rounds towards the long break, and all of today's.
    int done = s_rounds % ROUNDS;
    done = s_rounds && !done && s_phase != WORK ? ROUNDS : done;
    for (int i = 0; i < ROUNDS; i++) {
        draw_round(cx - 66 + i * 36, y + 34, 24, 24, 12, i < done ? 0 : 3, INK);
    }
    if (s_rounds > ROUNDS) {
        snprintf(s, sizeof(s), "%d today", s_rounds);
        draw_text(FONT_TEXT, s, 28, 0, LEFT, cx + 92, y + 55, 160, MUTED);
    }
    const char *hint = s_phase == OFF     ? "Press: start     Up, down: length"
                     : s_phase == READY   ? "Press: next round     Menu: stop"
                     : s_paused           ? "Press: go on     Menu: stop"
                                          : "Press: pause     Right: skip     Menu: stop";
    draw_text(FONT_TEXT, hint, 28, 0, CENTER, cx, h - 32, w - 60, MUTED);
}

// "19", or "45s" in the last minute.
static void short_time(char *s, size_t size)
{
    int seconds = focus_seconds();
    snprintf(s, size, seconds ? "%ds" : "%d", seconds ? seconds : focus_minutes());
}

// In the last minute it keeps its width, so nothing beside it moves every second.
int focus_pill_width(int high)
{
    char s[8] = "44s";
    if (!focus_seconds()) {
        short_time(s, sizeof(s));
    }
    return high / 4 + high * 6 / 10 + high / 4 + draw_width(FONT_BOLD, s, (float)high * 0.8f) + high * 4 / 10;
}

pill_t focus_pill(int x, int y, int high)
{
    char s[40];
    pill_t p = { .y = y, .h = high };
    if (focus_grown()) {
        p.w = 440;
        p.h = high < 40 ? 40 : 92;
        p.x = draw_w() / 2 - p.w / 2;
        p.y = high < 40 ? y + high - p.h : y;
        bool ready = s_phase == READY;
        draw_round(p.x, p.y, p.w, p.h, p.h < 60 ? 20 : 34, 0, INK);
        snprintf(s, sizeof(s), ready ? "Ready for the next round?" : "Break, %d minutes", (int)(s_long / MINUTE));
        if (p.h < 60) {
            draw_text(FONT_BOLD, s, 28, 0, CENTER, p.x + p.w / 2, p.y + 29, p.w - 40, PAPER);
        } else {
            draw_text(FONT_BOLD, s, 36, 0, CENTER, p.x + p.w / 2, p.y + 42, p.w - 40, PAPER);
            draw_text(FONT_TEXT, ready ? "Press: start     Back: stop" : "Well done. Look away for a while", 26, 0, CENTER,
                      p.x + p.w / 2, p.y + 74, p.w - 40, PAPER);
        }
        return p;
    }
    float size = (float)high * 0.8f;
    int dot = high * 6 / 10, gap = high / 4;
    short_time(s, sizeof(s));
    p.w = focus_pill_width(high);
    p.x = x;
    draw_round(p.x, p.y, p.w, p.h, (float)high / 2, 0, INK);
    int cx = p.x + gap + dot / 2, cy = p.y + high / 2;
    if (s_paused) {
        draw_fill(cx - dot / 4 - 1, cy - dot / 3, dot / 5 + 1, dot * 2 / 3, PAPER);
        draw_fill(cx + dot / 10 + 1, cy - dot / 3, dot / 5 + 1, dot * 2 / 3, PAPER);
    } else if (s_phase == BREAK) { // a cup
        draw_round(cx - dot / 2, cy - dot / 3, dot * 7 / 10, dot * 2 / 3, 4, 0, PAPER);
        draw_ring(cx + dot / 4, cy - dot / 20, dot / 4, 3, 1, PAPER);
    } else {
        draw_ring(cx, cy, dot / 2, 2, 1, 0x70);
        draw_ring(cx, cy, dot / 2, dot / 5 + 1, part_left(), PAPER);
    }
    draw_text(FONT_BOLD, s, size, 0, LEFT, cx + dot / 2 + gap, p.y + high / 2 + (int)(size * 0.27f), 200, PAPER);
    return p;
}
