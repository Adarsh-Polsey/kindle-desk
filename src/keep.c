#include <errno.h>
#include <stdbool.h>
#include <string.h>
#include <unistd.h>
#include "keep.h"

static void beside(const char *path, char *out, size_t size)
{
    snprintf(out, size, "%s.new", path);
}

FILE *keep_open(const char *path)
{
    char tmp[320];
    if (!*path) {
        return NULL;
    }
    beside(path, tmp, sizeof(tmp));
    FILE *f = fopen(tmp, "w");
    if (!f) {
        fprintf(stderr, "cannot write %s: %s\n", tmp, strerror(errno));
    }
    return f;
}

void keep_close(FILE *f, const char *path)
{
    char tmp[320];
    beside(path, tmp, sizeof(tmp));
    bool whole = !ferror(f) && fflush(f) == 0 && fsync(fileno(f)) == 0;
    whole = fclose(f) == 0 && whole;
    if (!whole || rename(tmp, path) != 0) {
        fprintf(stderr, "cannot keep %s: %s\n", path, strerror(errno));
        unlink(tmp);
    }
}
