#pragma once

#include <stdio.h>

// Small files that must outlive an empty battery. They are written beside the old one and take its place
// only when they are whole.

// NULL when the path is empty or cannot be written.
FILE *keep_open(const char *path);
void keep_close(FILE *f, const char *path);
