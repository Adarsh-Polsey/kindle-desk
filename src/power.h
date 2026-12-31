#pragma once

#include <stdbool.h>
#include <stddef.h>

// `battery` holds the charge as "99%", `charging` 1 while power comes in.
void power_open(const char *battery, const char *charging);

// The charge in percent, or -1 when it is not known.
int power_percent(void);
bool power_charging(void);

// The power switch, which is not one of the buttons: the kernel tells everybody who listens on this socket.
// -1 where there is none.
int power_switch_open(void);
// Reads what came. True when the switch was slid.
bool power_switch_read(int fd);
// One of the kernel's messages: texts that each end with a 0. Not when the switch is held.
bool power_is_switch(const char *text, size_t len);
