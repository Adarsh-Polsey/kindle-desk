#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>
#include "base64.h"
#include "config.h"
#include "fb.h"
#include "files.h"
#include "focus.h"
#include "keys.h"
#include "mac.h"
#include "power.h"
#include "remind.h"
#include "ui.h"

#define CLOCK_OFF_MS 1500 // set it when the Mac's time differs by more
#define NOW_EVERY_MS 5000
#define SHOT_PIECE (20 * 1024)

static bool s_set_clock, s_here;
static char s_now_text[256], s_address[64];
static int64_t s_now_at;

static void say(const char *what)
{
    link_send(what);
}

// All of them, for the console: "reminders", then a line "time <tab> title" for each.
static void send_reminders(void)
{
    static char out[REMIND_MAX * 120 + 16];
    int n = snprintf(out, sizeof(out), "reminders");
    for (int i = 0; i < remind_count(); i++) {
        n += snprintf(out + n, sizeof(out) - (size_t)n, "\n%lld\t%s\t%s\t%d", (long long)remind_at(i)->at, remind_at(i)->title, remind_at(i)->task,
                      remind_at(i)->number);
    }
    say(out);
}

void mac_ask(const char *what)
{
    if (!strcmp(what, "reminders")) {
        send_reminders();
        return;
    }
    say(what);
}

static void set_clock(int64_t mac_ms)
{
    struct timeval t;
    gettimeofday(&t, NULL);
    int64_t off = mac_ms - ((int64_t)t.tv_sec * 1000 + t.tv_usec / 1000);
    if (off > -CLOCK_OFF_MS && off < CLOCK_OFF_MS) {
        return;
    }
    t = (struct timeval) { .tv_sec = mac_ms / 1000, .tv_usec = (suseconds_t)(mac_ms % 1000 * 1000) };
    printf("clock off by %lld ms: %s\n", (long long)off, settimeofday(&t, NULL) == 0 ? "set" : strerror(errno));
}

static void send_shot(void)
{
    static uint8_t shot[FB_SHOT_MAX];
    static char out[SHOT_PIECE / 3 * 4 + 64];
    size_t all = fb_shot(shot);
    for (size_t at = 0; at < all; at += SHOT_PIECE) {
        size_t n = all - at < SHOT_PIECE ? all - at : SHOT_PIECE;
        int head = snprintf(out, sizeof(out), "shot\t%zu\t%zu\n", all, at);
        base64_encode(out + head, shot + at, n);
        say(out);
    }
}

// Through the kernel, so a button also works while a book is open. Not with stdio: that ends with an empty
// write, for which the driver presses the button once more.
void mac_press(int code)
{
    bool pad = code == KEY_LEFT_ARROW || code == KEY_RIGHT_ARROW || code == KEY_UP_ARROW || code == KEY_DOWN_ARROW ||
               code == KEY_PRESS;
    char send[20];
    int n = snprintf(send, sizeof(send), "send %d\n", code), fd = open(pad ? "/proc/fiveway" : "/proc/keypad", O_WRONLY);
    if (fd >= 0) {
        if (write(fd, send, (size_t)n) != n) {
            perror("press");
        }
        close(fd);
    } else {
        ui_key(code); // the tests on the Mac
    }
}

static void on_text(const char *text)
{
    char arg[256] = "", path[400];
    long next;
    long long ms;
    s_here = true;
    int east, got = sscanf(text, "time\t%lld\t%d", &ms, &east);
    if (got >= 1) {
        if (s_set_clock) {
            set_clock(ms);
        }
        if (s_set_clock && got == 2) {
            config_zone(east);
        }
        if (strchr(text, '\n')) {
            ui_mac(text);
        } else { // a Mac that has just arrived
            *s_now_text = 0;
        }
        say("ok");
    } else if (!strncmp(text, "view\t", 5)) {
        ui_mac(text);
    } else if (!strncmp(text, "file\t", 5)) {
        if (files_take(text, say)) {
            ui_files();
        }
    } else if (!strcmp(text, "ls")) {
        files_list(say);
        send_reminders();
    } else if (!strncmp(text, "remind\t", 7)) {
        if (!ui_remind(text + 7)) {
            say("remindbad");
        }
        send_reminders();
    } else if (sscanf(text, "remindtask\t%11[0-9]\t%ld", arg, &next) == 2) {
        ui_remind_task(arg, (int)next);
        send_reminders();
    } else if (sscanf(text, "unremind\t%ld", &next) == 1) {
        ui_unremind((int)next);
        send_reminders();
    } else if (sscanf(text, "rm\t%255[^\n]", arg) == 1) {
        files_remove(arg);
        files_list(say);
        ui_files();
    } else if (sscanf(text, "open\t%255[^\n]", arg) == 1) {
        if (files_path(arg, path, sizeof(path))) {
            ui_open(path);
        }
    } else if (sscanf(text, "key\t%ld", &next) == 1) {
        mac_press((int)next);
    } else if (!strncmp(text, "type\t", 5)) {
        ui_type(text + 5); // not with sscanf, which would swallow a space
    } else if (!strcmp(text, "focus") || !strcmp(text, "focus\tstop")) {
        ui_focus(text[5] != 0);
    } else if (!strcmp(text, "shot")) {
        send_shot();
    }
}

static void on_lost(void)
{
    s_here = false;
    *s_now_text = 0;
    ui_mac(NULL);
}

void mac_open(const mac_config_t *config)
{
    s_set_clock = config->set_clock;
    link_open(&(link_config_t) { .port = config->port,
                                 .announce_port = config->announce_port,
                                 .key_file = config->key_file,
                                 .on_text = on_text,
                                 .on_lost = on_lost });
}

void mac_address(const char *address)
{
    snprintf(s_address, sizeof(s_address), "%s", address);
}

void mac_rest(void)
{
    link_rest();
}

void mac_fds(struct pollfd p[LINK_FDS])
{
    link_fds(p);
}

// How the Kindle is, when that changed. Reading the charge and the free space takes a while, so not
// on every pass; a new screen is told at once.
static void tell_now(int64_t now)
{
    static char quick[128];
    static int charge, charging, room;
    char q[128], text[sizeof(s_now_text)];
    snprintf(q, sizeof(q), "%s\t%s\t%d\t%s\t%d", ui_where(), s_address, ui_turn(), focus_state(), focus_minutes());
    if (now >= s_now_at) {
        s_now_at = now + NOW_EVERY_MS;
        charge = power_percent();
        charging = power_charging();
        room = files_free_mb();
    } else if (*s_now_text && !strcmp(q, quick)) {
        return;
    }
    snprintf(quick, sizeof(quick), "%s", q);
    snprintf(text, sizeof(text), "now\t%d\t%d\t%d\t%s", charge, charging, room, q);
    if (strcmp(text, s_now_text) != 0) {
        snprintf(s_now_text, sizeof(s_now_text), "%s", text);
        say(text);
    }
}

void mac_run(const struct pollfd p[LINK_FDS], int64_t now)
{
    link_run(p, now);
    if (s_here) {
        tell_now(now);
    }
}
