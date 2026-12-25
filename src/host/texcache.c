/* texcache.c -- see texcache.h. A texture is a piece of the board's 4 MB of texture memory: where it begins, its size and its texels' format name it.
 * Each page of that memory has a number that goes up when it is written; a texture whose pages have moved on is compared (by a hash) and, when it
 * really differs, made again. */
#include <SDL2/SDL.h>
#include "eng_gl.h"
#include "texcache.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { PAGE = 10, PAGES = 0x100000 >> PAGE, MAX = 1024, BUCKETS = 512, MOST = 96 << 20 /* texels kept */ };
typedef struct { uint32_t address, format, words, seen, sum; uint64_t hash; GLuint id; uint32_t used, wrap; int aniso, next, texels; } Tex;
static Tex tex[MAX]; static int bucket[BUCKETS]; static bool ready;
static uint32_t page_no[PAGES], now = 1, clock_;
static int64_t kept;
unsigned tcache_made, tcache_count;

void tcache_changed(uint32_t word, uint32_t n)
{
    if (!n) return;
    if (word + n > 0x100000) { word = 0; n = 0x100000; }
    now++;
    for (uint32_t p = word >> PAGE; p <= (word + n - 1) >> PAGE; p++) page_no[p]++;
}

static uint32_t pages(const Tex *t) { uint32_t s = 0; for (uint32_t p = t->address >> PAGE; p <= (t->address + t->words - 1) >> PAGE; p++) s += page_no[p & (PAGES - 1)]; return s; }
static uint64_t hash(const Tex *t)
{
    uint64_t h = 0xcbf29ce484222325ull;
    for (uint32_t i = 0; i < t->words; i++) h = (h ^ gfx_tex[(t->address + i) & 0xfffff]) * 0x9e3779b97f4a7c15ull, h ^= h >> 29;
    return h;
}

/* half the size; what cannot be seen does not colour what can */
static void halve(uint8_t *to, const uint8_t *s, int w, int h)
{
    const int nw = w > 1 ? w / 2 : 1, nh = h > 1 ? h / 2 : 1, dx = w > 1, dy = h > 1;
    for (int y = 0; y < nh; y++) for (int x = 0; x < nw; x++) {
        const uint8_t *p[4];
        const int X = x << dx, Y = y << dy;
        p[0] = s + 4 * (Y * w + X); p[1] = p[0] + 4 * dx; p[2] = p[0] + 4 * w * dy; p[3] = p[2] + 4 * dx;
        const int a = p[0][3] + p[1][3] + p[2][3] + p[3][3];
        uint8_t *o = to + 4 * (y * nw + x);
        if (a == 0 || a == 1020) for (int c = 0; c < 3; c++) o[c] = (uint8_t)((p[0][c] + p[1][c] + p[2][c] + p[3][c] + 2) >> 2);
        else for (int c = 0; c < 3; c++) o[c] = (uint8_t)((p[0][c] * p[0][3] + p[1][c] * p[1][3] + p[2][c] * p[2][3] + p[3][c] * p[3][3] + a / 2) / a);
        o[3] = (uint8_t)((a + 2) >> 2);
    }
}

static void make(Tex *t)
{
    int w = 1 << (t->format >> 28), h = 1 << (t->format >> 24 & 15), level = 0;
    const bool four = (t->format >> 2 & 7) == 6;
    static uint8_t *b[2]; static size_t room;
    const size_t need = (size_t)w * h * 4;
    if (need > room) { free(b[0]); free(b[1]); b[0] = malloc(need); b[1] = malloc(need); room = b[0] && b[1] ? need : 0; if (!room) return; }
    for (int i = 0; i < w * h; i++) {
        const uint32_t v = gfx_tex[(t->address + ((uint32_t)i >> 1)) & 0xfffff], c = i & 1 ? v & 0xffff : v >> 16;
        uint8_t *o = b[0] + 4 * i;
        if (four) { o[0] = (uint8_t)((c >> 12 & 15) * 17); o[1] = (uint8_t)((c >> 8 & 15) * 17); o[2] = (uint8_t)((c >> 4 & 15) * 17); o[3] = (uint8_t)((c & 15) * 17); }
        else { const uint32_t r = c >> 11 & 31, g = c >> 6 & 31, l = c >> 1 & 31; o[0] = (uint8_t)(r << 3 | r >> 2); o[1] = (uint8_t)(g << 3 | g >> 2); o[2] = (uint8_t)(l << 3 | l >> 2); o[3] = c & 1 ? 255 : 0; }
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    uint8_t *a = b[0], *n = b[1];
    for (;; level++) {
        glTexImage2D(GL_TEXTURE_2D, level, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, a);
        if (w == 1 && h == 1) break;
        halve(n, a, w, h);
        uint8_t *const x = a; a = n; n = x;
        if (w > 1) w /= 2;
        if (h > 1) h /= 2;
    }
    tcache_made++;
}

static void forget(int i)
{
    int *p = &bucket[(tex[i].address * 31 + (tex[i].format >> 24)) % BUCKETS];
    while (*p != i) p = &tex[*p].next;
    *p = tex[i].next;
    glDeleteTextures(1, &tex[i].id);
    kept -= tex[i].texels; tex[i].id = 0; tcache_count--;
}

void tcache_bind(const Draw *d, int aniso)
{
    const uint32_t address = d->address & 0xfffff, format = d->format & 0xff00001c;
    if (!ready) { ready = true; for (int i = 0; i < BUCKETS; i++) bucket[i] = -1; }
    int *const b = &bucket[(address * 31 + (format >> 24)) % BUCKETS], i = *b;
    while (i >= 0 && (tex[i].address != address || tex[i].format != format)) i = tex[i].next;
    Tex *t = &tex[i < 0 ? 0 : i];
    if (i < 0) {
        const int texels = 1 << ((format >> 28) + (format >> 24 & 15));
        for (;;) {                             /* room for it: the one not used for the longest time goes */
            int free_one = -1, old = -1;
            for (int k = 0; k < MAX; k++) { if (!tex[k].id) { if (free_one < 0) free_one = k; } else if (old < 0 || tex[k].used < tex[old].used) old = k; }
            if (free_one >= 0 && (kept + texels < MOST || old < 0)) { i = free_one; break; }
            forget(old);
        }
        t = &tex[i];
        *t = (Tex){ .address = address, .format = format, .words = ((uint32_t)texels + 1) / 2, .texels = texels, .wrap = ~0u, .next = *b };
        *b = i; kept += texels; tcache_count++;
        glGenTextures(1, &t->id); glBindTexture(GL_TEXTURE_2D, t->id);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        t->hash = hash(t); t->sum = pages(t); t->seen = now;
        make(t);
    } else {
        glBindTexture(GL_TEXTURE_2D, t->id);
        if (t->seen != now) {
            const uint32_t s = pages(t);
            t->seen = now;
            if (s != t->sum) { const uint64_t h = hash(t); t->sum = s; if (h != t->hash) { t->hash = h; make(t); } }
        }
    }
    t->used = ++clock_;
    if (t->wrap != d->wrap) {
        static const GLint how[3] = { GL_REPEAT, 0x8370 /* mirrored */, 0x812F /* to the edge */ };
        const uint32_t s = d->wrap >> 17 & 7, v = d->wrap >> 14 & 7;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, how[s > 2 ? 2 : s]); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, how[v > 2 ? 2 : v]);
        t->wrap = d->wrap;
    }
    if (t->aniso != aniso) { glTexParameteri(GL_TEXTURE_2D, 0x84FE /* most anisotropy */, aniso < 1 ? 1 : aniso); t->aniso = aniso; }
}
