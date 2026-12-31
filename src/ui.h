#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

// The screens and what the buttons do on them. `now` is a steady clock in ms; `wall` is the
// time of day. Both come from the caller, so the tests can choose them.

typedef struct {
    const char *name;   // greeted on Home
    const char *reader; // KOReader's start script
    const char *todo;   // where the todo's copy is kept
    const char *scores; // and the games' best scores
    const char *look;   // and what was chosen in Settings (config.h)
    const char *focus;  // and the timer's length and today's rounds
    const char *wifi;   // the script for the Wi-Fi page
    const char *remind; // where the reminders are kept
    void (*quit)(void);            // to the Kindle's own reader; this program ends
    void (*suspend)(time_t until); // puts the Kindle to sleep, at most until then (0 for no end), and returns
                                   // when it is awake again
    void (*ask)(const char *what); // tells the Mac: "start N", "view ID", "view" for no longer, the todo's news, "due TITLE", "reminders" when they changed
    void (*press)(int code); // presses a real button, for a keyboard while a book is open
} ui_config_t;

void ui_init(const ui_config_t *config, int64_t now, time_t wall);

void ui_key(int code);

// The power switch was slid: the Kindle sleeps, or is woken.
void ui_switch(void);

// A key of a keyboard: "up", "down", "left", "right", "enter", "esc", "back", "pgup", "pgdn", "home",
// "turn" for a quarter turn, or the character it types.
void ui_type(const char *key);

// Opens a file in KOReader, over whatever is there, a book included.
void ui_open(const char *path);

// A reminder from the Mac, as a line (remind.h). False when it has no time in it. And taken away again.
bool ui_remind(const char *text);
void ui_unremind(int number);
void ui_remind_task(const char *id, int minutes);

// Books came or went.
void ui_files(void);

// Shown in Settings.
void ui_address(const char *address);

// Starts, pauses or goes on with the focus timer, or stops it, from anywhere.
void ui_focus(bool stop);

// The screen's name, for the Mac, and how many quarters to the left it is drawn for.
const char *ui_where(void);
int ui_turn(void);

// How long the caller may sleep before the next ui_tick, at most `most` ms.
int ui_wait(int64_t now, int most);

// What the Mac helper sent (dash.h has its form), or NULL when the Mac went away.
void ui_mac(const char *text);

// Call often: moves the clock and the games, and notices that the reader has ended.
void ui_tick(int64_t now, time_t wall);

const char *ui_greeting(int hour);
