// Checks the screens at chosen times: build/ui-test <empty folder>. Leaves a picture of each.
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include "dash.h"
#include "draw.h"
#include "files.h"
#include "fb.h"
#include "focus.h"
#include "games.h"
#include "board.h"
#include "config.h"
#include "keys.h"
#include "remind.h"
#include "settings.h"
#include "power.h"
#include "todo.h"
#include "ui.h"

#define AT(h, m) ((time_t)20817 * 86400 + (h) * 3600 + (m) * 60) // 30 Dec 2026, UTC

static int s_failed;
static char s_asked[900];
static const char *s_dir;
static uint8_t s_a[W * H], s_b[W * H];
static char s_fb[300];

static void check(const char *name, bool ok)
{
    printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    s_failed += !ok;
}

static void grab(uint8_t *to)
{
    memcpy(to, draw_px, W * H);
}

static void save(const char *name)
{
    char path[300];
    snprintf(path, sizeof(path), "%s/%s.pgm", s_dir, name);
    FILE *f = fopen(path, "wb");
    fprintf(f, "P5 %d %d 255\n", W, H);
    fwrite(draw_px, 1, W * H, f);
    fclose(f);
}

static void battery(const char *path, int percent)
{
    FILE *f = fopen(path, "w");
    fprintf(f, "%d\n", percent);
    fclose(f);
}

// A stand-in for KOReader: notes how it was asked to open, draws nothing, and ends with the
// code written to `done`.
static void put(const char *name, const char *text)
{
    char path[300];
    snprintf(path, sizeof(path), "%s/%s", s_dir, name);
    FILE *f = fopen(path, "w");
    fputs(text, f);
    fclose(f);
}

#define LAST "Pride and Prejudice - Jane Austen.epub"

// What KOReader keeps about a book.
static void write_notes(const char *name, const char *percent, time_t when)
{
    char path[400], text[200];
    snprintf(path, sizeof(path), "%s/books/%s", s_dir, name);
    *strrchr(path, '/') = 0;
    mkdir(path, 0755);
    snprintf(path, sizeof(path), "books/%s", name);
    snprintf(text, sizeof(text), "return {\n    [\"doc_pages\"] = 557,\n    [\"percent_finished\"] = %s,\n    [\"stats\"] = {\n        [\"authors\"] = \"Bram Stoker\\\nSomebody\",\n    },\n}\n", percent);
    put(path, text);
    snprintf(path, sizeof(path), "%s/books/%s", s_dir, name);
    utimes(path, (struct timeval[]) { { .tv_sec = when }, { .tv_sec = when } });
}

static void put_book(const char *name, time_t when)
{
    char path[400];
    snprintf(path, sizeof(path), "books/%s", name);
    put(path, "x");
    snprintf(path, sizeof(path), "%s/books/%s", s_dir, name);
    utimes(path, (struct timeval[]) { { .tv_sec = when }, { .tv_sec = when } });
}

static bool opened_with(const char *want)
{
    char path[300], got[100] = "";
    snprintf(path, sizeof(path), "%s/opened", s_dir);
    for (int i = 0; i < 100 && !*got; i++) {
        usleep(20000);
        FILE *f = fopen(path, "r");
        if (f) {
            if (!fgets(got, sizeof(got), f)) {
                *got = 0;
            }
            got[strcspn(got, "\n")] = 0;
            fclose(f);
        }
    }
    unlink(path);
    return !strcmp(got, want);
}

static void set_file(const char *name, const char *text, char *path, size_t size)
{
    snprintf(path, size, "%s/%s", s_dir, name);
    put(name, text);
}

// Ends the stand-in and lets the screens notice.
static void end_reader(const char *code, int64_t now, time_t wall)
{
    memset(draw_px, 0x55, W * H);
    put("done", code);
    for (int i = 0; i < 150 && draw_px[0] == 0x55; i++) {
        usleep(20000);
        ui_tick(now, wall);
    }
}

static void on_ask(const char *what)
{
    snprintf(s_asked, sizeof(s_asked), "%s", what);
}

static bool asked(const char *what)
{
    bool same = !strcmp(s_asked, what);
    *s_asked = 0;
    return same;
}

#define HOME_LINE "time\t1\nhome\t2 working, 1 your turn\n"
#define ONE "claude\tworking\tWrite the release notes\tgarden\t11\n"
#define OTHER "claude\tyour turn\tFix the login test\twebsite\t22\n"
#define TWO ONE OTHER
#define FOLDERS "start\trecipes\t\nstart\twebsite\ton your phone\nstart\tgarden\tstarting\nstart\tnotes\t!see the Mac\n"

static void turn_until(int quarters)
{
    for (int i = 0; i < 4 && ui_turn() != quarters; i++) {
        ui_type("turn");
    }
}

// From any place to an app: so many icons further than the last one.
static void open_icon(int number)
{
    ui_key(KEY_HOME_BUTTON);
    ui_key(KEY_DOWN_ARROW);
    for (int i = 0; i < number; i++) {
        ui_key(KEY_RIGHT_ARROW);
    }
    ui_key(KEY_PRESS);
}

// From the Claude page with session 22 chosen, and back to it.
static void view(void)
{
    static uint8_t page[W * H], first[W * H];
    char text[16000] = "view\t22\tlive\n";
    grab(page);
    ui_key(KEY_PRESS);
    save("view-opening");
    check("Press opens the session", asked("view 22") && memcmp(page, draw_px, W * H) != 0);
    grab(first);
    ui_mac("view\t11\tlive\nanother session\n");
    ui_mac(HOME_LINE OTHER ONE FOLDERS);
    check("other news does not disturb it", !memcmp(first, draw_px, W * H));
    for (int i = 0; i < 40; i++) {
        snprintf(text + strlen(text), sizeof(text) - strlen(text), "%s line %d \u2500\u2500\u256e \u276f \u25cf \u20ac and some words%s",
                 i % 2 ? "\u2502  " : "\u2588\u2588 ", i + 1, i < 39 ? "\n" : "");
    }
    ui_mac(text);
    save("view-live");
    grab(first);
    ui_mac(text);
    check("the same screen draws nothing new", !memcmp(first, draw_px, W * H));
    ui_key(KEY_LEFT_BACK);
    save("view-live-up");
    grab(s_b);
    check("the page buttons look further up", memcmp(first, s_b, W * H) != 0);
    snprintf(text + strlen(text), sizeof(text) - strlen(text), "\nline 41");
    ui_mac(text);
    check("and new lines do not pull it down", !memcmp(s_b, draw_px, W * H));
    ui_key(KEY_RIGHT_FORWARD);
    ui_key(KEY_RIGHT_FORWARD);
    save("view-live-end");
    ui_mac("view\t22\tgone\nThis session has ended.");
    save("view-gone");
    ui_mac(HOME_LINE TWO FOLDERS);
    ui_key(KEY_BACK_BUTTON);
    check("Back returns to the list", asked("view") && !memcmp(page, draw_px, W * H));

    ui_key(KEY_PRESS);
    text[0] = 0;
    strcpy(text, "view\t22\treply\n");
    for (int i = 0; i < 60; i++) {
        snprintf(text + strlen(text), sizeof(text) - strlen(text), "%d. A reply is read from its start.\n", i + 1);
    }
    ui_mac(text);
    save("view-reply");
    ui_key(KEY_RIGHT_FORWARD);
    save("view-reply-2");
    ui_key(KEY_HOME_BUTTON);
    check("Home leaves it", asked("view"));
    ui_key(KEY_PRESS);
    ui_key(KEY_DOWN_ARROW);
    ui_key(KEY_PRESS);
    asked("");
    ui_mac(NULL);
    check("a Mac that goes away closes it", asked(""));
    ui_mac(HOME_LINE TWO FOLDERS);
    check("and its return shows the list", !memcmp(page, draw_px, W * H));
}

#define TODOS "todos\ntodo\tp2\tDraft the talk\tWork\t4\ntodo\to1\tReply to the bank\tPersonal\t2\n" \
              "todo\to0\tBook the dentist, and ask about the bill from last time\tPersonal\t7\ntodo\td3\tPay the rent\tPersonal\t1\n"

static char s_heard[400];
static void on_tell(const char *what)
{
    snprintf(s_heard + strlen(s_heard), sizeof(s_heard) - strlen(s_heard), "%s;", what);
}

static bool heard(const char *what)
{
    bool same = !strcmp(s_heard, what);
    if (!same) {
        printf("heard: %s\n", s_heard);
    }
    *s_heard = 0;
    return same;
}

// Ends on Home, with the Mac away and an empty todo.
static void todo(ui_config_t config)
{
    char path[300], other[W];
    static uint8_t page[W * H];
    snprintf(path, sizeof(path), "%s/todo", s_dir);
    config.todo = path;
    config.ask = on_tell;
    unlink(path);
    ui_init(&config, 0, AT(13, 6));
    grab(s_a);
    ui_mac(HOME_LINE TWO FOLDERS TODOS);
    save("home-todo");
    check("Home shows what is in progress", memcmp(s_a, draw_px, W * H) != 0);
    ui_mac(HOME_LINE TWO FOLDERS "todos\ntodo\to1\tReply to the bank\tPersonal\t2\n");
    save("home-todo-next");
    ui_mac(HOME_LINE TWO FOLDERS TODOS);

    open_icon(1);
    save("todo");
    grab(page);
    ui_key(KEY_DOWN_ARROW);
    ui_key(KEY_PRESS);
    save("todo-ticked");
    check("Press ticks a task", heard("todo 2 d;"));
    grab(s_a);
    ui_mac(HOME_LINE TWO FOLDERS TODOS);
    check("and it stays ticked until the Mac knows", !memcmp(s_a, draw_px, W * H) && heard("todo 2 d;"));
    ui_mac(HOME_LINE TWO FOLDERS "todos\ntodo\tp2\tDraft the talk\tWork\t4\ntodo\to0\tBook the dentist\tPersonal\t7\n"
                                 "todo\td1\tReply to the bank\tPersonal\t2\n");
    save("todo-moved");
    check("then nothing is sent again", heard(""));
    ui_key(KEY_MENU_BUTTON);
    for (int i = 0; i < 3; i++) {
        ui_key(KEY_DOWN_ARROW);
    }
    save("task-menu");
    ui_key(KEY_PRESS);
    check("the choice is now on the next task, and Menu can start it", heard("todo 7 p;"));
    ui_key(KEY_MENU_BUTTON);
    for (int i = 0; i < 3; i++) {
        ui_key(KEY_DOWN_ARROW);
    }
    ui_key(KEY_PRESS);
    check("and stop it", heard("todo 7 o;"));
    ui_mac("time\t9\nhome\t!cannot read sessions\n");
    heard("todo 7 o;");
    grab(s_b);

    ui_mac(NULL);
    check("the todo stays when the Mac goes", !memcmp(s_b, draw_px, W * H));
    ui_key(KEY_PRESS);
    ui_key(KEY_UP_ARROW);
    ui_key(KEY_PRESS);
    ui_key(KEY_PRESS);
    grab(s_b);
    heard("todo 7 d;todo 7 d;todo 4 d;todo 7 d;todo 4 o;");
    ui_key(KEY_LEFT_FORWARD);
    check("the todo has one page", !memcmp(s_b, draw_px, W * H));
    ui_key(KEY_HOME_BUTTON);
    save("home-todo-away");
    open_icon(2); // two further than the todo
    save("dash-claude-away");
    ui_key(KEY_PRESS);
    check("the Mac's own pages ask nothing then", heard(""));

    ui_init(&config, 0, AT(13, 6)); // a restart
    open_icon(1);
    save("todo-restarted");
    check("the todo survives a restart", !memcmp(s_b, draw_px, W * H) && heard(""));
    ui_mac(HOME_LINE TWO FOLDERS "todos\ntodo\tp2\tDraft the talk\tWork\t4\ntodo\to0\tBook the dentist\tPersonal\t7\n");
    check("and the Mac hears what it missed", heard("todo 7 d;todo 4 o;"));
    ui_mac(HOME_LINE TWO FOLDERS "todos\ntodo\to2\tDraft the talk\tWork\t4\n");
    check("a task deleted on the Mac is forgotten", heard(""));

    memset(other, 'x', sizeof(other));
    static char many[TODO_MAX * 400] = "time\t1\nhome\tnothing running\ntodos\n";
    for (int i = 0; i < TODO_MAX + 5; i++) {
        snprintf(many + strlen(many), sizeof(many) - strlen(many), "todo\to%d\t%.*s %d\tPersonal\t%d\n", i % 5, 150, other, i, i + 100);
    }
    ui_mac(many);
    save("todo-many");
    ui_mac(HOME_LINE "todos\n");
    save("todo-empty");
    grab(s_a);
    ui_key(KEY_PRESS);
    ui_key(KEY_MENU_BUTTON);
    check("an empty todo has nothing to press", heard(""));
    ui_key(KEY_RIGHT_ARROW);
    save("todo-empty-new");
    check("but Right writes the first task", memcmp(s_a, draw_px, W * H) != 0);
    ui_key(KEY_BACK_BUTTON);
    check("and Back leaves it", !memcmp(s_a, draw_px, W * H) && !strcmp(ui_where(), "Todo"));
    ui_mac(NULL);
    ui_key(KEY_HOME_BUTTON);
}

static int s_pressed;
static void on_press(int code)
{
    s_pressed = code;
}

static bool black_and_white(void)
{
    for (int i = 0; i < W * H; i++) {
        if (draw_px[i] != INK && draw_px[i] != PAPER) {
            return false;
        }
    }
    return true;
}

static void dash(ui_config_t config)
{
    ui_init(&config, 0, AT(13, 6));
    ui_tick(0, AT(13, 6));
    grab(s_a);
    ui_mac(HOME_LINE TWO FOLDERS);
    save("home-mac");
    grab(s_b);
    check("Home shows the Claude line", memcmp(s_a, s_b, W * H) != 0);
    ui_mac("time\t2\nhome\t2 working, 1 your turn\n" TWO FOLDERS);
    check("the same news draws nothing new", !memcmp(s_b, draw_px, W * H));
    ui_mac(HOME_LINE ONE "claude\t!needs you\tFix the login test\twebsite\t22\n" FOLDERS);
    save("home-needs-you");
    check("a session that needs you shows on Home", memcmp(s_b, draw_px, W * H) != 0);
    ui_mac(HOME_LINE TWO FOLDERS);

    open_icon(3);
    check("the fourth icon opens Claude", !strcmp(ui_where(), "Claude"));
    save("dash-claude");
    grab(s_a);
    ui_key(KEY_UP_ARROW);
    check("the choice stops at the top", !memcmp(s_a, draw_px, W * H));
    ui_key(KEY_DOWN_ARROW);
    grab(s_b);
    check("Down chooses the next session", memcmp(s_a, s_b, W * H) != 0);
    ui_key(KEY_DOWN_ARROW);
    check("and stops at the last", !memcmp(s_b, draw_px, W * H));
    ui_mac(HOME_LINE OTHER ONE FOLDERS);
    ui_key(KEY_UP_ARROW);
    ui_key(KEY_UP_ARROW);
    ui_key(KEY_DOWN_ARROW);
    ui_mac(HOME_LINE TWO FOLDERS);
    check("the choice follows its session", !memcmp(s_a, draw_px, W * H));
    ui_key(KEY_DOWN_ARROW);
    view();
    ui_mac("time\t3\nhome\t1 working\n" ONE FOLDERS);
    save("dash-one");
    check("a session that ends leaves the list", memcmp(s_b, draw_px, W * H) != 0);
    ui_mac("time\t3\nhome\tnothing running\n" FOLDERS);
    save("dash-none");

    char many[8192] = "time\t4\nhome\t!1 needs you, 11 working\n";
    for (int i = 0; i < 40; i++) {
        snprintf(many + strlen(many), sizeof(many) - strlen(many),
                 "claude\t%s\tSession %d with quite a long name that cannot fit on the line\tquant-research-lab\t%d\n",
                 i ? "working" : "!needs you", i + 1, 100 + i);
    }
    ui_mac(many);
    save("dash-many");
    for (int i = 0; i < 7; i++) {
        ui_key(KEY_DOWN_ARROW);
    }
    save("dash-many-down");
    for (int i = 0; i < 60; i++) {
        ui_key(KEY_DOWN_ARROW);
    }
    save("dash-many-end");
    ui_mac(HOME_LINE TWO FOLDERS);
    grab(s_b);
    ui_key(KEY_UP_ARROW);
    check("a list that shrinks keeps a choice", !memcmp(s_a, draw_px, W * H));

    ui_key(KEY_RIGHT_FORWARD);
    save("dash-start");
    grab(s_a);
    ui_key(KEY_DOWN_ARROW);
    ui_key(KEY_DOWN_ARROW);
    save("dash-start-3");
    ui_key(KEY_PRESS);
    check("Press asks for the chosen folder", asked("start 3"));
    ui_key(KEY_LEFT_BACK);
    ui_key(KEY_RIGHT_ARROW);
    ui_key(KEY_UP_ARROW);
    ui_key(KEY_UP_ARROW);
    check("the pages turn both ways", !memcmp(s_a, draw_px, W * H));
    ui_mac(NULL);
    save("dash-asleep");
    check("Claude says when the Mac is away", memcmp(s_a, draw_px, W * H) != 0);
    ui_key(KEY_PRESS);
    check("and then asks nothing of it", asked(""));
    ui_key(KEY_BACK_BUTTON);
    save("home-asleep");
}

static bool s_down;
static bool on_held(int code)
{
    (void)code;
    return s_down;
}

// Plays Dino without ever jumping, or jumping at a steady beat. Returns the steps it lasted.
static int dino(int64_t *now, int every)
{
    int steps = 0;
    for (; games_wait(*now) >= 0 && steps < 5000; steps++) {
        *now += 120;
        if (every && steps % every == 0) {
            games_key(KEY_PRESS);
        }
        games_tick(*now, on_held);
    }
    return steps;
}

// Leaves the games at their list.
static void games(void)
{
    char path[300];
    int64_t now = 1000000;
    snprintf(path, sizeof(path), "%s/scores", s_dir);
    unlink(path);
    games_open(path, 7);
    games_reset();
    games_page(W, H);
    draw_clear();
    games_draw();
    save("games");
    check("Back leaves the list", games_key(KEY_BACK_BUTTON) == GAMES_LEAVE);
    check("nothing moves on the list", games_wait(now) < 0);
    games_tick(now, on_held);
    games_key(KEY_UP_ARROW); // the list remembers what was played last
    games_key(KEY_PRESS);
    for (int i = 0; i < 12; i++) {
        games_tick(now += 700, on_held);
    }
    games_key(KEY_UP_ARROW);
    games_tick(now += 120, on_held);
    games_tick(now += 120, on_held);
    draw_clear();
    games_draw();
    save("dino");
    check("a game is only black and white", black_and_white() && !strcmp(games_name(), "Dino"));
    games_pause();
    check("a pause stops it", games_wait(now) < 0 && games_tick(now + 5000, on_held) == GAMES_STAY);
    games_key(KEY_PRESS);
    int still = dino(&now, 0);
    draw_clear();
    games_draw();
    save("dino-over");
    check("a dino that never jumps meets a cactus", still < 200);

    // Someone who looks: jump when a cactus is near, by trying both on what the picture shows.
    games_key(KEY_PRESS);
    int steps = 0;
    for (; games_wait(now) >= 0 && steps < 1500; steps++) {
        draw_clear();
        games_draw();
        bool near = false;
        for (int x = 150; x < 215 && !near; x++) {
            near = draw_px[(560 - 20) * W + x] == INK;
        }
        if (near) {
            games_key(KEY_PRESS);
        }
        games_tick(now += 120, on_held);
    }
    printf("dino lasted %d steps\n", steps);
    check("one that jumps in time gets far, so every gap can be cleared", steps > 600);
    games_reset();

    games_key(KEY_DOWN_ARROW);
    games_key(KEY_PRESS);
    check("Blocks starts", !strcmp(games_name(), "Blocks"));
    for (int i = 0; i < 6; i++) {
        for (int k = 0; k < i * 2 % 7; k++) {
            games_key(i % 2 ? KEY_LEFT_ARROW : KEY_RIGHT_ARROW);
        }
        games_key(KEY_UP_ARROW);
        games_key(KEY_PRESS);
        games_tick(now += 50, on_held);
    }
    draw_clear();
    games_draw();
    save("blocks");
    check("it is only black and white too", black_and_white());
    grab(s_a);
    s_down = true;
    games_tick(now += 700, on_held);
    games_key(KEY_LEFT_ARROW);
    for (int i = 0; i < 12; i++) {
        games_tick(now += 60, on_held);
    }
    s_down = false;
    draw_clear();
    games_draw();
    save("blocks-held");
    check("a held button moves the piece along", memcmp(s_a, draw_px, W * H) != 0);

    games_reset();
    games_session(2);
    draw_clear();
    games_draw();
    save("games-session");
    games_key(KEY_PRESS);
    for (int i = 0; i < 1190; i++) {
        games_tick(now += 100, on_held);
        if (games_wait(now) < 0) {
            games_key(KEY_PRESS);
        }
    }
    bool still_on = games_wait(now) >= 0;
    for (int i = 0; i < 40; i++) {
        games_tick(now += 100, on_held);
    }
    draw_clear();
    games_draw();
    save("games-over");
    check("a session ends after its minutes", still_on && games_wait(now) < 0 && games_key(KEY_PRESS) == GAMES_STAY);
    games_key(KEY_BACK_BUTTON);
    draw_clear();
    games_draw();
    save("games-no-time");
    check("nothing starts then", games_key(KEY_PRESS) == GAMES_STAY && !strcmp(games_name(), "Games"));
    games_session(0);
    check("a new session does", games_key(KEY_PRESS) == GAMES_CLEAN && games_wait(now) >= 0);
    games_reset();
    games_key(KEY_DOWN_ARROW);
    games_key(KEY_PRESS);

    // Any buttons in any order, thousands of times, in both games: the checks built into this
    // program stop it at the first wrong index.
    static const int KEYS[] = { KEY_LEFT_ARROW, KEY_RIGHT_ARROW, KEY_UP_ARROW, KEY_DOWN_ARROW, KEY_PRESS, KEY_MENU_BUTTON };
    unsigned dice = 12345;
    int overs = 0;
    for (int i = 0; i < 60000; i++) {
        dice = dice * 1103515245u + 12345u;
        games_key(KEYS[(dice >> 16) % 6]);
        games_tick(now += 40 + (dice >> 20) % 300, on_held);
        overs += games_wait(now) < 0;
        if (i % 997 == 0) {
            draw_clear();
            games_draw();
        }
        if (i == 40000) {
            games_key(KEY_BACK_BUTTON);
            games_key(KEY_UP_ARROW);
            games_key(KEY_PRESS);
        }
    }
    check("random play breaks nothing", overs > 0);
    games_reset();
    games_open(path, 7);
    draw_clear();
    games_draw();
    save("games-best");
    FILE *f = fopen(path, "r");
    int best_dino = 0, best_blocks = 0;
    int got = f ? fscanf(f, "%d %d", &best_dino, &best_blocks) : 0;
    if (f) {
        fclose(f);
    }
    check("the best scores are kept", got == 2 && best_dino > 600 && best_blocks > 0);
}

static void type(const char *text)
{
    for (; *text; text++) {
        ui_type((char[2]) { *text, 0 });
    }
}

// A keyboard, with the Mac away and then back.
static void typing(ui_config_t config)
{
    char path[700], copy[300];
    snprintf(copy, sizeof(copy), "%s/todo-typed", s_dir);
    unlink(copy);
    config.todo = copy;
    config.ask = on_tell;
    config.press = on_press;
    ui_init(&config, 0, AT(13, 6));
    *s_heard = 0;
    ui_type("down");
    ui_type("right");
    ui_type("right");
    ui_type("right");
    ui_type("enter");
    check("arrows and Enter walk the screens", !strcmp(ui_where(), "Claude"));
    ui_type("esc");
    check("Esc goes back", !strcmp(ui_where(), "Home"));
    ui_type("g");
    check("a letter opens an app", !strcmp(ui_where(), "Games"));
    ui_type("n");
    save("typing-empty");
    check("n starts a task from anywhere", !strcmp(ui_where(), "Todo"));
    type(" Call the bank #personal");
    ui_type("back");
    save("typing");
    type("l");
    ui_type("left"); // means nothing here
    type("h");
    check("letters are text now, not shortcuts", !strcmp(ui_where(), "Todo"));
    ui_type("back");
    ui_type("enter");
    save("typing-added");
    char key[12] = "";
    const todo_t *t = todo_next();
    if (t) {
        snprintf(key, sizeof(key), "%s", t->id);
    }
    snprintf(path, sizeof(path), "todonew %s Call the bank #personal;", key);
    check("Enter adds it, also with the Mac away", t && !strcmp(t->title, "Call the bank #personal") && heard(path));
    type("Second");
    ui_type("esc");
    check("Esc drops what was typed", todo_open_count() == 1 && !strcmp(ui_where(), "Todo"));
    ui_type("enter");
    check("a new task cannot be ticked before the Mac has it", heard(path));

    ui_init(&config, 0, AT(13, 6));
    check("it survives a restart", todo_open_count() == 1);
    ui_mac(HOME_LINE TWO FOLDERS "todos\ntodo\to1\tReply\tWork\t2\n");
    check("and is told when the Mac is back", heard(path) && todo_open_count() == 2);
    snprintf(path, sizeof(path), HOME_LINE TWO FOLDERS "todos\nhas\t%s\ntodo\to1\tReply\tWork\t2\ntodo\to0\tCall the bank\tPersonal\t3\n", key);
    ui_mac(path);
    check("then it has its place, once", heard("") && todo_open_count() == 2 && !strcmp(todo_at(1)->id, "3"));
    ui_type("n");
    for (int i = 0; i < 200; i++) {
        ui_type("W");
    }
    save("typing-long");
    ui_type("home");
    check("Home leaves a half typed task", !strcmp(ui_where(), "Home") && todo_open_count() == 2);
    ui_type("n");
    for (int i = 0; i < 200; i++) {
        ui_type("W");
    }
    ui_type("enter");
    check("a very long task is cut, not lost", todo_open_count() == 3 && strlen(todo_at(0)->title) == 76);
    ui_type("esc");
    ui_type("b");
    opened_with(LAST);
    ui_type("pgdn");
    check("in a book the keyboard presses the Kindle's buttons", s_pressed == KEY_LEFT_FORWARD);
    s_pressed = 0;
    ui_type("x");
    check("and other letters do nothing", s_pressed == 0);
    end_reader("0", 0, AT(13, 6));
}

static void dock(ui_config_t config)
{
    ui_init(&config, 0, AT(13, 6));
    ui_mac(HOME_LINE TWO FOLDERS TODOS);
    grab(s_a);
    ui_key(KEY_UP_ARROW);
    save("home-clock");
    grab(s_b);
    ui_key(KEY_UP_ARROW);
    ui_key(KEY_LEFT_ARROW);
    check("Up chooses the clock, and only Down leaves it", memcmp(s_a, s_b, W * H) != 0 && !memcmp(s_b, draw_px, W * H));
    ui_key(KEY_DOWN_ARROW);
    check("Down goes back to the same icon", !memcmp(s_a, draw_px, W * H));
    ui_key(KEY_UP_ARROW);
    ui_key(KEY_PRESS);
    save("dock");
    check("Press on the clock opens the Dock", !strcmp(ui_where(), "Dock") && ui_turn() == 0);
    grab(s_a);
    ui_mac(HOME_LINE TWO FOLDERS TODOS);
    check("the same news draws nothing new", !memcmp(s_a, draw_px, W * H));
    ui_tick(60000, AT(13, 7));
    check("its clock moves", memcmp(s_a, draw_px, W * H) != 0);
    ui_mac(HOME_LINE "claude\t!needs you\tA\tb\t1\nclaude\tworking\tA\tb\t2\nclaude\tworking\tA\tb\t3\nclaude\tyour turn\tA\tb\t4\nclaude\tidle\tA\tb\t5\n" TODOS);
    save("dock-busy");
    check("it counts the sessions that need you", dash_needs() == 1);
    ui_key(KEY_MENU_BUTTON);
    save("dock-turned");
    check("Menu turns it on its side", !strcmp(ui_where(), "Dock") && ui_turn() == 1);
    ui_key(KEY_MENU_BUTTON);
    save("dock-turned-2");
    ui_key(KEY_MENU_BUTTON);
    save("dock-turned-3");
    check("then on its head and its other side", ui_turn() == 3);
    ui_key(KEY_MENU_BUTTON);
    check("and back", ui_turn() == 0);
    ui_mac(NULL);
    save("dock-away");
    ui_key(KEY_KEYBOARD);
    check("Keyboard still opens the book", opened_with(LAST));
    ui_key(KEY_KEYBOARD);
    end_reader("0", 0, AT(13, 6));
    check("and comes back to the Dock", !strcmp(ui_where(), "Dock"));
    grab(s_a);
    ui_key(KEY_LEFT_ARROW);
    check("any button leaves it, for Home", !strcmp(ui_where(), "Home"));
}

// The titles in the order of the list, as their first letters.
static bool order(const char *want)
{
    char have[TODO_MAX + 1] = "";
    for (int i = 0; i < todo_count(); i++) {
        have[i] = *todo_at(i)->title;
        have[i + 1] = 0;
    }
    if (strcmp(have, want) != 0) {
        printf("order %s, not %s\n", have, want);
    }
    return !strcmp(have, want);
}

// Opens Menu on the chosen row and presses the row that is `down` further.
static void menu_row(int down)
{
    ui_key(KEY_MENU_BUTTON);
    while (down--) {
        ui_key(KEY_DOWN_ARROW);
    }
    ui_key(KEY_PRESS);
}

#define ALPHA HOME_LINE "todos\ntodo\to1\tAlpha\tWork\t1\n"
#define BCD "todo\to1\tBeta\tWork\t2\ntodo\to2\tCedar\tWork\t3\ntodo\td0\tDone\tWork\t4\n"

// Deleting, moving, and a reminder for a task.
static void tasks(ui_config_t config)
{
    char path[300], bells[300];
    snprintf(path, sizeof(path), "%s/tasks", s_dir);
    snprintf(bells, sizeof(bells), "%s/task-bells", s_dir);
    unlink(path);
    unlink(bells);
    config.todo = path;
    config.remind = bells;
    config.ask = on_tell;
    const int64_t M = 60000;
    int64_t now = 0;
    *s_heard = 0;
    ui_init(&config, now, AT(13, 0));
    ui_mac(ALPHA BCD);
    ui_type("t");

    // Deleting asks first
    ui_key(KEY_LEFT_ARROW);
    save("todo-delete");
    check("Left asks first", order("ABCD") && heard(""));
    ui_key(KEY_DOWN_ARROW);
    ui_key(KEY_UP_ARROW);
    ui_key(KEY_LEFT_ARROW);
    check("any other button calls it off", order("ABCD") && heard(""));
    ui_key(KEY_LEFT_ARROW);
    check("Left again deletes", order("BCD") && heard("todo 1 x;"));
    ui_mac(ALPHA BCD);
    check("it stays away until the Mac knows", order("BCD") && heard("todo 1 x;"));
    ui_mac(HOME_LINE "todos\n" BCD);
    check("then nothing is sent again", order("BCD") && heard(""));
    ui_mac(ALPHA BCD); // Alpha again, for the rest

    // Moving
    ui_key(KEY_HOME_BUTTON);
    ui_type("t");
    menu_row(4);
    save("todo-moving");
    ui_key(KEY_DOWN_ARROW);
    check("Down carries it", order("BACD") && heard(""));
    ui_mac(ALPHA BCD);
    check("news from the Mac does not put it back", order("BACD") && heard("todomove 1 2;"));
    ui_key(KEY_DOWN_ARROW);
    ui_key(KEY_DOWN_ARROW);
    save("todo-carried");
    check("never past what is done", order("BCAD") && heard(""));
    ui_key(KEY_PRESS);
    check("Press leaves it there", heard("todomove 1 3;") && !dash_moving());
    ui_key(KEY_DOWN_ARROW);
    check("and the arrows only choose again", order("BCAD") && heard(""));
    ui_key(KEY_UP_ARROW); // on Alpha
    ui_key(KEY_UP_ARROW); // on Cedar
    menu_row(4);
    ui_key(KEY_UP_ARROW);
    ui_key(KEY_BACK_BUTTON);
    check("a second one, and Back leaves it there too", order("CBAD") && heard("todomove 3 0;todomove 1 2;") && !strcmp(ui_where(), "Todo"));
    ui_mac(HOME_LINE "todos\ntodo\to2\tCedar\tWork\t3\n" "todo\to1\tAlpha\tWork\t1\ntodo\to1\tBeta\tWork\t2\ntodo\td0\tDone\tWork\t4\n");
    check("one that is there is not sent again", order("CBAD") && heard("todomove 1 2;"));
    ui_init(&config, now, AT(13, 0));
    ui_mac(ALPHA BCD);
    check("a move survives a restart", order("BACD") && heard("todomove 1 2;"));
    ui_mac(HOME_LINE "todos\ntodo\to2\tCedar\tWork\t3\ntodo\to1\tAlpha\tWork\t1\n");
    check("without the task before it, it stays where the Mac has it", order("CA") && heard(""));
    ui_mac(ALPHA BCD);
    ui_type("t");
    menu_row(4);
    ui_key(KEY_DOWN_ARROW);
    ui_mac(HOME_LINE "todos\n" BCD);
    ui_key(KEY_DOWN_ARROW);
    check("a task that the Mac deleted moves nothing", order("BCD") && !dash_moving());
    *s_heard = 0;

    // A reminder: minutes, hours and days
    ui_mac(ALPHA BCD);
    ui_key(KEY_HOME_BUTTON);
    ui_type("t");
    ui_key(KEY_MENU_BUTTON);
    save("task-remind");
    check("Menu alone sets nothing", remind_count() == 0);
    ui_key(KEY_LEFT_ARROW); // 25 minutes
    ui_key(KEY_DOWN_ARROW);
    ui_key(KEY_RIGHT_ARROW); // and an hour
    save("task-remind-hour");
    ui_key(KEY_PRESS);
    save("todo-bell");
    check("a task gets a reminder", remind_count() == 1 && remind_at(0)->at == AT(14, 25) && !strcmp(remind_at(0)->task, "1") && heard("reminders;"));
    check("and stays one row", todo_count() == 4);
    ui_key(KEY_MENU_BUTTON);
    ui_key(KEY_DOWN_ARROW);
    ui_key(KEY_DOWN_ARROW);
    ui_key(KEY_RIGHT_ARROW);
    ui_key(KEY_RIGHT_ARROW); // two days and 30 minutes
    ui_key(KEY_PRESS);
    check("a new one takes its place", remind_count() == 1 && remind_at(0)->at == AT(13, 30) + 2 * 86400);
    menu_row(5);
    check("and it can be taken away", remind_count() == 0);
    ui_key(KEY_MENU_BUTTON);
    ui_key(KEY_LEFT_ARROW);
    for (int i = 0; i < 5; i++) {
        ui_key(KEY_LEFT_ARROW);
    }
    ui_key(KEY_PRESS);
    check("nothing in no time", remind_count() == 0);
    ui_key(KEY_BACK_BUTTON);
    check("Back leaves the page, not the list", !strcmp(ui_where(), "Todo"));

    // The last half hour stands at the edge
    ui_key(KEY_MENU_BUTTON);
    ui_key(KEY_RIGHT_ARROW);
    ui_key(KEY_PRESS); // 35 minutes: 13:35
    ui_key(KEY_HOME_BUTTON);
    check("not before the last half hour", !remind_soon(AT(13, 4) + 59));
    ui_tick(now += 4 * M, AT(13, 4));
    save("home-not-soon");
    ui_tick(now += M, AT(13, 5));
    save("home-soon");
    ui_type("t");
    ui_key(KEY_MENU_BUTTON);
    save("task-menu-soon");
    turn_until(1);
    save("task-menu-turned");
    turn_until(0);
    ui_type("h");
    check("in the last half hour it shows", remind_soon(AT(13, 5)) && remind_soon(AT(13, 34)));
    ui_type("d");
    save("dock-soon");
    ui_type("t");
    ui_mac(HOME_LINE "todos\n" BCD);
    check("a task that is gone rings no more", remind_count() == 0);
    ui_mac(ALPHA BCD);
    ui_type("h");
    ui_type("t");
    ui_key(KEY_MENU_BUTTON);
    ui_mac(HOME_LINE "todos\n" BCD);
    ui_key(KEY_PRESS);
    check("Menu never lands on another task", remind_count() == 0 && todo_count() == 3);

    // When it rings: done, later, or only quiet
    ui_mac(ALPHA BCD);
    ui_type("h");
    ui_type("t");
    menu_row(0); // 13:35
    ui_type("h");
    *s_heard = 0;
    ui_tick(now += 30 * M, AT(13, 35));
    save("task-rings");
    ui_key(KEY_BACK_BUTTON);
    check("Back: again in 10 minutes", remind_count() == 1 && remind_at(0)->at == AT(13, 45) && todo_at(0)->state == 'o');
    ui_tick(now += 6 * M, AT(13, 41));
    ui_tick(now += 4 * M, AT(13, 45));
    ui_key(KEY_MENU_BUTTON);
    check("Menu: quiet, and the task stays", remind_count() == 0 && todo_at(0)->state == 'o' && !strcmp(ui_where(), "Dock") && config_get("turned", 0) == 0);
    ui_type("t");
    menu_row(0);
    ui_tick(now += 30 * M, AT(14, 15));
    *s_heard = 0;
    ui_key(KEY_PRESS);
    check("Press: the task is done", remind_count() == 0 && todo_at(0)->state == 'd' && heard("todo 1 d;reminders;"));

    // A task that was typed here keeps its reminder when it gets its number
    ui_init(&config, now, AT(14, 15));
    ui_mac(HOME_LINE "todos\n" BCD);
    ui_type("t");
    ui_type("n");
    ui_type("Z");
    ui_type("enter");
    ui_type("esc");
    ui_key(KEY_UP_ARROW);
    ui_type("h");
    ui_type("t");
    menu_row(0);
    char key[16], text[300];
    snprintf(key, sizeof(key), "%s", remind_count() ? remind_at(0)->task : "");
    snprintf(text, sizeof(text), HOME_LINE "todos\nhas\t%s\t9\ntodo\to0\tZ\tWork\t9\n" BCD, key);
    ui_mac(text);
    check("a new task keeps its reminder", *key == 'n' && remind_count() == 1 && !strcmp(remind_at(0)->task, "9"));
    ui_init(&config, now, AT(14, 15));
    check("also after a restart", remind_count() == 1 && !strcmp(remind_at(0)->task, "9") && !strcmp(remind_at(0)->title, "Z"));
    ui_tick(now += 6 * M, AT(14, 21));
    ui_type("t");
    ui_key(KEY_MENU_BUTTON);
    ui_tick(now += 5 * M, AT(14, 26));
    check("a page left open does not keep the Dock away", !strcmp(ui_where(), "Dock"));
}

// The pill calls until you have looked, and not again for the same thing.
static void calls(ui_config_t config)
{
    static const char NEED[] = HOME_LINE "claude\t!needs you\tAsk\tb\t7\nclaude\tworking\tB\tb\t8\n";
    ui_init(&config, 0, AT(13, 6));
    ui_mac(HOME_LINE "claude\tworking\tAsk\tb\t7\nclaude\tworking\tB\tb\t8\n");
    grab(s_a);
    ui_mac(NEED);
    check("a session that needs you calls", dash_needs() == 1 && memcmp(s_a, draw_px, W * H) != 0);
    ui_type("c");
    save("claude-needs");
    ui_type("h");
    check("not once you have seen it", dash_needs() == 0);
    ui_mac(NEED);
    ui_mac(NULL);
    ui_mac(NEED);
    check("nor with the next news", dash_needs() == 0);
    ui_mac(HOME_LINE "claude\t!needs you\tAsk\tb\t7\nclaude\t!needs you\tB\tb\t8\n");
    check("another one calls again", dash_needs() == 1);
    ui_mac(HOME_LINE "claude\tworking\tAsk\tb\t7\nclaude\tworking\tB\tb\t8\n");
    ui_mac(NEED);
    check("and the same one, when it went on in between", dash_needs() == 1);
}

// On its left side: what is right on the Kindle is up in the hand.
static void turned(ui_config_t config)
{
    char look[300];
    snprintf(look, sizeof(look), "%s/look", s_dir);
    unlink(look);
    config.look = look;
    config.press = on_press;
    ui_init(&config, 0, AT(13, 6));
    ui_mac(HOME_LINE "claude\t!needs you\tA\tb\t1\nclaude\tyour turn\tA\tb\t4\n" FOLDERS TODOS);
    save("home-full");
    ui_type("turn");
    save("home-turned");
    check("everything turns", ui_turn() == 1);
    grab(s_a);
    ui_key(KEY_RIGHT_ARROW);
    save("home-turned-clock");
    ui_key(KEY_PRESS);
    check("the pad turns along: right is up, to the clock", !strcmp(ui_where(), "Dock"));
    ui_key(KEY_HOME_BUTTON);
    ui_key(KEY_LEFT_ARROW); // down, from the clock
    ui_key(KEY_DOWN_ARROW); // right, to the todo
    ui_key(KEY_PRESS);
    check("down is right", !strcmp(ui_where(), "Todo"));
    save("todo-turned");
    grab(s_b);
    ui_key(KEY_LEFT_ARROW);
    check("left is down", memcmp(s_b, draw_px, W * H) != 0);
    ui_key(KEY_RIGHT_ARROW);
    check("right is up", !memcmp(s_b, draw_px, W * H));
    ui_type("down");
    check("a keyboard's arrows stay as they are", memcmp(s_b, draw_px, W * H) != 0);
    ui_type("n");
    ui_type("H");
    ui_type("i");
    save("typing-turned");
    ui_type("esc");
    ui_type("c");
    save("claude-turned");
    ui_type("g");
    save("games-turned");
    ui_type("enter");
    for (int i = 1; i < 16; i++) {
        ui_tick(1000 + i * 700, AT(13, 6));
    }
    save("dino-turned");
    check("a game fills the turned screen", black_and_white() && !strcmp(ui_where(), "Dino"));
    ui_type("esc");
    ui_type("down");
    ui_type("enter");
    for (int i = 0; i < 5; i++) {
        ui_type(i % 2 ? "left" : "right");
        ui_type("enter");
        ui_tick(20000 + i * 700, AT(13, 6));
    }
    save("blocks-turned");
    ui_type("m");
    save("blocks-turned-paused");
    ui_type("h");
    ui_type("b");
    opened_with(LAST);
    s_pressed = 0;
    ui_type("up");
    check("in a book, a typed up is the button that lies on top", s_pressed == KEY_RIGHT_ARROW);
    end_reader("0", 30000, AT(13, 6));

    // On every side, the four ways lead to where they point.
    static const int RING[] = { KEY_UP_ARROW, KEY_RIGHT_ARROW, KEY_DOWN_ARROW, KEY_LEFT_ARROW };
    for (int q = 0; q < 4; q++) {
        char name[60];
        ui_init(&config, 0, AT(13, 6));
        ui_mac(HOME_LINE TWO FOLDERS TODOS);
        turn_until(q);
        grab(s_a);
        ui_type("right");
        grab(s_b);
        ui_type("left");
        ui_key(RING[(1 + q) % 4]);
        bool right = !memcmp(s_b, draw_px, W * H);
        ui_key(RING[(3 + q) % 4]);
        bool left = !memcmp(s_a, draw_px, W * H);
        ui_key(RING[q]);
        ui_key(KEY_PRESS);
        snprintf(name, sizeof(name), "side %d: right, left and up are what they look like", q);
        check(name, right && left && !strcmp(ui_where(), "Dock"));
        ui_key(KEY_HOME_BUTTON);
        ui_type("b");
        opened_with(LAST);
        FILE *f = fopen(strcat(strcpy(look, s_dir), "/turned"), "r");
        int told = -1;
        if (f) {
            if (fscanf(f, "%d", &told) != 1) {
                told = -1;
            }
            fclose(f);
        }
        snprintf(name, sizeof(name), "side %d: books are told", q);
        check(name, told == (4 - q) % 4);
        end_reader("0", 0, AT(13, 6));
        snprintf(look, sizeof(look), "%s/look", s_dir);
    }
    ui_init(&config, 0, AT(13, 6));
    check("it stays so after a restart", ui_turn() == 3);
    ui_type("t");
    ui_key(KEY_LEFT_BACK);
    turn_until(0);
    ui_type("h");
    turn_until(0);
    ui_init(&config, 0, AT(13, 6));
    check("and upright after turning back", ui_turn() == 0);
}

// A pomodoro day, on every kind of screen. A minute is 60,000 of the clock's ms.
static void focus(ui_config_t config)
{
    char path[300];
    const int64_t M = 60000;
    int64_t now = 0;
    snprintf(path, sizeof(path), "%s/focus", s_dir);
    unlink(path);
    char look[300];
    set_file("look-focus", "dock 0\noff 0\n", look, sizeof(look)); // the days here pass too fast for them
    config.focus = path;
    config.look = look;
    ui_init(&config, 0, AT(9, 0));
    ui_mac(HOME_LINE "claude\t!needs you\tA\tb\t1\nclaude\tworking\tA\tb\t2\nclaude\tyour turn\tA\tb\t4\n" FOLDERS TODOS);
    ui_tick(0, AT(9, 0));
    grab(s_a);
    ui_type("f");
    save("focus");
    check("f opens Focus, 25 minutes", !strcmp(ui_where(), "Focus") && !strcmp(focus_state(), "off") && focus_minutes() == 25);
    ui_key(KEY_UP_ARROW);
    ui_key(KEY_DOWN_ARROW);
    ui_key(KEY_DOWN_ARROW);
    check("Up and Down change it by 5", focus_minutes() == 20);
    ui_key(KEY_UP_ARROW);
    ui_key(KEY_PRESS);
    ui_tick(now = 60 * 1000 - 1, AT(9, 0));
    check("a minute lasts a minute", focus_minutes() == 25);
    ui_tick(now = 6 * M, AT(9, 6));
    save("focus-running");
    check("Press starts it", !strcmp(focus_state(), "work") && focus_minutes() == 19);
    ui_key(KEY_BACK_BUTTON);
    save("home-pill");
    check("Back leaves it running, with the pill on Home", !strcmp(focus_state(), "work") && memcmp(s_a, draw_px, W * H) != 0);
    grab(s_b);
    ui_tick(now += 1000, AT(9, 6));
    check("no second is drawn", !memcmp(s_b, draw_px, W * H));
    ui_type("d");
    save("dock-pill");
    ui_key(KEY_MENU_BUTTON);
    save("dock-pill-turned");
    ui_key(KEY_BACK_BUTTON);
    save("home-pill-turned");
    ui_type("c");
    save("claude-pill-turned");
    ui_type("enter");
    ui_mac("view\t1\tlive\nOne line of a session that is wide enough to reach the middle of the screen, and more\nTwo");
    save("view-pill");
    ui_type("h");
    turn_until(0);

    ui_focus(false);
    ui_tick(now += 30 * M, AT(9, 36));
    save("home-pill-paused");
    check("a pause holds the time", !strcmp(focus_state(), "paused") && focus_minutes() == 19);
    ui_focus(false);
    ui_type("g");
    ui_type("up");
    ui_type("enter");
    ui_tick(now += 700, AT(9, 36));
    int64_t end = now + 19 * M;
    ui_init(&config, now, AT(9, 36)); // a restart in the middle
    ui_mac(HOME_LINE TWO FOLDERS TODOS);
    check("a restart does not lose a running timer", !strcmp(focus_state(), "work") && focus_minutes() == 19);
    ui_type("g");
    ui_type("up");
    ui_type("enter");
    for (; now < end - 5000; now += 500) {
        ui_tick(now, AT(9, 36) + (time_t)((now - 36 * M) / 1000));
        if (games_wait(now) < 0) {
            ui_type("enter");
        }
        ui_type("up");
    }
    check("a running game has no pill", !strcmp(ui_where(), "Dino"));
    ui_tick(now = end + 100, AT(9, 56));
    save("dino-break");
    check("the break starts by itself, stops the game and says so", !strcmp(focus_state(), "break") && focus_minutes() == 5 && focus_grown() && games_wait(now) < 0);
    ui_type("h");
    ui_type("h");
    save("home-break");
    ui_tick(now += M, AT(9, 57));
    save("home-break-small");
    check("after a minute it is small again", !focus_grown() && focus_minutes() == 4);

    ui_type("b");
    opened_with(LAST);
    int fd = open(s_fb, O_RDWR);
    memset(s_a, 0x11, W * H);
    pwrite(fd, s_a, W * H, 0); // a page of a book
    ui_tick(now += M, AT(9, 58));
    pread(fd, s_b, W * H, 0);
    int top = H, bottom = 0, touched = 0;
    for (int i = 0; i < W * H; i++) {
        if (s_b[i] != 0x11) {
            touched++;
            top = i / W < top ? i / W : top;
            bottom = i / W;
        }
    }
    check("on a book it is small and at the very bottom", touched > 500 && touched < 5000 && top > H - 40 && bottom < H);
    pwrite(fd, s_a, W * H, 0);
    ui_key(KEY_LEFT_FORWARD);
    ui_tick(now += 1000, AT(9, 58));
    pread(fd, s_b, W * H, 0);
    bool early = memcmp(s_a, s_b, W * H) != 0;
    ui_tick(now += 1000, AT(9, 58));
    pread(fd, s_b, W * H, 0);
    check("it comes back once a turned page is drawn", !early && memcmp(s_a, s_b, W * H) != 0);
    ui_tick(now += 4 * M, AT(10, 2));
    pread(fd, draw_px, W * H, 0);
    for (int i = 0; i < W * H; i++) {
        draw_px[i] = 0xFF - draw_px[i];
    }
    save("book-ready");
    close(fd);
    check("after the break it waits", focus_waits());
    end_reader("0", now, AT(10, 2));
    save("home-ready");
    ui_focus(true);
    ui_focus(false);
    ui_tick(now += 24 * M + 100, AT(10, 27));
    check("the last minute counts in seconds", focus_seconds() == 60);
    ui_tick(now += 14900, AT(10, 27));
    save("home-seconds");
    check("one by one", focus_seconds() == 45);
    grab(s_a);
    ui_tick(now += 300, AT(10, 27));
    check("drawn once a second", !memcmp(s_a, draw_px, W * H));
    ui_tick(now += 700, AT(10, 27));
    int left = W, right = 0;
    for (int i = 0; i < W * H; i++) {
        if (s_a[i] != draw_px[i]) {
            left = i % W < left ? i % W : left;
            right = i % W > right ? i % W : right;
        }
    }
    check("only inside the pill", focus_seconds() == 44 && right - left < 130 && right > left);
    check("and the loop comes round in time", ui_wait(now, 1000) <= 200);
    ui_type("f");
    save("focus-seconds");
    ui_type("h");
    ui_tick(now += 45000, AT(10, 28));
    ui_tick(now += 5 * M, AT(10, 33));
    const char *where = ui_where();
    ui_key(KEY_LEFT_ARROW);
    check("other buttons work as always", focus_waits() && !strcmp(where, "Home"));
    ui_key(KEY_PRESS);
    check("Press starts the next round and opens nothing", !strcmp(focus_state(), "work") && !strcmp(ui_where(), "Home"));
    for (int i = 0; i < 2; i++) {
        ui_type("f");
        ui_key(KEY_RIGHT_ARROW); // skip the rest of the work
        ui_tick(now += 100, AT(10, 3));
        if (i < 1) {
            ui_key(KEY_RIGHT_ARROW); // and the break
            ui_key(KEY_PRESS);
        }
    }
    ui_tick(now += 3000, AT(10, 3));
    save("focus-long-break");
    check("the fourth break is long", !strcmp(focus_state(), "break") && focus_minutes() == 15);
    ui_key(KEY_MENU_BUTTON);
    save("focus-done");
    check("Menu stops it", !strcmp(focus_state(), "off"));
    ui_init(&config, 0, AT(10, 30));
    ui_type("f");
    save("focus-restarted");
    ui_key(KEY_PRESS);
    ui_key(KEY_RIGHT_ARROW);
    ui_key(KEY_RIGHT_ARROW);
    ui_key(KEY_HOME_BUTTON);
    ui_key(KEY_BACK_BUTTON);
    check("Back answers no", !strcmp(focus_state(), "off"));
    ui_type("t");
    ui_type("n");
    ui_focus(false);
    ui_type("p");
    ui_type("enter");
    check("typing goes on under the pill", todo_next() != NULL && focus_on());
    ui_focus(true);
    check("the Mac can stop it", !focus_on());
}

static int s_slept;
static time_t s_until;
static void on_suspend(time_t until)
{
    s_slept++;
    s_until = until;
}

static void alone(ui_config_t config)
{
    char look[300], charging[300], bat[300];
    const int64_t M = 60000;
    snprintf(look, sizeof(look), "%s/look-alone", s_dir);
    unlink(look);
    set_file("charging-now", "0", charging, sizeof(charging));
    snprintf(bat, sizeof(bat), "%s/battery", s_dir);
    power_open(bat, charging);
    config.look = look;
    config.suspend = on_suspend;
    ui_init(&config, 0, AT(13, 0));
    ui_tick(5 * M - 1, AT(13, 4));
    check("Home stays for 5 minutes", !strcmp(ui_where(), "Home"));
    ui_tick(5 * M, AT(13, 5));
    check("then the Dock comes by itself", !strcmp(ui_where(), "Dock"));
    ui_tick(59 * M, AT(13, 59));
    check("and stays", !strcmp(ui_where(), "Dock") && s_slept == 0);
    ui_tick(60 * M, AT(14, 0));
    save("asleep");
    check("after an hour on battery the Kindle sleeps", s_slept == 1 && s_until == 0 && !strcmp(ui_where(), "Asleep"));
    ui_tick(60 * M + 100, AT(17, 0));
    check("the power switch brings Home back", !strcmp(ui_where(), "Home"));
    ui_key(KEY_DOWN_ARROW);
    ui_tick(64 * M, AT(17, 4));
    ui_key(KEY_RIGHT_ARROW);
    ui_tick(68 * M, AT(17, 8));
    check("a button starts the wait again", !strcmp(ui_where(), "Home"));

    put("charging-now", "1");
    ui_tick(300 * M, AT(21, 0));
    check("while it charges it never sleeps", s_slept == 1 && !strcmp(ui_where(), "Dock"));
    ui_key(KEY_DOWN_ARROW);
    check("the first button only brings Home back", !strcmp(ui_where(), "Home"));
    ui_type("s");
    for (int i = 0; i < 6; i++) {
        ui_key(KEY_DOWN_ARROW);
    }
    ui_key(KEY_PRESS);
    save("asleep-charging");
    check("Sleep now only darkens it then", s_slept == 1 && !strcmp(ui_where(), "Asleep"));
    ui_key(KEY_RIGHT_ARROW);
    check("any button wakes that", !strcmp(ui_where(), "Home"));
    put("charging-now", "0");

    int64_t now = 300 * M;
    ui_type("t");
    ui_type("n");
    ui_type("x");
    ui_tick(now += 200 * M, AT(13, 8));
    check("a half typed task is never covered", !strcmp(ui_where(), "Todo") && s_slept == 1);
    ui_type("esc");
    ui_type("b");
    opened_with(LAST);
    ui_tick(now += 200 * M, AT(13, 8));
    check("a book is never covered by the clock", !strcmp(ui_where(), "A book"));
    end_reader("0", now, AT(13, 8));
    s_slept = 1;
    ui_tick(now += 1000, AT(13, 8));
    ui_type("left");
    ui_type("f");
    ui_type("enter");
    ui_tick(now += 24 * M, AT(13, 32));
    ui_type("h");
    ui_tick(now += 30000, AT(13, 32));
    config_set("off", 15);
    ui_tick(now += 20 * M, AT(13, 52));
    ui_tick(now += 100 * M, AT(15, 52));
    check("it does not sleep while the timer is on", s_slept == 1 && focus_on());
    ui_focus(true);
    config_set("dock", 0);
    config_set("off", 0);
    ui_type("h");
    ui_tick(now += 1000 * M, AT(15, 52));
    check("never means never", !strcmp(ui_where(), "Home") && s_slept == 1);
    power_open(bat, NULL);
}

static void read_screen(uint8_t *to)
{
    if (!fb_read(to)) {
        memset(to, 0, W * H);
    }
}

// What wakes the Kindle, what lets it sleep again, and sleep over a book.
static void switched(ui_config_t config)
{
    static uint8_t before[W * H], during[W * H], after[W * H];
    char look[300], charging[300], bat[300];
    const int64_t M = 60000;
    int64_t now = 0;
    snprintf(look, sizeof(look), "%s/look-switch", s_dir);
    unlink(look);
    set_file("charging-now", "0", charging, sizeof(charging));
    snprintf(bat, sizeof(bat), "%s/battery", s_dir);
    power_open(bat, charging);
    config.look = look;
    config.suspend = on_suspend;
    s_slept = 0;
    ui_init(&config, now, AT(13, 0));

    static const char SLID[] = "change@/devices/virtual/misc/yoshibutton\0ACTION=change\0SUBSYSTEM=misc\0BUTTON=pressed";
    static const char HELD[] = "change@/devices/virtual/misc/yoshibutton\0ACTION=change\0SUBSYSTEM=misc\0BUTTON=held";
    static const char NEW[] = "add@/devices/virtual/misc/yoshibutton\0ACTION=add";
    static const char CARD[] = "change@/devices/platform/mmc\0ACTION=change\0NAME=yoshibutton";
    check("the kernel tells of the power switch", power_is_switch(SLID, sizeof(SLID)) && power_is_switch(SLID, sizeof(SLID) - 1));
    check("and of other things", !power_is_switch(HELD, sizeof(HELD)) && !power_is_switch(NEW, sizeof(NEW)) &&
                                     !power_is_switch(CARD, sizeof(CARD)) && !power_is_switch("", 0));

    ui_switch();
    check("the switch puts the Kindle to sleep at once", s_slept == 1 && !strcmp(ui_where(), "Asleep"));
    ui_tick(now += 100, AT(15, 0));
    ui_switch();
    check("the slide that wakes it does not put it back", s_slept == 1 && !strcmp(ui_where(), "Home"));
    int64_t woken = now;
    static const int AGAIN[] = { 1200, 2400, 5400, 8000 };
    for (int i = 0; i < 4; i++) {
        ui_tick(now = woken + AGAIN[i], AT(15, 0));
        ui_switch();
    }
    check("nor do more of them, from somebody who waits for the screen", s_slept == 1 && !strcmp(ui_where(), "Home"));
    now = woken;
    ui_tick(now += 59 * M, AT(15, 59));
    check("and then it stays for the hour", s_slept == 1);
    ui_tick(now += 1 * M, AT(16, 0));
    check("not longer", s_slept == 2);

    ui_tick(now += 100, AT(16, 5));
    ui_tick(now += 1 * M, AT(16, 6));
    check("woken by nobody it looks around", s_slept == 2 && !strcmp(ui_where(), "Home"));
    ui_tick(now += 1 * M, AT(16, 7));
    check("and sleeps again after 2 minutes, not after an hour", s_slept == 3);
    ui_tick(now += 100, AT(17, 0));
    ui_key(KEY_DOWN_ARROW);
    ui_tick(now += 30 * M, AT(17, 30));
    check("a button tells that somebody is there", s_slept == 3);
    config_set("off", 0);
    ui_switch();
    ui_tick(now += 100, AT(18, 0));
    ui_tick(now += 2 * M, AT(18, 2));
    check("also when it never sleeps by itself", s_slept == 5);
    config_set("off", 60);
    ui_tick(now += 100, AT(19, 0));
    ui_switch();

    ui_type("b");
    opened_with(LAST);
    fb_forget();
    memset(before, 0xC0, sizeof(before));
    fb_show(before, FB_PARTIAL); // KOReader's page
    ui_tick(now += 59 * M, AT(19, 59));
    read_screen(after);
    check("a book stays for an hour without a button", s_slept == 5 && !memcmp(before, after, sizeof(after)));
    ui_tick(now += 1 * M, AT(20, 0));
    read_screen(during);
    save("book-asleep");
    check("then the Kindle sleeps over it, and says so", s_slept == 6 && !strcmp(ui_where(), "A book") && memcmp(before, during, sizeof(during)));
    ui_tick(now += 100, AT(22, 0));
    read_screen(after);
    check("awake again, the page is as it was", !strcmp(ui_where(), "A book") && !memcmp(before, after, sizeof(after)));
    ui_switch();
    ui_key(KEY_RIGHT_ARROW);
    ui_tick(now += 10000, AT(22, 0));
    ui_switch();
    check("the switch also works in a book", s_slept == 7);
    ui_tick(now += 100, AT(23, 0));
    ui_tick(now += 10000, AT(23, 0));
    put("charging-now", "1");
    ui_switch();
    check("not on the charger, where the page stays", s_slept == 7 && !strcmp(ui_where(), "A book"));
    end_reader("0", now, AT(23, 0));
    ui_type("h");
    ui_tick(now += 10000, AT(23, 0));
    ui_switch();
    check("elsewhere it darkens the screen then", s_slept == 7 && !strcmp(ui_where(), "Asleep"));
    ui_tick(now += 10000, AT(23, 0));
    ui_switch();
    check("and brings Home back", s_slept == 7 && !strcmp(ui_where(), "Home"));
    put("charging-now", "0");
    power_open(bat, NULL);
}

// Settings, Wi-Fi, and the first new network, up to its password.
static void open_settings_network(void)
{
    ui_key(KEY_MENU_BUTTON);
    ui_key(KEY_DOWN_ARROW);
    ui_key(KEY_PRESS);
    for (int i = 0; i < 60; i++) {
        usleep(10000);
        ui_tick(160 + i / 2, AT(13, 6));
    }
    ui_key(KEY_DOWN_ARROW);
    ui_key(KEY_DOWN_ARROW);
    ui_key(KEY_DOWN_ARROW);
    ui_key(KEY_PRESS);
}

static int s_quits;
static void on_quit(void)
{
    s_quits++;
}

static void settings(ui_config_t config)
{
    char look[300], script[300];
    snprintf(look, sizeof(look), "%s/look-set", s_dir);
    unlink(look);
    // A stand-in for the Kindle's Wi-Fi: what it was asked goes to a file, what it knows comes from another.
    set_file("wifi-stub.sh",
             "D=$(dirname \"$0\")\necho \"$1|$ESSID|$PSK|$OPEN\" >>$D/wifi-asked\n"
             "case $1 in\nlist) cat $D/wifi-list ;;\njoin) [ \"$PSK\" = wrong ] && exit 1\n"
             "printf 'on 1\\nnet\\t%s\\t4\\t1\\t1\\t1\\n' \"$ESSID\" >$D/wifi-list ;;\nesac\nexit 0\n",
             script, sizeof(script));
    put("wifi-list", "on 1\nnet\tHome\t4\t1\t1\t1\nnet\tOffice\t2\t1\t1\t0\nnet\tNeighbour \"5G\"\t3\t1\t0\t0\nnet\tCafe\t1\t0\t0\t0\n");
    config.look = look;
    config.wifi = script;
    config.quit = on_quit;
    ui_init(&config, 0, AT(13, 6));
    ui_address("192.168.1.20");
    ui_key(KEY_MENU_BUTTON);
    check("Menu on Home opens Settings", !strcmp(ui_where(), "Settings"));
    for (int i = 0; i < 100; i++) {
        usleep(10000);
        ui_tick(i, AT(13, 6));
    }
    save("settings");
    ui_key(KEY_PRESS);
    check("the first row turns the screen", ui_turn() == 1 && config_get("turned", 0) == 1);
    save("settings-turned");
    turn_until(0);
    for (int i = 0; i < 9; i++) {
        ui_key(KEY_DOWN_ARROW);
    }
    ui_key(KEY_PRESS);
    save("settings-quit");
    check("leaving for the Kindle's own reader asks first", s_quits == 0 && !strcmp(ui_where(), "Settings"));
    ui_key(KEY_UP_ARROW);
    ui_key(KEY_DOWN_ARROW);
    ui_key(KEY_PRESS);
    check("and again after another button", s_quits == 0);
    ui_key(KEY_PRESS);
    ui_key(KEY_PRESS);
    check("then it goes, once", s_quits == 1);
    for (int i = 0; i < 9; i++) {
        ui_key(KEY_UP_ARROW);
    }
    ui_key(KEY_DOWN_ARROW);
    ui_key(KEY_DOWN_ARROW);
    ui_key(KEY_PRESS);
    check("the Dock's time goes on by one", config_get("dock", DOCK_AFTER) == 10);
    ui_key(KEY_LEFT_ARROW);
    ui_key(KEY_LEFT_ARROW);
    check("and back", config_get("dock", DOCK_AFTER) == 2);
    ui_key(KEY_UP_ARROW);
    ui_key(KEY_PRESS);
    for (int i = 0; i < 60; i++) {
        usleep(10000);
        ui_tick(100 + i, AT(13, 6));
    }
    save("wifi");
    ui_key(KEY_DOWN_ARROW);
    ui_key(KEY_DOWN_ARROW);
    ui_key(KEY_DOWN_ARROW);
    save("wifi-new");
    ui_key(KEY_PRESS);
    save("password");
    check("a new network asks for its password", settings_writes());
    ui_key(KEY_PRESS); // q
    ui_key(KEY_DOWN_ARROW);
    ui_key(KEY_RIGHT_ARROW);
    ui_key(KEY_PRESS); // s
    check("the pad writes", !strcmp(board_text(), "qs"));
    ui_key(KEY_MENU_BUTTON);
    ui_key(KEY_PRESS);
    ui_type("back");
    ui_type("back");
    ui_type("back");
    for (const char *c = "wrong"; *c; c++) {
        ui_type((char[2]) { *c, 0 });
    }
    save("password-typed");
    ui_focus(false);
    ui_key(KEY_HOME_BUTTON);
    save("home-after-password");
    check("the timer is back at the edge after a password was left", draw_px[40 * W + W / 2 - 40] == INK || draw_px[31 * W + W / 2 - 40] == INK);
    ui_focus(true);
    open_settings_network();
    for (const char *c = "wrong"; *c; c++) {
        ui_type((char[2]) { *c, 0 });
    }
    ui_type("enter");
    for (int i = 0; i < 100; i++) {
        usleep(10000);
        ui_tick(200 + i, AT(13, 6));
    }
    save("wifi-failed");
    ui_key(KEY_PRESS);
    for (const char *c = "right one"; *c; c++) {
        ui_type((char[2]) { *c, 0 });
    }
    ui_type("enter");
    for (int i = 0; i < 100; i++) {
        usleep(10000);
        ui_tick(400 + i, AT(13, 6));
    }
    save("wifi-joined");
    char path[300], got[600] = "";
    snprintf(path, sizeof(path), "%s/wifi-asked", s_dir);
    FILE *f = fopen(path, "r");
    if (f) {
        got[fread(got, 1, sizeof(got) - 1, f)] = 0;
        fclose(f);
    }
    check("the script gets the name and the password, and only then", strstr(got, "join|Neighbour \"5G\"|wrong|\n") && strstr(got, "join|Neighbour \"5G\"|right one|\n") && !strncmp(got, "list|||\n", 8));
    ui_key(KEY_BACK_BUTTON);
    ui_key(KEY_BACK_BUTTON);
    check("Back leads out", !strcmp(ui_where(), "Home"));
    ui_init(&config, 0, AT(13, 6));
    check("what was chosen is kept", config_get("dock", DOCK_AFTER) == 2);
}

static time_t read_at(const char *text, int h, int m, char *title)
{
    remind_t r = { 0 };
    bool ok = remind_read(text, AT(h, m), &r);
    strcpy(title, r.title);
    return ok ? r.at - AT(0, 0) : -1;
}

static void reminders(ui_config_t config)
{
    static const struct {
        const char *text;
        int h, m;      // now
        long at;       // minutes of the day, or -1
        const char *title;
    } SAY[] = {
        { "Tea in 10m", 13, 6, 13 * 60 + 16, "Tea" },
        { "Rice in 1h30", 13, 6, 14 * 60 + 36, "Rice" },
        { "Stretch in 2 hours", 13, 6, 15 * 60 + 6, "Stretch" },
        { "Look in the oven in 5 minutes", 13, 6, 13 * 60 + 11, "Look in the oven" },
        { "Call Ma at 18:30", 13, 6, 18 * 60 + 30, "Call Ma" },
        { "Bank at 6pm", 13, 6, 18 * 60, "Bank" },
        { "Bank at 6", 13, 6, 18 * 60, "Bank" },
        { "Run at 6", 5, 0, 6 * 60, "Run" },
        { "Run at 6 am", 13, 6, 30 * 60, "Run" },
        { "Dentist tomorrow at 9", 13, 6, 33 * 60, "Dentist" },
        { "Lunch at 12:15", 13, 6, 36 * 60 + 15, "Lunch" },
        { "in 20", 13, 6, 13 * 60 + 26, "Time is up" },
        { "Look at 5 houses", 13, 6, -1, "" },
        { "Be back in time", 13, 6, -1, "" },
        { "Meet at 25:00", 13, 6, -1, "" },
        { "Buy milk", 13, 6, -1, "" },
        { "Write the plan in 2027 words", 13, 6, -1, "" },
    };
    bool all = true;
    for (size_t i = 0; i < sizeof(SAY) / sizeof(SAY[0]); i++) {
        char title[80];
        time_t at = read_at(SAY[i].text, SAY[i].h, SAY[i].m, title);
        bool ok = SAY[i].at < 0 ? at == -1 : at == SAY[i].at * 60 && !strcmp(title, SAY[i].title);
        if (!ok) {
            printf("\"%s\" gave %ld min, \"%s\"\n", SAY[i].text, (long)at / 60, title);
        }
        all &= ok;
    }
    check("times are read as people write them", all);

    char path[300], charging[300], bat[300], look[300];
    const int64_t M = 60000;
    int64_t now = 0;
    snprintf(path, sizeof(path), "%s/reminders", s_dir);
    snprintf(look, sizeof(look), "%s/look-remind", s_dir);
    snprintf(bat, sizeof(bat), "%s/battery", s_dir);
    set_file("charging-now", "1", charging, sizeof(charging));
    power_open(bat, charging);
    unlink(path);
    put("look-remind", "dock 0\n");
    config.remind = path;
    config.look = look;
    config.ask = on_tell;
    config.suspend = on_suspend;
    s_slept = 0;
    ui_init(&config, now, AT(13, 0));
    ui_mac(HOME_LINE TWO FOLDERS TODOS);
    int tasks = todo_open_count();
    *s_heard = 0;
    ui_type("n");
    for (const char *c = "Tea in 10m"; *c; c++) {
        ui_type((char[2]) { *c, 0 });
    }
    ui_type("enter");
    ui_type("esc");
    save("todo-reminder");
    check("a task with a time becomes a reminder", remind_count() == 1 && todo_open_count() == tasks && heard("reminders;"));
    ui_key(KEY_RIGHT_ARROW);
    save("todo-board");
    for (const char *c = "Bank at 18:30"; *c; c++) {
        ui_type((char[2]) { *c, 0 });
    }
    ui_type("enter");
    check("Right writes one with the pad", remind_count() == 2 && !strcmp(remind_at(1)->title, "Bank"));
    ui_type("h");
    ui_tick(now = 10 * M - 1000, AT(13, 9) + 59);
    grab(s_a);
    *s_heard = 0;
    ui_tick(now = 10 * M, AT(13, 10));
    save("home-rings");
    check("it rings on time, and the Mac hears of it", remind_due(AT(13, 10)) && heard("due\tTea;"));
    ui_key(KEY_BACK_BUTTON);
    save("home-snoozed");
    check("Back puts it off by 10 minutes", !remind_due(AT(13, 19)) && remind_due(AT(13, 20)) && !strcmp(ui_where(), "Home"));
    ui_init(&config, now, AT(13, 12));
    check("reminders survive a restart", remind_count() == 2);
    ui_type("g");
    ui_type("up");
    ui_type("enter");
    ui_tick(now += 1000, AT(13, 12));
    ui_tick(now = 20 * M, AT(13, 20));
    save("dino-rings");
    check("it stops a game", games_wait(now) < 0 && !strcmp(ui_where(), "Dino"));
    ui_key(KEY_PRESS);
    check("Press ends it, and nothing is left of it", remind_count() == 1 && !strcmp(ui_where(), "Dino"));
    FILE *f = fopen(path, "r");
    char kept[300] = "";
    if (f) {
        kept[fread(kept, 1, sizeof(kept) - 1, f)] = 0;
        fclose(f);
    }
    check("no trace in the file", !strstr(kept, "Tea") && strstr(kept, "Bank"));
    ui_type("h");

    put("charging-now", "0");
    ui_tick(now += 60 * M, AT(14, 20));
    check("the alarm is set when it sleeps", s_slept == 1 && s_until == AT(18, 30));
    ui_tick(now += 1000, AT(18, 30));
    save("woken");
    check("it wakes for the reminder", !strcmp(ui_where(), "Home") && remind_due(AT(18, 30)));
    ui_tick(now += 10 * M, AT(18, 40));
    check("with nobody there it sleeps on, and tries again", s_slept == 2 && s_until == AT(18, 50));
    ui_tick(now += 1000, AT(18, 50));
    ui_key(KEY_PRESS);
    check("until it is done", remind_count() == 0);
    check("the Mac can add one", ui_remind("Water in 1h") && !ui_remind("Water") && remind_count() == 1);
    ui_type("t");
    ui_key(KEY_MENU_BUTTON);
    save("reminder-menu");
    ui_key(KEY_PRESS);
    check("Menu gives it another time", remind_at(0)->at == AT(19, 20));
    ui_key(KEY_PRESS);
    check("and Press removes it", remind_count() == 0);
    power_open(bat, NULL);
}

static void books(ui_config_t config)
{
    char path[400], look[300];
    snprintf(look, sizeof(look), "%s/look-of-books", s_dir);
    config.look = look;
    ui_init(&config, 0, AT(13, 6));
    open_icon(1);
    grab(s_b);
    ui_key(KEY_KEYBOARD);
    save("read-opening");
    check("Keyboard opens the last book", opened_with(LAST));
    int fd = open(s_fb, O_RDWR);
    pread(fd, s_a, W * H, 0);
    ui_key(KEY_RIGHT_ARROW);
    ui_tick(60000, AT(13, 9));
    ui_mac(HOME_LINE TWO FOLDERS "todos\n");
    pread(fd, draw_px, W * H, 0);
    check("nothing of ours is drawn over a book", !memcmp(s_a, draw_px, W * H));
    ui_mac(NULL);
    ui_key(KEY_KEYBOARD);
    end_reader("0", 500000, AT(13, 6));
    check("Keyboard again goes back to where it was", !strcmp(ui_where(), "Todo"));
    ui_key(KEY_KEYBOARD);
    opened_with(LAST);
    ui_key(KEY_HOME_BUTTON);
    end_reader("0", 0, AT(13, 6));
    check("Home during a book goes to Home", !strcmp(ui_where(), "Home"));
    open_icon(3); // three further than the todo
    check("the last icon opens the games", !strcmp(ui_where(), "Games"));
    ui_key(KEY_HOME_BUTTON);
    ui_key(KEY_RIGHT_ARROW);
    ui_key(KEY_PRESS);
    save("books");
    check("the Read icon opens our list", !strcmp(ui_where(), "Read") && !opened_with(LAST));
    ui_key(KEY_PRESS);
    check("the last book comes first", opened_with(LAST));
    ui_key(KEY_MENU_BUTTON);
    ui_key(KEY_BACK_BUTTON);
    end_reader("0", 0, AT(13, 6));
    check("Back in a book goes to the list", !strcmp(ui_where(), "Read"));
    grab(s_a);
    ui_key(KEY_DOWN_ARROW);
    ui_key(KEY_PRESS);
    check("then the new ones, the newest first", opened_with("Frankenstein.azw3"));
    write_notes("Frankenstein.sdr/metadata.azw3.lua", "0.5049", 3000);
    ui_key(KEY_BACK_BUTTON);
    end_reader("0", 0, AT(13, 6));
    save("books-other-first");
    check("then it is the first", memcmp(s_a, draw_px, W * H) != 0 && !strcmp(dash_book(), "Frankenstein.azw3"));
    ui_key(KEY_KEYBOARD);
    check("and Keyboard opens it from the list", opened_with("Frankenstein.azw3"));
    ui_key(KEY_KEYBOARD);
    end_reader("0", 0, AT(13, 6));
    check("and leads back to the list", !strcmp(ui_where(), "Read"));
    ui_key(KEY_PRESS);
    opened_with("Frankenstein.azw3");
    end_reader("3", 0, AT(13, 6));
    save("read-failed");
    check("a book that does not open says so", !strcmp(ui_where(), "Read"));
    grab(s_a);
    ui_key(KEY_PRESS);
    check("and any button shows the list", memcmp(s_a, draw_px, W * H) != 0 && !strcmp(ui_where(), "Read"));

    // Deleting asks first.
    grab(s_a);
    ui_key(KEY_LEFT_ARROW);
    save("books-sure");
    ui_key(KEY_RIGHT_ARROW);
    check("another button keeps the book", !memcmp(s_a, draw_px, W * H));
    ui_key(KEY_LEFT_ARROW);
    ui_key(KEY_LEFT_ARROW);
    snprintf(path, sizeof(path), "%s/books/Frankenstein.azw3", s_dir);
    bool gone = access(path, F_OK) != 0;
    snprintf(path, sizeof(path), "%s/books/Frankenstein.sdr", s_dir);
    check("Left twice deletes it, with its notes", gone && access(path, F_OK) != 0 && !strcmp(dash_book(), LAST));
    check("and the Mac hears of it", !strncmp(s_asked, "files\n", 6) && !strstr(s_asked, "Frankenstein"));
    put("books/Frankenstein.azw3", "x");
    grab(s_a);
    ui_files();
    check("a book that comes shows at once", memcmp(s_a, draw_px, W * H) != 0);
    ui_key(KEY_DOWN_ARROW);
    ui_key(KEY_DOWN_ARROW);
    ui_key(KEY_DOWN_ARROW);
    ui_key(KEY_PRESS);
    grab(s_a);
    check("those in a folder are there, too, and read ones come last", opened_with("A page.epub"));
    ui_key(KEY_HOME_BUTTON);
    end_reader("0", 0, AT(13, 6));

    // From the Mac.
    snprintf(path, sizeof(path), "%s/books/Quick reads/A page.epub", s_dir);
    ui_open(path);
    check("the Mac can open a file", opened_with("A page.epub") && !strcmp(ui_where(), "A book"));
    snprintf(path, sizeof(path), "%s/books/" LAST, s_dir);
    ui_open(path);
    end_reader("0", 0, AT(13, 6));
    check("and another in its place", opened_with(LAST) && !strcmp(ui_where(), "A book"));
    ui_tick(20000000, AT(13, 6));
    check("which nothing ends later", !strcmp(ui_where(), "A book"));
    ui_key(KEY_KEYBOARD);
    end_reader("0", 0, AT(13, 6));
    check("Home is behind it", !strcmp(ui_where(), "Home"));

    // Turned from the book's own menu.
    ui_type("b");
    opened_with(LAST);
    put("turnto", "1");
    for (int i = 0; i < 100 && ui_turn() != 1; i++) {
        usleep(20000);
        ui_tick(0, AT(13, 6));
    }
    check("a book can be turned from its menu", ui_turn() == 1 && !strcmp(ui_where(), "A book"));
    put("turnto", "9");
    usleep(100000);
    ui_tick(0, AT(13, 6));
    check("but not to a side that is none", ui_turn() == 1);
    put("turnto", "2");
    usleep(100000);
    ui_key(KEY_BACK_BUTTON);
    end_reader("0", 0, AT(13, 6));
    check("the list lies the same way afterwards", ui_turn() == 2 && !strcmp(ui_where(), "Read"));
    ui_init(&config, 0, AT(13, 6));
    check("and so it stays", ui_turn() == 2);
    ui_type("turn");
    ui_type("turn");

    // The list turned, with a timer, left alone, and with nothing in it.
    ui_type("turn");
    ui_type("r");
    save("books-turned");
    ui_type("turn");
    ui_type("turn");
    ui_type("turn");
    ui_focus(false);
    save("books-pill");
    ui_focus(true);
    ui_tick(6 * 60000, AT(13, 12));
    check("left alone, the list becomes the Dock", !strcmp(ui_where(), "Dock"));
    snprintf(path, sizeof(path), "%s/none", s_dir);
    files_open(path);
    ui_type("r");
    save("books-empty");
    ui_key(KEY_PRESS);
    ui_key(KEY_LEFT_ARROW);
    ui_key(KEY_LEFT_ARROW);
    check("without books, there is nothing to open", !strcmp(ui_where(), "Read"));
    ui_key(KEY_KEYBOARD);
    check("and Keyboard stays there", !strcmp(ui_where(), "Read"));
    snprintf(path, sizeof(path), "%s/books", s_dir);
    files_open(path);
    close(fd);
}

// What went wrong once, or nearly did.
static void asleep_with_reminders(ui_config_t config)
{
    char path[300], charging[300], bat[300], look[300];
    const int64_t M = 60000;
    int64_t now = 0;
    snprintf(path, sizeof(path), "%s/reminders-asleep", s_dir);
    snprintf(look, sizeof(look), "%s/look-asleep", s_dir);
    snprintf(bat, sizeof(bat), "%s/battery", s_dir);
    set_file("charging-now", "0", charging, sizeof(charging));
    power_open(bat, charging);
    config.remind = path;
    config.look = look;
    config.ask = on_tell;
    config.suspend = on_suspend;
    s_slept = 0;
    ui_init(&config, now, AT(13, 0));
    ui_remind("Tea at 13:30");
    ui_remind("Rice at 13:30");
    ui_remind("Late at 20:00");
    ui_tick(now = 30 * M, AT(13, 30));
    check("a reminder is seen, however long nobody touched the Kindle", s_slept == 0 && remind_due(AT(13, 30)));
    ui_tick(now = 39 * M, AT(13, 39));
    check("for ten minutes", s_slept == 0);
    ui_tick(now = 40 * M, AT(13, 40));
    check("then all that are due come later, and the alarm is ahead", s_slept == 1 && s_until == AT(13, 50) && !remind_due(AT(13, 49)));
    time_t wall = AT(13, 50);
    for (int i = 0; i < 2; i++) {
        ui_tick(now += 1000, wall);
        ui_tick(now += 10 * M, wall += 600);
        wall = s_until;
    }
    check("three times", s_slept == 3 && s_until == AT(14, 30));
    ui_tick(now += 1000, AT(14, 30));
    ui_tick(now += 10 * M, AT(14, 40));
    check("and then they let it sleep until the next one", s_slept == 4 && s_until == AT(20, 0) && remind_due(AT(14, 40)));
    *s_heard = 0;
    ui_tick(now += 1000, AT(20, 0));
    check("which still rings", heard("due\tLate;") && remind_count() == 3);
    ui_key(KEY_PRESS);
    ui_key(KEY_PRESS);
    ui_key(KEY_PRESS);
    check("and all of them wait to be answered", remind_count() == 0);

    ui_focus(false);
    ui_remind("Tea in 1m");
    ui_tick(now += M, AT(20, 1));
    ui_tick(now += 11 * M, AT(20, 12));
    check("with the timer on it stays awake for it", s_slept == 4);
    ui_focus(true);
    ui_init(&config, now, AT(20, 12));
    ui_key(KEY_PRESS);

    // Two at the same time are still two.
    ui_remind("One at 21:00");
    ui_remind("Two at 21:00");
    ui_unremind(remind_at(1)->number);
    check("the Mac removes the one it means", remind_count() == 1 && !strcmp(remind_at(0)->title, "One"));
    ui_unremind(12345);
    check("and no other", remind_count() == 1);
    remind_remove(0);

    // The list goes on while a task beyond the first 60 has a reminder.
    char many[8000] = HOME_LINE "todos\n";
    for (int i = 1; i <= TODO_MAX; i++) {
        snprintf(many + strlen(many), sizeof(many) - strlen(many), "todo\to0\tTask %d\tWork\t%d\n", i, i);
    }
    ui_mac(many);
    ui_remind_task("60", 90);
    char *last = strstr(many, "todo\to0\tTask 60");
    strcpy(last, "also\t600\nalso\t60\nalso\t61\n");
    ui_mac(many);
    check("a task that no longer fits keeps its reminder", remind_find("60") >= 0);
    strcpy(last, "also\t600\n");
    ui_mac(many);
    check("one that is done loses it", remind_find("60") < 0);

    // The choice stays with its task when something comes above it.
    ui_mac(HOME_LINE TODOS);
    ui_type("t");
    ui_key(KEY_DOWN_ARROW);
    ui_remind("Milk at 22:00");
    ui_key(KEY_PRESS);
    check("the choice stays with its task", todo_at(0)->state == 'p' && todo_at(1)->state == 'd' && todo_at(2)->state == 'o');
    remind_remove(0);

    // Typed while the Mac is away, more than there is room for.
    ui_mac(NULL);
    ui_type("h");
    ui_type("t");
    int before = todo_open_count(), typed = 0;
    ui_key(KEY_RIGHT_ARROW);
    ui_type(" ");
    ui_type("enter");
    check("a blank is no task", todo_open_count() == before && !strcmp(ui_where(), "Todo"));
    for (; typed < 60; typed++) {
        ui_key(KEY_RIGHT_ARROW);
        type(" Later");
        ui_type("enter");
        if (todo_open_count() == before + typed || strcmp(todo_at(0)->title, "Later") != 0) {
            break;
        }
        if (!strcmp(board_text(), " Later") && typed == 40) {
            break;
        }
    }
    save("todo-full");
    check("forty wait for the Mac, and the next one is not lost", typed == 40 && !strcmp(board_text(), " Later"));
    ui_key(KEY_BACK_BUTTON);
    int had = remind_count();
    while (remind_add("Tea in 5h", AT(12, 0))) {
    }
    ui_key(KEY_RIGHT_ARROW);
    type("Cake in 5h");
    ui_type("enter");
    save("reminders-full");
    check("nor is a reminder when there are forty", remind_count() == REMIND_MAX && !strcmp(board_text(), "Cake in 5h"));
    ui_key(KEY_BACK_BUTTON);
    while (remind_count() > had) {
        remind_remove(remind_count() - 1);
    }
    ui_key(KEY_HOME_BUTTON);
    power_open(bat, NULL);
}

static void names(void)
{
    // Two books of one name keep their notes in one folder.
    char path[400];
    put_book("Dune.epub", 100);
    put_book("Dune.pdf", 100);
    write_notes("Dune.sdr/metadata.epub.lua", "0.5", 100);
    write_notes("Dune.sdr/metadata.epub.lua.old", "0.4", 100);
    write_notes("Dune.sdr/metadata.pdf.lua", "0.7", 100);
    files_remove("Dune.epub");
    snprintf(path, sizeof(path), "%s/books/Dune.sdr/metadata.pdf.lua", s_dir);
    check("deleting a book leaves the notes of another", access(path, F_OK) == 0);
    snprintf(path, sizeof(path), "%s/books/Dune.sdr/metadata.epub.lua.old", s_dir);
    check("and takes all of its own", access(path, F_OK) != 0);
    files_remove("Dune.pdf");
    snprintf(path, sizeof(path), "%s/books/Dune.sdr", s_dir);
    check("the last one takes the folder", access(path, F_OK) != 0);

    // More books than the list holds.
    static book_t few[3];
    check("a full list keeps the first ones", files_books(few, 3) == 3 && !strcmp(few[0].name, LAST) && few[0].percent == 12 && !few[1].read &&
                                                  few[1].added >= few[2].added);

    // Titles from other languages.
    char title[] = "Émile Zola, œuvres complètes", cut[] = "ééééééééééééééé";
    float e = (float)draw_width(FONT_TEXT, "eeeeeeeeee", 40);
    float accents = (float)draw_width(FONT_TEXT, "éééééééééé", 40), loose = (float)draw_width(FONT_TEXT, "e\u0301e\u0301e\u0301e\u0301e\u0301e\u0301e\u0301e\u0301e\u0301e\u0301", 40);
    check("a letter with an accent is one letter", fabsf(e - accents) < e / 20 && loose == e);
    check("a script the font lacks becomes question marks", draw_width(FONT_TEXT, "漢字", 40) == draw_width(FONT_TEXT, "??", 40));
    check("half a letter at the end is left out", draw_width(FONT_TEXT, "ab\xC3", 40) == draw_width(FONT_TEXT, "ab", 40));
    draw_cut(FONT_TEXT, cut, 40, 200);
    size_t n = strlen(cut);
    check("cutting keeps letters whole", draw_width(FONT_TEXT, cut, 40) <= 200 && n > 5 && !strcmp(cut + n - 3, "...") && n % 2 == 1);
    draw_clear();
    draw_text(FONT_BOLD, title, 40, 0, LEFT, 40, 200, 520, INK);
    save("accents");

    // The Mac's time zone.
    time_t at = AT(20, 0);
    struct tm t;
    config_zone(330);
    localtime_r(&at, &t);
    check("a zone east of London", t.tm_hour == 1 && t.tm_min == 30 && t.tm_mday == 31);
    config_zone(-210);
    localtime_r(&at, &t);
    check("and one west of it", t.tm_hour == 16 && t.tm_min == 30);
    config_zone(100000);
    check("nonsense is no zone", config_get("zone", 0) == -210);
    setenv("TZ", "UTC0", 1);
    tzset();
}

int main(int argc, char **argv)
{
    char fb[300], bat[300], reader[300];
    s_dir = argc > 1 ? argv[1] : ".";
    setenv("TZ", "UTC0", 1);
    snprintf(fb, sizeof(fb), "%s/fb", s_dir);
    snprintf(bat, sizeof(bat), "%s/battery", s_dir);
    int fd = open(fb, O_RDWR | O_CREAT | O_TRUNC, 0644);
    ftruncate(fd, W * H);
    battery(bat, 80);
    snprintf(reader, sizeof(reader), "%s/reader.sh", s_dir);
    put("reader.sh", "cd \"$(dirname \"$0\")\"\necho $DESK_TURNED >turned\nbasename \"$1\" >opened\nwhile [ ! -s done ]; do [ -f turnto ] && mv turnto \"$DESK_TURN_FILE\"; sleep 0.02; done\n"
                     "code=$(cat done)\nrm done\nexit $code\n");

    char shelf[300];
    snprintf(shelf, sizeof(shelf), "%s/books", s_dir);
    mkdir(shelf, 0755);
    files_open(shelf);
    snprintf(shelf, sizeof(shelf), "%s/books/Quick reads", s_dir);
    mkdir(shelf, 0755);
    put_book(LAST, 500);
    write_notes("Pride and Prejudice - Jane Austen.sdr/metadata.epub.lua", "0.12345", 2000);
    put_book("Frankenstein.azw3", 900);
    put_book("A very long title that never ends, and goes on - Somebody Else.pdf", 800);
    put_book("Quick reads/A page.epub", 700);
    put_book("Old one.epub", 600);
    write_notes("Old one.sdr/metadata.epub.lua", "0.99", 1000);

    check("greetings", !strcmp(ui_greeting(4), "Good evening") && !strcmp(ui_greeting(5), "Good morning") &&
                           !strcmp(ui_greeting(11), "Good morning") && !strcmp(ui_greeting(12), "Good afternoon") &&
                           !strcmp(ui_greeting(16), "Good afternoon") && !strcmp(ui_greeting(17), "Good evening"));

    snprintf(s_fb, sizeof(s_fb), "%s", fb);
    fb_open(fb);
    power_open(bat, NULL);
    ui_config_t config = { .name = "Sam", .reader = reader, .ask = on_ask };
    ui_init(&config, 0, AT(13, 6));
    grab(s_a);
    save("home");
    pread(fd, s_b, W * H, 0);
    bool same = true;
    for (int i = 0; i < W * H; i++) {
        same &= s_b[i] == 0xFF - s_a[i];
    }
    check("the screen holds the picture, inverted", same);

    ui_tick(30000, AT(13, 6) + 30);
    check("nothing changes within a minute", !memcmp(s_a, draw_px, W * H));
    ui_tick(60000, AT(13, 7));
    check("the next minute changes the picture", memcmp(s_a, draw_px, W * H) != 0);
    ui_tick(60000, AT(13, 6));
    check("a clock set back redraws the old time", !memcmp(s_a, draw_px, W * H));
    for (int i = 0; i < 5; i++) {
        ui_key(KEY_RIGHT_ARROW);
    }
    check("the choice wraps round", !memcmp(s_a, draw_px, W * H));
    ui_key(KEY_BACK_BUTTON);
    ui_key(KEY_LEFT_FORWARD);
    ui_key(KEY_DOWN_ARROW);
    check("other buttons do nothing on Home", !memcmp(s_a, draw_px, W * H));

    dash(config);
    todo(config);
    dock(config);
    tasks(config);
    calls(config);
    turned(config);
    alone(config);
    switched(config);
    focus(config);
    settings(config);
    reminders(config);
    books(config);
    asleep_with_reminders(config);
    names();
    typing(config);
    games();
    ui_init(&config, 0, AT(13, 6));
    battery(bat, 20);
    ui_tick(130000, AT(23, 58));
    save("home-low-battery");
    snprintf(reader, sizeof(reader), "%s/charging", s_dir);
    battery(reader, 1);
    power_open(bat, reader);
    battery(bat, 64);
    ui_tick(130000, AT(23, 59));
    save("home-charging");
    ui_tick(130000, (time_t)20721 * 86400 + 60); // a Friday in September: the longest date we have
    save("home-long-date");
    printf("%d failed\n", s_failed);
    return s_failed != 0;
}
