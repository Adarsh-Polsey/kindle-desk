#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "dash.h"
#include "draw.h"
#include "files.h"
#include "icons.h"
#include "keys.h"
#include "remind.h"
#include "todo.h"

#define LEFT_X 40
#define RIGHT_X (draw_w() - 40)
#define ROW_Y 124
#define ROW_H 100
#define ROWS ((draw_h() - 194) / ROW_H) // 6 upright, 4 on its side
#define MAX_ROWS (TODO_MAX + REMIND_MAX)
#define TODO_X 126
#define FAINT 0xC0

typedef struct {
    char name[80], under[48], note[32], id[24];
    bool bell; // the note is when it reminds
    char state, priority; // of a task; NEEDS or SEEN for a session that needs you
} row_t;

typedef struct {
    const char *title, *empty, *hint;
    row_t rows[MAX_ROWS];
    int count, chosen, first;
} list_t;

static list_t s_pages[] = {
    { .title = "Claude", .empty = "No Claude sessions", .hint = "Press to look inside" },
    { .title = "Start", .empty = "No folders set", .hint = "Press to start Claude here" },
    { .title = "Todo", .empty = "Nothing to do", .hint = "Press: done    Menu: remind    Left: delete    Right: new" },
    { .title = "Read", .empty = "No books yet", .hint = "Press: open    Left: delete" },
};
enum { CLAUDE, START, TODO, BOOKS };
enum { NEEDS = 1, SEEN = 2 };
#define PAGES (int)(sizeof(s_pages) / sizeof(s_pages[0]))
static int s_page, s_from, s_to = 1; // the page, and the first and last of the app it is in
static char s_home[64];
static bool s_away;
static time_t s_wall;
static bool s_keyboard; // keys come from the Mac, so the hints name those
static book_t s_books[MAX_ROWS];
static bool s_sure; // Left was pressed once on the chosen book
static bool s_moving; // Up and Down carry the task
static char s_target[24]; // the one that Menu was pressed on
static char s_deleting[24]; // Left was pressed once on this one

// Copies the next tab-separated word of a line and moves past it.
static void word(const char **at, char *out, size_t size)
{
    size_t len = strcspn(*at, "\t\n");
    snprintf(out, size, "%.*s", (int)len, *at);
    *at += len + ((*at)[len] == '\t');
}

static bool same_rows(const list_t *a, const row_t *rows, int count)
{
    return a->count == count && !memcmp(a->rows, rows, sizeof(row_t) * (size_t)count);
}

// The sessions change places as they work, so the choice follows its session. A task that is done
// goes to the end of the list; the choice does not follow it there, but moves on to the next one.
static int same_choice(const list_t *l, row_t was)
{
    for (int i = 0; *was.id && was.state != 'd' && i < l->count; i++) {
        if (!strcmp(l->rows[i].id, was.id)) {
            return i;
        }
    }
    return l->chosen < l->count ? l->chosen : l->count ? l->count - 1 : 0;
}

// Whether this session already needed you when you last looked. Once it goes on, it can call again.
static bool was_seen(const char *id)
{
    for (int i = 0; i < s_pages[CLAUDE].count; i++) {
        if (s_pages[CLAUDE].rows[i].state == SEEN && !strcmp(s_pages[CLAUDE].rows[i].id, id)) {
            return true;
        }
    }
    return false;
}

// "18:30", with the day when it is not today.
static void clock_words(time_t at, char *out, size_t size)
{
    struct tm t, today;
    time_t now = s_wall;
    localtime_r(&at, &t);
    localtime_r(&now, &today);
    strftime(out, size, t.tm_yday == today.tm_yday ? "%H:%M" : "%a %H:%M", &t);
}

// The reminders that stand alone first, then the tasks, with the time of theirs.
static int todo_rows(row_t *rows)
{
    int n = 0;
    for (int i = 0; i < remind_count(); i++) {
        if (*remind_at(i)->task) {
            continue;
        }
        row_t *r = &rows[n++];
        snprintf(r->name, sizeof(r->name), "%s", remind_at(i)->title);
        clock_words(remind_at(i)->at, r->under, sizeof(r->under));
        snprintf(r->id, sizeof(r->id), "r%d", remind_at(i)->number);
        r->state = 'r';
    }
    for (int i = 0; i < todo_count(); i++) {
        const todo_t *t = todo_at(i);
        row_t *r = &rows[n++];
        snprintf(r->name, sizeof(r->name), "%s", t->title);
        snprintf(r->under, sizeof(r->under), "%s", t->list);
        snprintf(r->id, sizeof(r->id), "%s", t->id);
        snprintf(r->note, sizeof(r->note), "%s", t->state == 'p' ? "in progress" : t->state == 'd' ? "done" : "");
        int bell = remind_find(t->id);
        if (bell >= 0) {
            clock_words(remind_at(bell)->at, r->note, sizeof(r->note));
            r->bell = true;
        }
        r->state = t->state;
        r->priority = t->priority;
    }
    return n;
}

static void fill_todo(void)
{
    list_t *l = &s_pages[TODO];
    memset(l->rows, 0, sizeof(l->rows));
    l->count = todo_rows(l->rows);
}

// "Folder/Title - Author.epub"
static void book_row(const book_t *b, row_t *r)
{
    const char *slash = strchr(b->name, '/'), *title = slash ? slash + 1 : b->name;
    snprintf(r->id, sizeof(r->id), "%s", b->read ? "opened" : "new");
    snprintf(r->name, sizeof(r->name), "%.*s", (int)(strrchr(title, '.') - title), title);
    char *by = strstr(r->name, " - ");
    if (slash) {
        snprintf(r->under, sizeof(r->under), "%.*s", (int)(slash - b->name), b->name);
    } else if (by) {
        snprintf(r->under, sizeof(r->under), "%s", by + 3);
        *by = 0;
    } else {
        snprintf(r->under, sizeof(r->under), "%s", *b->author ? b->author : strcasecmp(strrchr(title, '.'), ".pdf") ? "Book" : "PDF");
    }
    if (!b->read) {
        snprintf(r->note, sizeof(r->note), "new");
    } else if (b->percent >= BOOK_READ) {
        snprintf(r->note, sizeof(r->note), "read");
    } else {
        snprintf(r->note, sizeof(r->note), "%d%%", b->percent);
    }
}

void dash_books(void)
{
    list_t *l = &s_pages[BOOKS];
    char was[sizeof(s_books[0].name)];
    snprintf(was, sizeof(was), "%s", l->count ? s_books[l->chosen].name : "");
    memset(l->rows, 0, sizeof(l->rows));
    l->count = files_books(s_books, MAX_ROWS);
    for (int i = 0; i < l->count; i++) {
        book_row(&s_books[i], &l->rows[i]);
    }
    l->chosen = l->chosen < l->count ? l->chosen : l->count ? l->count - 1 : 0;
    for (int i = 0; i < l->count; i++) {
        l->chosen = !strcmp(s_books[i].name, was) ? i : l->chosen; // a book that was opened is on top now
    }
    s_sure = false;
}

const char *dash_book(void)
{
    return s_pages[BOOKS].count ? s_books[s_pages[BOOKS].chosen].name : NULL;
}

const char *dash_last_book(void)
{
    const book_t *last = NULL;
    for (int i = 0; i < s_pages[BOOKS].count; i++) {
        last = s_books[i].read && (!last || s_books[i].read > last->read) ? &s_books[i] : last;
    }
    return last ? last->name : NULL;
}

void dash_init(const char *todo_file)
{
    todo_open(todo_file);
    fill_todo();
}

void dash_away(bool away)
{
    s_away = away;
}

dash_change_t dash_set(const char *text)
{
    static row_t rows[PAGES][MAX_ROWS];
    char home[sizeof(s_home)] = "", kind[16];
    int count[PAGES] = { 0 };
    memset(rows, 0, sizeof(rows));
    for (const char *at = text; *at; at += strcspn(at, "\n"), at += *at == '\n') {
        word(&at, kind, sizeof(kind));
        int page = !strcmp(kind, "claude") ? 0 : !strcmp(kind, "start") ? 1 : -1;
        if (!strcmp(kind, "home")) {
            word(&at, home, sizeof(home));
        } else if (page >= 0 && count[page] < MAX_ROWS) {
            row_t *r = &rows[page][count[page]++];
            if (page == 0) {
                word(&at, r->note, sizeof(r->note));
            }
            word(&at, r->name, sizeof(r->name));
            word(&at, page == 0 ? r->under : r->note, page == 0 ? sizeof(r->under) : sizeof(r->note));
            if (page == 0) {
                word(&at, r->id, sizeof(r->id));
                r->state = *r->note == '!' ? was_seen(r->id) ? SEEN : NEEDS : 0;
            }
        }
    }
    dash_change_t change = todo_take(text) ? DASH_HOME : DASH_NOTHING;
    count[TODO] = todo_rows(rows[TODO]);
    if (strcmp(home, s_home) != 0) {
        memcpy(s_home, home, sizeof(home));
        change = DASH_HOME;
    }
    for (int i = 0; i < BOOKS; i++) {
        list_t *l = &s_pages[i];
        if (!same_rows(l, rows[i], count[i])) {
            row_t chosen = l->rows[l->chosen];
            memcpy(l->rows, rows[i], sizeof(rows[i]));
            l->count = count[i];
            l->chosen = same_choice(l, chosen);
            change = i == s_page ? DASH_PAGE : change == DASH_NOTHING ? DASH_HOME : change;
        }
    }
    return change;
}

const char *dash_home_line(bool *urgent)
{
    *urgent = *s_home == '!';
    return s_home + *urgent;
}

static void todo_row(const row_t *r, int y, bool chosen)
{
    char s[80];
    uint8_t ink = chosen ? PAPER : INK, paper = chosen ? INK : PAPER, soft = chosen ? PAPER : MUTED;
    if (chosen) {
        draw_round(20, y + 4, draw_w() - 40, ROW_H - 8, 18, 0, INK);
    }
    if (r->state == 'r') {
        icon_bell(LEFT_X + 38, y + 17, ink);
    } else {
        icon_priority(r->priority, LEFT_X, y + 23, ink, paper, chosen ? MUTED : FAINT);
        icon_tick(r->state, LEFT_X + 40, y + 20, ink, paper);
    }
    font_t font = chosen ? FONT_BOLD : FONT_TEXT;
    snprintf(s, sizeof(s), "%s", r->name);
    draw_cut(font, s, 36, RIGHT_X - TODO_X);
    draw_text(font, s, 36, 0, LEFT, TODO_X, y + 45, RIGHT_X - TODO_X, r->state == 'd' ? soft : ink);
    draw_text(FONT_TEXT, r->under, 28, 0, LEFT, TODO_X, y + 81, 240, soft);
    bool sure = *s_deleting && !strcmp(s_deleting, r->id);
    bool moving = chosen && s_moving;
    const char *note = sure ? "Left again: delete" : moving ? "moving" : r->note;
    draw_text(sure ? FONT_BOLD : FONT_TEXT, note, 28, 0, RIGHT, RIGHT_X, y + 81, 260, soft);
    if (r->bell && !sure && !moving) {
        icon_bell(RIGHT_X - draw_width(FONT_TEXT, note, 28) - 44, y + 54, soft);
    }
}

static void row(const row_t *r, int y, bool chosen)
{
    if (r->state > SEEN) {
        todo_row(r, y, chosen);
        return;
    }
    char s[80];
    if (chosen) {
        draw_round(20, y + 4, draw_w() - 40, ROW_H - 8, 18, 0, INK);
    }
    font_t name_font = chosen || !*r->under ? FONT_BOLD : FONT_TEXT;
    uint8_t ink = chosen ? PAPER : INK, soft = chosen ? PAPER : MUTED;
    bool urgent = *r->note == '!';
    const char *note = r->note + urgent;
    if (chosen && s_page == BOOKS && s_sure) {
        note = "Left again: delete";
        urgent = true;
    }
    font_t note_font = urgent ? FONT_BOLD : FONT_TEXT;
    int name_w = RIGHT_X - LEFT_X, line = y + 45;
    if (!*r->under) { // one line: the note stands beside the name
        line = y + 62;
        name_w -= *note ? 250 : 0;
    }
    snprintf(s, sizeof(s), "%s", r->name);
    draw_cut(name_font, s, 36, name_w);
    draw_text(name_font, s, 36, 0, LEFT, LEFT_X, line, name_w, ink);
    draw_text(FONT_TEXT, r->under, 28, 0, LEFT, LEFT_X, y + 81, 300, soft);
    draw_text(note_font, note, 30, 0, RIGHT, RIGHT_X, *r->under ? y + 81 : line, 240, urgent ? ink : soft);
}

void dash_draw(void)
{
    list_t *l = &s_pages[s_page];
    char s[16];
    draw_text(FONT_BOLD, l->title, 66, 0, LEFT, LEFT_X, 84, 400, INK);
    if (s_to > s_from) {
        snprintf(s, sizeof(s), "%d/%d", s_page - s_from + 1, s_to - s_from + 1);
        draw_text(FONT_MONO, s, 30, 0, RIGHT, RIGHT_X, 80, 100, MUTED);
    }
    draw_fill(LEFT_X, 108, RIGHT_X - LEFT_X, 2, INK);
    bool away = s_away && s_page < TODO;
    if (away) {
        icon_no_mac(draw_w() / 2 - 60, draw_h() / 2 - 40, 120, 0xA0, PAPER);
        return;
    }
    if (!l->count) {
        draw_text(FONT_TEXT, l->empty, 38, 0, CENTER, draw_w() / 2, draw_h() / 2, draw_w() - 80, MUTED);
        if (s_page == TODO) {
            draw_text(FONT_TEXT, s_keyboard ? "N: new task" : "Right: new task", 28, 0, CENTER, draw_w() / 2, draw_h() - 32, draw_w() - 80, MUTED);
        } else if (s_page == BOOKS) {
            draw_text(FONT_TEXT, "Send one from the Mac", 28, 0, CENTER, draw_w() / 2, draw_h() - 32, draw_w() - 80, MUTED);
        }
        return;
    }
    if (l->chosen < l->first) {
        l->first = l->chosen;
    } else if (l->chosen >= l->first + ROWS) {
        l->first = l->chosen - ROWS + 1;
    }
    if (l->first > 0 && l->first + ROWS > l->count) {
        l->first = l->count > ROWS ? l->count - ROWS : 0;
    }
    for (int i = l->first; i < l->count && i < l->first + ROWS; i++) {
        row(&l->rows[i], ROW_Y + (i - l->first) * ROW_H, i == l->chosen);
    }
    int below = l->count - l->first - ROWS;
    if (below > 0) {
        snprintf(s, sizeof(s), "%d more", below);
        draw_text(FONT_TEXT, s, 28, 0, CENTER, draw_w() / 2, draw_h() - 32, draw_w() - 80, MUTED);
    } else if (l->hint) {
        draw_text(FONT_TEXT, s_page == TODO && s_moving ? "Up, down: move    Press: leave it there" : l->hint, 28, 0, CENTER, draw_w() / 2, draw_h() - 32, draw_w() - 80, MUTED);
    }
}

// Which task or reminder an id stands for. The Mac may have taken it away in the meantime.
static dash_item_t item(const char *id)
{
    dash_item_t it = { .task = -1, .reminder = -1 };
    if (*id == 'r') {
        it.reminder = remind_numbered(atoi(id + 1));
    } else if (*id) {
        it.task = todo_find(id);
        it.reminder = remind_find(id);
    }
    return it;
}

// The row of the task that Menu was pressed on, or -1.
static int target_row(void)
{
    const list_t *l = &s_pages[TODO];
    for (int i = 0; *s_target && i < l->count; i++) {
        if (!strcmp(l->rows[i].id, s_target)) {
            return i;
        }
    }
    return -1;
}

dash_item_t dash_item(void)
{
    return item(s_target);
}

void dash_move(void)
{
    int at = target_row();
    s_moving = at >= 0;
    s_pages[TODO].chosen = at >= 0 ? at : s_pages[TODO].chosen;
}

bool dash_moving(void)
{
    return s_moving;
}

bool dash_stop_moving(void)
{
    bool was = s_moving;
    s_moving = false;
    return was;
}

static dash_did_t todo_key(list_t *l, int code)
{
    row_t *r = &l->rows[l->chosen];
    if (s_moving) {
        int at = target_row(), what = todo_find(s_target), by = code == KEY_DOWN_ARROW ? 1 : code == KEY_UP_ARROW ? -1 : 0;
        if (at < 0 || what < 0 || code == KEY_PRESS) {
            s_moving = false;
            return DASH_TODO;
        }
        int to = by ? todo_move(what, by) : what;
        fill_todo();
        l->chosen = at + to - what;
        return to != what ? DASH_MOVED : DASH_STAY;
    }
    bool sure = l->count && *s_deleting && !strcmp(s_deleting, r->id), asked = *s_deleting;
    *s_deleting = 0;
    int move = code == KEY_DOWN_ARROW ? 1 : code == KEY_UP_ARROW ? -1 : 0;
    if (move && l->chosen + move >= 0 && l->chosen + move < l->count) {
        l->chosen += move;
        return DASH_MOVED;
    }
    if (code == KEY_RIGHT_ARROW) {
        return DASH_NEW;
    }
    if (l->count && code == KEY_MENU_BUTTON && r->state != 'd') {
        snprintf(s_target, sizeof(s_target), "%s", r->id);
        return DASH_MORE;
    }
    if (l->count && code == KEY_LEFT_ARROW && !sure) {
        snprintf(s_deleting, sizeof(s_deleting), "%s", r->id);
        return DASH_MOVED;
    }
    if (l->count && (code == KEY_PRESS || code == KEY_LEFT_ARROW)) {
        dash_item_t it = item(r->id);
        if (it.task < 0) {
            remind_remove(it.reminder);
        } else if (code == KEY_LEFT_ARROW) {
            todo_delete(it.task);
        } else {
            todo_set(it.task, r->state == 'd' ? 'o' : 'd');
        }
        dash_todo_changed();
        return DASH_TODO;
    }
    return asked ? DASH_MOVED : DASH_STAY;
}

static dash_did_t book_key(list_t *l, int code, int turn)
{
    bool sure = s_sure;
    s_sure = false;
    int move = code == KEY_DOWN_ARROW ? 1 : code == KEY_UP_ARROW ? -1 : code == KEY_LEFT_ARROW || code == KEY_RIGHT_ARROW ? 0 : turn * ROWS;
    int to = l->chosen + move;
    to = to < 0 ? 0 : to >= l->count ? l->count - 1 : to;
    if (l->count && to != l->chosen) {
        l->chosen = to;
        return DASH_MOVED;
    }
    if (l->count && code == KEY_PRESS) {
        return DASH_OPEN;
    }
    if (l->count && code == KEY_LEFT_ARROW && !sure) {
        s_sure = true;
        return DASH_MOVED;
    }
    if (l->count && code == KEY_LEFT_ARROW) {
        files_remove(s_books[l->chosen].name);
        dash_books();
        return DASH_FILES;
    }
    return sure ? DASH_MOVED : DASH_STAY;
}

dash_did_t dash_key(int code)
{
    list_t *l = &s_pages[s_page];
    int turn = code == KEY_RIGHT_ARROW || code == KEY_LEFT_FORWARD || code == KEY_RIGHT_FORWARD ? 1
             : code == KEY_LEFT_ARROW || code == KEY_LEFT_BACK || code == KEY_RIGHT_BACK        ? -1
                                                                                                : 0;
    if (s_page == TODO) {
        return todo_key(l, code);
    }
    if (s_page == BOOKS) {
        return book_key(l, code, turn);
    }
    int move = code == KEY_DOWN_ARROW ? 1 : code == KEY_UP_ARROW ? -1 : 0;
    if (turn) {
        int count = s_to - s_from + 1;
        s_page = s_from + (s_page - s_from + turn + count) % count;
        return count > 1 ? DASH_TURNED : DASH_STAY;
    }
    if (s_away) {
        return DASH_STAY;
    }
    if (move && l->chosen + move >= 0 && l->chosen + move < l->count) {
        l->chosen += move;
        return DASH_MOVED;
    }
    if (code == KEY_PRESS && l->count) {
        return s_page == START ? DASH_START : DASH_VIEW;
    }
    return DASH_STAY;
}

int dash_folder(void)
{
    return s_pages[START].chosen + 1;
}

const char *dash_session(const char **name)
{
    const row_t *r = &s_pages[CLAUDE].rows[s_pages[CLAUDE].chosen];
    *name = r->name;
    return r->id;
}

void dash_open(dash_app_t app)
{
    s_from = s_page = app == DASH_CLAUDE ? CLAUDE : app == DASH_READ ? BOOKS : TODO;
    s_to = app == DASH_CLAUDE ? START : s_from;
    s_sure = false;
    *s_deleting = 0;
    if (app == DASH_READ) {
        dash_books();
    }
    for (int i = 0; i < PAGES; i++) {
        s_pages[i].chosen = s_pages[i].first = 0;
    }
}

int dash_needs(void)
{
    int n = 0;
    for (int i = 0; i < s_pages[CLAUDE].count; i++) {
        n += s_pages[CLAUDE].rows[i].state == NEEDS;
    }
    return n;
}

void dash_seen(void)
{
    for (int i = 0; i < s_pages[CLAUDE].count; i++) {
        row_t *r = &s_pages[CLAUDE].rows[i];
        r->state = r->state == NEEDS ? SEEN : r->state;
    }
}

void dash_keyboard(void)
{
    s_keyboard = true;
    s_pages[BOOKS].hint = "Enter: open    Left: delete";
    s_pages[TODO].hint = "Enter: done    M: remind    Left: delete    N: new";
}

void dash_time(time_t wall)
{
    s_wall = wall;
}

void dash_todo_changed(void)
{
    list_t *l = &s_pages[TODO];
    row_t was = l->rows[l->chosen];
    fill_todo();
    l->chosen = same_choice(l, was);
}
