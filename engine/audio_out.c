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
static uint32_t underruns, per_sec_ur, cb_samples, latency_resets;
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
    /* A push brings a fixed length of sound, however long the frame took. Frames a little over theirs (a heavy scene on a variable-refresh display: no picture
     * is lost and nothing is seen) would drain the ring. So the sound goes as slowly as the game does: pace is how long the last frames took against the sound
     * they brought. What is still missing or too much in the ring is made up for by 0.5% a quarter off the target, 1.5% at half, 5% at the very end; above the
     * target by 1% at most. In small steps, for a jump in pitch would be heard. */
    static double level = -1, adj = 1.0, pace = 1.0; static uint64_t before;
    const uint64_t now = SDL_GetPerformanceCounter();
    const double took = before ? (double)(now - before) / (double)SDL_GetPerformanceFrequency() * 44100.0 / n : 1.0;
    before = now;
    if (took > 0.7 && took < 1.5) pace += (took - pace) * 0.03; else if (took > 3) pace = 1.0;          /* a pause */
    if (level < 0 || !atomic_load(&primed)) level = TARGET;
    level += (fill - level) * 0.3;
    const double err = (TARGET - level) / TARGET, slow = pace > 1.004 ? pace : 1.0;
    double back = 0.01 * err + 0.04 * err * fabs(err);
    if (back < -0.01) back = -0.01;
    double want = slow + back;
    if (want > 1.1) want = 1.1;
    if (want > adj + 0.0006) adj += 0.0006; else if (want < adj - 0.0006) adj -= 0.0006; else adj = want;
    const double step = 44100.0 / OUT_HZ / adj;       /* input samples per output sample */
    while (rs_pos < n) {
        const int i = (int)rs_pos; const double f = rs_pos - i;
        for (int ch = 0; ch < 2; ch++) {
            const double a = i == 0 ? rs_prev[ch] : in2[(i - 1) * 2 + ch], b = in2[i * 2 + ch], v = soft_limit((a + (b - a) * f) * g_volume * g_out_gain);
            if (h - t < RING) ring[(h & (RING - 1)) * 2 + ch] = (int16_t)lrint(v);
        }
        if (h - t < RING) h++;
        rs_pos += step;
    }
    rs_pos -= n;
    memcpy(rs_prev, &in2[(n - 1) * 2], sizeof rs_prev);
    atomic_store_explicit(&r_head, h, memory_order_release);
}

void eng_audio_close(void)
{
    if (dev) { SDL_CloseAudioDevice(dev); dev = 0; if (underruns) fprintf(stderr, "[AUDIO] %u output underrun samples\n", underruns); }
}
