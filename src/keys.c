#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "keys.h"

// The kernel's own layout on this 32-bit device. The C library's struct can differ, because
// its time_t is 64-bit.
typedef struct {
    uint32_t sec, usec;
    uint16_t type, code;
    int32_t value;
} event_t;
_Static_assert(sizeof(event_t) == 16, "input events are 16 bytes on the Kindle");

#define TYPE_KEY 1
#define VALUE_UP 0
#define VALUE_DOWN 1

static bool s_held[256];

void keys_open(const char *paths, int fds[KEY_DEVICES])
{
    char all[256];
    snprintf(all, sizeof(all), "%s", paths);
    char *rest = all;
    for (int i = 0; i < KEY_DEVICES; i++) {
        char *path = strsep(&rest, ":");
        fds[i] = path && *path ? open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC) : -1;
        if (path && *path && fds[i] < 0) {
            fprintf(stderr, "no buttons on %s: %s\n", path, strerror(errno));
        }
    }
}

void keys_read(int *fd, void (*on_key)(int code))
{
    event_t e[32];
    ssize_t n = read(*fd, e, sizeof(e));
    if (n == 0 || (n < 0 && errno != EAGAIN && errno != EINTR)) {
        fprintf(stderr, "the buttons went away: %s\n", n ? strerror(errno) : "closed");
        close(*fd);
        *fd = -1;
    }
    for (int i = 0; i < n / (ssize_t)sizeof(e[0]); i++) {
        if (e[i].type == TYPE_KEY && e[i].code < sizeof(s_held)) {
            s_held[e[i].code] = e[i].value != VALUE_UP;
        }
        if (e[i].type == TYPE_KEY && e[i].value == VALUE_DOWN) {
            on_key(e[i].code);
        }
    }
}

bool keys_held(int code)
{
    return code >= 0 && code < (int)sizeof(s_held) && s_held[code];
}
