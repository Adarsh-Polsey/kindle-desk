#pragma once

#include <stdbool.h>
#include <time.h>

// The Dock: a big clock to leave standing, like an iPhone on its charger. The day is under it, and
// below that the task to do.
// `away` when the Mac is not there, which a small sign beside the day tells.
// `line` is what stands below, or NULL.
void dock_draw(time_t wall, bool away, const char *line);

// "Wed 30 Dec".
void dock_day(time_t wall, char *out, size_t size);
