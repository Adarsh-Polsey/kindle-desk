#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "board.h"
#include "config.h"
#include "dash.h"
#include "dock.h"
#include "draw.h"
#include "files.h"
#include "fb.h"
#include "focus.h"
#include "games.h"
#include "icons.h"
#include "keys.h"
#include "power.h"
#include "reader.h"
#include "remind.h"
#include "settings.h"
#include "task.h"
#include "todo.h"
#include "ui.h"
#include "view.h"
#include "wifi.h"

#define MARGIN 36
#define BOX 60 // an app's icon
#define MINUTE_MS 60000
#define CLEAN_EVERY_MIN 30  // a full flash this often, for the ghosts partial refreshes leave
#define CLEAN_EVERY_NEWS 60 // the same in a live view, which changes much more often
#define BATTERY_LOW 20
#define READER_LEAVES_MS 10000 // to save the page, before it is made to end
#define LINE_MAX 76
#define PILL 44
#define BOOK_OPENS_MS 9000
#define UNASKED_MIN 2          // awake this long when nobody seems to have asked for it
#define SWITCH_WAKES_MS 5000   // the switch also tells of the slide that woke the Kindle
#define SWITCH_AGAIN_MS 4000   // and who sees nothing yet slides it again
#define BOOK_SETTLES_MS 1300 // after a button KOReader draws its page, over our pill

typedef enum { HOME, READ, TODO, FOCUS, CLAUDE, GAMES, DOCK, SETTINGS, ASLEEP } page_t;
static const page_t APPS[] = { READ, TODO, FOCUS, CLAUDE, GAMES };
static const char *const NAMES[] = { [HOME] = "Home", [READ] = "Read", [TODO] = "Todo", [FOCUS] = "Focus", [CLAUDE] = "Claude", [GAMES] = "Games", [DOCK] = "Dock", [SETTINGS] = "Settings", [ASLEEP] = "Asleep" };
#define APP_COUNT (int)(sizeof(APPS) / sizeof(APPS[0]))

static ui_config_t s_config;
static int64_t s_now;
static time_t s_wall;

static page_t s_page, s_before_read; // READ is the list of books, and also a book itself
static int s_selected;
static bool s_on_clock; // the choice on Home is the clock, not an icon
static int s_turn;      // how many quarters the Kindle is turned to the left; the pictures and the pad follow
static int64_t s_touched; // the last button
static bool s_woke;       // the Kindle slept, and is back
static int64_t s_woken_at; // since then
static int64_t s_slid_at;  // the switch, the last time
static bool s_unasked;    // and neither the switch nor a button tells that somebody is there
static bool s_viewing;  // a session covers the Claude page
static int s_news;

static bool s_writing; // a new task is being typed
static char s_line[LINE_MAX + 1];
static bool s_boarding; // the same, on the keyboard on the screen
static bool s_choosing; // what Menu opens on a task
static int s_soon;      // the minutes on the bell that are shown
static time_t s_rings;  // the reminder that is shown now, and since when
static int64_t s_rang_at;
static int s_rung;

static bool s_reading; // KOReader has the screen and the buttons
static bool s_read_failed;
static char s_title[200]; // of that book
static int64_t s_leave_by;
static int s_last_key;        // pressed while reading
static char s_open_next[400]; // to open once the reader has ended
static int64_t s_pill_at;     // when to put the pill on the book again; 0 for not

static uint8_t s_under[W * H]; // the book's page, without the pill that says it sleeps
static pill_t s_over;          // that pill; its width is 0 when there is none

static bool s_mac; // the Mac helper is there
static char s_address[20];

const char *ui_greeting(int hour)
{
    return hour >= 5 && hour < 12 ? "Good morning" : hour >= 12 && hour < 17 ? "Good afternoon" : "Good evening";
}

// --- Drawing --------------------------------------------------------------------------------------

// One family: a rounded box, drawn as a line, with a sign in it. The chosen one is filled.
static void app_icon(page_t app, int cx, int cy, bool on)
{
    int x = cx - BOX / 2, y = cy - BOX / 2;
    uint8_t ink = on ? PAPER : INK;
    draw_round(x, y, BOX, BOX, 17, on ? 0 : 5, INK);
    if (app == READ) {
        draw_line(cx, cy - 15, cx, cy + 15, 4, ink);
        for (int i = 0; i < 2; i++) {
            draw_line(cx - 16, cy - 7 + i * 13, cx - 9, cy - 7 + i * 13, 4, ink);
            draw_line(cx + 9, cy - 7 + i * 13, cx + 16, cy - 7 + i * 13, 4, ink);
        }
    } else if (app == TODO) {
        draw_line(cx - 13, cy + 1, cx - 4, cy + 10, 5, ink);
        draw_line(cx - 4, cy + 10, cx + 13, cy - 9, 5, ink);
    } else if (app == FOCUS) {
        draw_round(cx - 17, cy - 17, 34, 34, 17, 4, ink);
        draw_line(cx, cy, cx, cy - 8, 4, ink);
        draw_line(cx, cy, cx + 6, cy, 4, ink);
    } else if (app == CLAUDE) {
        draw_line(cx - 14, cy - 10, cx - 4, cy, 5, ink);
        draw_line(cx - 4, cy, cx - 14, cy + 10, 5, ink);
        draw_line(cx + 3, cy + 11, cx + 15, cy + 11, 5, ink);
    } else { // a game pad
        draw_line(cx - 17, cy, cx - 3, cy, 5, ink);
        draw_line(cx - 10, cy - 7, cx - 10, cy + 7, 5, ink);
        draw_round(cx + 11, cy - 10, 8, 8, 4, 0, ink);
        draw_round(cx + 4, cy + 3, 8, 8, 4, 0, ink);
    }
}

// How many tasks are open, on their icon.
static void badge(int cx, int cy, int number)
{
    char s[8];
    snprintf(s, sizeof(s), "%d", number > 99 ? 99 : number);
    int w = number > 9 ? 46 : 34;
    draw_round(cx - w / 2 - 4, cy - 21, w + 8, 42, 21, 0, PAPER);
    draw_round(cx - w / 2, cy - 17, w, 34, 17, 3, INK);
    draw_text(FONT_BOLD, s, 28, 0, CENTER, cx, cy + 9, w, INK);
}

// What stands under the clock: a reminder that comes soon, or else the task to do.
static const char *under_clock(void)
{
    const remind_t *soon = remind_soon(s_wall);
    const todo_t *next = todo_next();
    return soon ? soon->title : next ? next->title : NULL;
}

// The time, the day, one task, and the apps. Everything else is a press away.
static void home(void)
{
    char s[100];
    struct tm t;
    int w = draw_w(), h = draw_h();
    bool upright = h > w;
    localtime_r(&s_wall, &t);
    int base = upright ? 360 : 298, line = upright ? 506 : 424, icons = upright ? 640 : 504;
    snprintf(s, sizeof(s), "%02d:%02d", t.tm_hour, t.tm_min);
    draw_digits(FONT_BOLD, s, upright ? 226 : 300, w / 2, base, INK);

    dock_day(s_wall, s, sizeof(s));
    int percent = power_percent();
    if (percent >= 0) {
        snprintf(s + strlen(s), sizeof(s) - strlen(s), "  \u00B7  %d%%", percent > 100 ? 100 : percent);
    }
    font_t font = percent >= 0 && percent <= BATTERY_LOW ? FONT_BOLD : FONT_TEXT;
    draw_text(font, s, 30, 0, CENTER, w / 2, base + 52, w - 2 * MARGIN, MUTED);
    int beside = w / 2 + draw_width(font, s, 30) / 2 + 12;
    if (power_charging()) { // a flash
        int x = beside, y = base + 28;
        beside += 24;
        draw_line(x + 8, y, x + 1, y + 13, 3, MUTED);
        draw_line(x + 1, y + 13, x + 11, y + 11, 3, MUTED);
        draw_line(x + 11, y + 11, x + 4, y + 24, 3, MUTED);
    }
    if (!s_mac) {
        icon_no_mac(beside + 4, base + 31, 30, MUTED, PAPER);
    }

    const char *next = under_clock();
    if (s_on_clock) {
        draw_round(w / 2 - 70, line - 24, 140, 9, 4.5f, 0, INK); // the choice
        draw_text(FONT_BOLD, "Dock", 34, 0, CENTER, w / 2, line + 22, 200, INK);
    } else if (next) {
        snprintf(s, sizeof(s), "%s", next);
        draw_cut(FONT_TEXT, s, 36, w - 2 * MARGIN);
        draw_text(FONT_TEXT, s, 36, 0, CENTER, w / 2, line, w - 2 * MARGIN, INK);
    } else {
        snprintf(s, sizeof(s), "%s%s%s", ui_greeting(t.tm_hour), *s_config.name ? ", " : "", s_config.name);
        draw_text(FONT_TEXT, s, 36, 0, CENTER, w / 2, line, w - 2 * MARGIN, INK);
    }

    int step = upright ? 110 : 136;
    for (int i = 0; i < APP_COUNT; i++) {
        int cx = w / 2 + step * (2 * i - APP_COUNT + 1) / 2;
        bool on = i == s_selected && !s_on_clock;
        app_icon(APPS[i], cx, icons, on);
        if (on) {
            draw_text(FONT_TEXT, NAMES[APPS[i]], 30, 0, CENTER, cx, icons + BOX / 2 + 42, step, INK);
        }
        if (APPS[i] == TODO && todo_open_count()) {
            badge(cx + 31, icons - 29, todo_open_count());
        }
    }
}

// While a book opens, or when it does not.
static void opening(void)
{
    char title[sizeof(s_title)];
    int w = draw_w(), mid = draw_h() / 2;
    snprintf(title, sizeof(title), "%s", s_title);
    draw_cut(FONT_BOLD, title, 48, w - 80);
    draw_text(FONT_BOLD, title, 48, 0, CENTER, w / 2, mid - 10, w - 60, INK);
    draw_text(FONT_TEXT, s_read_failed ? "It did not open" : "Opening", 32, 0, CENTER, w / 2, mid + 44, w - 48, MUTED);
    if (s_read_failed) {
        draw_text(FONT_TEXT, "Press: your books", 28, 0, CENTER, w / 2, draw_h() - 32, w - 48, MUTED);
    }
}

// The line a new task is typed on, over the bottom of the list. A long one shows its end.
static void writing(void)
{
    const char *s = s_line;
    int w = draw_w(), y = draw_h() - 106, x = 44, row = 124 + (y - 124) / 100 * 100; // no half row above it
    draw_fill(0, row, w, draw_h() - row, PAPER);
    draw_round(20, y, w - 40, 66, 18, 3, INK);
    while (*s && draw_width(FONT_TEXT, s, 36) > w - 100) {
        s++;
    }
    draw_text(FONT_TEXT, *s ? s : "New task", 36, 0, LEFT, x, y + 46, w - 90, *s ? INK : MUTED);
    draw_fill(*s ? x + draw_width(FONT_TEXT, s, 36) + 3 : x - 5, y + 15, 3, 36, INK);
    draw_text(FONT_TEXT, "Enter: add     Esc: cancel", 26, 0, CENTER, w / 2, y + 93, w - 80, MUTED);
}

// The side a page is drawn for: a session needs the width, so it always lies.
static int side(void)
{
    return s_viewing && !(s_turn & 1) ? s_turn + 1 : s_turn;
}

// A Wi-Fi password is being typed, which nothing may cover.
static bool password(void)
{
    return s_page == SETTINGS && settings_writes();
}

// Sessions that need you, as a pill like the timer's.
static int claude_pill(int x, int y, int number, bool draw)
{
    char s[8];
    snprintf(s, sizeof(s), "%d", number);
    int w = 14 + 34 + 10 + draw_width(FONT_BOLD, s, 35) + 18;
    if (draw) {
        draw_round(x, y, w, PILL, PILL / 2.0f, 0, INK);
        draw_text(FONT_MONO, ">_", 34, -2, LEFT, x + 14, y + 31, 60, PAPER);
        draw_text(FONT_BOLD, s, 35, 0, LEFT, x + 14 + 34 + 10, y + 32, 60, PAPER);
    }
    return w;
}

static int minutes_to(const remind_t *r)
{
    return (int)((r->at - s_wall + 59) / 60);
}

// A reminder that comes within half an hour: a bell and the minutes, like the timer.
static int bell_pill(int x, int y, int high, bool draw)
{
    char s[8];
    float size = (float)high * 0.8f;
    snprintf(s, sizeof(s), "%d", minutes_to(remind_soon(s_wall)));
    int w = high / 3 + high * 7 / 10 + high / 5 + draw_width(FONT_BOLD, s, size) + high * 4 / 10;
    if (draw) {
        draw_round(x, y, w, high, (float)high / 2, 0, INK);
        icon_bell_small(x + high / 3, y + high / 5, high * 6 / 10, PAPER);
        draw_text(FONT_BOLD, s, size, 0, LEFT, x + high / 3 + high * 7 / 10 + high / 5, y + high / 2 + (int)(size * 0.27f), 100, PAPER);
    }
    return w;
}

// A reminder whose time has come, as the large pill.
static pill_t ring_pill(const remind_t *due, int y, int high)
{
    char s[100], when[8];
    struct tm t;
    pill_t p = { .w = high < 60 ? 440 : 520, .h = high, .y = y };
    p.x = (draw_w() - p.w) / 2;
    draw_round(p.x, p.y, p.w, p.h, high < 60 ? 20 : 36, 0, INK);
    localtime_r(&due->at, &t);
    strftime(when, sizeof(when), "%H:%M", &t);
    if (high < 60) {
        snprintf(s, sizeof(s), "%s  %s", when, due->title);
        draw_cut(FONT_BOLD, s, 28, p.w - 50);
        draw_text(FONT_BOLD, s, 28, 0, CENTER, p.x + p.w / 2, p.y + 29, p.w - 40, PAPER);
        return p;
    }
    icon_bell(p.x + 30, p.y + 30, PAPER);
    snprintf(s, sizeof(s), "%s", due->title);
    draw_cut(FONT_BOLD, s, 38, p.w - 120);
    draw_text(FONT_BOLD, s, 38, 0, LEFT, p.x + 82, p.y + 46, p.w - 110, PAPER);
    snprintf(s, sizeof(s), *due->task ? "%s    Press: done    Back: %d min    Menu: stop" : "%s     Press: done     Back: in %d minutes", when, SNOOZE_MIN);
    draw_text(FONT_TEXT, s, 25, 0, LEFT, p.x + 82, p.y + 80, p.w - 110, PAPER);
    return p;
}

// What stands at the top edge: the focus timer, and on Home and the Dock the one thing that cannot
// wait, a session that needs you. The timer's own page and a running game go without it, until it
// has something to say. A reminder comes before all of it.
static void pills(void)
{
    const remind_t *due = remind_due(s_wall);
    if (due && s_page != ASLEEP && !s_boarding && !password()) {
        ring_pill(due, 10, 102);
        return;
    }
    int needs = 0, high = s_viewing ? 32 : PILL, y = s_viewing ? 0 : 10;
    bool timer = focus_on() && s_page != FOCUS && s_page != ASLEEP && !password() && !(s_page == GAMES && games_wait(s_now) >= 0);
    if (s_mac && (s_page == HOME || s_page == DOCK)) {
        needs = dash_needs();
    }
    if (timer && focus_grown()) {
        focus_pill(0, y, high);
        return;
    }
    bool soon = remind_soon(s_wall) && s_page != ASLEEP && !s_boarding && !password() && !(s_page == GAMES && games_wait(s_now) >= 0);
    int first = timer ? focus_pill_width(high) + 12 : 0, second = soon ? bell_pill(0, 0, high, false) + 12 : 0;
    int third = needs ? claude_pill(0, 0, needs, false) + 12 : 0, x = (draw_w() - first - second - third + 12) / 2;
    if (first) {
        focus_pill(x, y, high);
    }
    if (second) {
        bell_pill(x + first, y, high, true);
    }
    if (third) {
        claude_pill(x + first + second, y, needs, true);
    }
}

// Whether anything of ours belongs on a book now.
static bool pill_wanted(void)
{
    return focus_on() || remind_due(s_wall) || remind_soon(s_wall);
}

// The timer on a book, which another program draws: small, and at the bottom, off the text.
static void pill_on_book(void)
{
    draw_clear();
    draw_turn(s_turn);
    const remind_t *due = remind_due(s_wall);
    pill_t p = { .y = draw_h() - 30, .h = 28 };
    if (due) {
        p = ring_pill(due, draw_h() - 42, 40);
    } else if (focus_on() && focus_grown()) {
        p = focus_pill(0, p.y, p.h);
    } else {
        int first = focus_on() ? focus_pill_width(p.h) : 0, second = remind_soon(s_wall) ? bell_pill(0, 0, p.h, false) : 0;
        p.w = first + second + (first && second ? 8 : 0);
        p.x = (draw_w() - p.w) / 2;
        if (first) {
            focus_pill(p.x, p.y, p.h);
        }
        if (second) {
            bell_pill(p.x + p.w - second, p.y, p.h, true);
        }
    }
    draw_place(&p.x, &p.y, &p.w, &p.h);
    draw_turn(0);
    fb_patch(draw_px, p.x, p.y, p.w, p.h, !due && focus_seconds() ? FB_FAST : FB_PARTIAL);
}

// Nearly nothing, so the e-ink rests: a moon, and how to come back.
static void asleep(void)
{
    int cx = draw_w() / 2, cy = draw_h() / 2 - 20;
    draw_round(cx - 34, cy - 34, 68, 68, 34, 0, 0x90);
    draw_round(cx - 12, cy - 46, 68, 68, 34, 0, PAPER);
    draw_text(FONT_TEXT, power_charging() ? "Press a button" : "Slide the power switch", 28, 0, CENTER, cx, cy + 86, 400, 0x90);
}

static void show_how(fb_how_t how)
{
    if (s_reading) {
        return;
    }
    draw_clear();
    draw_turn(side());
    if (s_page == HOME) {
        home();
    } else if (s_page == DOCK) {
        dock_draw(s_wall, !s_mac, under_clock());
    } else if (s_page == SETTINGS) {
        settings_draw(s_turn, s_address);
    } else if (s_page == ASLEEP) {
        asleep();
    } else if (s_page == FOCUS) {
        focus_draw();
    } else if (s_page == READ && *s_title) {
        opening();
    } else if (s_page == GAMES) {
        games_draw();
    } else if (s_viewing) {
        view_draw();
    } else {
        if (s_page == TODO && s_boarding) {
            board_draw();
        } else if (s_page == TODO && s_choosing) {
            task_draw(s_wall);
        } else {
            dash_draw();
        }
        if (s_page == CLAUDE) {
            dash_seen();
        }
        if (s_page == TODO && s_writing) {
            writing();
        }
    }
    pills();
    draw_turn(0);
    fb_show(draw_px, how);
}

static void show(bool full)
{
    show_how(full ? FB_FULL : FB_PARTIAL);
}

// How it lies is kept, so a restart does not turn it back.
static void turn_to(int quarters)
{
    s_turn = quarters & 3;
    games_page(s_turn & 1 ? H : W, s_turn & 1 ? W : H);
}

static void turn_on(void)
{
    turn_to(s_turn + 1);
    config_set("turned", s_turn);
    show(true);
}

// A book can be turned from its own menu. Then everything stays so.
static void book_turned(void)
{
    int turn = reader_turned();
    if (turn >= 0 && turn != s_turn) {
        turn_to(turn);
        config_set("turned", s_turn);
    }
}

// --- Going somewhere ------------------------------------------------------------------------------

static void leave_view(void)
{
    if (s_viewing) {
        s_viewing = false;
        s_config.ask("view");
    }
}

static void go(page_t page)
{
    if (page != CLAUDE) {
        leave_view();
    }
    s_writing = s_boarding = s_choosing = false;
    if (page == READ && !*s_title) {
        dash_open(DASH_READ);
    }
    if (dash_stop_moving()) { // it stays where it is
        todo_tell(s_config.ask);
    }
    s_page = page;
    printf("screen %s\n", NAMES[page]);
    show(true);
}

// A book has the whole path.
static void read_book(const char *book)
{
    const char *name = strrchr(book, '/') ? strrchr(book, '/') + 1 : book, *end = strrchr(name, '.');
    const char *by = strstr(name, " - ");
    end = by ? by : end;
    s_before_read = s_page;
    snprintf(s_title, sizeof(s_title), "%.*s", end ? (int)(end - name) : (int)strlen(name), name);
    s_read_failed = false;
    s_last_key = 0;
    s_leave_by = 0;
    games_pause();
    go(READ);
    s_reading = reader_start(s_config.reader, book, s_turn);
    if (!s_reading) {
        s_read_failed = true;
        show(false);
    }
    s_pill_at = pill_wanted() ? s_now + BOOK_OPENS_MS : 0;
}

static void open_book(const char *name)
{
    char path[400];
    if (name && files_path(name, path, sizeof(path))) {
        read_book(path);
    } else {
        *s_title = 0;
        go(READ);
    }
}

static void open_app(page_t app)
{
    *s_title = 0;
    if (app == TODO || app == CLAUDE) {
        dash_open(app == TODO ? DASH_TASKS : DASH_CLAUDE);
        leave_view();
    } else if (app == GAMES) {
        games_reset();
        games_session(config_get("play", PLAY_FOR));
    } else if (app == SETTINGS) {
        settings_open();
    }
    for (int i = 0; i < APP_COUNT; i++) {
        s_selected = APPS[i] == app ? i : s_selected; // also when a letter on the keyboard opened it
    }
    s_on_clock = app == DOCK;
    go(app);
}

static void reader_ended(int code)
{
    printf("reader ended (%d)\n", code);
    book_turned();
    s_reading = false;
    s_touched = s_now;
    s_read_failed = code != 0;
    fb_forget();
    if (*s_open_next) {
        char book[sizeof(s_open_next)];
        memcpy(book, s_open_next, sizeof(book));
        *s_open_next = 0;
        s_page = s_before_read;
        read_book(book);
    } else if (s_read_failed) {
        go(READ);
    } else {
        *s_title = 0;
        go(s_last_key == KEY_HOME_BUTTON ? HOME : s_last_key == KEY_KEYBOARD ? s_before_read : READ);
    }
}

void ui_open(const char *path)
{
    if (s_reading) {
        snprintf(s_open_next, sizeof(s_open_next), "%s", path);
        s_leave_by = s_now + READER_LEAVES_MS;
        if (s_config.press) {
            s_config.press(KEY_HOME_BUTTON); // so it saves the page first
        }
    } else {
        read_book(path);
    }
}

static uint64_t s_told; // the reminders that the Mac heard of

static uint64_t reminders_now(void)
{
    uint64_t sum = (uint64_t)remind_count();
    for (int i = 0; i < remind_count(); i++) {
        sum = sum * 31 + (uint64_t)remind_at(i)->at + (uint64_t)atoi(remind_at(i)->task);
    }
    return sum;
}

void ui_init(const ui_config_t *config, int64_t now, time_t wall)
{
    s_config = *config;
    s_now = now;
    s_wall = wall;
    s_selected = 0;
    s_on_clock = false;
    s_touched = now;
    s_woken_at = s_slid_at = now - SWITCH_WAKES_MS;
    s_woke = s_unasked = false;
    *s_title = 0;
    config_open(config->look);
    turn_to(config_get("turned", 0));
    wifi_open(config->wifi);
    draw_init();
    remind_open(config->remind);
    s_told = reminders_now(); // it hears them all when it comes
    dash_time(wall);
    dash_init(config->todo);
    focus_open(config->focus, now, wall);
    games_open(config->scores, (uint32_t)wall ^ (uint32_t)now);
    dash_away(true);
    go(HOME);
}

// --- Buttons --------------------------------------------------------------------------------------

static void home_button(int code)
{
    if (code == KEY_PRESS) {
        open_app(s_on_clock ? DOCK : APPS[s_selected]);
    } else if (code == KEY_MENU_BUTTON) {
        open_app(SETTINGS);
    } else if (code == KEY_UP_ARROW || code == KEY_DOWN_ARROW) {
        if (s_on_clock != (code == KEY_UP_ARROW)) {
            s_on_clock = !s_on_clock;
            show(false);
        }
    } else if (!s_on_clock && (code == KEY_LEFT_ARROW || code == KEY_RIGHT_ARROW)) {
        s_selected = (s_selected + (code == KEY_RIGHT_ARROW ? 1 : APP_COUNT - 1)) % APP_COUNT;
        show(false);
    }
}

static void dock_button(int code)
{
    if (code == KEY_MENU_BUTTON) {
        turn_on();
    } else { // any other: it may have come by itself
        s_on_clock = false;
        go(HOME);
    }
}

// Over a book: the page stays, on the screen and in KOReader, and a small pill says why no button answers.
static void sleep_on_book(void)
{
    pill_t p = { .w = 400, .h = 40, .y = draw_h() - 42 };
    draw_clear();
    draw_turn(s_turn);
    p.x = (draw_w() - p.w) / 2;
    draw_round(p.x, p.y, p.w, p.h, 20, 0, INK);
    draw_text(FONT_BOLD, "Asleep: slide the power switch", 28, 0, CENTER, p.x + p.w / 2, p.y + 29, p.w - 40, PAPER);
    draw_place(&p.x, &p.y, &p.w, &p.h);
    draw_turn(0);
    s_over = fb_read(s_under) ? p : (pill_t) { 0 };
    fb_patch(draw_px, p.x, p.y, p.w, p.h, FB_PARTIAL);
}

// The screen rests. On battery the whole Kindle does, until the power switch or a reminder wakes it.
static void sleep_now(void)
{
    if (s_reading) {
        sleep_on_book();
    } else {
        games_reset();
        go(ASLEEP);
    }
    if (!power_charging() && s_config.suspend) {
        s_config.suspend(remind_next(s_wall));
        s_woke = true;
    }
}

static void settings_did(set_did_t did)
{
    if (did == SET_LEAVE) {
        go(HOME);
    } else if (did == SET_TURN) {
        turn_on();
    } else if (did == SET_SLEEP) {
        sleep_now();
    } else if (did == SET_QUIT) {
        show(false);
        if (s_config.quit) {
            s_config.quit();
        }
    } else if (did != SET_STAY) {
        show(did == SET_CLEAN);
    }
}

// To the Mac, when they are not what it heard last.
static void tell_reminders(void)
{
    if (reminders_now() != s_told) {
        s_told = reminders_now();
        s_config.ask("reminders");
    }
}

// A line that was typed: a reminder when it ends in a time, otherwise a task. Says why when there is no room.
static const char *take_line(const char *text)
{
    remind_t r;
    text += strspn(text, " ");
    if (!*text) {
        return NULL;
    }
    if (remind_read(text, s_wall, &r)) {
        if (!remind_add(text, s_wall)) {
            return "Too many reminders: delete one first";
        }
        tell_reminders();
    } else if (todo_add(text)) {
        todo_tell(s_config.ask);
    } else {
        return "No room for more until the Mac is back";
    }
    dash_todo_changed();
    return NULL;
}

// What was chosen on the page that Menu opens.
static void chosen(task_did_t did)
{
    dash_item_t it = dash_item();
    if (it.task < 0 && it.reminder < 0) {
        did = TASK_LEAVE; // the Mac took it away
    }
    if (did == TASK_TIME && it.task >= 0) {
        remind_task(todo_at(it.task)->id, todo_at(it.task)->title, task_minutes(), s_wall);
    } else if (did == TASK_TIME) {
        remind_move(it.reminder, s_wall + task_minutes() * 60);
    } else if (did == TASK_PROGRESS) {
        todo_set(it.task, todo_at(it.task)->state == 'p' ? 'o' : 'p');
        todo_tell(s_config.ask);
    } else if (did == TASK_MOVE) {
        dash_move();
    } else if (did == TASK_STAY || did == TASK_CHANGED) {
        if (did == TASK_CHANGED) {
            show(false);
        }
        return;
    }
    s_choosing = false;
    dash_todo_changed();
    tell_reminders();
    show(true);
}

static void boarded(board_did_t did)
{
    const char *full = did == BOARD_DONE ? take_line(board_text()) : NULL;
    if (full) {
        board_title(full); // what was typed stays
        did = BOARD_CHANGED;
    }
    s_boarding = did == BOARD_STAY || did == BOARD_CHANGED;
    if (did != BOARD_STAY) {
        show(!s_boarding);
    }
}

static void list_button(int code)
{
    char ask[40];
    dash_did_t did = dash_key(code);
    if (did == DASH_START) {
        snprintf(ask, sizeof(ask), "start %d", dash_folder());
        printf("%s\n", ask);
        s_config.ask(ask);
    } else if (did == DASH_VIEW) {
        const char *name, *id = dash_session(&name);
        view_open(id, name);
        s_viewing = true;
        s_news = 0;
        show(true);
        snprintf(ask, sizeof(ask), "view %s", id);
        s_config.ask(ask);
    } else if (did == DASH_OPEN) {
        open_book(dash_book());
    } else if (did == DASH_FILES) {
        show(false);
        files_list(s_config.ask);
    } else if (did == DASH_TODO) {
        show(false);
        todo_tell(s_config.ask);
        tell_reminders();
    } else if (did == DASH_MORE) {
        dash_item_t it = dash_item();
        time_t at = it.reminder >= 0 ? remind_at(it.reminder)->at : 0;
        if (it.task < 0) {
            task_open(remind_at(it.reminder)->title, at, false, false);
        } else {
            task_open(todo_at(it.task)->title, at, true, todo_at(it.task)->state == 'p');
        }
        s_choosing = true;
        show(true);
    } else if (did == DASH_NEW) {
        s_boarding = true;
        board_open("New task, or Tea in 10m, or Bank at 18:30", "add");
        show(true);
    } else if (did != DASH_STAY) {
        show(did == DASH_TURNED);
    }
}

static void games_show(games_did_t did)
{
    if (did == GAMES_LEAVE) {
        go(HOME);
    } else if (did != GAMES_STAY) {
        bool playing = games_wait(s_now) >= 0;
        show_how(did == GAMES_CLEAN ? FB_FULL : playing ? FB_FAST : FB_PARTIAL);
    }
}

// The pad as it lies in the hand: a quarter to the left, the Kindle's right is up. `quarters` back
// gives the button again. The page buttons change places when back would be below forward, as in KOReader.
static int as_it_lies(int code, int quarters)
{
    static const int RING[] = { KEY_UP_ARROW, KEY_RIGHT_ARROW, KEY_DOWN_ARROW, KEY_LEFT_ARROW };
    static const int PAGES[][2] = { { KEY_LEFT_BACK, KEY_LEFT_FORWARD }, { KEY_RIGHT_BACK, KEY_RIGHT_FORWARD } };
    for (int i = 0; i < 4; i++) {
        if (RING[i] == code) {
            return RING[(i - quarters + 8) % 4];
        }
    }
    for (int i = 0; i < 2 && s_turn >= 2; i++) {
        if (code == PAGES[i][0] || code == PAGES[i][1]) {
            return PAGES[i][code == PAGES[i][0]];
        }
    }
    return code;
}

static bool held(int code)
{
    return keys_held(as_it_lies(code, -s_turn));
}

void ui_switch(void)
{
    printf("the power switch\n");
    bool again = s_now - s_slid_at < SWITCH_AGAIN_MS;
    s_slid_at = s_now;
    if (again || s_woke || s_now - s_woken_at < SWITCH_WAKES_MS) {
        s_unasked = false; // this slide woke it
        return;
    }
    s_touched = s_now;
    if (s_page == ASLEEP) { // on the charger, where only the screen rests
        go(HOME);
    } else if (!s_reading || !power_charging()) {
        sleep_now();
    }
}

static void button(int code)
{
    s_touched = s_now;
    s_unasked = false;
    int due = !s_reading && !s_writing && !s_boarding && s_page != ASLEEP && !password() && remind_due(s_wall) ? 0 : -1;
    int task = due == 0 ? todo_find(remind_at(0)->task) : -1;
    if (due == 0 && (code == KEY_PRESS || code == KEY_BACK_BUTTON || (code == KEY_MENU_BUTTON && task >= 0))) {
        if (code == KEY_BACK_BUTTON) {
            remind_put_off(0, s_wall);
        } else if (task >= 0 && code == KEY_PRESS && *todo_at(task)->id != 'n') {
            todo_set(task, 'd'); // done means the task, too
            todo_tell(s_config.ask);
        } else {
            remind_remove(0);
        }
        s_rings = 0;
        dash_todo_changed();
        tell_reminders();
        show(true);
        return;
    }
    bool answers = focus_waits() && !s_reading && s_page != FOCUS && !s_writing && !password();
    if (answers && (code == KEY_PRESS || code == KEY_BACK_BUTTON)) { // it asks, so these are for it
        code == KEY_PRESS ? focus_toggle() : focus_stop();
        focus_tick(s_now, s_wall);
        show(true);
    } else if (s_reading) {
        s_pill_at = pill_wanted() ? s_now + BOOK_SETTLES_MS : 0;
        s_last_key = code; // KOReader acts on it
    } else if (code == KEY_HOME_BUTTON) {
        if (s_page != HOME || s_on_clock) {
            s_on_clock = false;
            go(HOME);
        }
    } else if (code == KEY_KEYBOARD) {
        dash_books();
        open_book(dash_last_book());
    } else if (s_page == READ && *s_title) { // it did not open
        open_book(NULL);
    } else if (s_page == ASLEEP) {
        go(HOME);
    } else if (s_page == SETTINGS) {
        settings_did(settings_key(code));
    } else if (s_page == HOME) {
        home_button(code);
    } else if (s_page == DOCK) {
        dock_button(code);
    } else if (s_page == GAMES) {
        games_show(games_key(code));
    } else if (s_page == FOCUS && code != KEY_BACK_BUTTON) {
        if (focus_key(code)) {
            focus_tick(s_now, s_wall);
            show(false);
        }
    } else if (s_boarding) {
        boarded(board_key(code));
    } else if (s_choosing && s_page == TODO) {
        chosen(task_key(code));
    } else if (s_page == TODO && dash_moving()) {
        list_button(code == KEY_BACK_BUTTON ? KEY_PRESS : code);
    } else if (code == KEY_BACK_BUTTON) {
        if (s_viewing) {
            leave_view();
            go(CLAUDE);
        } else if (s_writing) {
            s_writing = false;
            show(false);
        } else {
            go(HOME);
        }
    } else if (s_viewing) {
        if (view_key(code)) {
            show(true);
        }
    } else if (!s_writing) {
        list_button(code);
    }
}

void ui_key(int code)
{
    button(as_it_lies(code, side()));
}

// --- A keyboard -----------------------------------------------------------------------------------

static void write_key(const char *key)
{
    size_t len = strlen(s_line);
    if (!strcmp(key, "enter")) {
        while (len && s_line[len - 1] == ' ') {
            s_line[--len] = 0;
        }
        if (take_line(s_line)) {
            return; // it stays, too
        }
        *s_line = 0;
        s_writing = len > 0; // another one may follow; an empty line ends it
    } else if (!strcmp(key, "esc")) {
        s_writing = false;
    } else if (!strcmp(key, "home")) {
        go(HOME);
        return;
    } else if (!strcmp(key, "back")) {
        s_line[len ? len - 1 : 0] = 0;
    } else if (key[0] >= ' ' && !key[1] && len < LINE_MAX && (len || *key != ' ')) {
        s_line[len] = *key;
        s_line[len + 1] = 0;
    } else {
        return;
    }
    show(false);
}

void ui_type(const char *key)
{
    static const struct {
        const char *name;
        int code;
    } BUTTONS[] = {
        { "up", KEY_UP_ARROW }, { "down", KEY_DOWN_ARROW }, { "left", KEY_LEFT_ARROW }, { "right", KEY_RIGHT_ARROW },
        { "enter", KEY_PRESS }, { "esc", KEY_BACK_BUTTON }, { "back", KEY_BACK_BUTTON }, { "home", KEY_HOME_BUTTON },
        { "pgup", KEY_LEFT_BACK }, { "pgdn", KEY_LEFT_FORWARD }, { " ", KEY_LEFT_FORWARD }, { "h", KEY_HOME_BUTTON },
        { "m", KEY_MENU_BUTTON }, { "b", KEY_KEYBOARD },
    };
    dash_keyboard();
    s_touched = s_now;
    if (s_writing) {
        write_key(key);
        return;
    }
    if (s_boarding && (!key[1] || !strcmp(key, "enter") || !strcmp(key, "esc") || !strcmp(key, "back"))) {
        boarded(board_type(key));
        return;
    }
    if (s_page == SETTINGS && settings_writes() && (!key[1] || !strcmp(key, "enter") || !strcmp(key, "esc") || !strcmp(key, "back"))) {
        settings_did(settings_type(key));
        return;
    }
    if (!strcmp(key, "turn")) { // the Mac's menu
        if (!s_reading) {
            turn_on();
        }
        return;
    }
    int code = 0;
    for (size_t i = 0; i < sizeof(BUTTONS) / sizeof(BUTTONS[0]); i++) {
        code = !strcmp(key, BUTTONS[i].name) ? BUTTONS[i].code : code;
    }
    if (s_page == GAMES && !s_reading && *key == ' ') {
        code = KEY_PRESS;
    }
    if (s_reading) {
        if (code) {
            book_turned();
            s_config.press(as_it_lies(code, -s_turn)); // KOReader only knows the Kindle's own buttons
        }
    } else if (code) {
        button(code);
    } else if (*key == 'n') {
        if (s_page != TODO) {
            open_app(TODO);
        }
        *s_line = 0;
        s_writing = true;
        show(false);
    } else {
        page_t app = *key == 'r' ? READ : *key == 't' ? TODO : *key == 'f' ? FOCUS : *key == 'c' ? CLAUDE : *key == 'g' ? GAMES : *key == 'd' ? DOCK : *key == 's' ? SETTINGS : HOME;
        if (app != HOME && !key[1]) {
            open_app(app);
        }
    }
}

// --- News and time --------------------------------------------------------------------------------

const char *ui_where(void)
{
    return s_reading ? "A book" : s_page == GAMES ? games_name() : s_viewing ? "Session" : NAMES[s_page];
}

int ui_turn(void)
{
    return s_reading ? s_turn : side();
}

bool ui_remind(const char *text)
{
    bool ok = remind_add(text, s_wall);
    if (ok) {
        dash_todo_changed();
        if (s_page == TODO && !s_boarding) {
            show(false);
        }
    }
    return ok;
}

void ui_unremind(int number)
{
    int i = remind_numbered(number);
    if (i >= 0) {
        remind_remove(i);
        dash_todo_changed();
        if (!s_reading) {
            show(false);
        }
    }
}

void ui_remind_task(const char *id, int minutes)
{
    int task = todo_find(id);
    if (task >= 0) {
        remind_task(id, todo_at(task)->title, minutes, s_wall);
        dash_todo_changed();
        if (!s_reading) {
            show(false);
        }
    }
}

void ui_files(void)
{
    if (s_page == READ && !s_reading && !*s_title) {
        dash_books();
        show(false);
    }
}

void ui_address(const char *address)
{
    snprintf(s_address, sizeof(s_address), "%s", address);
}

void ui_focus(bool stop)
{
    stop ? focus_stop() : focus_toggle();
    focus_tick(s_now, s_wall);
    if (s_reading) {
        s_pill_at = focus_on() ? s_now : 0;
    } else {
        show(false);
    }
}

int ui_wait(int64_t now, int most)
{
    int wait = s_page == GAMES && !s_reading ? games_wait(now) : -1;
    most = focus_seconds() && most > 200 ? 200 : most; // so that no second is left out
    return wait >= 0 && wait < most ? wait : most;
}

void ui_mac(const char *text)
{
    if (text && !strncmp(text, "view\t", 5)) {
        if (s_viewing && view_set(text)) {
            show(s_news++ % CLEAN_EVERY_NEWS == 0);
        }
        return;
    }
    bool had = s_mac;
    s_viewing &= text != NULL;
    s_mac = text != NULL;
    dash_away(!s_mac);
    dash_change_t change = text ? dash_set(text) : DASH_NOTHING;
    if (text) {
        todo_tell(s_config.ask); // what was done while the Mac was away
        tell_reminders();
    }
    bool glance = s_page == HOME || s_page == DOCK, list = s_page == TODO || s_page == CLAUDE;
    if (!s_viewing && ((glance && (had != s_mac || change != DASH_NOTHING)) || (list && (had != s_mac || change == DASH_PAGE)))) {
        show(false);
    }
}

void ui_tick(int64_t now, time_t wall)
{
    bool minute = wall / 60 != s_wall / 60;
    s_now = now;
    s_wall = wall;
    dash_time(wall);
    bool woke = s_woke;
    if (woke) { // by the power switch or a reminder: it wants to be seen
        s_woke = false;
        s_touched = s_woken_at = now;
        s_unasked = true;
        if (!s_reading) {
            s_page = HOME;
        } else if (s_over.w) {
            fb_patch(s_under, s_over.x, s_over.y, s_over.w, s_over.h, FB_PARTIAL);
        }
    }
    // A reminder flashes when its time comes, and again each minute for a while: there is no sound.
    const remind_t *due = remind_newest(wall);
    bool ring = due && (due->at != s_rings || (s_rung < 4 && now - s_rang_at >= MINUTE_MS));
    if (ring) {
        s_rung = due->at == s_rings ? s_rung + 1 : 0;
        s_rings = due->at;
        s_rang_at = now;
        s_touched = s_rung ? s_touched : now; // time to see it, before the Kindle rests again
        if (!s_rung) {
            char what[100];
            snprintf(what, sizeof(what), "due\t%s", due->title);
            s_config.ask(what);
        }
    }
    bool was_grown = focus_grown(), news = focus_tick(now, wall), grew = news && focus_grown() && !was_grown;
    const remind_t *near = remind_soon(wall);
    int soon = near ? minutes_to(near) : 0;
    news |= soon != s_soon;
    s_soon = soon;
    if (s_reading) {
        book_turned();
        if (ring || (pill_wanted() && (news || (s_pill_at && now >= s_pill_at)))) {
            s_pill_at = 0;
            pill_on_book();
        }
        if (s_leave_by && now >= s_leave_by) {
            s_leave_by = 0;
            reader_stop();
        }
        int code = reader_poll();
        if (code >= 0) {
            reader_ended(code);
        }
    } else if (ring || grew || woke) {
        games_pause();
        if (s_page == ASLEEP) {
            s_page = HOME;
        }
        show(true); // a flash, because there is no sound
    } else if (news && s_page != GAMES && s_page != ASLEEP && !minute) {
        show_how(focus_seconds() ? FB_FAST : FB_PARTIAL); // a second must not flicker
    } else if (s_page == GAMES) {
        bool still = games_wait(now) < 0;
        games_show(games_tick(now, held));
        s_touched = still ? s_touched : now; // a game that runs is not idle
    } else if ((minute && (s_page == HOME || s_page == DOCK)) || (news && s_page != ASLEEP)) {
        show(minute && wall / 60 % CLEAN_EVERY_MIN == 0);
    }
    if (wifi_tick() && s_page == SETTINGS && !s_reading) {
        show(false);
    }
    // Left alone, it becomes a clock, which never covers a book or a session, and after a long while it sleeps, over
    // those too. Neither happens over a half typed text, and it does not sleep while the timer runs.
    int64_t alone = (now - s_touched) / MINUTE_MS;
    int dock = config_get("dock", DOCK_AFTER), off = s_unasked ? UNASKED_MIN : config_get("off", OFF_AFTER);
    if (s_page == ASLEEP) {
        if (!power_charging() && s_config.suspend) { // the cable was pulled out
            sleep_now();
        }
    } else if (s_writing || s_boarding || password()) {
        return;
    } else if (due && !power_charging() && s_config.suspend && !focus_on() && alone >= SNOOZE_MIN) { // nobody is there
        remind_unheard(wall);
        sleep_now();
    } else if (off && alone >= off && !due && !focus_on() && !power_charging()) {
        sleep_now();
    } else if (s_reading || s_viewing) {
        return;
    } else if (dock && alone >= dock && s_page != DOCK && !(s_page == FOCUS && focus_on())) {
        games_reset();
        open_app(DOCK);
    }
}
