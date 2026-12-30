#pragma once

#include <stdbool.h>

// `battery` holds the charge as "99%", `charging` 1 while power comes in.
void power_open(const char *battery, const char *charging);

// The charge in percent, or -1 when it is not known.
int power_percent(void);
bool power_charging(void);
