#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "reader.h"

static pid_t s_pid, s_stopper = -1;
static char s_turn_file[48]; // the patch in KOReader writes it

bool reader_start(const char *script, const char *book, int turn)
{
    if (access(script, R_OK) != 0) {
        fprintf(stderr, "no reader at %s: %s\n", script, strerror(errno));
        return false;
    }
    snprintf(s_turn_file, sizeof(s_turn_file), "/tmp/desk-turned-%d", (int)getpid());
    unlink(s_turn_file);
    s_pid = fork();
    if (s_pid == 0) {
        setsid();
        setenv("KO_DONT_GRAB_INPUT", "1", 1); // we listen along: which button ended it, and when a page turns
        setenv("DESK_TURNED", (char[2]) { (char)('0' + (4 - turn) % 4), 0 }, 1); // KOReader counts to the right
        setenv("DESK_TURN_FILE", s_turn_file, 1);
        execl("/bin/sh", "sh", script, book, (char *)NULL);
        _exit(127);
    }
    if (s_pid < 0) {
        perror("fork");
    }
    return s_pid > 0;
}

void reader_stop(void)
{
    s_stopper = fork();
    if (s_stopper == 0) {
        execlp("killall", "killall", "-TERM", "reader.lua", (char *)NULL);
        _exit(127);
    }
}

int reader_turned(void)
{
    int turn = -1;
    FILE *f = *s_turn_file ? fopen(s_turn_file, "r") : NULL;
    if (f) {
        if (fscanf(f, "%d", &turn) != 1 || turn < 0 || turn > 3) {
            turn = -1;
        }
        fclose(f);
        unlink(s_turn_file);
    }
    return turn;
}

int reader_poll(void)
{
    int status;
    if (s_stopper > 0 && waitpid(s_stopper, &status, WNOHANG) != 0) {
        s_stopper = -1;
    }
    if (waitpid(s_pid, &status, WNOHANG) != s_pid) {
        return -1;
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}
