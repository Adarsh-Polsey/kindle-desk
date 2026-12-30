#include <dirent.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#include "base64.h"
#include "files.h"
#include "link.h"

#define KEEP_FREE_MB 50
#define PART ".incoming"

static const char *const KINDS[] = { ".epub", ".pdf", ".txt", ".md", ".html", ".htm", ".fb2", ".mobi", ".azw3", ".prc",
                                     ".djvu", ".cbz", ".docx", ".rtf", ".png", ".jpg", ".jpeg" };
static char s_dir[128];
static char s_name[200]; // the file that is arriving
static long s_at;

void files_open(const char *dir)
{
    snprintf(s_dir, sizeof(s_dir), "%s", dir);
}

static bool readable(const char *name)
{
    const char *dot = strrchr(name, '.');
    for (size_t i = 0; dot && i < sizeof(KINDS) / sizeof(KINDS[0]); i++) {
        if (!strcasecmp(dot, KINDS[i])) {
            return true;
        }
    }
    return false;
}

static bool good_name(const char *name)
{
    int slashes = 0;
    for (const char *p = name; *p; p++) {
        if ((uint8_t)*p < ' ' || strchr("\\:*?\"<>|", *p) || (*p == '.' && (p == name || p[-1] == '/'))) {
            return false;
        }
        slashes += *p == '/';
    }
    return *name && *name != '/' && slashes <= 1 && !strstr(name, "//") && strlen(name) < sizeof(s_name) && readable(name);
}

bool files_path(const char *name, char *out, size_t size)
{
    return good_name(name) && snprintf(out, size, "%s/%s", s_dir, name) < (int)size && access(out, R_OK) == 0;
}

int files_free_mb(void)
{
    struct statvfs v;
    return statvfs(s_dir, &v) == 0 ? (int)((uint64_t)v.f_bavail * v.f_frsize >> 20) : 0;
}

static const char *take(const char *name, long total, long offset, const char *body)
{
    static uint8_t piece[LINK_MAX_TEXT];
    char part[160], path[360];
    if (!good_name(name)) {
        return "not a name for a book";
    }
    snprintf(part, sizeof(part), "%s/%s", s_dir, PART);
    if (offset == 0) {
        if (total <= 0 || files_free_mb() - (total >> 20) < KEEP_FREE_MB) {
            return "no room on the Kindle";
        }
        snprintf(s_name, sizeof(s_name), "%s", name);
        s_at = 0;
    } else if (strcmp(name, s_name) != 0 || offset != s_at) {
        return "a piece is missing";
    }
    size_t n = base64_decode(piece, body);
    FILE *f = fopen(part, offset ? "ab" : "wb");
    bool ok = f && n > 0 && fwrite(piece, 1, n, f) == n;
    s_at += (long)n;
    bool last = s_at >= total;
    ok = ok && fflush(f) == 0 && (!last || fsync(fileno(f)) == 0);
    ok = f && fclose(f) == 0 && ok;
    if (!ok || s_at > total) {
        return "cannot write it";
    }
    if (last) {
        snprintf(path, sizeof(path), "%s/%s", s_dir, name);
        char *slash = strrchr(path, '/');
        *slash = 0;
        mkdir(path, 0755);
        *slash = '/';
        if (rename(part, path) != 0) {
            return "cannot save it";
        }
        *s_name = 0;
        printf("file %s, %ld bytes\n", name, total);
    }
    return NULL;
}

bool files_take(const char *text, void (*say)(const char *what))
{
    char name[sizeof(s_name)] = "", what[300];
    long total = 0, offset = 0;
    const char *body = strchr(text, '\n');
    if (!body || sscanf(text, "file\t%199[^\t\n]\t%ld\t%ld", name, &total, &offset) != 3) {
        return false;
    }
    const char *bad = take(name, total, offset, body + 1);
    if (bad) {
        char part[160];
        snprintf(part, sizeof(part), "%s/%s", s_dir, PART);
        unlink(part);
        *s_name = 0;
        snprintf(what, sizeof(what), "filebad\t%s\t%s", name, bad);
    } else {
        snprintf(what, sizeof(what), "filegot\t%s\t%ld", name, s_at);
    }
    say(what);
    return !bad && s_at >= total;
}

// Every book, also those one folder down.
static void each(const char *folder, void (*found)(const char *name, const struct stat *st))
{
    char path[400], name[256];
    snprintf(path, sizeof(path), "%s/%s", s_dir, folder);
    DIR *d = opendir(path);
    for (struct dirent *e; d && (e = readdir(d));) {
        struct stat st;
        snprintf(name, sizeof(name), "%s%s%s", folder, *folder ? "/" : "", e->d_name);
        snprintf(path, sizeof(path), "%s/%s", s_dir, name);
        if (e->d_name[0] == '.' || stat(path, &st) != 0) {
            continue;
        }
        if (S_ISREG(st.st_mode) && good_name(name)) {
            found(name, &st);
        } else if (S_ISDIR(st.st_mode) && !*folder && !strstr(name, ".sdr")) {
            each(e->d_name, found);
        }
    }
    if (d) {
        closedir(d);
    }
}

static char s_list[LINK_MAX_TEXT];

static void to_list(const char *name, const struct stat *st)
{
    size_t used = strlen(s_list);
    if (used + strlen(name) + 40 < sizeof(s_list)) {
        snprintf(s_list + used, sizeof(s_list) - used, "\n%s\t%lld\t%lld", name, (long long)st->st_size, (long long)st->st_mtime);
    }
}

void files_list(void (*say)(const char *what))
{
    strcpy(s_list, "files");
    each("", to_list);
    say(s_list);
}

// KOReader keeps them beside each book: "Book.sdr/metadata.epub.lua" beside "Book.epub".
static void notes_path(const char *name, char *out, size_t size)
{
    const char *dot = strrchr(name, '.');
    char kind[12];
    snprintf(kind, sizeof(kind), "%s", dot + 1);
    for (char *p = kind; *p; p++) {
        *p = (char)(*p >= 'A' && *p <= 'Z' ? *p + 32 : *p);
    }
    snprintf(out, size, "%s/%.*s.sdr/metadata.%s.lua", s_dir, (int)(dot - name), name, kind);
}

static book_t *s_books;
static int s_book_count, s_most;

static int in_order(const void *a, const void *b);

static void to_books(const char *name, const struct stat *st)
{
    static char text[64 * 1024];
    static const char MARK[] = "[\"percent_finished\"] = ";
    char path[500];
    struct stat notes;
    book_t *b = &(book_t) { 0 };
    snprintf(b->name, sizeof(b->name), "%s", name);
    b->added = st->st_mtime;
    notes_path(name, path, sizeof(path));
    FILE *f = stat(path, &notes) == 0 ? fopen(path, "r") : NULL;
    if (f) {
        b->read = notes.st_mtime;
        text[fread(text, 1, sizeof(text) - 1, f)] = 0;
        fclose(f);
        const char *at = strstr(text, MARK);
        b->percent = at ? (int)(atof(at + sizeof(MARK) - 1) * 100 + 0.5) : 0;
        at = strstr(text, "[\"authors\"] = \"");
        if (at && sscanf(at + 15, "%79[^\"\\]", b->author) != 1) { // a second one stands on a line of its own
            *b->author = 0;
        }
    }
    if (s_book_count < s_most) {
        s_books[s_book_count++] = *b;
        return;
    }
    book_t *last = s_books; // full: the one that would stand last makes room
    for (int i = 1; i < s_book_count; i++) {
        last = in_order(&s_books[i], last) > 0 ? &s_books[i] : last;
    }
    if (in_order(b, last) < 0) {
        *last = *b;
    }
}

static int in_order(const void *a, const void *b)
{
    const book_t *x = a, *y = b;
    int px = !x->read ? 1 : x->percent < BOOK_READ ? 0 : 2, py = !y->read ? 1 : y->percent < BOOK_READ ? 0 : 2;
    if (px != py) {
        return px - py;
    }
    if (x->read != y->read) {
        return x->read > y->read ? -1 : 1;
    }
    return x->added != y->added ? (x->added > y->added ? -1 : 1) : strcmp(x->name, y->name);
}

int files_books(book_t *out, int most)
{
    s_books = out;
    s_most = most;
    s_book_count = 0;
    each("", to_books);
    qsort(out, (size_t)s_book_count, sizeof(*out), in_order);
    return s_book_count;
}

bool files_remove(const char *name)
{
    char path[400], notes[500], old[510];
    if (!files_path(name, path, sizeof(path)) || unlink(path) != 0) {
        return false;
    }
    // Only its own: "Dune.pdf" keeps its notes in the same folder as "Dune.epub".
    notes_path(name, notes, sizeof(notes));
    snprintf(old, sizeof(old), "%s.old", notes);
    unlink(notes);
    unlink(old);
    *strrchr(notes, '/') = 0;
    rmdir(notes); // stays when it holds anything else
    printf("removed %s\n", name);
    return true;
}
