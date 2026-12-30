/* headless.c -- runs a game without a window, for tests: headless ZIP FRAMES [picture every N frames] [prefix] */
#include "nwk.h"
#include "voodoo.h"
#include "../board.h"
#include <stdio.h>
#include <stdlib.h>
static uint32_t pic[512 * 400];
static void picture(const char *name)
{
    voodoo_picture(nwk_voodoo(nwk_shown), pic, 512, 400);
    psac_draw(pic, 512, 512, 400, true);
    FILE *f = fopen(name, "wb"); if (!f) return;
    fprintf(f, "P6\n512 400\n255\n");
    for (int i = 0; i < 512 * 400; i++) { fputc(pic[i] >> 16 & 255, f); fputc(pic[i] >> 8 & 255, f); fputc(pic[i] & 255, f); }
    fclose(f);
}
static void keys(uint32_t frame)              /* NWK_KEYS=100-110:test,300-320:start,400-900:gas=4095,... */
{
    memset(&nwk_in, 0, sizeof nwk_in); nwk_in.wheel = 0x800;
    for (const char *p = getenv("NWK_KEYS"); p && *p; p = strchr(p, ',') ? strchr(p, ',') + 1 : NULL) {
        unsigned a, b; char n[32] = ""; NwkInputs *const i = &nwk_in;
        if (sscanf(p, "%u-%u:%31[^,]", &a, &b, n) != 3 || frame < a || frame > b) continue;
        char *q = strchr(n, '='); const int v = q ? atoi(q + 1) : 1; if (q) *q = 0;
        const struct { const char *n; bool *b; uint16_t *w; } t[] = { { "start", &i->start, 0 }, { "coin", &i->coin, 0 }, { "service", &i->service, 0 }, { "test", &i->test, 0 }, { "gu", &i->gear_up, 0 }, { "gd", &i->gear_down, 0 },
            { "gl", &i->gear_left, 0 }, { "gr", &i->gear_right, 0 }, { "wheel", 0, &i->wheel }, { "gas", 0, &i->gas }, { "brake", 0, &i->brake }, { "hand", 0, &i->handbrake }, { "clutch", 0, &i->clutch } };
        for (unsigned k = 0; k < sizeof t / sizeof *t; k++) if (!strcmp(t[k].n, n)) { if (t[k].b) *t[k].b = v; else *t[k].w = (uint16_t)v; }
    }
}
static void none(Voodoo *v) { (void)v; }
static void none3(Voodoo *v, int u, uint32_t a) { (void)v; (void)u; (void)a; }
static const VoodooSink nothing = { none, none, none, none3 };
int main(int argc, char **argv)
{
    if (getenv("NWK_NODRAW")) voodoo_sink = &nothing;      /* to time the rest */
    if (argc < 3) return 2;
    const int frames = atoi(argv[2]), every = argc > 3 ? atoi(argv[3]) : 0; const char *const prefix = argc > 4 ? argv[4] : "nwk";
    if (!nwk_init(argv[1])) return 1;
    nwk_slow = true;
    if (getenv("NWK_WIDE")) nwk_wide = (float)atof(getenv("NWK_WIDE"));
    nwk_nvram(getenv("NWK_NVRAM"), false);
    for (int i = 1; i <= frames; i++) {
        keys((uint32_t)i); nwk_frame();
        int16_t (*s)[2]; const int n = sound_take(&s);
        static FILE *pcm; if (i == 1 && getenv("NWK_PCM")) pcm = fopen(getenv("NWK_PCM"), "wb"); if (pcm) fwrite(s, 4, (size_t)n, pcm);      /* 44.1 kHz stereo, 16 bits */
        if (every && i % every == 0) {
            char n[400]; snprintf(n, sizeof n, "%s_%05d.ppm", prefix, i); picture(n);
            const Voodoo *const a = nwk_voodoo(0), *const b = nwk_voodoo(1);
            fprintf(stderr, "%d: board %d, triangles %u %u, swaps %u %u, writes %u %u; 403 %08x sharc %05x%s %05x%s\n", i, nwk_shown, a->triangles, b->triangles, a->swaps, b->swaps, a->writes, b->writes, cpu_sub.pc, sharc[0].pc, sharc[0].running ? sharc[0].idle ? "z" : "" : "-", sharc[1].pc, sharc[1].running ? sharc[1].idle ? "z" : "" : "-");
        }
    }

    nwk_nvram(getenv("NWK_NVRAM"), true);
    for (int i = 0; i < 2; i++) fprintf(stderr, "sharc %d: %.1f M instructions interpreted, %.1f M recompiled\n", i, (double)sharc[i].n_int / 1e6, (double)sharc[i].n_rec / 1e6);
    if (getenv("NWK_RAM")) { FILE *const f = fopen(getenv("NWK_RAM"), "wb"); fwrite(nwk_ram, 1, 0x400000, f); fclose(f); }
    if (getenv("NWK_DUMP")) { ppc_dump(&cpu_sub); sharc_dump(&sharc[0]); }
    return 0;
}
