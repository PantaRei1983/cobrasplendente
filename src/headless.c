/* headless.c -- runs the board without a window, for tests: headless ROM_DIR DISK FRAMES [picture every N frames] [output prefix] */
#include "board.h"
#include "wide.h"
#include "scene.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static void picture(const char *name)
{
    static uint32_t p[512 * 400];
    const uint32_t *fb = gfx_shown();
    memset(p, 0, sizeof p);
    psac_draw(p, 512, 512, 400, false);
    for (int y = 0; y < 400; y++) for (int x = 0; x < 512; x++) if (fb[y * 1024 + x]) p[y * 512 + x] = fb[y * 1024 + x];
    psac_draw(p, 512, 512, 400, true);
    FILE *f = fopen(name, "wb");
    if (!f) return;
    fprintf(f, "P6\n512 400\n255\n");
    for (int i = 0; i < 512 * 400; i++) { fputc(p[i] >> 16 & 255, f); fputc(p[i] >> 8 & 255, f); fputc(p[i] & 255, f); }
    fclose(f);
}

static FILE *wav; static uint32_t wav_n;       /* COBRA_WAV=file */
static void wave(void)
{
    int16_t (*s)[2];
    const int n = sound_take(&s);
    if (!wav) return;
    fwrite(s, 4, (size_t)n, wav); wav_n += (uint32_t)n * 4;
}
static void wave_head(void)
{
    const uint32_t h[11] = { 0x46464952, wav_n + 36, 0x45564157, 0x20746d66, 16, 0x00020001, 44100, 176400, 0x00100004, 0x61746164, wav_n };
    if (!wav) return;
    fseek(wav, 0, SEEK_SET); fwrite(h, 4, 11, wav);
}

static void dump(void)                         /* COBRA_RAM=prefix: the memories at the end, for inspection */
{
    const char *p = getenv("COBRA_RAM");
    if (!p) return;
    const struct { const char *n; const void *d; size_t s; } m[] = { { "main", main_ram, sizeof main_ram }, { "sub", sub_ram, sizeof sub_ram }, { "gfx0", gfx_ram0, sizeof gfx_ram0 }, { "gfx1", gfx_ram1, sizeof gfx_ram1 } };
    for (int i = 0; i < 4; i++) { char n[512]; snprintf(n, sizeof n, "%s_%s.bin", p, m[i].n); FILE *f = fopen(n, "wb"); if (f) { fwrite(m[i].d, 1, m[i].s, f); fclose(f); } }
}

static void keys(uint32_t frame)              /* COBRA_KEYS=100-110:test,300-320:start,...  analog: 400-900:gas=1023 */
{
    static char *e; static bool got;
    if (!got) { got = true; e = getenv("COBRA_KEYS"); }
    const uint16_t wheel = 0x200;
    memset(&inputs, 0, sizeof inputs); inputs.wheel = wheel;
    for (const char *p = e; p && *p; p = strchr(p, ',') ? strchr(p, ',') + 1 : NULL) {
        unsigned a, b; char n[32] = "";
        if (sscanf(p, "%u-%u:%31[^,]", &a, &b, n) != 3 || frame < a || frame > b) continue;
        char *q = strchr(n, '='); const int v = q ? atoi(q + 1) : 1; if (q) *q = 0;
        const struct { const char *n; bool *b; uint16_t *w; } t[] = { { "start", &inputs.start }, { "view", &inputs.view }, { "coin", &inputs.coin }, { "coin2", &inputs.coin2 }, { "service", &inputs.service }, { "test", &inputs.test }, { "gl", &inputs.gear_left }, { "gr", &inputs.gear_right },
            { "gu", &inputs.gear_up }, { "gd", &inputs.gear_down }, { "wheel", 0, &inputs.wheel }, { "gas", 0, &inputs.gas }, { "brake", 0, &inputs.brake }, { "hand", 0, &inputs.handbrake }, { "clutch", 0, &inputs.clutch } };
        if (n[0] == '1' || n[0] == '2') {      /* 1up, 1down, 1left, 1right, 1a..1f, 1start, 1service; 2... */
            Pad *pad = &inputs.pad[n[0] - '1'];
            const struct { const char *n; bool *b; } u[] = { { "up", &pad->up }, { "down", &pad->down }, { "left", &pad->left }, { "right", &pad->right }, { "start", &pad->start }, { "service", &pad->service },
                { "a", &pad->button[0] }, { "b", &pad->button[1] }, { "c", &pad->button[2] }, { "d", &pad->button[3] }, { "e", &pad->button[4] }, { "f", &pad->button[5] } };
            for (unsigned i = 0; i < sizeof u / sizeof *u; i++) if (!strcmp(u[i].n, n + 1)) *u[i].b = true;
        }
        for (unsigned i = 0; i < sizeof t / sizeof *t; i++) if (!strcmp(t[i].n, n)) { if (t[i].b) *t[i].b = v; else *t[i].w = (uint16_t)v; }
    }
}

int main(int argc, char **argv)
{
    if (argc < 4) { fprintf(stderr, "headless ROM_DIR DISK FRAMES [N] [prefix]\n"); return 2; }
    const int frames = atoi(argv[3]), every = argc > 4 ? atoi(argv[4]) : 0;
    const char *prefix = argc > 5 ? argv[5] : "shot";
    inputs.wheel = 0x200;
    ppc_fatal = dump;
    board_original = getenv("COBRA_ORIGINAL") != NULL;
    scene_far = getenv("COBRA_FAR") != NULL; scene_fine = getenv("COBRA_FINE") != NULL;
    if (getenv("COBRA_WIDE")) wide_set((float)atof(getenv("COBRA_WIDE")), true);
    gfx_no_raster = getenv("COBRA_NORASTER") != NULL;
    if (!board_init(argv[1], argv[2])) return 1;
    board_nvram(getenv("COBRA_NVRAM"), false);
    if (getenv("COBRA_WAV")) { wav = fopen(getenv("COBRA_WAV"), "wb"); wave_head(); }
    const clock_t t = clock();
    for (int i = 1; i <= frames; i++) {
        keys(i);
        const uint32_t swaps = gfx_frames, tris = gfx_tris;
        const uint64_t was[3] = { cpu_main.n_int, cpu_sub.n_int, cpu_gfx.n_int };
        struct timespec a, b; clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &a);
        if (i > 1500 && getenv("COBRA_STAGE")) for (uint32_t o = 0; o < 14; o++) pbe32(main_ram + 0xf2288 + 4 * o, (uint32_t)atoi(getenv("COBRA_STAGE")));      /* Fighting Wu-Shu 2nd!: every opponent's stage */
        board_frame();
        wave();
        if (getenv("COBRA_WATCH")) {           /* hex,hex,...: these words of main RAM after every frame, as numbers */
            printf("W %d", i);
            for (const char *q = getenv("COBRA_WATCH"); q && *q; q = strchr(q, ',') ? strchr(q, ',') + 1 : NULL) { uint32_t w = be32(main_ram + (strtoul(q, NULL, 16) & 0x7ffffc)); float f; memcpy(&f, &w, 4); printf(" %.6g", f); }
            putchar('\n');
        }
        if (getenv("COBRA_HASH")) {            /* a number for every frame's picture: two runs show when a key does something */
            uint32_t h = 0; const uint32_t *p = gfx_shown();
            for (int y = 0; y < 400; y++) for (int x = 0; x < 512; x++) h = (h ^ p[1024 * y + x]) * 16777619u;
            printf("H %d %08x\n", i, h);
        }
        if (getenv("COBRA_PACE")) {                        /* this 60th: new pictures, triangles, time it took here, interpreted instructions */
            clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &b);
            printf("%d %u %u %.2f %u %u %u\n", i, gfx_frames - swaps, gfx_tris - tris, (b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) / 1e6, (unsigned)(cpu_main.n_int - was[0]), (unsigned)(cpu_sub.n_int - was[1]), (unsigned)(cpu_gfx.n_int - was[2]));
        }
        if (every && i % every == 0) {
            char n[512];
            snprintf(n, sizeof n, "%s_%05d.ppm", prefix, i);
            picture(n);
            static clock_t last; static int li; static uint64_t before[3];
            const clock_t now = clock();
            const Cpu *const cpu[3] = { &cpu_main, &cpu_sub, &cpu_gfx };
            fprintf(stderr, "frame %d: %u swaps, %u triangles; main %08x sub %08x gfx %08x; %.1f fps; interpreted per frame", i, gfx_frames, gfx_tris, cpu_main.pc, cpu_sub.pc, cpu_gfx.pc, (i - li) / ((double)(now - (last ? last : t)) / CLOCKS_PER_SEC));
            for (int k = 0; k < 3; k++) { fprintf(stderr, " %llu", (unsigned long long)(cpu[k]->n_int - before[k]) / (i - li)); before[k] = cpu[k]->n_int; }
            fputc('\n', stderr);
            last = now; li = i;
        }
    }
    if (getenv("COBRA_DUMP")) { ppc_dump(&cpu_main); ppc_dump(&cpu_sub); ppc_dump(&cpu_gfx); }
    dump(); wave_head();
    board_nvram(getenv("COBRA_NVRAM"), true);
    return 0;
}
