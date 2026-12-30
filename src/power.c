#include <stdio.h>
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
