/* audio_out.c -- see audio_out.h. The producer is the emulation thread (per slice), the consumer SDL's audio thread; a
 * lock-free single-producer / single-consumer ring joins them. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdatomic.h>
#include <SDL2/SDL.h>
#include "audio_out.h"
#include "eng_speakers.h"

#define OUT_HZ 48000
#define RING 16384                            /* stereo frames, power of two */
/* THE CUSHION: the ring aims to hold TARGET of sound. It starts at 90 ms; every time the card runs dry it grows by 20 ms, up to 170 ms, and
 * the card waits (silent, already faded out) until the ring holds the new amount. A machine whose frames are sometimes slower than the
 * cushion -- a weak GPU in Dirt Dash's jungle -- used to pop on EVERY such frame; now it pops a few times and then has room. A machine that
 * never runs dry keeps 90 ms. ENG_AUDIO_MAXMS caps it. */
#define TARGET_START (OUT_HZ * 90 / 1000)
#define TARGET_STEP  (OUT_HZ * 20 / 1000)
static atomic_int g_target = TARGET_START;
static int target_max = OUT_HZ * 170 / 1000;
#define TARGET atomic_load_explicit(&g_target, memory_order_relaxed)
static int16_t ring[RING * 2];
static atomic_uint r_head, r_tail;
static SDL_AudioDeviceID dev;
static double rs_pos;                         /* resampler position in input samples */
static int16_t rs_prev[2];
static float g_volume = 1.0f;
static double g_out_gain = 1.0;
static uint32_t spliced, underruns, per_sec_ur, cb_samples, latency_resets;
static atomic_uint ur_total, reset_total;      /* the audio thread's counts, read by the emulation thread for the log */
#define FADE 240                               /* samples (5 ms): the soft landing when the card is starved, and the fade back in */
static int16_t last_out[2], hold[2];          /* the last sample handed to the card / the one a starvation fades out from */
static int fade_phase, fade_step;              /* 0 data flowing, 1 fading the held sample out, 2 silent / fading the data back in */
static atomic_int primed;                     /* 0 until the ring first reaches TARGET: start-up silence is not an underrun */

static inline double soft_limit(double v)
{
    const double knee = 16384.0, room = 32767.0 - knee;
    double a = v < 0 ? -v : v;
    if (a <= knee) return v;
    a = knee + room * (1.0 - 1.0 / (1.0 + (a - knee) / room));   /* approaches 32767, never passes */
    return v < 0 ? -a : a;
}

static void audio_cb(void *u, Uint8 *stream, int len)
{
    (void)u;
    int16_t *o = (int16_t *)stream;
    int n = len / (2 * spk_ch);
    unsigned t = atomic_load_explicit(&r_tail, memory_order_relaxed);
    unsigned h = atomic_load_explicit(&r_head, memory_order_acquire);
    if ((int)(h - t) > 4 * TARGET) { t = h - TARGET; latency_resets++; atomic_fetch_add(&reset_total, 1); }   /* far behind: drop to the target once */
    if (!atomic_load(&primed) && fade_phase != 1) {       /* waiting for the cushion (start-up, or after a dry spell: the fade-out first) */
        if ((int)(h - t) < TARGET) {
            for (int i = 0; i < n; i++) spk_put(o, i, 0, 0, 0, 0);
            last_out[0] = last_out[1] = 0;
            if (fade_phase == 0) { fade_phase = 2; fade_step = 0; }         /* the sound fades back in when it resumes */
            return;
        }
        atomic_store(&primed, 1);
    }
    unsigned ur_now = 0;
    /* A starved card would be handed zeros: a step from the last sample to silence is a click. Instead the last sample is HELD and faded to zero over
     * FADE samples, always to the end (even if the data comes back sooner: it waits in the ring), and only then is the data faded back in -- so every step
     * of the output stays small whatever the length of the gap. */
    for (int i = 0; i < n; i++) {
        int16_t l = 0, r = 0;
        if (fade_phase == 0 && t == h) {
            hold[0] = last_out[0]; hold[1] = last_out[1]; fade_phase = 1; fade_step = 0;
            const int tg = TARGET;                                    /* ran dry: a bigger cushion, refilled before the sound comes back */
            if (tg < target_max) { atomic_store(&g_target, tg + TARGET_STEP > target_max ? target_max : tg + TARGET_STEP); atomic_store(&primed, 0); }
        }
        if (t == h) { underruns++; per_sec_ur++; ur_now++; }
        if (fade_phase == 1) {
            const float k = 1.0f - (float)(fade_step + 1) / FADE;
            l = (int16_t)(hold[0] * k); r = (int16_t)(hold[1] * k);
            if (++fade_step >= FADE) { fade_phase = 2; fade_step = 0; }
        } else if (t != h) {
            l = ring[(t & (RING - 1)) * 2]; r = ring[(t & (RING - 1)) * 2 + 1];
            t++;
            if (fade_phase == 2) {
                const float k = (float)fade_step / FADE; l = (int16_t)(l * k); r = (int16_t)(r * k);
                if (++fade_step >= FADE) { fade_phase = 0; fade_step = 0; }
            }
        }
        spk_put(o, i, l, r, 0, 0); last_out[0] = l; last_out[1] = r;
    }
    if (ur_now) atomic_fetch_add(&ur_total, ur_now);
    atomic_store_explicit(&r_tail, t, memory_order_release);
    cb_samples += (uint32_t)n;
    if (cb_samples >= OUT_HZ) {
        static int logon = -1; if (logon < 0) logon = getenv("ENG_AUDIOLOG") != NULL;
        if (logon) fprintf(stderr, "[AUDIO] second: %u underrun samples, ring %d, cushion %d ms, latency resets %u\n", per_sec_ur, (int)(h - t), TARGET * 1000 / OUT_HZ, latency_resets);
        cb_samples -= OUT_HZ; per_sec_ur = 0;
    }
}

bool eng_audio_open(void)
{
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) { fprintf(stderr, "[AUDIO] SDL audio: %s\n", SDL_GetError()); return false; }
    SDL_AudioSpec want, have;
    memset(&want, 0, sizeof want);
    want.freq = OUT_HZ; want.format = AUDIO_S16SYS; want.channels = (Uint8)spk_open(OUT_HZ); want.callback = audio_cb;
#ifdef _WIN32
    want.samples = 1024;                         /* WASAPI's callback thread is scheduled less tightly than ALSA's: a 10 ms buffer crackles when it is late (the ring sets the latency, not this) */
#else
    want.samples = 512;                          /* ENG_AUDIO_SAMPLES: 480 = exactly 10 ms, for SDL's disk driver (it sleeps whole ms) */
#endif
    if (getenv("ENG_AUDIO_SAMPLES")) want.samples = (Uint16)atoi(getenv("ENG_AUDIO_SAMPLES"));
    dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (!dev) { fprintf(stderr, "[AUDIO] no audio device: %s\n", SDL_GetError()); return false; }
    if (getenv("ENG_AUDIO_MAXMS")) { int ms = atoi(getenv("ENG_AUDIO_MAXMS")); if (ms < 90) ms = 90; if (ms > 300) ms = 300; target_max = OUT_HZ * ms / 1000; }
    if (getenv("ENG_OUTPUT_GAIN")) { g_out_gain = atof(getenv("ENG_OUTPUT_GAIN")); if (g_out_gain < 0) g_out_gain = 0; }
    SDL_PauseAudioDevice(dev, 0);
    fprintf(stderr, "[AUDIO] output %d Hz %s, %d-sample buffer, gain x%.2f\n", have.freq, spk_ch == 6 ? "5.1" : "stereo", have.samples, g_out_gain);
    return true;
}

/* Audio > Speakers (eng_speakers.h): the board has a stereo pair, so stereo or surround. The card is opened again with the other number of channels */
void eng_audio_set_speakers(int mode)
{
    mode = spk_valid(mode, false);
    if (mode == spk_mode) return;
    if (dev) { SDL_CloseAudioDevice(dev); dev = 0; spk_mode = mode; atomic_store(&primed, 0); fade_phase = 0; eng_audio_open(); }
    spk_mode = mode;
}
int eng_audio_step_speakers(int dir) { eng_audio_set_speakers(spk_step(dir, false)); return spk_mode; }
const char *eng_audio_speakers(void) { return spk_name(); }

void eng_audio_set_gain(double gain) { if (gain > 0) g_out_gain = gain; }
void eng_audio_set_volume(int percent) { g_volume = (percent < 0 ? 0 : percent > 100 ? 100 : percent) / 100.0f; }

/* LONGER OR SHORTER AT THE SAME PITCH. A frame brings a fixed length of sound, however long it took. When frames take a little more than theirs the ring drains;
 * played slower, like a tape, the sound would last, but everything in it would sink, and that is heard at once. So a short stretch of it is played twice instead:
 * SHORTEST to LONGEST samples, as long as makes the wave go on where it was, over a crossfade of BLEND samples. (Too much in the ring: a stretch is left out.) It is
 * looked for among the last samples and those of this push, so nothing is held back for it: no delay is added. */
enum { SHORTEST = 380, LONGEST = 900, BLEND = 300, PAST = LONGEST + 60, MOST_IN = 4096 };
static int16_t past[PAST][2];                  /* what came before this push */
static int splice(const int16_t (*x)[2], int n, bool more, int16_t (*out)[2])           /* x: PAST samples of the past, then n new ones; returns how many go out */
{
    int best_at = -1, best_by = 0; double best = -2;
    static float m[PAST + MOST_IN]; for (int i = 0; i < PAST + n; i++) m[i] = (float)(x[i][0] + x[i][1]);
    for (int pass = 0; pass < 2; pass++) {     /* coarse, then sample by sample round the best */
        const int a0 = pass ? best_at : 0, a1 = pass ? best_at : n - BLEND - (more ? 0 : SHORTEST), as = 90, b0 = pass ? best_by - 5 : SHORTEST, b1 = pass ? best_by + 5 : LONGEST, bs = pass ? 1 : 5, step = pass ? 1 : 4;
        double top = -2; int at_ = -1, by_ = 0;
        if (pass && best_at < 0) return -1;
        for (int at = a0; at <= a1; at += as) {
            const float *const p = m + PAST + at; double e = 1; for (int i = 0; i < BLEND; i += step) e += p[i] * p[i];
            for (int by = b0; by <= b1; by += bs) {
                if (by < SHORTEST || by > LONGEST || (!more && at + by + BLEND > n)) continue;
                const float *const q = more ? p - by : p + by; double c = 0, g = 1;
                for (int i = 0; i < BLEND; i += step) { c += p[i] * q[i]; g += q[i] * q[i]; }
                const double like = c / sqrt(e * g);
                if (like > top) { top = like; at_ = at; by_ = by; }
            }
        }
        best = top; best_at = at_; best_by = by_;
    }
    if (best_at < 0) return -1;
    if (best < 0) best = 0;
    const int16_t (*const p)[2] = x + PAST; const int to = more ? best_at - best_by : best_at + best_by; int k = 0;
    for (int i = 0; i < best_at; i++, k++) { out[k][0] = p[i][0]; out[k][1] = p[i][1]; }
    for (int i = 0; i < BLEND; i++, k++) {     /* as loud in the middle as at the ends, whether the two are alike or not */
        const double w = 0.5 - 0.5 * cos(M_PI * (i + 0.5) / BLEND), v = 1 - w, g = 1 / sqrt(v * v + w * w + 2 * v * w * best);
        for (int c = 0; c < 2; c++) { const double s = g * (v * p[best_at + i][c] + w * p[to + i][c]); out[k][c] = (int16_t)(s > 32767 ? 32767 : s < -32768 ? -32768 : lrint(s)); }
    }
    for (int i = to + BLEND; i < n; i++, k++) { out[k][0] = p[i][0]; out[k][1] = p[i][1]; }
    return k;
}

void eng_audio_push(const int16_t *in2, int n)
{
    if (!dev || n <= 0) return;
    {   /* a starved sound card is heard as pops: say so in the log, at most every 3 s */
        static uint32_t last_ms, seen_ur, seen_rs;
        const uint32_t now = SDL_GetTicks();
        if (now - last_ms >= 3000) {
            const uint32_t ur = atomic_load(&ur_total), rs = atomic_load(&reset_total);
            if (last_ms && (ur != seen_ur || rs != seen_rs))
                fprintf(stderr, "[AUDIO] the sound card ran dry: %u samples of silence (%.0f ms) and %u latency resets in the last %.1f s -- the game did not deliver "
                        "sound fast enough (heard as pops); a slow frame, or the window busy\n", ur - seen_ur, (ur - seen_ur) * 1000.0 / OUT_HZ, rs - seen_rs, (now - last_ms) / 1000.0);
            last_ms = now; seen_ur = ur; seen_rs = rs;
        }
    }
    unsigned h = atomic_load_explicit(&r_head, memory_order_relaxed);
    unsigned t = atomic_load_explicit(&r_tail, memory_order_acquire);
    const int fill = (int)(h - t);
    /* The resampler alone keeps the ring at its target as long as a few thousandths do, which nobody hears: a display of 59.94 Hz, a long frame now and then. When
     * a quarter of it is missing, splice() makes the sound longer; when it is half as much again, shorter. */
    static double level = -1, adj = 1.0;
    static int16_t x[PAST + MOST_IN][2], y[MOST_IN + LONGEST][2]; int m = n;
    if (n > MOST_IN) { in2 += 2 * (n - MOST_IN); n = m = MOST_IN; }
    memcpy(x, past, sizeof past); memcpy(x + PAST, in2, (size_t)n * sizeof *x);
    memcpy(past, x + n, sizeof past);
    if (level < 0 || !atomic_load(&primed)) level = TARGET;
    level += (fill - level) * 0.3;
    if (n >= BLEND + 90 && atomic_load(&primed) && (level < 0.75 * TARGET || (level > 1.5 * TARGET && n >= BLEND + SHORTEST))) {
        const int k = splice((const int16_t (*)[2])x, n, level < TARGET, y);
        if (k > 0) { level += (k - n) * (OUT_HZ / 44100.0); in2 = &y[0][0]; m = k; spliced++; }
    }
    const double err = (TARGET - level) / TARGET;
    double want = 1.0 + 0.012 * err;
    if (want > 1.004) want = 1.004; else if (want < 0.996) want = 0.996;
    if (want > adj + 0.0001) adj += 0.0001; else if (want < adj - 0.0001) adj -= 0.0001; else adj = want;
    const double step = 44100.0 / OUT_HZ / adj;       /* input samples per output sample */
    while (rs_pos < m) {
        const int i = (int)rs_pos; const double f = rs_pos - i;
        for (int ch = 0; ch < 2; ch++) {
            const double a = i == 0 ? rs_prev[ch] : in2[(i - 1) * 2 + ch], b = in2[i * 2 + ch], v = soft_limit((a + (b - a) * f) * g_volume * g_out_gain);
            if (h - t < RING) ring[(h & (RING - 1)) * 2 + ch] = (int16_t)lrint(v);
        }
        if (h - t < RING) h++;
        rs_pos += step;
    }
    rs_pos -= m;
    memcpy(rs_prev, &in2[(m - 1) * 2], sizeof rs_prev);
    atomic_store_explicit(&r_head, h, memory_order_release);
}

void eng_audio_close(void)
{
    if (dev) { SDL_CloseAudioDevice(dev); dev = 0; if (underruns) fprintf(stderr, "[AUDIO] %u output underrun samples\n", underruns); if (spliced) fprintf(stderr, "[AUDIO] %u times the sound was made a little longer or shorter, for the frames' sake\n", spliced); }
}
