#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "keep.h"
#include "remind.h"

static remind_t s_have[REMIND_MAX];
static int s_count;
static char s_path[300];

static void save(void)
{
    FILE *f = keep_open(s_path);
    if (!f) {
        return;
    }
    for (int i = 0; i < s_count; i++) {
        fprintf(f, "%lld\t#%s\t%s\n", (long long)s_have[i].at, s_have[i].task, s_have[i].title);
    }
    keep_close(f, s_path);
}

static void put(const remind_t *r)
{
    static int last;
    int i = s_count++;
    for (; i > 0 && s_have[i - 1].at > r->at; i--) {
        s_have[i] = s_have[i - 1];
    }
    s_have[i] = *r;
    s_have[i].number = r->number ? r->number : ++last;
}

void remind_open(const char *path)
{
    snprintf(s_path, sizeof(s_path), "%s", path ? path : "");
    s_count = 0;
    FILE *f = *s_path ? fopen(s_path, "r") : NULL;
    char line[140];
    while (f && s_count < REMIND_MAX && fgets(line, sizeof(line), f)) {
        remind_t r = { .at = (time_t)atoll(line) };
        char *title = strchr(line, '\t');
        if (!title || title[1] != '#') {
            continue; // not "time <tab> #task <tab> title"
        }
        snprintf(r.task, sizeof(r.task), "%.*s", (int)strcspn(title + 2, "\t\n"), title + 2);
        title = strchr(title + 1, '\t');
        if (title && r.at) {
            snprintf(r.title, sizeof(r.title), "%.*s", (int)strcspn(title + 1, "\n"), title + 1);
            put(&r);
        }
    }
    if (f) {
        fclose(f);
    }
}

// Moves past spaces and this word, when it is next.
static bool word(const char **at, const char *w)
{
    const char *p = *at + strspn(*at, " ");
    size_t len = strlen(w);
    if (strncasecmp(p, w, len) != 0 || isalpha((unsigned char)p[len])) {
        return false;
    }
    *at = p + len;
    return true;
}

static bool number(const char **at, int *out)
{
    char *end;
    const char *p = *at + strspn(*at, " ");
    if (!isdigit((unsigned char)*p)) {
        return false;
    }
    long n = strtol(p, &end, 10);
    *at = end;
    *out = n > 9999 ? 9999 : (int)n;
    return true;
}

static bool ends(const char *at)
{
    return !at[strspn(at, " .")];
}

// "10", "10m", "10 minutes", "2h", "1h30": how many minutes, or 0.
static int read_span(const char *at)
{
    int n, more = 0;
    if (!number(&at, &n)) {
        return 0;
    }
    if (word(&at, "h") || word(&at, "hr") || word(&at, "hour") || word(&at, "hours")) {
        number(&at, &more);
        n = n * 60 + more;
    }
    (void)(word(&at, "m") || word(&at, "min") || word(&at, "mins") || word(&at, "minute") || word(&at, "minutes"));
    return ends(at) && n > 0 && n <= 7 * 24 * 60 ? n : 0;
}

// "18:30", "6pm", "6:15 pm", "9": the next time the clock says so, or 0.
static time_t read_clock(const char *at, time_t now, bool tomorrow)
{
    int hour, minute = 0;
    if (!number(&at, &hour) || (*at == ':' && (at++, !number(&at, &minute)))) {
        return 0;
    }
    bool pm = word(&at, "pm"), am = !pm && word(&at, "am");
    if (!ends(at) || hour > 23 || minute > 59 || ((am || pm) && (hour < 1 || hour > 12))) {
        return 0;
    }
    hour = am || pm ? hour % 12 + (pm ? 12 : 0) : hour;
    struct tm t;
    localtime_r(&now, &t);
    t.tm_hour = hour;
    t.tm_min = minute;
    t.tm_sec = 0;
    t.tm_isdst = -1;
    t.tm_mday += tomorrow;
    time_t then = mktime(&t);
    if (then <= now && !am && !pm && hour < 12) { // "at 6" in the afternoon is this evening
        t.tm_hour += 12;
        then = mktime(&t);
    }
    if (then <= now) {
        t.tm_hour = hour;
        t.tm_mday++;
        then = mktime(&t);
    }
    return then;
}

bool remind_read(const char *text, time_t now, remind_t *out)
{
    size_t title = 0;
    time_t at = 0;
    for (const char *p = text; *p; p++) { // the last "in" or "at" that a time follows
        if (p != text && p[-1] != ' ') {
            continue;
        }
        const char *q = p;
        if (word(&q, "in") && *p != ' ') {
            int minutes = read_span(q);
            at = minutes ? now + minutes * 60 : at;
            title = minutes ? (size_t)(p - text) : title;
        } else if ((q = p, word(&q, "at")) && *p != ' ') {
            size_t len = (size_t)(p - text);
            while (len && text[len - 1] == ' ') {
                len--;
            }
            bool tomorrow = len >= 8 && !strncasecmp(text + len - 8, "tomorrow", 8) && (len == 8 || text[len - 9] == ' ');
            time_t then = read_clock(q, now, tomorrow);
            at = then ? then : at;
            title = then ? len - (tomorrow ? 8 : 0) : title;
        }
    }
    if (!at) {
        return false;
    }
    while (title && text[title - 1] == ' ') {
        title--;
    }
    out->at = at;
    snprintf(out->title, sizeof(out->title), "%.*s", (int)title, text);
    for (char *c = out->title; *c; c++) {
        *c = *c == '\t' || *c == '\n' ? ' ' : *c;
    }
    if (!*out->title) {
        strcpy(out->title, "Time is up");
    }
    return true;
}

bool remind_add(const char *text, time_t now)
{
    remind_t r = { 0 };
    if (s_count == REMIND_MAX || !remind_read(text, now, &r)) {
        return false;
    }
    put(&r);
    save();
    return true;
}

int remind_count(void)
{
    return s_count;
}

const remind_t *remind_at(int i)
{
    return &s_have[i];
}

void remind_remove(int i)
{
    if (i >= 0 && i < s_count) {
        memmove(&s_have[i], &s_have[i + 1], sizeof(s_have[0]) * (size_t)(s_count - i - 1));
        s_count--;
        save();
    }
}

void remind_put_off(int i, time_t now)
{
    if (i >= 0 && i < s_count) {
        remind_t r = s_have[i];
        remind_move(i, (r.at > now ? r.at : now) + SNOOZE_MIN * 60);
    }
}

void remind_move(int i, time_t at)
{
    if (i >= 0 && i < s_count) {
        remind_t r = s_have[i];
        r.at = at;
        r.tries = 0;
        remind_remove(i);
        put(&r);
        save();
    }
}

void remind_unheard(time_t now)
{
    for (int i = 0; i < s_count && s_have[i].at <= now;) {
        remind_t r = s_have[i];
        if (r.tries == TRIES) {
            i++;
            continue;
        }
        r.at = now + SNOOZE_MIN * 60;
        r.tries++;
        remind_remove(i); // the next one is here now
        put(&r);
    }
    save();
}

int remind_find(const char *task)
{
    for (int i = 0; *task && i < s_count; i++) {
        if (!strcmp(s_have[i].task, task)) {
            return i;
        }
    }
    return -1;
}

int remind_numbered(int number)
{
    for (int i = 0; i < s_count; i++) {
        if (s_have[i].number == number) {
            return i;
        }
    }
    return -1;
}

void remind_task(const char *task, const char *title, int minutes, time_t now)
{
    remind_remove(remind_find(task));
    if (minutes > 0 && s_count < REMIND_MAX) {
        remind_t r = { .at = now + minutes * 60 };
        snprintf(r.title, sizeof(r.title), "%s", title);
        snprintf(r.task, sizeof(r.task), "%s", task);
        put(&r);
        save();
    }
}

void remind_renamed(const char *key, const char *task)
{
    int i = remind_find(key);
    if (i >= 0) {
        snprintf(s_have[i].task, sizeof(s_have[i].task), "%s", task);
        save();
    }
}

const remind_t *remind_soon(time_t now)
{
    return s_count && s_have[0].at > now && s_have[0].at - now <= SOON_MIN * 60 ? &s_have[0] : NULL;
}

const remind_t *remind_due(time_t now)
{
    return s_count && s_have[0].at <= now ? &s_have[0] : NULL;
}

const remind_t *remind_newest(time_t now)
{
    const remind_t *last = NULL;
    for (int i = 0; i < s_count && s_have[i].at <= now; i++) {
        last = &s_have[i];
    }
    return last;
}

time_t remind_next(time_t now)
{
    for (int i = 0; i < s_count; i++) {
        if (s_have[i].at > now) {
            return s_have[i].at;
        }
    }
    return 0;
}
