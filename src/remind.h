#pragma once

#include <stdbool.h>
#include <time.h>

// Reminders: a title and a time, like an alarm. One that is done is gone, without a trace; one that is
// put off comes back. They live on the Kindle, so they work while the Mac is away.

#define REMIND_MAX 40
#define SNOOZE_MIN 10
#define SOON_MIN 30 // so long before its time it shows at the edge of the screen

typedef struct {
    time_t at;
    char title[80];
    char task[12]; // the task's id when it belongs to one, otherwise empty
    int number;    // stays the same until the program ends
} remind_t;

void remind_open(const char *path);

// Reads a time at the end of a line: "Tea in 10m", "Rice in 1h30", "Call Ma at 18:30", "Bank at 6pm",
// "Dentist tomorrow at 9". False when there is none, so it is no reminder.
bool remind_read(const char *text, time_t now, remind_t *out);

// Takes such a line. False when it is none, or there are too many.
bool remind_add(const char *text, time_t now);

// For a task, in so many minutes, in place of the one it had. 0 takes it away.
void remind_task(const char *task, const char *title, int minutes, time_t now);
int remind_find(const char *task); // its place, or -1
int remind_numbered(int number);   // the same

// A task that was typed here got its number on the Mac.
void remind_renamed(const char *key, const char *task);

// The next ones first.
int remind_count(void);
const remind_t *remind_at(int i);
void remind_remove(int i);
void remind_put_off(int i, time_t now);
void remind_move(int i, time_t at);

// The one whose time has come, or NULL.
const remind_t *remind_due(time_t now);

// The one that comes within half an hour, or NULL.
const remind_t *remind_soon(time_t now);
