#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __linux__
#include <linux/fb.h>
#endif
#include "fb.h"

// Amazon's e-ink driver, not in the kernel headers.
#define FBIO_EINK_UPDATE_DISPLAY_AREA 0x46DD
enum { FX_PARTIAL = 0, FX_FAST = 2, FX_SLOW = 3 }; // FX_SLOW is a full flash, even where no pixel changed
struct update_area {
    int x1, y1, x2, y2;
    int which_fx;
    uint8_t *buffer;
};

static int s_fd = -1;
static bool s_device;
static uint8_t s_shown[W * H]; // in the screen's own values: 0 is white
static bool s_known;           // false until the first frame

void fb_open(const char *path)
{
    struct stat st;
    s_fd = open(path, O_RDWR | O_CLOEXEC);
    if (s_fd < 0 || fstat(s_fd, &st) != 0) {
        fprintf(stderr, "cannot open the screen %s: %s\n", path, strerror(errno));
        exit(1);
    }
    s_device = S_ISCHR(st.st_mode);
#ifdef __linux__
    struct fb_var_screeninfo v;
    struct fb_fix_screeninfo f;
    if (s_device && (ioctl(s_fd, FBIOGET_VSCREENINFO, &v) != 0 || ioctl(s_fd, FBIOGET_FSCREENINFO, &f) != 0 ||
                     v.xres != W || v.yres != H || v.bits_per_pixel != 8 || f.line_length != W)) {
        fprintf(stderr, "%s is not a 600 x 800 grey screen\n", path);
        exit(1);
    }
#endif
}

void fb_forget(void)
{
    s_known = false;
}

size_t fb_shot(uint8_t out[FB_SHOT_MAX])
{
    static uint8_t px[W * H];
    size_t n = 0;
    if (pread(s_fd, px, sizeof(px), 0) != (ssize_t)sizeof(px)) {
        return 0;
    }
    for (int i = 0, run; i < W * H; i += run) {
        uint8_t grey = (uint8_t)(0xFF - px[i]) >> 4;
        for (run = 1; i + run < W * H && run < 0xFFFF && (uint8_t)(0xFF - px[i + run]) >> 4 == grey; run++) {
        }
        if (run <= 15) {
            out[n++] = (uint8_t)(grey << 4 | (run - 1));
        } else {
            out[n++] = (uint8_t)(grey << 4 | 15);
            out[n++] = (uint8_t)run;
            out[n++] = (uint8_t)(run >> 8);
        }
    }
    return n;
}

bool fb_read(uint8_t px[W * H])
{
    if (pread(s_fd, px, W * H, 0) != W * H) {
        return false;
    }
    for (int i = 0; i < W * H; i++) {
        px[i] = (uint8_t)(0xFF - px[i]);
    }
    return true;
}

void fb_patch(const uint8_t *px, int x, int y, int w, int h, fb_how_t how)
{
    uint8_t row[W];
    for (int r = y; r < y + h; r++) {
        for (int c = 0; c < w; c++) {
            row[c] = (uint8_t)(0xFF - px[r * W + x + c]);
        }
        if (pwrite(s_fd, row, (size_t)w, (off_t)r * W + x) != w) {
            return;
        }
    }
    struct update_area a = { x, y, x + w, y + h, how == FB_FAST ? FX_FAST : FX_PARTIAL, NULL };
    if (s_device) {
        ioctl(s_fd, FBIO_EINK_UPDATE_DISPLAY_AREA, &a);
    }
}

void fb_show(const uint8_t *px, fb_how_t how)
{
    bool full = how == FB_FULL;
    int x1 = W, y1 = H, x2 = 0, y2 = 0;
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            uint8_t v = (uint8_t)(0xFF - px[y * W + x]);
            if (v != s_shown[y * W + x] || !s_known) {
                s_shown[y * W + x] = v;
                x1 = x < x1 ? x : x1;
                x2 = x >= x2 ? x + 1 : x2;
                y1 = y < y1 ? y : y1;
                y2 = y + 1;
            }
        }
    }
    full |= !s_known;
    s_known = true;
    if (full) {
        x1 = y1 = 0;
        x2 = W;
        y2 = H;
    } else if (x1 >= x2) {
        return; // nothing changed
    }
    size_t len = (size_t)(y2 - y1) * W;
    if (pwrite(s_fd, s_shown + y1 * W, len, (off_t)y1 * W) != (ssize_t)len) {
        fprintf(stderr, "cannot write to the screen: %s\n", strerror(errno));
        return;
    }
    struct update_area a = { x1, y1, x2, y2, full ? FX_SLOW : how == FB_FAST ? FX_FAST : FX_PARTIAL, NULL };
    if (s_device && ioctl(s_fd, FBIO_EINK_UPDATE_DISPLAY_AREA, &a) < 0) {
        fprintf(stderr, "cannot refresh the screen: %s\n", strerror(errno));
    }
}
