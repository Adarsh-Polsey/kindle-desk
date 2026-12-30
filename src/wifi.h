#pragma once

#include <stdbool.h>

// The Kindle's Wi-Fi, through a script (kindle/wifi.sh) that runs beside us, because looking for
// networks and joining one take many seconds.

#define WIFI_MAX 20

typedef struct {
    char name[36];
    int bars; // 0 to 5
    bool locked, known, joined;
} net_t;

void wifi_open(const char *script);

// Each starts something; wifi_tick() says when there is news. Only one thing at a time: another
// call before it has ended is dropped.
void wifi_look(void);
void wifi_switch(bool on);
void wifi_join(const net_t *net, const char *password); // NULL for a network it knows, or an open one
void wifi_forget(const net_t *net);

bool wifi_tick(void);
bool wifi_busy(void);

bool wifi_on(void);
int wifi_count(void);
const net_t *wifi_at(int i);

// What is going on or went wrong, or "".
const char *wifi_says(void);
