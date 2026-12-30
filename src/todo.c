#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "keep.h"
#include "remind.h"
#include "todo.h"

#define TODO_NEW_MAX 40
#define FILE_MAX (24 * 1024) // more than all of it takes

typedef struct {
    char id[12];
    char state;
} change_t;

static todo_t s_todo[TODO_MAX];
static int s_count;
static change_t s_waiting[TODO_MAX]; // made here, not yet seen in the Mac's list
static int s_waiting_count;
static struct {
    char key[12], title[80];
} s_new[TODO_NEW_MAX]; // typed here, not yet on the Mac
static int s_new_count;
static struct {
    char id[12], after[12]; // "0" for the top
} s_moved[TODO_MAX]; // moved here, not yet so in the Mac's list; in the order of the list
static int s_moved_count;
static char s_path[128];

// Copies the next tab-separated word of a line and moves past it.
static void word(const char **at, char *out, size_t size)
{
    size_t len = strcspn(*at, "\t\n");
    snprintf(out, size, "%.*s", (int)len, *at);
    *at += len + ((*at)[len] == '\t');
}

static int find(const char *id)
{
    for (int i = 0; i < s_count; i++) {
        if (!strcmp(s_todo[i].id, id)) {
            return i;
        }
    }
    return -1;
}

// Reads the "todo" lines of a message, or of the file, which also has "waiting" lines.
static int parse(const char *text, todo_t *out, change_t *waiting, int *waiting_count)
{
    int count = 0;
    char kind[12], state[4];
    for (const char *at = text; *at; at += strcspn(at, "\n"), at += *at == '\n') {
        word(&at, kind, sizeof(kind));
        if (!strcmp(kind, "todo") && count < TODO_MAX) {
            todo_t *t = &out[count];
            word(&at, state, sizeof(state));
            word(&at, t->title, sizeof(t->title));
            word(&at, t->list, sizeof(t->list));
            word(&at, t->id, sizeof(t->id));
            t->state = state[0];
            t->priority = state[0] ? (char)(state[1] - '0') : 0;
            count += *t->id != 0;
        } else if (waiting && !strcmp(kind, "new") && s_new_count < TODO_NEW_MAX) {
            word(&at, s_new[s_new_count].key, sizeof(s_new[0].key));
            word(&at, s_new[s_new_count].title, sizeof(s_new[0].title));
            s_new_count += *s_new[s_new_count].title != 0;
        } else if (waiting && !strcmp(kind, "moved") && s_moved_count < TODO_MAX) {
            word(&at, s_moved[s_moved_count].id, sizeof(s_moved[0].id));
            word(&at, s_moved[s_moved_count].after, sizeof(s_moved[0].after));
            s_moved_count += *s_moved[s_moved_count].after != 0;
        } else if (waiting && !strcmp(kind, "waiting") && *waiting_count < TODO_MAX) {
            change_t *c = &waiting[*waiting_count];
            word(&at, state, sizeof(state));
            word(&at, c->id, sizeof(c->id));
            c->state = state[0];
            *waiting_count += *c->id != 0;
        }
    }
    return count;
}

static void save(void)
{
    FILE *f = keep_open(s_path);
    if (f) {
        for (int i = 0; i < s_count; i++) {
            const todo_t *t = &s_todo[i];
            if (*t->id == 'n') {
                continue; // it is among the new ones
            }
            fprintf(f, "todo\t%c%d\t%s\t%s\t%s\n", t->state, t->priority, t->title, t->list, t->id);
        }
        for (int i = 0; i < s_waiting_count; i++) {
            fprintf(f, "waiting\t%c\t%s\n", s_waiting[i].state, s_waiting[i].id);
        }
        for (int i = 0; i < s_moved_count; i++) {
            fprintf(f, "moved\t%s\t%s\n", s_moved[i].id, s_moved[i].after);
        }
        for (int i = 0; i < s_new_count; i++) {
            fprintf(f, "new\t%s\t%s\n", s_new[i].key, s_new[i].title);
        }
        keep_close(f, s_path);
    }
}

// Puts the new ones on top of the list.
static void place_new(void)
{
    int from = 0;
    while (from < s_count && *s_todo[from].id == 'n') {
        from++; // the ones from last time
    }
    int kept = s_count - from < TODO_MAX - s_new_count ? s_count - from : TODO_MAX - s_new_count;
    memmove(&s_todo[s_new_count], &s_todo[from], sizeof(s_todo[0]) * (size_t)kept);
    memset(s_todo, 0, sizeof(s_todo[0]) * (size_t)s_new_count);
    for (int i = 0; i < s_new_count; i++) {
        todo_t *t = &s_todo[i];
        snprintf(t->title, sizeof(t->title), "%s", s_new[i].title);
        snprintf(t->list, sizeof(t->list), "new");
        snprintf(t->id, sizeof(t->id), "%s", s_new[i].key);
        t->state = 'o';
    }
    s_count = s_new_count + kept;
    memset(&s_todo[s_count], 0, sizeof(s_todo[0]) * (size_t)(TODO_MAX - s_count));
}

void todo_open(const char *path)
{
    snprintf(s_path, sizeof(s_path), "%s", path ? path : "");
    s_count = s_waiting_count = s_new_count = s_moved_count = 0;
    memset(s_todo, 0, sizeof(s_todo));
    static char text[FILE_MAX];
    FILE *f = *s_path ? fopen(s_path, "r") : NULL;
    if (f) {
        text[fread(text, 1, sizeof(text) - 1, f)] = 0;
        fclose(f);
        s_count = parse(text, s_todo, s_waiting, &s_waiting_count);
        place_new();
    }
}

static void take_out(int i)
{
    memmove(&s_todo[i], &s_todo[i + 1], sizeof(s_todo[0]) * (size_t)(s_count - i - 1));
    s_count--;
    memset(&s_todo[s_count], 0, sizeof(s_todo[0]));
}

// Whether the todo part of a message has a line about this task. Its id stands last on each.
static bool mentions(const char *todos, const char *id)
{
    char last[16];
    int len = snprintf(last, sizeof(last), "\t%s", id);
    for (const char *at = todos; (at = strstr(at, last)) != NULL; at += len) {
        if (!at[len] || at[len] == '\n') {
            return true;
        }
    }
    return false;
}

bool todo_take(const char *text)
{
    static todo_t was[TODO_MAX];
    const char *mark = strstr(text, "\ntodos");
    if (!mark || (mark[6] && mark[6] != '\n')) {
        return false; // this message is not about the todo
    }
    int count = s_count, waited = s_waiting_count, moving = s_moved_count;
    memcpy(was, s_todo, sizeof(was));
    memset(s_todo, 0, sizeof(s_todo));
    s_count = parse(text, s_todo, NULL, NULL);

    for (const char *at = text; (at = strstr(at, "\nhas\t")) != NULL;) {
        char key[12], id[12];
        at += 5;
        word(&at, key, sizeof(key));
        word(&at, id, sizeof(id));
        for (int i = 0; i < s_new_count; i++) {
            if (!strcmp(s_new[i].key, key)) {
                remind_renamed(key, id);
                memmove(&s_new[i], &s_new[i + 1], sizeof(s_new[0]) * (size_t)(s_new_count - i - 1));
                s_new_count--;
                waited = -1; // so it is saved
            }
        }
    }

    // The same for places: a task goes where it was put, until the Mac has it there.
    int still = 0;
    for (int i = 0; i < s_moved_count; i++) {
        int at = find(s_moved[i].id), after = find(s_moved[i].after), to = after + 1;
        bool lost = after < 0 ? *s_moved[i].after != '0' : s_todo[after].state == 'd';
        if (at < 0 || s_todo[at].state == 'd' || lost || at == to) {
            continue; // it is there, or there is no such place any more
        }
        todo_t t = s_todo[at];
        memmove(&s_todo[at], &s_todo[at + 1], sizeof(t) * (size_t)(s_count - at - 1));
        to -= at < to;
        memmove(&s_todo[to + 1], &s_todo[to], sizeof(t) * (size_t)(s_count - 1 - to));
        s_todo[to] = t;
        s_moved[still++] = s_moved[i];
    }
    s_moved_count = still;

    // Our own changes stay on top until the Mac's list has them, or no longer has the task.
    int kept = 0;
    for (int i = 0; i < s_waiting_count; i++) {
        int at = find(s_waiting[i].id);
        if (at >= 0 && s_waiting[i].state == 'x') {
            take_out(at);
            s_waiting[kept++] = s_waiting[i];
        } else if (at >= 0 && s_todo[at].state != s_waiting[i].state) {
            s_todo[at].state = s_waiting[i].state;
            s_waiting[kept++] = s_waiting[i];
        }
    }
    s_waiting_count = kept;
    place_new();
    // A task that is done or gone, wherever that happened, needs no reminder. One that only did not fit does.
    for (int i = remind_count() - 1; i >= 0; i--) {
        int at = find(remind_at(i)->task);
        if (*remind_at(i)->task && (at < 0 ? !mentions(mark, remind_at(i)->task) : s_todo[at].state == 'd')) {
            remind_remove(i);
        }
    }
    bool changed = count != s_count || memcmp(was, s_todo, sizeof(was)) != 0;
    if (changed || kept != waited || still != moving) {
        save();
    }
    return changed;
}

int todo_count(void)
{
    return s_count;
}

int todo_open_count(void)
{
    int open = 0;
    for (int i = 0; i < s_count; i++) {
        open += s_todo[i].state != 'd';
    }
    return open;
}

const todo_t *todo_at(int i)
{
    return &s_todo[i];
}

const todo_t *todo_next(void)
{
    const todo_t *open = NULL;
    for (int i = 0; i < s_count; i++) {
        if (s_todo[i].state == 'p') {
            return &s_todo[i];
        }
        open = !open && s_todo[i].state == 'o' ? &s_todo[i] : open;
    }
    return open;
}

bool todo_add(const char *title)
{
    static unsigned last;
    if (s_new_count == TODO_NEW_MAX) {
        return false;
    }
    unsigned now = (unsigned)time(NULL);
    last = now > last ? now : last + 1;
    snprintf(s_new[s_new_count].key, sizeof(s_new[0].key), "n%x", last);
    snprintf(s_new[s_new_count].title, sizeof(s_new[0].title), "%s", title);
    s_new_count++;
    place_new();
    save();
    return true;
}

static void wait_for_mac(const char *id, char state)
{
    int at = 0;
    while (at < s_waiting_count && strcmp(s_waiting[at].id, id) != 0) {
        at++;
    }
    if (at < TODO_MAX) {
        snprintf(s_waiting[at].id, sizeof(s_waiting[at].id), "%s", id);
        s_waiting[at].state = state;
        s_waiting_count = at < s_waiting_count ? s_waiting_count : at + 1;
    }
}

void todo_set(int i, char state)
{
    if (*s_todo[i].id == 'n') {
        return; // the Mac has to give it its number first
    }
    s_todo[i].state = state;
    if (state == 'd') {
        remind_remove(remind_find(s_todo[i].id));
    }
    wait_for_mac(s_todo[i].id, state);
    save();
}

void todo_delete(int i)
{
    remind_remove(remind_find(s_todo[i].id));
    if (*s_todo[i].id == 'n') { // the Mac never heard of it, or will not again
        int k = 0;
        while (k < s_new_count && strcmp(s_new[k].key, s_todo[i].id) != 0) {
            k++;
        }
        if (k < s_new_count) {
            memmove(&s_new[k], &s_new[k + 1], sizeof(s_new[0]) * (size_t)(s_new_count - k - 1));
            s_new_count--;
        }
    } else {
        wait_for_mac(s_todo[i].id, 'x');
    }
    take_out(i);
    save();
}

// Every task that waits for its new place now stands after the one before it, so the Mac gets the same
// order when it moves them from the top down.
static void moved(int which)
{
    bool waits[TODO_MAX] = { false };
    waits[which] = true;
    for (int i = 0; i < s_moved_count; i++) {
        int at = find(s_moved[i].id);
        if (at >= 0) {
            waits[at] = true;
        }
    }
    s_moved_count = 0;
    for (int i = 0; i < s_count; i++) {
        if (waits[i] && s_todo[i].state != 'd') {
            bool top = i == 0 || *s_todo[i - 1].id == 'n';
            snprintf(s_moved[s_moved_count].id, sizeof(s_moved[0].id), "%s", s_todo[i].id);
            snprintf(s_moved[s_moved_count++].after, sizeof(s_moved[0].after), "%s", top ? "0" : s_todo[i - 1].id);
        }
    }
    save();
}

int todo_move(int i, int by)
{
    int to = i + by;
    if (to < 0 || to >= s_count || s_todo[to].state == 'd' || s_todo[i].state == 'd' || *s_todo[to].id == 'n' || *s_todo[i].id == 'n') {
        return i;
    }
    todo_t t = s_todo[i];
    s_todo[i] = s_todo[to];
    s_todo[to] = t;
    moved(to);
    return to;
}

int todo_find(const char *id)
{
    return find(id);
}

void todo_tell(void (*ask)(const char *what))
{
    char what[120];
    for (int i = 0; i < s_new_count; i++) {
        snprintf(what, sizeof(what), "todonew %s %s", s_new[i].key, s_new[i].title);
        ask(what);
    }
    for (int i = 0; i < s_moved_count; i++) {
        snprintf(what, sizeof(what), "todomove %s %s", s_moved[i].id, s_moved[i].after);
        ask(what);
    }
    for (int i = 0; i < s_waiting_count; i++) {
        snprintf(what, sizeof(what), "todo %s %c", s_waiting[i].id, s_waiting[i].state);
        ask(what);
    }
}
