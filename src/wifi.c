#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "wifi.h"

#define NO_FIREWALL 4 // the script says so
#define NOT_SAFE "Off: the firewall that stops updates is missing"

typedef enum { NOTHING, LOOK, SWITCH, JOIN, FORGET } job_t;

static const char *s_script;
static job_t s_job;
static pid_t s_pid;
static int s_out = -1;
static char s_text[4096];
static size_t s_len;
static bool s_on = true;
static net_t s_net[WIFI_MAX];
static int s_count;
static char s_says[80], s_joining[36];

void wifi_open(const char *script)
{
    s_script = script;
}

static void start(job_t job, const char *what, const net_t *net, const char *password)
{
    int p[2];
    if (s_job != NOTHING || !s_script || pipe(p) != 0) {
        return;
    }
    s_pid = fork();
    if (s_pid == 0) {
        dup2(p[1], 1);
        close(p[0]);
        close(p[1]);
        unsetenv("PSK");
        unsetenv("OPEN");
        if (net) {
            setenv("ESSID", net->name, 1);
            if (password) {
                setenv("PSK", password, 1);
            } else if (!net->known && !net->locked) {
                setenv("OPEN", "1", 1);
            }
        }
        execl("/bin/sh", "sh", s_script, what, (char *)NULL);
        _exit(127);
    }
    close(p[1]);
    if (s_pid < 0) {
        close(p[0]);
        return;
    }
    fcntl(p[0], F_SETFL, O_NONBLOCK);
    fcntl(p[0], F_SETFD, FD_CLOEXEC);
    s_out = p[0];
    s_len = 0;
    s_job = job;
}

void wifi_look(void)
{
    start(LOOK, "list", NULL, NULL);
    if (s_job == LOOK && !*s_says) {
        snprintf(s_says, sizeof(s_says), "Looking for networks");
    }
}

void wifi_switch(bool on)
{
    if (s_job == NOTHING) {
        start(SWITCH, on ? "on" : "off", NULL, NULL);
        s_on = on;
        s_count = 0;
        snprintf(s_says, sizeof(s_says), "%s", on ? "Switching it on" : "");
    }
}

void wifi_join(const net_t *net, const char *password)
{
    if (s_job == NOTHING) {
        snprintf(s_joining, sizeof(s_joining), "%s", net->name);
        snprintf(s_says, sizeof(s_says), "Joining %s", net->name);
        start(JOIN, "join", net, password);
    }
}

void wifi_forget(const net_t *net)
{
    start(FORGET, "forget", net, NULL);
}

static void read_list(void)
{
    s_text[s_len] = 0;
    s_count = 0;
    s_on = strncmp(s_text, "on 0", 4) != 0;
    for (char *at = s_text; (at = strstr(at, "net\t")) && s_count < WIFI_MAX; at += 4) {
        net_t *n = &s_net[s_count];
        int locked, known, joined;
        if (sscanf(at, "net\t%35[^\t\n]\t%d\t%d\t%d\t%d", n->name, &n->bars, &locked, &known, &joined) == 5) {
            n->locked = locked;
            n->known = known;
            n->joined = joined;
            s_count++;
        }
    }
}

static void ended(int code)
{
    job_t job = s_job;
    s_job = NOTHING;
    if (job == LOOK) {
        read_list();
        if (!strncmp(s_says, "Looking", 7)) {
            snprintf(s_says, sizeof(s_says), "%s", s_on && !s_count ? "No networks here" : "");
        }
    } else if (job == JOIN) {
        snprintf(s_says, sizeof(s_says), code == 0 ? "Joined %s" : code == NO_FIREWALL ? NOT_SAFE : code == 3 ? "That password has a \" or \\ in it, which cannot be used" : "Could not join %s", s_joining);
        printf("wifi: join %s\n", code == 0 ? "worked" : "failed");
        wifi_look();
    } else if (job == SWITCH) {
        s_on &= code != NO_FIREWALL;
        snprintf(s_says, sizeof(s_says), "%s", code == NO_FIREWALL ? NOT_SAFE : "");
        if (s_on) {
            wifi_look();
        }
    } else {
        wifi_look();
    }
}

bool wifi_tick(void)
{
    if (s_job == NOTHING) {
        return false;
    }
    for (ssize_t n; s_len < sizeof(s_text) - 1 && (n = read(s_out, s_text + s_len, sizeof(s_text) - 1 - s_len)) > 0;) {
        s_len += (size_t)n;
    }
    int status;
    pid_t got = waitpid(s_pid, &status, WNOHANG);
    if (got == 0) {
        return false;
    }
    for (ssize_t n; s_len < sizeof(s_text) - 1 && (n = read(s_out, s_text + s_len, sizeof(s_text) - 1 - s_len)) > 0;) {
        s_len += (size_t)n;
    }
    close(s_out);
    s_out = -1;
    ended(got == s_pid && WIFEXITED(status) ? WEXITSTATUS(status) : 1);
    return true;
}

bool wifi_busy(void)
{
    return s_job != NOTHING;
}

bool wifi_on(void)
{
    return s_on;
}

int wifi_count(void)
{
    return s_count;
}

const net_t *wifi_at(int i)
{
    return &s_net[i];
}

const char *wifi_says(void)
{
    return s_says;
}
