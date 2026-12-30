#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "draw.h"
#include "games.h"
#include "keep.h"
#include "keys.h"

typedef enum { LIST, DINO, BLOCKS } game_t;
typedef enum { PLAYING, PAUSED, OVER, ENOUGH } play_t; // ENOUGH: the session is over

static const char *const NAMES[] = { [LIST] = "Games", [DINO] = "Dino", [BLOCKS] = "Blocks" };
static const char *const HINTS[] = { [DINO] = "Press to jump", [BLOCKS] = "Up turns, press drops" };
#define GAME_COUNT 2

static game_t s_game;
static play_t s_play;
static int s_chosen;
static int s_score, s_best[3];
static bool s_new_best;
static int64_t s_next, s_now; // the next step
static uint32_t s_seed = 1;
static char s_path[128];
static int s_limit;      // minutes for one session, 0 for none
static int64_t s_played; // in this session, in ms
static int64_t s_ticked;
static int s_w = W, s_h = H; // the page

static int random_below(int n)
{
    s_seed ^= s_seed << 13;
    s_seed ^= s_seed >> 17;
    s_seed ^= s_seed << 5;
    return (int)(s_seed % (uint32_t)n);
}

static void save(void)
{
    FILE *f = keep_open(s_path);
    if (f) {
        fprintf(f, "%d %d\n", s_best[DINO], s_best[BLOCKS]);
        keep_close(f, s_path);
    }
}

static void save_best(void)
{
    s_new_best = s_score > s_best[s_game];
    s_best[s_game] = s_new_best ? s_score : s_best[s_game];
    save();
}

static int64_t time_left(void)
{
    return (int64_t)s_limit * 60000 - s_played;
}

static void game_over(void)
{
    s_play = OVER;
    save_best();
    printf("%s over, %d\n", NAMES[s_game], s_score);
}

// --- Dino -----------------------------------------------------------------------------------------

#define DINO_STEP_MS 120
#define GROUND (s_h > s_w ? 560 : 450)
#define DINO_X 70
#define PIXEL 5
#define GRAVITY 15
#define JUMP 52
#define CACTI 3

static const char *const DINO_ART[] = {
    "         #######",
    "         ## ####",
    "         #######",
    "         ####   ",
    "#       ######  ",
    "##     ####     ",
    "###   ######    ",
    "########## #    ",
    " #########      ",
    "  #######       ",
    "   #####        ",
};
static const char *const LEGS_ART[3][3] = {
    { "   ## ##", "   #   #", "   ##  ##" }, // in the air
    { "   ## ##", "   #    ", "   ##   " },
    { "   ## ##", "       #", "       ##" },
};
static const char *const CACTUS_ART[2][10] = {
    { "   ##   ", "#  ##   ", "#  ##  #", "## ##  #", " ####  #", "   ## ##", "   ###  ", "   ##   ", "   ##   ", "   ##   " },
    { " ##     ", " ## #   ", "### #  #", "# ###  #", "# ## # #", " ##  ###", " ##   # ", " ##   # ", " ##   # ", " ##   # " },
};
#define DINO_H ((int)(sizeof(DINO_ART) / sizeof(DINO_ART[0]) + 3) * PIXEL)
#define CACTUS_W (8 * PIXEL)
#define CACTUS_H (10 * PIXEL)

static int s_up, s_rise; // height above the ground, and speed
static int s_steps, s_cloud;
static struct {
    int x, kind;
} s_cactus[CACTI];

static void art(const char *const *rows, int count, int x, int y)
{
    for (int r = 0; r < count; r++) {
        for (int c = 0; rows[r][c]; c++) {
            int left = x + c * PIXEL, right = left + PIXEL;
            left = left < 0 ? 0 : left;
            right = right > s_w ? s_w : right;
            if (rows[r][c] == '#' && left < right) {
                draw_fill(left, y + r * PIXEL, right - left, PIXEL, INK);
            }
        }
    }
}

static int dino_speed(void)
{
    int v = 24 + s_steps / 40;
    return v < 46 ? v : 46;
}

// Far enough behind the last one to land and jump again, at any speed.
static void place_cactus(int i, int after)
{
    s_cactus[i].x = after + dino_speed() * (13 + random_below(14));
    s_cactus[i].kind = random_below(2);
}

static void dino_start(void)
{
    s_up = s_rise = s_steps = s_score = 0;
    s_cloud = 380;
    for (int i = 0; i < CACTI; i++) {
        place_cactus(i, i ? s_cactus[i - 1].x : s_w / 2);
    }
}

static void dino_step(void)
{
    s_steps++;
    s_score = s_steps;
    if (s_up > 0 || s_rise > 0) {
        s_up += s_rise;
        s_rise -= GRAVITY;
        if (s_up <= 0) {
            s_up = s_rise = 0;
        }
    }
    int speed = dino_speed(), last = 0;
    for (int i = 0; i < CACTI; i++) {
        s_cactus[i].x -= speed;
        last = s_cactus[i].x > last ? s_cactus[i].x : last;
    }
    s_cloud = s_cloud < -120 ? s_w + random_below(200) : s_cloud - 4;
    for (int i = 0; i < CACTI; i++) {
        if (s_cactus[i].x < -CACTUS_W) {
            place_cactus(i, last > s_w ? last : s_w);
        }
        // Kinder than it looks: the edges of both may overlap a little.
        int x = s_cactus[i].x;
        if (x + CACTUS_W - 12 > DINO_X + 15 && x + 12 < DINO_X + 60 && s_up < CACTUS_H - 12) {
            game_over();
        }
    }
}

static void dino_draw(void)
{
    char s[32];
    snprintf(s, sizeof(s), "%05d", s_score);
    draw_text(FONT_MONO, s, 40, 0, RIGHT, s_w - 40, GROUND - 310, 200, INK);
    for (int i = 0; i < 3 && s_cloud > -120; i++) { // three flat lines are cloud enough
        int left = s_cloud + (i == 1 ? 0 : i ? 20 : 36), wide = i == 1 ? 110 : i ? 70 : 40;
        int from = left < 0 ? 0 : left, to = left + wide > s_w ? s_w : left + wide;
        if (from < to) {
            draw_fill(from, GROUND - 230 + i * 12, to - from, 4, INK);
        }
    }
    draw_fill(0, GROUND, s_w, 4, INK);
    for (int x = 40 - s_steps * dino_speed() % 120; x < s_w; x += 120) { // stones, so the ground moves
        int from = x < 0 ? 0 : x;
        if (x + 24 > from) {
            draw_fill(from, GROUND + 16, x + 24 > s_w ? s_w - from : x + 24 - from, 4, INK);
        }
    }
    for (int i = 0; i < CACTI; i++) {
        art(CACTUS_ART[s_cactus[i].kind], 10, s_cactus[i].x, GROUND - CACTUS_H);
    }
    int y = GROUND - DINO_H - s_up;
    art(DINO_ART, sizeof(DINO_ART) / sizeof(DINO_ART[0]), DINO_X, y);
    art(LEGS_ART[s_up ? 0 : 1 + s_steps % 2], 3, DINO_X, y + DINO_H - 3 * PIXEL);
}

// --- Blocks ---------------------------------------------------------------------------------------

#define COLS 10
#define ROWS 20
#define CELL (s_h > s_w ? 34 : 28)
#define BOARD_X (s_h > s_w ? 30 : 190)
#define BOARD_Y (s_h > s_w ? 80 : 20)
#define HOLD_MS 260   // before a held button moves the piece again
#define REPEAT_MS 110 // and between those moves

// Each turn of each piece: 16 cells, the top row in the high bits.
static const uint16_t PIECES[7][4] = {
    { 0x0F00, 0x2222, 0x00F0, 0x4444 }, { 0x8E00, 0x6440, 0x0E20, 0x44C0 }, { 0x2E00, 0x4460, 0x0E80, 0xC440 },
    { 0x6600, 0x6600, 0x6600, 0x6600 }, { 0x6C00, 0x4620, 0x06C0, 0x8C40 }, { 0x4E00, 0x4640, 0x0E40, 0x4C40 },
    { 0xC600, 0x2640, 0x0C60, 0x4C80 },
};
static uint8_t s_board[ROWS][COLS];
static int s_piece, s_turn, s_x, s_y, s_after, s_lines;
static uint8_t s_bag[7];
static int s_bag_left;
static int s_held_key;
static int64_t s_repeat_at, s_fall_at;

static bool cell(int piece, int turn, int r, int c)
{
    return PIECES[piece][turn] >> (15 - r * 4 - c) & 1;
}

static bool fits(int turn, int x, int y)
{
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            if (cell(s_piece, turn, r, c) &&
                (x + c < 0 || x + c >= COLS || y + r >= ROWS || (y + r >= 0 && s_board[y + r][x + c]))) {
                return false;
            }
        }
    }
    return true;
}

// Every seven pieces hold each shape once, so none stays away for long.
static int from_bag(void)
{
    if (!s_bag_left) {
        for (int i = 0; i < 7; i++) {
            int at = random_below(i + 1);
            s_bag[i] = s_bag[at];
            s_bag[at] = (uint8_t)i;
        }
        s_bag_left = 7;
    }
    return s_bag[--s_bag_left];
}

static int fall_ms(void)
{
    int ms = 800 - s_lines / 10 * 80;
    return ms > 200 ? ms : 200;
}

static void next_piece(void)
{
    s_piece = s_after;
    s_after = from_bag();
    s_turn = 0;
    s_x = 3;
    s_y = 0;
    s_fall_at = s_now + fall_ms();
    if (!fits(s_turn, s_x, s_y)) {
        game_over();
    }
}

static void blocks_start(void)
{
    memset(s_board, 0, sizeof(s_board));
    s_lines = s_score = s_bag_left = s_held_key = 0;
    s_after = from_bag();
    next_piece();
}

static void land(void)
{
    static const int POINTS[] = { 0, 100, 300, 500, 800 };
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            if (cell(s_piece, s_turn, r, c) && s_y + r >= 0) {
                s_board[s_y + r][s_x + c] = 1;
            }
        }
    }
    int cleared = 0;
    for (int r = ROWS - 1; r >= 0; r--) {
        if (!memchr(s_board[r], 0, COLS)) {
            memmove(s_board[1], s_board[0], (size_t)r * COLS);
            memset(s_board[0], 0, COLS);
            cleared++;
            r++; // the row that came down
        }
    }
    s_score += POINTS[cleared] * (s_lines / 10 + 1);
    s_lines += cleared;
    next_piece();
}

static bool move(int dx, int dy)
{
    bool ok = fits(s_turn, s_x + dx, s_y + dy);
    if (ok) {
        s_x += dx;
        s_y += dy;
    }
    return ok;
}

static void down(void)
{
    s_fall_at = s_now + fall_ms();
    if (!move(0, 1)) {
        land();
    }
}

static void turn(void)
{
    static const int TRY[][2] = { { 0, 0 }, { -1, 0 }, { 1, 0 }, { 0, -1 }, { -2, 0 }, { 2, 0 } };
    int to = (s_turn + 1) % 4;
    for (size_t i = 0; i < sizeof(TRY) / sizeof(TRY[0]); i++) {
        if (fits(to, s_x + TRY[i][0], s_y + TRY[i][1])) {
            s_turn = to;
            s_x += TRY[i][0];
            s_y += TRY[i][1];
            return;
        }
    }
}

static void blocks_key(int code)
{
    if (code == KEY_LEFT_ARROW || code == KEY_RIGHT_ARROW) {
        move(code == KEY_LEFT_ARROW ? -1 : 1, 0);
    } else if (code == KEY_UP_ARROW) {
        turn();
    } else if (code == KEY_DOWN_ARROW) {
        down();
    } else if (code == KEY_PRESS) {
        while (move(0, 1)) {
            s_score += 2;
        }
        land();
    }
    s_held_key = code;
    s_repeat_at = s_now + HOLD_MS;
}

static void brick(int x, int y, int size)
{
    draw_fill(x + 1, y + 1, size - 2, size - 2, INK);
}

static void blocks_draw(void)
{
    char s[24];
    int right = BOARD_X + COLS * CELL, label = right + 28;
    draw_fill(BOARD_X - 4, BOARD_Y, 4, ROWS * CELL + 4, INK);
    draw_fill(right, BOARD_Y, 4, ROWS * CELL + 4, INK);
    draw_fill(BOARD_X - 4, BOARD_Y + ROWS * CELL, COLS * CELL + 8, 4, INK);
    int ghost = s_y;
    while (s_play != OVER && fits(s_turn, s_x, ghost + 1)) {
        ghost++;
    }
    for (int r = 0; r < ROWS; r++) {
        for (int c = 0; c < COLS; c++) {
            int x = BOARD_X + c * CELL, y = BOARD_Y + r * CELL;
            int pr = r - s_y, gr = r - ghost, pc = c - s_x;
            bool in = pc >= 0 && pc < 4;
            if (s_board[r][c] || (in && pr >= 0 && pr < 4 && cell(s_piece, s_turn, pr, pc))) {
                brick(x, y, CELL);
            } else if (s_play != OVER && in && gr >= 0 && gr < 4 && cell(s_piece, s_turn, gr, pc)) {
                draw_fill(x + CELL / 2 - 3, y + CELL / 2 - 3, 6, 6, INK); // where it will land
            }
        }
    }
    draw_text(FONT_TEXT, "Next", 30, 0, LEFT, label, BOARD_Y + 30, 160, INK);
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            if (cell(s_after, 0, r, c)) {
                brick(label + c * 28, BOARD_Y + 50 + r * 28, 28);
            }
        }
    }
    const char *const labels[] = { "Score", "Lines", "Best" };
    int values[] = { s_score, s_lines, s_best[BLOCKS] };
    for (int i = 0; i < 3; i++) {
        snprintf(s, sizeof(s), "%d", values[i]);
        draw_text(FONT_TEXT, labels[i], 30, 0, LEFT, label, BOARD_Y + 210 + i * 110, 160, INK);
        draw_text(FONT_BOLD, s, 48, 0, LEFT, label, BOARD_Y + 258 + i * 110, 170, INK);
    }
}

// --- Both -----------------------------------------------------------------------------------------

void games_open(const char *scores, uint32_t seed)
{
    snprintf(s_path, sizeof(s_path), "%s", scores ? scores : "");
    s_seed = seed ? seed : 1;
    s_best[DINO] = s_best[BLOCKS] = 0;
    FILE *f = *s_path ? fopen(s_path, "r") : NULL;
    if (f) {
        if (fscanf(f, "%d %d", &s_best[DINO], &s_best[BLOCKS]) != 2) {
            fprintf(stderr, "no best scores in %s\n", s_path);
        }
        fclose(f);
    }
}

void games_reset(void)
{
    if (s_game != LIST && s_play != OVER && s_play != ENOUGH) {
        save_best();
    }
    s_game = LIST;
}

void games_session(int minutes)
{
    s_limit = minutes;
    s_played = 0;
}

void games_page(int w, int h)
{
    s_w = w;
    s_h = h;
}

const char *games_name(void)
{
    return NAMES[s_game];
}

static void start(game_t game)
{
    s_game = game;
    s_play = PLAYING;
    s_new_best = false;
    s_next = s_now + 600; // time to see it
    if (game == DINO) {
        dino_start();
    } else {
        blocks_start();
        s_fall_at = s_now + 600 + fall_ms();
    }
    printf("%s\n", NAMES[game]);
}

void games_pause(void)
{
    if (s_game != LIST && s_play == PLAYING) {
        s_play = PAUSED;
    }
}

games_did_t games_key(int code)
{
    if (s_game == LIST) {
        if (code == KEY_BACK_BUTTON) {
            return GAMES_LEAVE;
        }
        if (code == KEY_PRESS && s_limit && time_left() <= 0) {
            return GAMES_STAY; // the list says why
        }
        if (code == KEY_PRESS) {
            start((game_t)(s_chosen + 1));
            return GAMES_CLEAN;
        }
        int to = s_chosen + (code == KEY_DOWN_ARROW) - (code == KEY_UP_ARROW);
        bool moved = to != s_chosen && to >= 0 && to < GAME_COUNT;
        s_chosen = moved ? to : s_chosen;
        return moved ? GAMES_MOVED : GAMES_STAY;
    }
    if (code == KEY_BACK_BUTTON) {
        games_reset();
        return GAMES_CLEAN;
    }
    if (s_play != PLAYING) {
        if (code != KEY_PRESS || s_play == ENOUGH) {
            return GAMES_STAY;
        }
        if (s_play == OVER) {
            start(s_game);
        } else {
            s_play = PLAYING;
            s_next = s_fall_at = s_now + 600;
        }
        return GAMES_CLEAN;
    }
    if (code == KEY_MENU_BUTTON) {
        s_play = PAUSED;
        return GAMES_CLEAN;
    }
    if (s_game == DINO) {
        if (!s_up && code != KEY_DOWN_ARROW) { // any button: there is only one thing to do
            s_rise = JUMP;
        }
        return GAMES_STAY; // the next step shows it
    }
    blocks_key(code);
    return s_play == OVER ? GAMES_CLEAN : GAMES_MOVED;
}

games_did_t games_tick(int64_t now, bool (*held)(int code))
{
    s_now = now;
    if (s_game == LIST || s_play != PLAYING) {
        s_ticked = 0;
        return GAMES_STAY;
    }
    int64_t since = s_ticked ? now - s_ticked : 0;
    s_ticked = now;
    s_played += since > 0 && since < 5000 ? since : 0;
    if (s_limit && time_left() <= 0) {
        s_play = ENOUGH;
        save_best();
        printf("games: time is up\n");
        return GAMES_CLEAN;
    }
    if (now < s_next) {
        return GAMES_STAY;
    }
    if (s_game == DINO) {
        s_next = now + DINO_STEP_MS;
        dino_step();
        return s_play == OVER ? GAMES_CLEAN : GAMES_MOVED;
    }
    s_next = now + 50;
    bool drawn = false;
    if (s_held_key && s_held_key != KEY_UP_ARROW && s_held_key != KEY_PRESS && now >= s_repeat_at) {
        if (held(s_held_key)) {
            int64_t wait = now + REPEAT_MS;
            blocks_key(s_held_key);
            s_repeat_at = wait;
            drawn = true;
        } else {
            s_held_key = 0;
        }
    }
    if (s_play == PLAYING && now >= s_fall_at) {
        down();
        drawn = true;
    }
    return s_play == OVER ? GAMES_CLEAN : drawn ? GAMES_MOVED : GAMES_STAY;
}

int games_wait(int64_t now)
{
    if (s_game == LIST || s_play != PLAYING) {
        return -1;
    }
    return s_next > now ? (int)(s_next - now) : 0;
}

static void list_draw(void)
{
    char s[32];
    draw_text(FONT_BOLD, "Games", 66, 0, LEFT, 40, 84, 400, INK);
    if (s_limit) {
        int left = (int)((time_left() + 59999) / 60000);
        snprintf(s, sizeof(s), left > 0 ? "%d min this session" : "Session over", left);
        draw_text(left > 0 ? FONT_TEXT : FONT_BOLD, s, 30, 0, RIGHT, s_w - 40, 80, 300, left > 0 ? MUTED : INK);
        if (left <= 0) {
            draw_text(FONT_TEXT, "Open Games again for another session", 28, 0, CENTER, s_w / 2, s_h - 32, s_w - 60, MUTED);
        }
    }
    draw_fill(40, 108, s_w - 80, 2, INK);
    for (int i = 0; i < GAME_COUNT; i++) {
        int y = 124 + i * 100;
        bool on = i == s_chosen;
        uint8_t ink = on ? PAPER : INK, soft = on ? PAPER : MUTED;
        if (on) {
            draw_round(20, y + 4, s_w - 40, 92, 18, 0, INK);
        }
        draw_text(on ? FONT_BOLD : FONT_TEXT, NAMES[i + 1], 36, 0, LEFT, 40, y + 45, 300, ink);
        draw_text(FONT_TEXT, HINTS[i + 1], 28, 0, LEFT, 40, y + 81, 360, soft);
        if (s_best[i + 1]) {
            snprintf(s, sizeof(s), "best %d", s_best[i + 1]);
            draw_text(FONT_TEXT, s, 28, 0, RIGHT, s_w - 40, y + 81, 200, soft);
        }
    }
}

static void notice(const char *title, const char *line)
{
    int y = s_h > s_w ? 280 : 150;
    draw_round(s_w / 2 - 240, y, 480, 170, 24, 0, PAPER);
    draw_round(s_w / 2 - 240, y, 480, 170, 24, 4, INK);
    draw_text(FONT_BOLD, title, 56, 0, CENTER, s_w / 2, y + 76, 440, INK);
    draw_text(FONT_TEXT, line, 32, 0, CENTER, s_w / 2, y + 130, 440, INK);
}

void games_draw(void)
{
    char s[48];
    if (s_game == LIST) {
        list_draw();
        return;
    }
    if (s_game == DINO) {
        dino_draw();
    } else {
        blocks_draw();
    }
    if (s_play == PAUSED) {
        notice("Paused", "Press to go on");
    } else if (s_play == ENOUGH) {
        notice("Session over", "Back: leave the game");
    } else if (s_play == OVER) {
        snprintf(s, sizeof(s), s_new_best ? "New best: %d" : "Score: %d", s_score);
        notice(s, "Press to play again");
    } else {
        // The fast mode knows only black and white.
        for (size_t i = 0; i < sizeof(draw_px); i++) {
            draw_px[i] = draw_px[i] < 0x80 ? INK : PAPER;
        }
    }
}
