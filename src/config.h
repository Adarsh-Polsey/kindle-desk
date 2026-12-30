#pragma once

// Small numbers chosen on the Kindle, kept in one file of "name value" lines.

void config_open(const char *path);
int config_get(const char *name, int fallback);
void config_set(const char *name, int value);

// Where the clock stands, in minutes east of UTC. The Mac says so, and it is kept, because this Kindle may
// never have heard of another zone than its first.
void config_zone(int east);
