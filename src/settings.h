#pragma once

#include <stdbool.h>

// The Settings page, its Wi-Fi page, and the keyboard for a password. What it changes is in config.h
// ("dock", "off" and "play" in minutes, 0 for never or no limit), wifi.h and focus.h.

typedef enum {
    SET_STAY,
    SET_CHANGED,
    SET_CLEAN, // another page: flash the ghosts away
    SET_LEAVE,
    SET_TURN,  // turn the screen a quarter
    SET_SLEEP, // now
    SET_QUIT,  // to the Kindle's own reader
} set_did_t;

void settings_open(void);
set_did_t settings_key(int code);
set_did_t settings_type(const char *key);

// True while letters are typed, so they are no shortcuts.
bool settings_writes(void);

void settings_draw(int turn, const char *address);

#define DOCK_AFTER 5 // minutes, until something else is chosen
#define OFF_AFTER 60
#define PLAY_FOR 15
