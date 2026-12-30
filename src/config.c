#include <stdio.h>
#include <string.h>
#include "config.h"
#include "keep.h"

#define MOST 12

static struct {
    char name[16];
    int value;
} s_have[MOST];
static int s_count;
static char s_path[300];

void config_open(const char *path)
{
    snprintf(s_path, sizeof(s_path), "%s", path ? path : "");
    s_count = 0;
    FILE *f = *s_path ? fopen(s_path, "r") : NULL;
    if (f) {
        while (s_count < MOST && fscanf(f, "%15s %d", s_have[s_count].name, &s_have[s_count].value) == 2) {
            s_count++;
        }
        fclose(f);
    }
}

int config_get(const char *name, int fallback)
{
    for (int i = 0; i < s_count; i++) {
        if (!strcmp(s_have[i].name, name)) {
            return s_have[i].value;
        }
    }
    return fallback;
}

void config_set(const char *name, int value)
{
    int i = 0;
    while (i < s_count && strcmp(s_have[i].name, name) != 0) {
        i++;
    }
    if (i == MOST) {
        return;
    }
    snprintf(s_have[i].name, sizeof(s_have[i].name), "%s", name);
    s_have[i].value = value;
    s_count = i < s_count ? s_count : i + 1;
    FILE *f = keep_open(s_path);
    if (f) {
        for (int k = 0; k < s_count; k++) {
            fprintf(f, "%s %d\n", s_have[k].name, s_have[k].value);
        }
        keep_close(f, s_path);
    }
}
