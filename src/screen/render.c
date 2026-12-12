/* Drawing Unspilt's own screen. See render.h.
 *
 * The same composition as the web view (web/view.css): pale paper, the sage table band
 * with the grip's name and the painting of the hand crossing its edges, the plum level that
 * never tilts while a grip is held, and below it the forearm ring of pads and the strip
 * (muscles, decoder, hand on one clock). Sized to be read on video from about 2 m.
 * Brand laws: .design/brand/CHARTER.md (plum twice at most, no alarm colour, grip names in
 * lowercase, ink on sage or chalk). */
#include "render.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "stb_truetype.h"

#define PAPER    0xe4e8e2u
#define SAGE     0x8e988eu
#define INK      0x221d19u
#define INK2     0x332c27u
#define PLUM     0x691660u
#define CHALK    0xf1eee6u
#define PADPRINT 0xb06a5eu

/* layout, on the 1920 x 1080 frame */
#define BAND_TOP    170
#define BAND_BOT    745
#define ART_X       880
#define ART_Y       105
#define NAME_X      72
#define NAME_BASE   410
#define NAME_MAXW   800
#define LEVEL_Y     484
#define LEVEL_END   905
#define SAY_Y       564
#define SAY_SIZE    48
#define SAY_LINE    58
#define SAY_MAXW    850
#define ASKED_SIZE  36
#define RING_X      240
#define RING_Y      930
#define RING_R      88
#define STRIP_LAB   470
#define STRIP_X0    640
#define STRIP_X1    1848

enum { F_DISPLAY, F_UI, F_UIB, F_N };
static const char *const FONT_FILES[F_N] = { "display.ttf", "ui.ttf", "ui-bold.ttf" };
static const char *const ART_NAMES[] = { "open", "power", "tripod", "pinch", "lateral", "point" };
#define N_ART (int)(sizeof ART_NAMES / sizeof ART_NAMES[0])

typedef struct {
    unsigned char *data;
    stbtt_fontinfo info;
} font_t;

typedef struct {
    int used, font, size;
    uint32_t cp;
    int w, h, xoff, yoff;
    float adv;
    unsigned char *bmp;
} glyph_t;

#define GCAP 4096

typedef struct {
    int w, h;
    uint32_t *px;            /* premultiplied, 0xAARRGGBB */
} art_t;

struct scr {
    font_t font[F_N];
    glyph_t glyphs[GCAP];
    art_t art[N_ART];
    uint32_t *bg;            /* paper, band and grain */
    uint32_t *comp;          /* bg with the current painting and the wordmark on it */
    const art_t *comp_art;
};

/* ---------------------------------------------------------------- files */

static unsigned char *slurp(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *b = n > 0 ? malloc((size_t)n) : NULL;
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) {
        free(b);
        b = NULL;
    }
    fclose(f);
    if (b && len) {
        *len = (size_t)n;
    }
    return b;
}

static int load_art(art_t *a, const char *path)
{
    size_t n = 0;
    unsigned char *b = slurp(path, &n);
    if (!b || n < 12 || memcmp(b, "URGB", 4)) {
        free(b);
        return -1;
    }
    uint32_t w, h;
    memcpy(&w, b + 4, 4);
    memcpy(&h, b + 8, 4);
    if ((size_t)w * h * 4 + 12 != n) {
        free(b);
        return -1;
    }
    a->w = (int)w;
    a->h = (int)h;
    a->px = malloc((size_t)w * h * 4);
    for (size_t i = 0; i < (size_t)w * h; i++) {
        const unsigned char *p = b + 12 + i * 4;
        a->px[i] = (uint32_t)p[3] << 24 | (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
    }
    free(b);
    return 0;
}

/* ---------------------------------------------------------------- pixels */

typedef struct {
    uint32_t *px;
    int stride;
} canvas_t;

static inline uint32_t mix(uint32_t dst, uint32_t rgb, int a)
{
    if (a <= 0) return dst;
    if (a >= 255) return 0xff000000u | rgb;
    const int dr = (dst >> 16) & 255, dg = (dst >> 8) & 255, db = dst & 255;
    const int sr = (rgb >> 16) & 255, sg = (rgb >> 8) & 255, sb = rgb & 255;
    const int r = dr + ((sr - dr) * a + 127) / 255;
    const int g = dg + ((sg - dg) * a + 127) / 255;
    const int b = db + ((sb - db) * a + 127) / 255;
    return 0xff000000u | (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)b;
}

static void rect(canvas_t *c, int x, int y, int w, int h, uint32_t rgb, int a)
{
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > SCR_W ? SCR_W : x + w, y1 = y + h > SCR_H ? SCR_H : y + h;
    for (int j = y0; j < y1; j++) {
        uint32_t *row = c->px + (size_t)j * c->stride;
        for (int i = x0; i < x1; i++) {
            row[i] = mix(row[i], rgb, a);
        }
    }
}

/* A filled disc (ring_w 0) or a ring of width ring_w, anti-aliased. */
static void disc(canvas_t *c, float cx, float cy, float r, float ring_w, uint32_t rgb, int a)
{
    const float ext = r + ring_w + 1.5f;
    int x0 = (int)floorf(cx - ext), x1 = (int)ceilf(cx + ext);
    int y0 = (int)floorf(cy - ext), y1 = (int)ceilf(cy + ext);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > SCR_W - 1) x1 = SCR_W - 1;
    if (y1 > SCR_H - 1) y1 = SCR_H - 1;
    for (int j = y0; j <= y1; j++) {
        uint32_t *row = c->px + (size_t)j * c->stride;
        for (int i = x0; i <= x1; i++) {
            const float dx = (float)i + 0.5f - cx, dy = (float)j + 0.5f - cy;
            const float d = sqrtf(dx * dx + dy * dy);
            float cov = ring_w > 0 ? 0.5f * ring_w + 0.5f - fabsf(d - r) : r + 0.5f - d;
            if (cov <= 0) continue;
            if (cov > 1) cov = 1;
            row[i] = mix(row[i], rgb, (int)(cov * (float)a));
        }
    }
}

/* A small triangle pointing down (filled) or an outline of one, for kill and restart marks. */
static void tri(canvas_t *c, int cx, int top, int half, int filled, uint32_t rgb)
{
    for (int k = 0; k <= half; k++) {
        const int y = top + k, w = half - k;
        if (filled || k == 0 || k >= half - 1) {
            rect(c, cx - w, y, 2 * w + 1, 1, rgb, 255);
        } else {
            rect(c, cx - w, y, 2, 1, rgb, 255);
            rect(c, cx + w - 1, y, 2, 1, rgb, 255);
        }
    }
}

static void blit_art(canvas_t *c, const art_t *a, int x, int y)
{
    if (!a->px) return;
    for (int j = 0; j < a->h; j++) {
        const int yy = y + j;
        if (yy < 0 || yy >= SCR_H) continue;
        uint32_t *row = c->px + (size_t)yy * c->stride;
        const uint32_t *src = a->px + (size_t)j * a->w;
        for (int i = 0; i < a->w; i++) {
            const int xx = x + i;
            if (xx < 0 || xx >= SCR_W) continue;
            const uint32_t s = src[i];
            const uint32_t sa = s >> 24;
            if (!sa) continue;
            if (sa == 255) {
                row[xx] = s;
                continue;
            }
            const uint32_t d = row[xx], ia = 255 - sa;
            const uint32_t r = ((s >> 16) & 255) + (((d >> 16) & 255) * ia + 127) / 255;
            const uint32_t g = ((s >> 8) & 255) + (((d >> 8) & 255) * ia + 127) / 255;
            const uint32_t b = (s & 255) + ((d & 255) * ia + 127) / 255;
            row[xx] = 0xff000000u | (r > 255 ? 255 : r) << 16 | (g > 255 ? 255 : g) << 8 | (b > 255 ? 255 : b);
        }
    }
}

/* ---------------------------------------------------------------- text */

static uint32_t utf8_next(const char **p)
{
    const unsigned char *s = (const unsigned char *)*p;
    uint32_t c = s[0];
    int n = 1;
    if (c >= 0xf0 && s[1] && s[2] && s[3]) { c = (c & 7) << 18 | (s[1] & 63u) << 12 | (s[2] & 63u) << 6 | (s[3] & 63u); n = 4; }
    else if (c >= 0xe0 && s[1] && s[2]) { c = (c & 15) << 12 | (s[1] & 63u) << 6 | (s[2] & 63u); n = 3; }
    else if (c >= 0xc0 && s[1]) { c = (c & 31) << 6 | (s[1] & 63u); n = 2; }
    *p += n;
    return c;
}

static glyph_t *glyph(scr_t *s, int f, int size, uint32_t cp)
{
    uint32_t h = ((uint32_t)f * 31u + (uint32_t)size * 131u + cp * 2654435761u) % GCAP;
    for (int k = 0; k < GCAP; k++, h = (h + 1) % GCAP) {
        glyph_t *g = &s->glyphs[h];
        if (g->used && g->font == f && g->size == size && g->cp == cp) {
            return g;
        }
        if (!g->used) {
            const stbtt_fontinfo *fi = &s->font[f].info;
            const float sc = stbtt_ScaleForMappingEmToPixels(fi, (float)size);
            int adv, lsb;
            stbtt_GetCodepointHMetrics(fi, (int)cp, &adv, &lsb);
            g->used = 1;
            g->font = f;
            g->size = size;
            g->cp = cp;
            g->adv = (float)adv * sc;
            g->bmp = stbtt_GetCodepointBitmap(fi, sc, sc, (int)cp, &g->w, &g->h, &g->xoff, &g->yoff);
            return g;
        }
    }
    return NULL;
}

static float kern(scr_t *s, int f, int size, uint32_t a, uint32_t b)
{
    const stbtt_fontinfo *fi = &s->font[f].info;
    return (float)stbtt_GetCodepointKernAdvance(fi, (int)a, (int)b) * stbtt_ScaleForMappingEmToPixels(fi, (float)size);
}

static float text_w(scr_t *s, int f, int size, const char *str)
{
    float x = 0;
    uint32_t prev = 0;
    for (const char *p = str; *p;) {
        uint32_t cp = utf8_next(&p);
        glyph_t *g = glyph(s, f, size, cp);
        if (prev) x += kern(s, f, size, prev, cp);
        if (g) x += g->adv;
        prev = cp;
    }
    return x;
}

static float text(scr_t *s, canvas_t *c, int f, int size, float x, int base, uint32_t rgb, int alpha, const char *str)
{
    const float x0 = x;
    uint32_t prev = 0;
    for (const char *p = str; *p;) {
        uint32_t cp = utf8_next(&p);
        glyph_t *g = glyph(s, f, size, cp);
        if (prev) x += kern(s, f, size, prev, cp);
        if (g && g->bmp) {
            const int gx = (int)lroundf(x) + g->xoff, gy = base + g->yoff;
            for (int j = 0; j < g->h; j++) {
                const int yy = gy + j;
                if (yy < 0 || yy >= SCR_H) continue;
                uint32_t *row = c->px + (size_t)yy * c->stride;
                for (int i = 0; i < g->w; i++) {
                    const int xx = gx + i;
                    if (xx < 0 || xx >= SCR_W) continue;
                    const int a = g->bmp[j * g->w + i] * alpha / 255;
                    if (a) row[xx] = mix(row[xx], rgb, a);
                }
            }
        }
        if (g) x += g->adv;
        prev = cp;
    }
    return x - x0;
}

/* Wraps at spaces inside maxw, and always at '\n'; returns the number of lines drawn. */
static int text_wrap(scr_t *s, canvas_t *c, int f, int size, int x, int base, int line_h, int maxw,
                     uint32_t rgb, int alpha, const char *str, int max_lines)
{
    char line[512] = "";
    int lines = 0;
    const char *p = str;
    while (*p && lines < max_lines) {
        while (*p == ' ') p++;
        const char *e = p;
        while (*e && *e != ' ' && *e != '\n') e++;
        char word[256];
        size_t wl = (size_t)(e - p) < sizeof word - 1 ? (size_t)(e - p) : sizeof word - 1;
        memcpy(word, p, wl);
        word[wl] = 0;
        char trial[512];
        snprintf(trial, sizeof trial, "%s%s%s", line, line[0] && word[0] ? " " : "", word);
        if (line[0] && text_w(s, f, size, trial) > (float)maxw) {
            text(s, c, f, size, (float)x, base + lines * line_h, rgb, alpha, line);
            lines++;
            snprintf(line, sizeof line, "%s", word);
        } else {
            snprintf(line, sizeof line, "%s", trial);
        }
        p = e;
        if (*p == '\n') {
            p++;
            if (line[0] && lines < max_lines) {
                text(s, c, f, size, (float)x, base + lines * line_h, rgb, alpha, line);
                lines++;
            }
            line[0] = 0;
        }
    }
    if (line[0] && lines < max_lines) {
        text(s, c, f, size, (float)x, base + lines * line_h, rgb, alpha, line);
        lines++;
    }
    return lines;
}

/* ---------------------------------------------------------------- open / close */

scr_t *scr_open(const char *dir)
{
    scr_t *s = calloc(1, sizeof *s);
    char path[512];
    for (int f = 0; f < F_N; f++) {
        snprintf(path, sizeof path, "%s/fonts/%s", dir, FONT_FILES[f]);
        s->font[f].data = slurp(path, NULL);
        if (!s->font[f].data || !stbtt_InitFont(&s->font[f].info, s->font[f].data,
                                                stbtt_GetFontOffsetForIndex(s->font[f].data, 0))) {
            fprintf(stderr, "unspilt-screen: cannot load %s\n", path);
            scr_close(s);
            return NULL;
        }
    }
    for (int k = 0; k < N_ART; k++) {
        snprintf(path, sizeof path, "%s/art/%s.rgba", dir, ART_NAMES[k]);
        if (load_art(&s->art[k], path)) {
            fprintf(stderr, "unspilt-screen: cannot load %s\n", path);
        }
    }
    /* the still layers: paper, the sage band, and the paper grain over both */
    s->bg = malloc((size_t)SCR_W * SCR_H * 4);
    canvas_t c = { s->bg, SCR_W };
    rect(&c, 0, 0, SCR_W, SCR_H, PAPER, 255);
    rect(&c, 0, BAND_TOP, SCR_W, BAND_BOT - BAND_TOP, SAGE, 255);
    uint32_t r = 0x9e3779b9u;
    for (size_t i = 0; i < (size_t)SCR_W * SCR_H; i++) {
        r ^= r << 13;
        r ^= r >> 17;
        r ^= r << 5;
        const int n = (int)(r & 15) - 7;            /* grain: +-7 of 255, about 8 % */
        const uint32_t p = s->bg[i];
        int cr = (int)((p >> 16) & 255) + n, cg = (int)((p >> 8) & 255) + n, cb = (int)(p & 255) + n;
        cr = cr < 0 ? 0 : cr > 255 ? 255 : cr;
        cg = cg < 0 ? 0 : cg > 255 ? 255 : cg;
        cb = cb < 0 ? 0 : cb > 255 ? 255 : cb;
        s->bg[i] = 0xff000000u | (uint32_t)cr << 16 | (uint32_t)cg << 8 | (uint32_t)cb;
    }
    s->comp = malloc((size_t)SCR_W * SCR_H * 4);
    return s;
}

void scr_close(scr_t *s)
{
    if (!s) return;
    for (int f = 0; f < F_N; f++) free(s->font[f].data);
    for (int k = 0; k < GCAP; k++) {
        if (s->glyphs[k].used && s->glyphs[k].bmp) stbtt_FreeBitmap(s->glyphs[k].bmp, NULL);
    }
    for (int k = 0; k < N_ART; k++) free(s->art[k].px);
    free(s->bg);
    free(s->comp);
    free(s);
}

/* ---------------------------------------------------------------- histories */

void scr_push_decision(scr_model_t *m, uint64_t t, float conf, int held, const char *grip)
{
    if (m->n_dec == SCR_HIST) {
        memmove(m->dec, m->dec + 1, (SCR_HIST - 1) * sizeof m->dec[0]);
        m->n_dec--;
    }
    scr_decision_t *d = &m->dec[m->n_dec++];
    d->t = t;
    d->conf = conf;
    d->held = (int8_t)held;
    snprintf(d->grip, sizeof d->grip, "%s", grip);
}

void scr_push_effort(scr_model_t *m, uint64_t t, float e)
{
    if (m->n_eff == SCR_EFFORT) {
        memmove(m->eff_t, m->eff_t + 1, (SCR_EFFORT - 1) * sizeof m->eff_t[0]);
        memmove(m->eff, m->eff + 1, (SCR_EFFORT - 1) * sizeof m->eff[0]);
        m->n_eff--;
    }
    m->eff_t[m->n_eff] = t;
    m->eff[m->n_eff++] = e;
}

void scr_push_quiet(scr_model_t *m, uint64_t from, uint64_t to)
{
    if (m->n_quiet == SCR_QUIET) {
        memmove(m->quiet_from, m->quiet_from + 1, (SCR_QUIET - 1) * sizeof m->quiet_from[0]);
        memmove(m->quiet_to, m->quiet_to + 1, (SCR_QUIET - 1) * sizeof m->quiet_to[0]);
        m->n_quiet--;
    }
    m->quiet_from[m->n_quiet] = from;
    m->quiet_to[m->n_quiet++] = to;
}

/* ---------------------------------------------------------------- the frame */

static const art_t *art_for(const scr_t *s, const char *grip)
{
    for (int k = 0; k < N_ART; k++) {
        if (!strcmp(ART_NAMES[k], grip)) return &s->art[k];
    }
    return &s->art[0];
}

static float sx(uint64_t now, uint64_t t)
{
    const double age = now > t ? (double)(now - t) : 0.0;
    return (float)(STRIP_X1 - age * (STRIP_X1 - STRIP_X0) / SCR_WINDOW_MS);
}

static void draw_ring(scr_t *s, canvas_t *c, const scr_model_t *m)
{
    disc(c, RING_X, RING_Y, RING_R, 0, CHALK, 110);
    disc(c, RING_X, RING_Y, RING_R, 2, INK, 70);
    const int n = m->n_ch > 0 ? m->n_ch : 8;
    for (int i = 0; i < n; i++) {
        const float ang = (float)(-M_PI / 2 + 2 * M_PI * i / n);
        const float w = m->n_ch > 0 ? m->level[i] : 0.f;
        if (w > 0.02f) {
            const float gx = RING_X + cosf(ang) * (RING_R - 26), gy = RING_Y + sinf(ang) * (RING_R - 26);
            disc(c, gx, gy, 5 + 26 * sqrtf(w), 0, PADPRINT, (int)(0.85f * w * 255));
        }
    }
    for (int i = 0; i < n; i++) {
        const float ang = (float)(-M_PI / 2 + 2 * M_PI * i / n);
        const float px = RING_X + cosf(ang) * RING_R, py = RING_Y + sinf(ang) * RING_R;
        disc(c, px, py, 12, 0, CHALK, 255);
        disc(c, px, py, 12, 2, INK, 150);
        disc(c, px, py, 3, 0, INK, 160);
        char num[16];
        snprintf(num, sizeof num, "%d", i + 1);
        const float lx = RING_X + cosf(ang) * (RING_R + 28), ly = RING_Y + sinf(ang) * (RING_R + 28);
        text(s, c, F_UI, 22, lx - text_w(s, F_UI, 22, num) / 2, (int)ly + 8, INK2, 255, num);
    }
    const char *lab = "Forearm, seen end-on";
    text(s, c, F_UI, 24, RING_X - text_w(s, F_UI, 24, lab) / 2, 786, INK2, 255, lab);
}

static void draw_strip(scr_t *s, canvas_t *c, const scr_model_t *m)
{
    const uint64_t now = m->now;
    text(s, c, F_UI, 28, STRIP_LAB, 826, INK2, 255, "muscles");
    text(s, c, F_UI, 28, STRIP_LAB, 896, INK2, 255, "decoder");
    text(s, c, F_UI, 28, STRIP_LAB, 966, INK2, 255, "hand");
    /* one second apart, moving with the clock */
    for (uint64_t t = (now / 1000) * 1000; now - t < SCR_WINDOW_MS && t > 0; t -= 1000) {
        const int x = (int)sx(now, t);
        if (x > STRIP_X0 && x < STRIP_X1 - 4) rect(c, x, 790, 1, 186, INK, 40);
    }
    /* muscles: the arm's overall effort, one column per pixel */
    for (int i = 0; i + 1 < m->n_eff; i++) {
        if (now - m->eff_t[i + 1] > SCR_WINDOW_MS) continue;
        const float xa = sx(now, m->eff_t[i]), xb = sx(now, m->eff_t[i + 1]);
        for (int x = (int)xa; x < (int)xb; x++) {
            if (x < STRIP_X0 || x >= STRIP_X1) continue;
            const float f = xb > xa ? ((float)x - xa) / (xb - xa) : 0.f;
            const int hh = 2 + (int)((m->eff[i] + (m->eff[i + 1] - m->eff[i]) * f) * 22);
            rect(c, x, 815 - hh, 1, 2 * hh, INK, 70);
        }
    }
    /* decoder: one tick per decision, as tall as it was sure; silences as a pale gap */
    for (int q = 0; q <= m->n_quiet; q++) {
        uint64_t a, b;
        if (q < m->n_quiet) { a = m->quiet_from[q]; b = m->quiet_to[q]; }
        else if (m->narr.quiet_since_ms) { a = m->narr.quiet_since_ms; b = now; }
        else break;
        if (now - b > SCR_WINDOW_MS) continue;
        float x0 = sx(now, a), x1 = sx(now, b);
        if (x0 < STRIP_X0) x0 = STRIP_X0;
        rect(c, (int)x0, 858, (int)(x1 - x0) + 1, 54, INK, 26);
        if (x1 - x0 > 80) text(s, c, F_UI, 22, x0 + 8, 892, INK2, 255, "quiet");
    }
    for (int i = 0; i < m->n_dec; i++) {
        const scr_decision_t *d = &m->dec[i];
        if (now - d->t > SCR_WINDOW_MS) continue;
        const int x = (int)sx(now, d->t), h = 6 + (int)(44 * (d->conf < 0 ? 0 : d->conf > 1 ? 1 : d->conf));
        rect(c, x - 1, 912 - h, 3, h, INK, d->conf >= 0.6f ? 255 : 110);
    }
    /* kills (filled) and restarts (outlined), each named in a word or two beside it: a hang is
     * a kill then a restart close together, so the pair gets one label */
    for (int i = 0; i < m->narr.n_events; i++) {
        if (now - m->narr.event_ms[i] > SCR_WINDOW_MS) continue;
        const int kind = m->narr.event_kind[i];
        const int x = (int)sx(now, m->narr.event_ms[i]);
        tri(c, x, 840, 9, kind == 1, INK);
        const int paired_after = i > 0 && kind == 2 && m->narr.event_kind[i - 1] == 1
                              && m->narr.event_ms[i] - m->narr.event_ms[i - 1] < 1500;
        if (paired_after) continue;
        const int paired_before = kind == 1 && i + 1 < m->narr.n_events && m->narr.event_kind[i + 1] == 2
                               && m->narr.event_ms[i + 1] - m->narr.event_ms[i] < 1500;
        const char *what = paired_before ? "hung: killed, restarted" : kind == 1 ? "hung: killed" : "crashed: restarted";
        const float w = text_w(s, F_UI, 22, what);
        const float lx = x - 14 - w >= STRIP_X0 ? x - 14 - w : x + 14;
        text(s, c, F_UI, 22, lx, 847, INK, 255, what);
    }
    /* hand: one bar per run of a grip, its name above; the grip held as the window opens
     * carries in from the left */
    const char *cur = m->running ? screen_grip(&m->status) : "open";
    char run_grip[12];
    int run_held = 0;
    float run_x = STRIP_X0;
    int first = 0;
    while (first < m->n_dec && now - m->dec[first].t > SCR_WINDOW_MS) first++;
    if (first > 0) {
        snprintf(run_grip, sizeof run_grip, "%s", m->dec[first - 1].grip);
        run_held = m->dec[first - 1].held;
    } else if (m->n_dec > 0) {
        run_x = sx(now, m->dec[0].t);
        snprintf(run_grip, sizeof run_grip, "%s", m->dec[0].grip);
        run_held = m->dec[0].held;
    } else {
        snprintf(run_grip, sizeof run_grip, "%s", cur);
        run_held = strcmp(cur, "open") != 0;
        run_x = m->running ? STRIP_X0 : STRIP_X1;
    }
    for (int i = first; i <= m->n_dec; i++) {
        const int end = i == m->n_dec;
        const char *g = end ? "" : m->dec[i].grip;
        if (!end && !strcmp(g, run_grip)) continue;
        const float x1 = end ? STRIP_X1 : sx(now, m->dec[i].t);
        if (x1 - run_x > 2) {
            rect(c, (int)run_x, 950, (int)(x1 - run_x) - 2, 16, INK, run_held ? 255 : 80);
            if (x1 - run_x > 96) text(s, c, F_UIB, 24, run_x + 2, 940, INK, 255, run_grip);
        }
        if (!end) {
            snprintf(run_grip, sizeof run_grip, "%s", g);
            run_held = m->dec[i].held;
            run_x = x1;
        }
    }
    rect(c, STRIP_X1, 786, 2, 190, INK, 255);
    text(s, c, F_UI, 22, STRIP_X0, 1004, INK2, 255, "6 seconds ago");
    text(s, c, F_UI, 22, STRIP_X1 - text_w(s, F_UI, 22, "now") + 2, 1004, INK2, 255, "now");
}

void scr_draw(scr_t *s, const scr_model_t *m, uint32_t *px, int stride)
{
    canvas_t c = { px, stride };
    static scr_model_t idle;
    if (!m->running) {                 /* nothing running: no history, no glow */
        memset(&idle, 0, sizeof idle);
        idle.now = m->now;
        idle.n_ch = m->n_ch;
        snprintf(idle.source, sizeof idle.source, "%s", m->source);
        m = &idle;
    }
    const hand_status_t *st = &m->status;
    const char *grip = m->running ? screen_grip(st) : "open";
    const int held = m->running && strcmp(grip, "open") != 0;

    /* the still part (paper, band, painting, wordmark) is composed once per grip */
    const art_t *art = art_for(s, grip);
    if (s->comp_art != art) {
        memcpy(s->comp, s->bg, (size_t)SCR_W * SCR_H * 4);
        canvas_t cc = { s->comp, SCR_W };
        blit_art(&cc, art, ART_X, ART_Y);
        text(s, &cc, F_DISPLAY, 88, NAME_X - 2, 118, INK, 255, "Unspilt");
        s->comp_art = art;
    }
    if (stride == SCR_W) {
        memcpy(px, s->comp, (size_t)SCR_W * SCR_H * 4);
    } else {
        for (int j = 0; j < SCR_H; j++) {
            memcpy(px + (size_t)j * stride, s->comp + (size_t)j * SCR_W, SCR_W * 4);
        }
    }
    text_wrap(s, &c, F_UI, 30, 400, 82, 38, 780, INK2, 255, m->source, 2);

    /* the band: the name and the level sit on it, beside the painting */
    const char *name = m->running ? grip : "waiting";
    int size = 236;
    const float w = text_w(s, F_DISPLAY, size, name);
    if (w > NAME_MAXW) size = (int)(size * NAME_MAXW / w);
    rect(&c, 0, LEVEL_Y - 3, LEVEL_END, 6, PLUM, 255);
    text(s, &c, F_DISPLAY, size, NAME_X, NAME_BASE, INK, 255, name);
    if (held) disc(&c, LEVEL_END, LEVEL_Y, 11, 0, PLUM, 255);

    char say[400], asked[200], tally[200];
    if (m->running) {
        narrator_say(&m->narr, st, m->now, say, sizeof say);
        narrator_asked(st, m->asked, asked, sizeof asked);
        narrator_tally(st, tally, sizeof tally);
    } else {
        snprintf(say, sizeof say, "The hand controller is not running.");
        snprintf(asked, sizeof asked, "It starts with the replay or the live arm.");
        snprintf(tally, sizeof tally, "Nothing to count until it starts.");
    }
    const int n = text_wrap(s, &c, F_UI, SAY_SIZE, NAME_X, SAY_Y, SAY_LINE, SAY_MAXW, INK, 255, say, 3);
    if (asked[0] && n < 3) text_wrap(s, &c, F_UI, ASKED_SIZE, NAME_X, SAY_Y + n * SAY_LINE + 10, 44, SAY_MAXW, INK2, 255, asked, 1);

    /* below the band: where the muscles are, and the last six seconds */
    draw_ring(s, &c, m);
    draw_strip(s, &c, m);
    text(s, &c, F_UI, 30, STRIP_LAB, 1056, INK2, 255, tally);
}
