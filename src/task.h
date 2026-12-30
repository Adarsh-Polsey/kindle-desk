#pragma once

#include <stdbool.h>
#include <time.h>

// What Menu opens on a task or a reminder: when to be reminded, in minutes, hours and days from now, and
// for a task whether it is in progress, and moving it up or down the list. A reminder is a choice: without one nothing rings.

typedef enum { TASK_STAY, TASK_CHANGED, TASK_LEAVE, TASK_TIME, TASK_PROGRESS, TASK_MOVE } task_did_t;

// `at` is the time it rings now, 0 for none. `task` when it is a task and not only a reminder.
void task_open(const char *title, time_t at, bool task, bool in_progress);
task_did_t task_key(int code);

// After TASK_TIME: the minutes from now, 0 for no reminder.
int task_minutes(void);

void task_draw(time_t wall);
