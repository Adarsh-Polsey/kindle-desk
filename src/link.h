#pragma once

#include <poll.h>
#include <stdbool.h>
#include <stdint.h>

// The line to the Mac helper (mac/helper.mjs). The Mac dials in on Wi-Fi or the cable, both sides
// prove they hold the same 32-byte key, and every message is encrypted (ChaCha20-Poly1305) and
// counted, so nobody else on the network can read, change or replay one.
//
// Each side first sends "KDL1" and 16 random bytes. The two keys, one per direction, are the halves
// of BLAKE2b-512(key, "kindle-desk link 1", Kindle's random, Mac's random). A message is its
// length (4 bytes, big-endian, also authenticated), the encrypted text and a 16-byte tag.

#define LINK_FDS 3
#define LINK_MAX_TEXT (32 * 1024)

typedef struct {
    int port;                          // where the Mac dials in
    int announce_port;                 // told to the network while no Mac is there; 0 for never
    const char *key_file;              // 64 hex characters; without it the line stays closed
    void (*on_text)(const char *text); // a message from the Mac
    void (*on_lost)(void);             // the Mac went away
} link_config_t;

void link_open(const link_config_t *config);

// The sockets to wait on, then what to do after the wait.
void link_fds(struct pollfd p[LINK_FDS]);
void link_run(const struct pollfd p[LINK_FDS], int64_t now);

// Ends the line, before the Kindle sleeps: what the Mac sent last must not be read hours later, the time least of
// all. The Mac dials in again.
void link_rest(void);

// False when no Mac is there.
bool link_send(const char *text);
