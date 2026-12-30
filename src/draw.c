#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "draw.h"

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#include "stb_truetype.h"
#pragma clang diagnostic pop

static const uint8_t BOLD_TTF[] = {
#embed "../fonts/jakarta_extrabold.ttf"
};
static const uint8_t TEXT_TTF[] = {
#embed "../fonts/jakarta_medium.ttf"
};
static const uint8_t MONO_TTF[] = {
#embed "../fonts/jetbrains_mono_bold.ttf"
};

static const uint8_t TERM_TTF[] = {
#embed "../fonts/jetbrains_mono_term.ttf"
};

#define CELL_W 10
#define CELL_H 20
#define CELL_BASE 16

uint8_t draw_px[W * H];
static int s_turn;
static stbtt_fontinfo s_term;
static stbtt_fontinfo s_font[3];

void draw_init(void)
{
    if (!stbtt_InitFont(&s_font[FONT_BOLD], BOLD_TTF, 0) || !stbtt_InitFont(&s_font[FONT_TEXT], TEXT_TTF, 0) ||
        !stbtt_InitFont(&s_font[FONT_MONO], MONO_TTF, 0) || !stbtt_InitFont(&s_term, TERM_TTF, 0)) {
        fprintf(stderr, "fonts are damaged\n");
        exit(1);
    }
}

void draw_clear(void)
{
    memset(draw_px, PAPER, sizeof(draw_px));
}

void draw_turn(int quarters)
{
    s_turn = quarters & 3;
}

int draw_w(void)
{
    return s_turn & 1 ? H : W;
}

int draw_h(void)
{
    return s_turn & 1 ? W : H;
}

void draw_place(int *x, int *y, int *w, int *h)
{
    int px = *x, py = *y, pw = *w, ph = *h;
    if (s_turn == 1) {
        *x = W - py - ph;
        *y = px;
    } else if (s_turn == 2) {
        *x = W - px - pw;
        *y = H - py - ph;
    } else if (s_turn == 3) {
        *x = py;
        *y = H - px - pw;
    }
    if (s_turn & 1) {
        *w = ph;
        *h = pw;
    }
}

void draw_fill(int x, int y, int w, int h, uint8_t color)
{
    draw_place(&x, &y, &w, &h);
    for (int r = y; r < y + h; r++) {
        memset(draw_px + r * W + x, color, (size_t)w);
    }
}

static void blend(int x, int y, uint8_t color, int cover)
{
    int one = 1, high = 1;
    draw_place(&x, &y, &one, &high);
    if (x >= 0 && x < W && y >= 0 && y < H) {
        uint8_t *d = &draw_px[y * W + x];
        *d = (uint8_t)((*d * (255 - cover) + color * cover) / 255);
    }
}

void draw_round(int x, int y, int w, int h, float r, float border, uint8_t color)
{
    for (int py = y; py < y + h; py++) {
        for (int px = x; px < x + w; px++) {
            // Distance to the edge: negative inside.
            float qx = fabsf((float)px + 0.5f - (float)x - (float)w / 2) - (float)w / 2 + r;
            float qy = fabsf((float)py + 0.5f - (float)y - (float)h / 2) - (float)h / 2 + r;
            float d = hypotf(fmaxf(qx, 0), fmaxf(qy, 0)) + fminf(fmaxf(qx, qy), 0) - r;
            if (border > 0) {
                d = fmaxf(d, -d - border);
            }
            float cover = fminf(fmaxf(0.5f - d, 0), 1);
            blend(px, py, color, (int)(cover * 255));
        }
    }
}

void draw_ring(int cx, int cy, int r, int wide, float part, uint8_t color)
{
    for (int y = -r - 1; y <= r; y++) {
        for (int x = -r - 1; x <= r; x++) {
            float fx = (float)x + 0.5f, fy = (float)y + 0.5f, d = hypotf(fx, fy);
            float cover = fminf(fminf((float)r - d, d - (float)(r - wide)) + 0.5f, 1);
            if (cover <= 0) {
                continue;
            }
            float turn = atan2f(fx, -fy) / 6.2831853f;
            if ((turn < 0 ? turn + 1 : turn) < part) {
                blend(cx + x, cy + y, color, (int)(cover * 255));
            }
        }
    }
}

void draw_line(float x0, float y0, float x1, float y1, int wide, uint8_t color)
{
    float half = (float)wide / 2, dx = x1 - x0, dy = y1 - y0, long2 = dx * dx + dy * dy;
    int left = (int)(fminf(x0, x1) - half) - 1, right = (int)(fmaxf(x0, x1) + half) + 1;
    int top = (int)(fminf(y0, y1) - half) - 1, bottom = (int)(fmaxf(y0, y1) + half) + 1;
    for (int y = top; y <= bottom; y++) {
        for (int x = left; x <= right; x++) {
            // The distance to the nearest point of the line.
            float px = (float)x + 0.5f - x0, py = (float)y + 0.5f - y0;
            float along = long2 > 0 ? fminf(fmaxf((px * dx + py * dy) / long2, 0), 1) : 0;
            float cover = fminf(fmaxf(half + 0.5f - hypotf(px - along * dx, py - along * dy), 0), 1);
            blend(x, y, color, (int)(cover * 255));
        }
    }
}

// The next character of UTF-8 text, or '?' for a broken one.
static int next_char(const char **s, const char *end)
{
    uint8_t c = (uint8_t)*(*s)++;
    int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    int code = more ? c & (0x3F >> more) : c < 0x80 ? c : '?';
    for (; more > 0; more--) {
        if (*s >= end || ((uint8_t)**s & 0xC0) != 0x80) {
            return '?';
        }
        code = code << 6 | ((uint8_t)*(*s)++ & 0x3F);
    }
    return code;
}

// The next character that this font can draw, or 0 at the end. Names of books come in UTF-8.
static int letter(const stbtt_fontinfo *f, const char **s)
{
    int code;
    do {
        code = **s ? next_char(s, *s + 4) : 0;
        if (code == '?' && !**s && (*s)[-1] != '?') {
            code = 0; // the text was cut off in the middle of it
        }
    } while (code >= 0x300 && code < 0x370); // an accent of its own: the letter has to do
    return !code || stbtt_FindGlyphIndex(f, code) ? code : '?';
}

// From this character to the next one, which may be 0.
static float advance(const stbtt_fontinfo *f, float scale, int code, int next, int spacing)
{
    int adv, lsb;
    stbtt_GetCodepointHMetrics(f, code, &adv, &lsb);
    return scale * (float)(adv + (next ? stbtt_GetCodepointKernAdvance(f, code, next) : 0)) + (float)(next ? spacing : 0);
}

static void glyph(const stbtt_fontinfo *f, float scale, int code, float x, int y, uint8_t color)
{
    int gw, gh, ox, oy;
    uint8_t *g = stbtt_GetCodepointBitmap(f, scale, scale, code, &gw, &gh, &ox, &oy);
    for (int r = 0; g && r < gh; r++) {
        for (int c = 0; c < gw; c++) {
            blend((int)(x + 0.5f) + ox + c, y + oy + r, color, g[r * gw + c]);
        }
    }
    stbtt_FreeBitmap(g, NULL);
}

static float width_of(const stbtt_fontinfo *f, float scale, const char *s, int spacing)
{
    float width = 0;
    for (int code = letter(f, &s), next; code; code = next) {
        next = letter(f, &s);
        width += advance(f, scale, code, next, spacing);
    }
    return width;
}

int draw_width(font_t font, const char *s, float size)
{
    const stbtt_fontinfo *f = &s_font[font];
    return (int)ceilf(width_of(f, stbtt_ScaleForPixelHeight(f, size), s, 0));
}

void draw_cut(font_t font, char *s, float size, int max_w)
{
    const stbtt_fontinfo *f = &s_font[font];
    float scale = stbtt_ScaleForPixelHeight(f, size);
    for (size_t n = strlen(s); n > 4 && width_of(f, scale, s, 0) > (float)max_w;) {
        n -= 4; // the dots and one more
        while (n > 1 && (((uint8_t)s[n] & 0xC0) == 0x80 || s[n - 1] == ' ')) {
            n--; // not in the middle of a character, and no space before the dots
        }
        memcpy(s + n, "...", 4);
        n += 3;
    }
}

void draw_text(font_t font, const char *s, float size, int spacing, align_t align, int x, int y, int max_w,
               uint8_t color)
{
    const stbtt_fontinfo *f = &s_font[font];
    float scale, width;
    for (;; size -= 1) {
        scale = stbtt_ScaleForPixelHeight(f, size);
        width = width_of(f, scale, s, spacing);
        if (width <= (float)max_w || size <= 10) {
            break;
        }
    }
    float at = (float)x - (align == CENTER ? width / 2 : align == RIGHT ? width : 0);
    for (int code = letter(f, &s), next; code; code = next) {
        next = letter(f, &s);
        glyph(f, scale, code, at, y, color);
        at += advance(f, scale, code, next, spacing);
    }
}

void draw_cells(const char *s, size_t len, int x, int y, uint8_t color)
{
    // A screen has 2,000 cells and few different characters, so each is made only once.
    static struct {
        int code, w, h, ox, oy;
        uint8_t *px;
    } made[512];
    float scale = stbtt_ScaleForMappingEmToPixels(&s_term, CELL_W / 0.6f);
    for (const char *end = s + len; s < end; x += CELL_W) {
        int code = next_char(&s, end);
        typeof(&made[0]) g = &made[code % 512];
        if (code <= ' ') {
            continue;
        }
        if (g->code != code) {
            stbtt_FreeBitmap(g->px, NULL);
            g->code = code;
            g->px = stbtt_GetCodepointBitmap(&s_term, scale, scale, code, &g->w, &g->h, &g->ox, &g->oy);
        }
        for (int r = 0; g->px && r < g->h; r++) {
            for (int c = 0; c < g->w; c++) {
                blend(x + g->ox + c, y + CELL_BASE + g->oy + r, color, g->px[r * g->w + c]);
            }
        }
    }
}

void draw_digits(font_t font, const char *s, float size, int cx, int y, uint8_t color)
{
    const stbtt_fontinfo *f = &s_font[font];
    float scale = stbtt_ScaleForPixelHeight(f, size), cell = 0, width = 0;
    for (const char *d = "0123456789"; *d; d++) {
        cell = fmaxf(cell, advance(f, scale, *d, 0, 0));
    }
    for (const char *p = s; *p; p++) {
        width += *p >= '0' && *p <= '9' ? cell : advance(f, scale, *p, 0, 0);
    }
    float x = (float)cx - width / 2;
    for (const char *p = s; *p; p++) {
        float own = advance(f, scale, *p, 0, 0);
        float box = *p >= '0' && *p <= '9' ? cell : own;
        glyph(f, scale, *p, x + (box - own) / 2, y, color);
        x += box;
    }
}
