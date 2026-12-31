#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "link.h"
#include "monocypher.h"

#define MAGIC "KDL1"
#define LABEL "kindle-desk link 1"
#define RANDOM 16
#define HELLO (4 + RANDOM)
#define HEAD 4
#define TAG 16
#define PROVE_MS 5000   // to send a first valid message
#define SILENT_MS 60000 // the helper speaks every 20 s
#define ANNOUNCE_MS 5000
#define SEND_MS 3000

typedef struct {
    int fd;
    bool has_keys;
    uint8_t ours[RANDOM], in_key[32], out_key[32];
    uint64_t in_count, out_count;
    uint8_t buf[HEAD + LINK_MAX_TEXT + TAG];
    size_t len;
    int64_t heard;
} peer_t;

// A newcomer takes the line only after its first valid message, so a stranger cannot cut off the
// Mac, and a Mac that slept can come back while its old connection still looks open.
static peer_t s_peers[2] = { { .fd = -1 }, { .fd = -1 } };
static peer_t *s_mac = &s_peers[0], *s_new = &s_peers[1];
static int s_listener = -1, s_shout = -1;
static uint8_t s_key[32];
static link_config_t s_config;
static int64_t s_announce_at;

static bool random_bytes(uint8_t *out, size_t len)
{
    int fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    bool ok = fd >= 0 && read(fd, out, len) == (ssize_t)len;
    if (fd >= 0) {
        close(fd);
    }
    return ok;
}

static bool load_key(const char *path)
{
    char hex[65] = "";
    FILE *f = fopen(path, "r");
    bool ok = f && fread(hex, 1, 64, f) == 64;
    if (f) {
        fclose(f);
    }
    for (int i = 0; ok && i < 32; i++) {
        unsigned byte;
        int used = 0;
        ok = sscanf(hex + 2 * i, "%2x%n", &byte, &used) == 1 && used == 2;
        s_key[i] = (uint8_t)byte;
    }
    crypto_wipe(hex, sizeof(hex));
    return ok;
}

static void nonce(uint8_t out[12], uint64_t count)
{
    memset(out, 0, 12);
    for (int i = 0; i < 8; i++) {
        out[i] = (uint8_t)(count >> (8 * i));
    }
}

static void hang_up(peer_t *p)
{
    if (p->fd >= 0) {
        close(p->fd);
    }
    crypto_wipe(p, sizeof(*p));
    p->fd = -1;
}

static void lost(void)
{
    hang_up(s_mac);
    printf("mac gone\n");
    s_config.on_lost();
}

static bool send_on(peer_t *p, const char *text)
{
    static uint8_t out[HEAD + LINK_MAX_TEXT + TAG];
    size_t len = strlen(text);
    if (len > LINK_MAX_TEXT) {
        return false;
    }
    for (int i = 0; i < HEAD; i++) {
        out[i] = (uint8_t)(len >> (24 - 8 * i));
    }
    uint8_t n[12];
    nonce(n, p->out_count++);
    crypto_aead_ctx ctx;
    crypto_aead_init_ietf(&ctx, p->out_key, n);
    crypto_aead_write(&ctx, out + HEAD, out + HEAD + len, out, HEAD, (const uint8_t *)text, len);
    crypto_wipe(&ctx, sizeof(ctx));
    size_t all = HEAD + len + TAG;
    for (size_t done = 0; done < all;) {
        ssize_t sent = send(p->fd, out + done, all - done, MSG_NOSIGNAL);
        if (sent > 0) {
            done += (size_t)sent;
        } else if (errno != EINTR) {
            struct pollfd w = { .fd = p->fd, .events = POLLOUT }; // a long message may have to wait for room
            if (errno != EAGAIN || poll(&w, 1, SEND_MS) <= 0) {
                return false;
            }
        }
    }
    return true;
}

static void make_keys(peer_t *p, const uint8_t *theirs)
{
    uint8_t both[64];
    crypto_blake2b_ctx ctx;
    crypto_blake2b_init(&ctx, sizeof(both));
    crypto_blake2b_update(&ctx, s_key, sizeof(s_key));
    crypto_blake2b_update(&ctx, (const uint8_t *)LABEL, strlen(LABEL));
    crypto_blake2b_update(&ctx, p->ours, RANDOM);
    crypto_blake2b_update(&ctx, theirs, RANDOM);
    crypto_blake2b_final(&ctx, both);
    memcpy(p->in_key, both, 32);
    memcpy(p->out_key, both + 32, 32);
    crypto_wipe(both, sizeof(both));
    p->has_keys = true;
}

// Takes one whole piece from the front of the buffer. 1 = took one, 0 = needs more, -1 = not the Mac.
static int take(peer_t *p, char *text)
{
    size_t used;
    *text = 0;
    if (!p->has_keys) {
        if (p->len < HELLO) {
            return 0;
        }
        if (memcmp(p->buf, MAGIC, 4) != 0) {
            return -1;
        }
        make_keys(p, p->buf + 4);
        used = HELLO;
    } else {
        size_t len = 0;
        for (int i = 0; i < HEAD && p->len >= HEAD; i++) {
            len = len << 8 | p->buf[i];
        }
        if (len > LINK_MAX_TEXT) {
            return -1;
        }
        used = HEAD + len + TAG;
        if (p->len < HEAD || p->len < used) {
            return 0;
        }
        uint8_t n[12];
        nonce(n, p->in_count++);
        crypto_aead_ctx ctx;
        crypto_aead_init_ietf(&ctx, p->in_key, n);
        int bad = crypto_aead_read(&ctx, (uint8_t *)text, p->buf + HEAD + len, p->buf, HEAD, p->buf + HEAD, len);
        crypto_wipe(&ctx, sizeof(ctx));
        if (bad) {
            return -1;
        }
        text[len] = 0;
    }
    p->len -= used;
    memmove(p->buf, p->buf + used, p->len);
    return 1;
}

// False when the connection is over.
static bool read_from(peer_t *p, int64_t now)
{
    static char text[LINK_MAX_TEXT + 1];
    ssize_t n = recv(p->fd, p->buf + p->len, sizeof(p->buf) - p->len, 0);
    if (n <= 0) {
        return n < 0 && (errno == EAGAIN || errno == EINTR);
    }
    p->len += (size_t)n;
    int got;
    bool keyed = p->has_keys;
    while ((got = take(p, text)) > 0) {
        if (!keyed) {
            keyed = true; // that was the greeting, not a message
            continue;
        }
        if (p == s_new) {
            hang_up(s_mac);
            s_new = s_mac;
            s_mac = p;
            printf("mac here\n");
            if (!send_on(p, "ready")) {
                return false;
            }
        }
        p->heard = now;
        s_config.on_text(text);
    }
    return got == 0;
}

static void answer(int64_t now)
{
    struct sockaddr_in from;
    socklen_t size = sizeof(from);
    int fd = accept(s_listener, (struct sockaddr *)&from, &size);
    if (fd < 0) {
        return;
    }
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    fcntl(fd, F_SETFL, O_NONBLOCK);
    uint8_t hello[HELLO] = MAGIC;
    s_new->fd = fd;
    s_new->heard = now;
    if (!random_bytes(s_new->ours, RANDOM)) {
        hang_up(s_new);
        return;
    }
    memcpy(hello + 4, s_new->ours, RANDOM);
    if (send(fd, hello, HELLO, MSG_NOSIGNAL) != HELLO) {
        hang_up(s_new);
    }
}

// "Here I am" to every network we are on, so the Mac does not need our address. It says nothing
// secret, and whoever answers still has to know the key.
static void announce(void)
{
    char text[32];
    int len = snprintf(text, sizeof(text), "%s here %d", MAGIC, s_config.port);
    struct ifaddrs *list = NULL;
    if (getifaddrs(&list) != 0) {
        return;
    }
    for (struct ifaddrs *i = list; i; i = i->ifa_next) {
        if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET && (i->ifa_flags & IFF_UP) &&
            (i->ifa_flags & IFF_BROADCAST) && i->ifa_broadaddr) {
            struct sockaddr_in to = *(struct sockaddr_in *)(void *)i->ifa_broadaddr;
            to.sin_family = AF_INET;
            to.sin_port = htons((uint16_t)s_config.announce_port);
            sendto(s_shout, text, (size_t)len, MSG_NOSIGNAL, (struct sockaddr *)&to, sizeof(to));
        }
    }
    freeifaddrs(list);
}

void link_open(const link_config_t *config)
{
    s_config = *config;
    if (!load_key(config->key_file)) {
        printf("no key in %s: the Mac cannot connect\n", config->key_file);
        return;
    }
    int one = 1;
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons((uint16_t)config->port) };
    s_listener = socket(AF_INET, SOCK_STREAM, 0);
    if (s_listener < 0 || setsockopt(s_listener, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one)) != 0 ||
        bind(s_listener, (struct sockaddr *)&a, sizeof(a)) != 0 || listen(s_listener, 2) != 0) {
        fprintf(stderr, "cannot listen for the Mac on port %d: %s\n", config->port, strerror(errno));
        exit(1);
    }
    fcntl(s_listener, F_SETFD, FD_CLOEXEC);
    if (config->announce_port) {
        s_shout = socket(AF_INET, SOCK_DGRAM, 0);
        setsockopt(s_shout, SOL_SOCKET, SO_BROADCAST, &one, sizeof(one));
        fcntl(s_shout, F_SETFD, FD_CLOEXEC);
        fcntl(s_shout, F_SETFL, O_NONBLOCK);
    }
}

void link_fds(struct pollfd p[LINK_FDS])
{
    p[0] = (struct pollfd) { .fd = s_new->fd < 0 ? s_listener : -1, .events = POLLIN };
    p[1] = (struct pollfd) { .fd = s_mac->fd, .events = POLLIN };
    p[2] = (struct pollfd) { .fd = s_new->fd, .events = POLLIN };
}

void link_run(const struct pollfd p[LINK_FDS], int64_t now)
{
    if (s_mac->fd >= 0 && ((p[1].revents && !read_from(s_mac, now)) || now - s_mac->heard > SILENT_MS)) {
        lost();
    }
    if (s_new->fd >= 0) {
        peer_t *guest = s_new;
        bool ok = !p[2].revents || read_from(guest, now);
        if (guest == s_mac && !ok) {
            lost();
        } else if (guest == s_new && (!ok || now - guest->heard > PROVE_MS)) {
            printf("a caller without the key was refused\n");
            hang_up(guest);
        }
    }
    if (p[0].revents & POLLIN && s_new->fd < 0) {
        answer(now);
    }
    if (s_shout >= 0 && s_mac->fd < 0 && now >= s_announce_at) {
        s_announce_at = now + ANNOUNCE_MS;
        announce();
    }
}

void link_rest(void)
{
    hang_up(s_new);
    if (s_mac->fd >= 0) {
        lost();
    }
}

bool link_send(const char *text)
{
    if (s_mac->fd < 0) {
        return false;
    }
    if (!send_on(s_mac, text)) {
        lost();
        return false;
    }
    return true;
}
