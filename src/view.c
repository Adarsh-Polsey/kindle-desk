#include <stdio.h>
#include <string.h>
#include "draw.h"
#include "keys.h"
#include "link.h"
#include "view.h"

#define TOP 38
#define LEFT_X 10
#define STEP (VIEW_ROWS - 3)

static char s_id[24], s_name[80], s_kind[12];
static char s_text[LINK_MAX_TEXT + 1];
static const char *s_line[VIEW_LINES];
static int s_lines, s_first;

void view_open(const char *id, const char *name)
{
    snprintf(s_id, sizeof(s_id), "%s", id);
    snprintf(s_name, sizeof(s_name), "%s", name);
    *s_kind = *s_text = 0;
    s_lines = s_first = 0;
}

static int last_first(void)
{
    return s_lines > VIEW_ROWS ? s_lines - VIEW_ROWS : 0;
}

bool view_set(const char *text)
{
    char id[sizeof(s_id)] = "", kind[sizeof(s_kind)] = "";
    const char *body = strchr(text, '\n');
    if (sscanf(text, "view\t%23[^\t]\t%11[^\t\n]", id, kind) != 2 || strcmp(id, s_id) != 0) {
        return false;
    }
    body = body ? body + 1 : "";
    if (!strcmp(kind, s_kind) && !strcmp(body, s_text)) {
        return false;
    }
    bool at_end = s_first == last_first(); // follow a terminal, unless someone is looking further up
    bool opening = !*s_kind;
    snprintf(s_kind, sizeof(s_kind), "%s", kind);
    snprintf(s_text, sizeof(s_text), "%s", body);
    s_lines = 0;
    for (const char *at = s_text; *at && s_lines < VIEW_LINES; at += strcspn(at, "\n"), at += *at == '\n') {
        s_line[s_lines++] = at;
    }
    if (!strcmp(kind, "live")) {
        s_first = at_end ? last_first() : s_first;
    } else if (opening) {
        s_first = 0;
    }
    s_first = s_first < last_first() ? s_first : last_first();
    return true;
}

void view_draw(void)
{
    char s[80];
    snprintf(s, sizeof(s), "%s", s_name);
    draw_cut(FONT_BOLD, s, 26, draw_w() - 230);
    draw_text(FONT_BOLD, s, 26, 0, LEFT, LEFT_X, 24, draw_w() - 230, INK);
    const char *kind = !*s_kind ? "opening" : !strcmp(s_kind, "live") ? "live" : !strcmp(s_kind, "reply") ? "last reply" : "ended";
    if (s_lines > VIEW_ROWS && strcmp(s_kind, "live") != 0) {
        snprintf(s, sizeof(s), "%s, %d/%d", kind, (s_first + STEP - 1) / STEP + 1, (last_first() + STEP - 1) / STEP + 1);
    } else {
        snprintf(s, sizeof(s), "%s%s", kind, s_first < last_first() ? ", further up" : "");
    }
    draw_text(FONT_TEXT, s, 24, 0, RIGHT, draw_w() - LEFT_X, 24, 210, MUTED);
    draw_fill(LEFT_X, 33, draw_w() - 2 * LEFT_X, 1, INK);
    for (int i = 0; i < VIEW_ROWS && s_first + i < s_lines; i++) {
        const char *line = s_line[s_first + i];
        draw_cells(line, strcspn(line, "\n"), LEFT_X, TOP + i * 20, INK);
    }
}

bool view_key(int code)
{
    int by = code == KEY_LEFT_FORWARD || code == KEY_RIGHT_FORWARD ? STEP
           : code == KEY_LEFT_BACK || code == KEY_RIGHT_BACK       ? -STEP
                                                                   : 0;
    int to = s_first + by;
    to = to > last_first() ? last_first() : to < 0 ? 0 : to;
    bool moved = to != s_first;
    s_first = to;
    return moved;
}
