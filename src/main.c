// The desk companion for the Kindle 4: a clock with a Home screen, books, a todo, Claude's sessions,
// games, and a Dock. A helper on the Mac brings what comes from there (mac.h).

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include "fb.h"
#include "files.h"
#include "keys.h"
#include "mac.h"
#include "power.h"
#include "ui.h"

#define ADDRESS_CHECK_MS 5000
#define IDLE_WAIT_MS 1000
#define BATTERY "/sys/devices/system/yoshi_battery/yoshi_battery0/battery_capacity"
#define CHARGING "/sys/devices/platform/fsl-usb2-udc/charging"
#define OURS "/mnt/us/desk"
#define READER OURS "/read.sh"
#define WIFI OURS "/wifi.sh"
#define CHIP "/sys/class/rtc/rtc1"
#define NO_ALARM_S (30LL * 24 * 3600)
#define DRAWS_MS 2500 // the e-ink needs this long for a flash, longer when it is cold

static volatile sig_atomic_t s_stop;
static int s_switch = -1;

static int env_int(const char *name, int fallback)
{
    const char *v = getenv(name);
    return v && *v ? atoi(v) : fallback;
}

static const char *env_str(const char *name, const char *fallback)
{
    const char *v = getenv(name);
    return v && *v ? v : fallback;
}

static int64_t now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void on_signal(int sig)
{
    s_stop |= sig != SIGCHLD; // a reader that ended only has to wake the loop
}

// "192.168.1.20", or nothing without a network. Wi-Fi wins over the USB cable.
static void own_address(char *out, size_t size)
{
    struct ifaddrs *list = NULL;
    *out = 0;
    if (getifaddrs(&list) != 0) {
        return;
    }
    for (struct ifaddrs *i = list; i; i = i->ifa_next) {
        if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET && (i->ifa_flags & IFF_UP) &&
            !(i->ifa_flags & IFF_LOOPBACK)) {
            inet_ntop(AF_INET, &((struct sockaddr_in *)(void *)i->ifa_addr)->sin_addr, out, (socklen_t)size);
            if (strncmp(i->ifa_name, "usb", 3) != 0) {
                break;
            }
        }
    }
    freeifaddrs(list);
}

// The clock chip wakes the Kindle at this time, or at none (0). It counts from another day than we do.
// Taking an alarm away is not enough: the kernel then puts one 5 minutes ahead and calls it off, and this chip rings
// all the same. So there always is one, and "none" is a month away.
static void set_alarm(time_t until)
{
    long long chip = 0;
    FILE *f = fopen(CHIP "/since_epoch", "r");
    if (f) {
        if (fscanf(f, "%lld", &chip) != 1) {
            chip = 0;
        }
        fclose(f);
    }
    long long from_now = until ? (long long)until - (long long)time(NULL) : NO_ALARM_S;
    for (int i = 0; i < 2 && chip; i++) { // the old alarm has to go first
        f = fopen(CHIP "/wakealarm", "w");
        if (f) {
            fprintf(f, "%lld\n", i ? chip + (from_now > 5 ? from_now : 5) : 0);
            fclose(f);
        }
    }
}

// Real sleep, which the power switch ends, or a reminder. The Wi-Fi goes off first and comes back afterwards,
// beside us, so the screen does not wait for it.
static void suspend(time_t until)
{
    int64_t drawn = now_ms() + DRAWS_MS;
    mac_rest();
    if (system("sh " WIFI " sleep; sync") != 0) {
        fprintf(stderr, "sleep: the Wi-Fi did not answer\n");
    }
    int64_t left = drawn - now_ms();
    if (left > 0) {
        usleep((useconds_t)left * 1000); // asleep in the middle of a flash, the screen would stay dark
    }
    set_alarm(until); // last, because all this can take a while
    if (s_switch >= 0) {
        power_switch_read(s_switch); // the slide that brought us here, let go
    }
    time_t began = time(NULL);
    printf("asleep at %d%%\n", power_percent());
    FILE *f = fopen("/sys/power/state", "w");
    if (f) {
        fputs("mem", f);
        fclose(f); // comes back when the Kindle is awake
    }
    printf("awake at %d%%, after %lld s\n", power_percent(), (long long)(time(NULL) - began));
    if (system("sh " WIFI " wake &") != 0) {
        fprintf(stderr, "awake: the Wi-Fi did not answer\n");
    }
}

// The Kindle's own reader comes back, and this ends.
static void quit(void)
{
    if (system("sh " OURS "/desk.sh stop >/dev/null 2>&1 </dev/null &") != 0) {
        fprintf(stderr, "cannot give the Kindle back\n");
    }
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    signal(SIGPIPE, SIG_IGN);
    struct sigaction sa = { .sa_handler = on_signal };
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGCHLD, &sa, NULL);

    fb_open(env_str("DESK_FB", "/dev/fb0"));
    int keys[KEY_DEVICES];
    keys_open(env_str("DESK_KEYS", "/dev/input/event0:/dev/input/event1"), keys);
    power_open(env_str("DESK_BATTERY", BATTERY), env_str("DESK_CHARGING", CHARGING));
    files_open(env_str("DESK_BOOKS", "/mnt/us/books"));
    ui_init(&(ui_config_t) { .name = env_str("DESK_NAME", ""),
                             .reader = env_str("DESK_READER", READER),
                             .todo = env_str("DESK_TODO", OURS "/todo"),
                             .scores = env_str("DESK_SCORES", OURS "/scores"),
                             .look = env_str("DESK_LOOK", OURS "/look"),
                             .focus = env_str("DESK_FOCUS", OURS "/focus"),
                             .wifi = WIFI,
                             .remind = env_str("DESK_REMIND", OURS "/reminders"),
                             .suspend = suspend,
                             .quit = quit,
                             .ask = mac_ask,
                             .press = mac_press },
            now_ms(), time(NULL));
    mac_open(&(mac_config_t) { .port = env_int("DESK_LINK_PORT", 9101),
                               .announce_port = env_int("DESK_ANNOUNCE_PORT", 9102),
                               .key_file = env_str("DESK_KEY_FILE", OURS "/key"),
                               .set_clock = env_int("DESK_SET_CLOCK", 0) });
    s_switch = power_switch_open();
    printf("ready\n");

    int64_t check_at = 0;
    while (!s_stop) {
        struct pollfd p[KEY_DEVICES + LINK_FDS + 1];
        for (int i = 0; i < KEY_DEVICES; i++) {
            p[i] = (struct pollfd) { .fd = keys[i], .events = POLLIN };
        }
        mac_fds(p + KEY_DEVICES);
        p[KEY_DEVICES + LINK_FDS] = (struct pollfd) { .fd = s_switch, .events = POLLIN };
        if (poll(p, KEY_DEVICES + LINK_FDS + 1, ui_wait(now_ms(), IDLE_WAIT_MS)) < 0) {
            for (int i = 0; i < KEY_DEVICES + LINK_FDS + 1; i++) {
                p[i].revents = 0; // woken by a signal
            }
        }
        int64_t now = now_ms();
        ui_tick(now, time(NULL));
        for (int i = 0; i < KEY_DEVICES; i++) {
            if (keys[i] >= 0 && p[i].revents) {
                keys_read(&keys[i], ui_key);
            }
        }
        if (p[KEY_DEVICES + LINK_FDS].revents && power_switch_read(s_switch)) {
            ui_switch();
        }
        mac_run(p + KEY_DEVICES, now);
        if (now >= check_at) {
            char address[INET_ADDRSTRLEN];
            check_at = now + ADDRESS_CHECK_MS;
            own_address(address, sizeof(address));
            mac_address(address);
            ui_address(address);
        }
    }
    printf("stopped\n");
    return 0;
}
