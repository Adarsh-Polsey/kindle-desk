#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "reader.h"

static pid_t s_pid;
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
    if (fork() == 0) {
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
    pid_t ended;
    do {
        ended = waitpid(-1, &status, WNOHANG); // reader_stop's helper ends here too
    } while (ended > 0 && ended != s_pid);
    if (ended != s_pid) {
        return -1;
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}
