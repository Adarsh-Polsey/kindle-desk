#pragma once

// Small numbers chosen on the Kindle, kept in one file of "name value" lines.

void config_open(const char *path);
int config_get(const char *name, int fallback);
void config_set(const char *name, int value);
