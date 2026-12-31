/* rec.c -- see rec.h. A text file, a line for every change:
 *   cobrasplendente 1 | game BASE | clock SECONDS | memory HEX.. | then, each with its frame:
 *   o FRAME WIDE n..    the settings        i FRAME BUTTONS wheel gas brake handbrake clutch       r FRAME CLOCK    off and on
 *   c FRAME SUM         the machine's memory        k FRAME      the player has kept a copy (F9): what he means is just before
 *   e FRAME             the end */
#include "rec.h"
#include "../board.h"
#include "../files.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { EVERY = 600, MEMORY = 0x8000 };
bool rec_quick;
static FILE *out, *in; static char out_name[80], game_[32], line[256]; static bool have_line, over, told_over;
static uint32_t frame, differs; static int64_t clock_;
static uint8_t memory[MEMORY]; static int nmemory;
static RecOptions opt; static uint64_t was[2]; static bool any;          /* the inputs, packed */

static void pack(uint64_t v[2])
{
    const Inputs *const i = &inputs; uint64_t b = 0; int n = 0;
    #define B(x) b |= (uint64_t)(bool)(x) << n++
    B(i->start); B(i->view); B(i->coin); B(i->service); B(i->test); B(i->gear_left); B(i->gear_right); B(i->gear_up); B(i->gear_down); B(i->coin2); B(rec_quick);
    for (int p = 0; p < 2; p++) { const Pad *const d = &i->pad[p]; B(d->up); B(d->down); B(d->left); B(d->right); B(d->start); B(d->service); for (int k = 0; k < 6; k++) B(d->button[k]); }
    #undef B
    v[0] = b; v[1] = (uint64_t)i->wheel | (uint64_t)i->gas << 12 | (uint64_t)i->brake << 24 | (uint64_t)i->handbrake << 36 | (uint64_t)i->clutch << 48;
}
static void unpack(const uint64_t v[2])
{
    Inputs *const i = &inputs; int n = 0;
    #define B(x) x = v[0] >> n++ & 1
    B(i->start); B(i->view); B(i->coin); B(i->service); B(i->test); B(i->gear_left); B(i->gear_right); B(i->gear_up); B(i->gear_down); B(i->coin2); B(rec_quick);
    for (int p = 0; p < 2; p++) { Pad *const d = &i->pad[p]; B(d->up); B(d->down); B(d->left); B(d->right); B(d->start); B(d->service); for (int k = 0; k < 6; k++) B(d->button[k]); }
    #undef B
    i->wheel = v[1] & 0xfff; i->gas = v[1] >> 12 & 0xfff; i->brake = v[1] >> 24 & 0xfff; i->handbrake = v[1] >> 36 & 0xfff; i->clutch = v[1] >> 48 & 0xfff;
}
static uint64_t sum(const void *m, size_t n)
{
    uint64_t h = 0x9e3779b97f4a7c15ull, v; const uint8_t *const p = m;
    for (size_t i = 0; i + 8 <= n; i += 8) { memcpy(&v, p + i, 8); h = (h ^ v) * 0xff51afd7ed558ccdull; h ^= h >> 32; }
    return h;
}

/* ---- made */
static void put_options(void) { fprintf(out, "o %u %a", frame, (double)opt.wide); for (int i = 0; i < REC_OPTIONS; i++) fprintf(out, " %d", opt.o[i]); fputc('\n', out); }
void rec_start(const char *base, const char *nv_file, int64_t clock, const RecOptions *o)
{
    char prev[80]; snprintf(out_name, sizeof out_name, "%s_last.rec", base); snprintf(prev, sizeof prev, "%s_prev.rec", base);
    remove(prev); rename(out_name, prev);
    if (!(out = fopen(out_name, "wb"))) { fprintf(stderr, "[REC] cannot write %s\n", out_name); return; }
    fprintf(out, "cobrasplendente 1\ngame %s\nclock %" PRId64 "\n", base, clock);
    FILE *const f = fopen(nv_file, "rb");
    if (f) { nmemory = (int)fread(memory, 1, sizeof memory, f); fclose(f); fputs("memory ", out); for (int i = 0; i < nmemory; i++) fprintf(out, "%02x", memory[i]); fputc('\n', out); }
    frame = 0; any = false; opt = *o; put_options(); fflush(out);
}
bool rec_making(void) { return out; }
bool rec_keep(const char *to)
{
    if (!out) return false;
    fprintf(out, "k %u\n", frame); fflush(out);
    FILE *const a = fopen(out_name, "rb"), *const b = a ? fopen(to, "wb") : NULL; char t[4096]; size_t n; bool ok = b;
    while (b && (n = fread(t, 1, sizeof t, a))) ok = fwrite(t, 1, n, b) == n && ok;
    if (a) fclose(a);
    if (b) fprintf(b, "e %u\n", frame);
    if (b) ok = !fclose(b) && ok;
    return ok;
}
void rec_close(void) { if (out) { fprintf(out, "e %u\n", frame); fclose(out); } if (in) fclose(in); out = in = NULL; }

/* ---- played */
static bool next(void)                         /* the next line, if it is not later than this frame */
{
    if (!in || over) return false;
    for (;;) {
        if (!have_line) { if (!fgets(line, sizeof line, in) || !strchr(line, '\n')) { over = true; return false; } have_line = true; }      /* (half a line: the program was stopped there) */
        if (strtoul(line + 2, NULL, 10) > frame) return false;
        if (line[0] == 'e') { over = true; return false; }
        if (line[0] != 'k') return true;
        fprintf(stderr, "[REC] a copy was kept at frame %u\n", frame); have_line = false;
    }
}
static bool take_options(void)
{
    RecOptions n; char *p; strtoul(line + 2, &p, 10); n.wide = strtof(p, &p);
    for (int i = 0; i < REC_OPTIONS; i++) n.o[i] = (int)strtol(p, &p, 10);
    opt = n; return true;
}
bool rec_open(const char *path, char *why, size_t n)
{
    static char big[2 * MEMORY + 64];
    in = file_open(path, "rb"); frame = differs = 0; over = told_over = have_line = any = false; nmemory = -1; *game_ = 0;
    if (!in) { snprintf(why, n, "%s cannot be opened.", path); return false; }
    int kind = 0;
    if (!fgets(big, sizeof big, in) || sscanf(big, "cobrasplendente %d", &kind) != 1 || kind != 1) { snprintf(why, n, "%s is not a recording of this program.", path); rec_close(); return false; }
    while (fgets(big, sizeof big, in)) {
        if (!strncmp(big, "game ", 5)) sscanf(big + 5, "%31s", game_);
        else if (!strncmp(big, "clock ", 6)) clock_ = strtoll(big + 6, NULL, 10);
        else if (!strncmp(big, "memory ", 7)) { nmemory = 0; for (const char *p = big + 7; nmemory < MEMORY; p += 2) { unsigned v; if (sscanf(p, "%2x", &v) != 1) break; memory[nmemory++] = (uint8_t)v; } }
        else if (big[0] == 'o') { snprintf(line, sizeof line, "%s", big); take_options(); return true; }
    }
    snprintf(why, n, "%s is empty.", path); rec_close(); return false;
}
bool rec_memory(const char *to)
{
    if (nmemory < 0) return false;
    FILE *const f = fopen(to, "wb"); if (!f) return false;
    const bool ok = fwrite(memory, 1, (size_t)nmemory, f) == (size_t)nmemory; return !fclose(f) && ok;
}
int64_t rec_clock(void) { return clock_; }
const char *rec_which(void) { return game_; }
bool rec_playing(void) { return in && !over; }
bool rec_ended(void) { if (!in || !over || told_over) return false; return told_over = true; }
uint32_t rec_differs(void) { return differs; }

/* ---- both */
void rec_options(RecOptions *o)
{
    if (rec_playing()) { while (next() && line[0] == 'o') { take_options(); have_line = false; } *o = opt; }
    else if (out && memcmp(&opt, o, sizeof opt)) { opt = *o; put_options(); }
}
bool rec_reset(int64_t *clock)
{
    if (out) { fprintf(out, "r %u %" PRId64 "\n", frame, *clock); return true; }
    if (!next() || line[0] != 'r') return false;
    char *p; strtoul(line + 2, &p, 10); *clock = strtoll(p, NULL, 10); have_line = false; return true;
}
void rec_inputs(void)
{
    uint64_t v[2];
    if (in && !over) {
        while (next() && line[0] == 'i') { char *p; strtoul(line + 2, &p, 10); was[0] = strtoull(p, &p, 16); was[1] = strtoull(p, &p, 16); any = true; have_line = false; }
        if (!over && any) unpack(was);
        return;
    }
    if (!out) return;
    pack(v);
    if (!any || memcmp(v, was, sizeof v)) { memcpy(was, v, sizeof v); any = true; fprintf(out, "i %u %" PRIx64 " %" PRIx64 "\n", frame, v[0], v[1]); }
}
void rec_frame(const void *m, size_t n)
{
    if (!out && !in) return;
    if (out) {
        if (frame % EVERY == 0) fprintf(out, "c %u %" PRIx64 "\n", frame, sum(m, n));
        if (frame % 60 == 0) fflush(out);
    } else if (next() && line[0] == 'c') {
        char *p; strtoul(line + 2, &p, 10); const uint64_t want = strtoull(p, NULL, 16); have_line = false;
        if (!differs && want != sum(m, n)) { differs = frame ? frame : 1; fprintf(stderr, "[REC] at frame %u this is no longer the recorded game (another version of the program?)\n", frame); }
        else if (!differs && frame % 3600 == 0) fprintf(stderr, "[REC] frame %u: the same as recorded\n", frame);
    }
    frame++;
}
