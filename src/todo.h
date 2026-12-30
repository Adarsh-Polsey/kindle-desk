#pragma once

#include <stdbool.h>

// The todo, whose real list is on the Mac (mac/todo.mjs). A copy is kept in a file, so it
// also shows while the Mac is away, and what is ticked then is sent when the Mac is back.
//
// The Mac sends a line "todos", then for each task, in order:
//   todo <tab> state and priority <tab> title <tab> list <tab> id
// and, for a task that was typed here and has its place now, "has <tab> key <tab> id" (0 when the Mac did not
// take it). Open tasks beyond the first 60 come only as "also <tab> id", so their reminders stay. The state is
// o (open), p (in progress) or d (done); the priority 1 (urgent) to 4 (low), or 0.

#define TODO_MAX 60

typedef struct {
    char title[80], list[48], id[12];
    char state, priority;
} todo_t;

// Reads the copy. An empty path keeps none.
void todo_open(const char *path);

// Takes the Mac's whole message. True when the list changed.
bool todo_take(const char *text);

int todo_count(void);
int todo_open_count(void);
const todo_t *todo_at(int i);

// The task for Home: the one in progress, or else the first open one. NULL when all is done.
const todo_t *todo_next(void);

void todo_set(int i, char state);
void todo_delete(int i);

// Changes places with the open task before (-1) or after it (1). Its new place, or the same.
int todo_move(int i, int by);
int todo_find(const char *id); // its place, or -1

// A task that was typed here. It is on top of the list until the Mac has put it in its place. False when
// too many wait for the Mac already.
bool todo_add(const char *title);

// Calls ask with "todo ID STATE" (x to delete it) or "todonew KEY TITLE" or "todomove ID AFTER" (0 for the top) for all that the Mac does not know of yet.
void todo_tell(void (*ask)(const char *what));
