#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

// A pomodoro timer: work, a short break that starts by itself, and a long one after four rounds. After
// a break it waits for a button. It counts in minutes, so the screen changes once a minute, and in
// seconds only in the last one.
//
// While it runs, a black pill stands at the edge of every screen, like the iPhone's Dynamic Island. It
// grows for a minute when a break starts, and while it waits for you.

// Keeps the length of the work, today's rounds and a timer that runs in this file, so a restart of the
// program loses none of them.
void focus_open(const char *path, int64_t now, time_t wall);

// Call often. True when the pill or the page changed.
bool focus_tick(int64_t now, time_t wall);

// Starts, pauses and goes on; the same as the centre button on its page.
void focus_toggle(void);
void focus_stop(void);

// A button on its page. True when something changed.
bool focus_key(int code);

bool focus_on(void);
bool focus_waits(void); // a break is over: a button starts the next round
bool focus_grown(void); // the pill is large now

// "off", "work", "break", "ready" (it waits) or "paused", and the minutes left.
const char *focus_state(void);
int focus_minutes(void);

// The seconds left in the last minute, otherwise 0.
int focus_seconds(void);

// Its page, on the whole page.
void focus_draw(void);

// The pill, `high` px tall, from x to the right. The large one is always in the middle. Returns its
// place on the page.
typedef struct {
    int x, y, w, h;
} pill_t;
pill_t focus_pill(int x, int y, int high);
int focus_pill_width(int high);
