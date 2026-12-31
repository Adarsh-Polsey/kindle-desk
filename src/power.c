#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#ifdef __linux__
#include <linux/netlink.h>
#endif
#include "power.h"

static const char *s_battery, *s_charging;

void power_open(const char *battery, const char *charging)
{
    s_battery = battery;
    s_charging = charging;
}

static int number_in(const char *path, int fallback)
{
    int n = fallback;
    FILE *f = path ? fopen(path, "r") : NULL;
    if (f) {
        if (fscanf(f, "%d", &n) != 1) {
            n = fallback;
        }
        fclose(f);
    }
    return n;
}

int power_percent(void)
{
    return number_in(s_battery, -1);
}

bool power_charging(void)
{
    return number_in(s_charging, 0) == 1;
}

int power_switch_open(void)
{
#ifdef __linux__
    struct sockaddr_nl a = { .nl_family = AF_NETLINK, .nl_groups = 1 };
    int fd = socket(AF_NETLINK, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, NETLINK_KOBJECT_UEVENT);
    if (fd >= 0 && bind(fd, (struct sockaddr *)&a, sizeof(a)) == 0) {
        return fd;
    }
    fprintf(stderr, "the power switch cannot be heard\n");
    if (fd >= 0) {
        close(fd);
    }
#endif
    return -1;
}

bool power_is_switch(const char *text, size_t len)
{
    bool ours = false, held = false;
    for (size_t at = 0; at < len; at += strnlen(text + at, len - at) + 1) {
        char one[128];
        snprintf(one, sizeof(one), "%.*s", (int)strnlen(text + at, len - at), text + at);
        ours |= at == 0 && strstr(one, "yoshibutton") && strncmp(one, "add@", 4) != 0 && strncmp(one, "remove@", 7) != 0;
        held |= at > 0 && (strstr(one, "held") || strstr(one, "hold"));
    }
    return ours && !held;
}

bool power_switch_read(int fd)
{
    char text[2048];
    bool slid = false;
    ssize_t n;
    while ((n = recv(fd, text, sizeof(text), MSG_DONTWAIT)) > 0) {
        slid |= power_is_switch(text, (size_t)n);
    }
    return slid;
}
