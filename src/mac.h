#pragma once

#include <poll.h>
#include <stdbool.h>
#include <stdint.h>
#include "link.h"

// Everything that is said over the line to the Mac: what the lists show, files for the books folder,
// and what the Mac's console asks:
//
//   Mac     time <tab> ms <tab> minutes east of UTC, and on the lines after it what the lists show
//           ls | rm <tab> name | open <tab> name | key <tab> code | type <tab> key (ui_type) | shot | focus [<tab> stop]
//           remind <tab> line | unremind <tab> number | remindtask <tab> id <tab> minutes from now, 0 for none
//   Kindle  now <tab> charge <tab> charging <tab> free MB <tab> screen <tab> address <tab> quarters turned <tab> timer <tab> minutes
//   Kindle  reminders, then for each a line: time <tab> title <tab> task's id or nothing <tab> number
//   Kindle  shot <tab> bytes in all <tab> offset, then a line of base64 (fb.h has the picture's form)

typedef struct {
    int port, announce_port;
    const char *key_file;
    bool set_clock; // the firewall blocks internet time, so take the Mac's
} mac_config_t;

void mac_open(const mac_config_t *config);
void mac_fds(struct pollfd p[LINK_FDS]);
void mac_run(const struct pollfd p[LINK_FDS], int64_t now);

// Before the Kindle sleeps (link_rest).
void mac_rest(void);

// Tells the Mac something, for ui_config_t.
void mac_ask(const char *what);

// Presses one of the Kindle's own buttons, also while a book is open.
void mac_press(int code);

// Shown on the console.
void mac_address(const char *address);
