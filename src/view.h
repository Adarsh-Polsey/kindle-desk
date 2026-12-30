#pragma once

#include <stdbool.h>

// One Claude session, for a page that lies on its side (draw_turn 1 or 3). It shows the
// session's terminal, or its last reply when it does not run in tmux. Nothing can be typed here.
//
// The Mac sends "view <tab> id <tab> live|reply|gone", then up to VIEW_LINES lines of
// at most VIEW_COLS characters (UTF-8), already wrapped.

#define VIEW_COLS 78
#define VIEW_ROWS 28
#define VIEW_LINES 140

void view_open(const char *id, const char *name);

// False when nothing on the screen changes, such as news about another session.
bool view_set(const char *text);

void view_draw(void);

// The page buttons move through a long text. True when it moved.
bool view_key(int code);
