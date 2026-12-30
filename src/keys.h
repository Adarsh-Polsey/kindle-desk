#pragma once

#include <stdbool.h>
#include <stddef.h>

// The Kindle 4's buttons, by their Linux key codes.
enum {
    KEY_KEYBOARD = 29,
    KEY_HOME_BUTTON = 102,
    KEY_UP_ARROW = 103,
    KEY_LEFT_FORWARD = 104,
    KEY_LEFT_ARROW = 105,
    KEY_RIGHT_ARROW = 106,
    KEY_DOWN_ARROW = 108,
    KEY_RIGHT_BACK = 109,
    KEY_MENU_BUTTON = 139,
    KEY_BACK_BUTTON = 158,
    KEY_RIGHT_FORWARD = 191,
    KEY_LEFT_BACK = 193,
    KEY_PRESS = 194,
};

#define KEY_DEVICES 2

// Opens the input devices named in `paths`, split by ':'. A missing one is only reported.
void keys_open(const char *paths, int fds[KEY_DEVICES]);

// Calls on_key for each button pressed on *fd. Closes it and sets it to -1 when it is gone.
void keys_read(int *fd, void (*on_key)(int code));

// Whether a button is down right now.
bool keys_held(int code);
