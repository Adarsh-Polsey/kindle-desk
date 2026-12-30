#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <time.h>

// The lists: Claude's sessions, folders to start Claude in, and the todo (todo.h). The Mac
// helper sends what to show as lines of tab-separated words:
//
//   home <tab> 2 working, 1 your turn           the Claude line on Home; "!" in front makes it bold
//   claude <tab> working <tab> name <tab> folder <tab> id   one per session; "!" also marks a status
//   start <tab> label <tab> note                   one per folder, in order

typedef enum { DASH_NOTHING, DASH_HOME, DASH_PAGE } dash_change_t;

// Before anything else: `todo_file` keeps the todo's copy.
void dash_init(const char *todo_file);

// Whether the Mac is away, and its pages are empty for that reason.
void dash_away(bool away);

// Takes a whole message. Says what has to be drawn again: nothing, Home's line, or (also) a page.
dash_change_t dash_set(const char *text);

// Home's line, and whether it is urgent.
const char *dash_home_line(bool *urgent);

void dash_draw(void);

// What a button did: nothing, moved the choice, or turned the page.
typedef enum { DASH_STAY, DASH_MOVED, DASH_TURNED, DASH_START, DASH_VIEW, DASH_TODO, DASH_NEW, DASH_MORE, DASH_OPEN, DASH_FILES } dash_did_t;
dash_did_t dash_key(int code);

// After DASH_TODO a task or a reminder has changed, and the Mac should hear of it (todo_tell). After DASH_START,
// the number of the folder, from 1. After DASH_VIEW, the session.
int dash_folder(void);

// The books, as they are in their folder now. After DASH_OPEN the chosen one, after DASH_FILES one is gone.
void dash_books(void);
const char *dash_book(void);
const char *dash_last_book(void); // NULL when none was ever opened

// After DASH_MORE: what Menu was pressed on. A task and its reminder, or a reminder that stands alone;
// -1 for what it does not have. Both are -1 once it is gone.
typedef struct {
    int task, reminder; // as in todo_at and remind_at
} dash_item_t;
dash_item_t dash_item(void);

// From now on Up and Down carry that task, until the centre button leaves it there.
void dash_move(void);
bool dash_moving(void);
bool dash_stop_moving(void); // whether it was moving
const char *dash_session(const char **name);

// Claude has two pages, its sessions and the folders; the todo has one. Opens at the first row.
typedef enum { DASH_CLAUDE, DASH_TASKS, DASH_READ } dash_app_t;
void dash_open(dash_app_t app);

// How many sessions need you that you have not seen on the Claude page yet.
int dash_needs(void);

// They are on the screen now.
void dash_seen(void);

// Somebody types: say what the keys do.
void dash_keyboard(void);

// The time of day, for the reminders.
void dash_time(time_t wall);

// The todo or a reminder changed by other means than dash_key.
void dash_todo_changed(void);
