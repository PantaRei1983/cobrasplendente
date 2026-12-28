/* eng_speakers.h -- STEREO OR 5.1 (Esc > Audio > Speakers), for the file that owns the sound card. After LuKa-86's (Polygonizer 0.19.0, MIT): the board's own outputs on
 * their own speakers, the front pair in front and the rear pair behind, and what is below 120 Hz of all of them on the subwoofer too. Ours are
 * the choice in the menu and SURROUND, for the games that send little or nothing behind, or have two outputs at all: there the rear speakers also get the front pair,
 * half as loud, 15 ms late and without its treble, so that it is heard as the room and what is in front stays in front. The centre speaker is left alone.
 * On a card without the speakers SDL folds the six down to what it has. */
#ifndef ENG_SPEAKERS_H
#define ENG_SPEAKERS_H
#include <math.h>
#include <stdint.h>
#include <string.h>
enum { SPK_STEREO, SPK_51, SPK_SURROUND };
static int spk_mode, spk_ch = 2;                                       /* what is asked for; the card's channels: 2 or 6 */
static float spk_b, spk_soft[2];
static double spk_lp[2][5], spk_lz[2][2];                               /* the subwoofer's low pass: fourth order, two sections and their state */
static int16_t spk_past[2][2048]; static unsigned spk_at, spk_late;

static inline const char *spk_name(void) { return spk_mode == SPK_51 ? "5.1 (the cabinet's own)" : spk_mode == SPK_SURROUND ? "5.1 surround" : "Stereo"; }
static inline int spk_step(int dir, bool rear) { const int n = 3; int m = (spk_mode + (dir < 0 ? n - 1 : 1)) % n; if (m == SPK_51 && !rear) m = dir < 0 ? SPK_STEREO : SPK_SURROUND; return m; }   /* rear: the board has a rear pair */
static inline int spk_valid(int m, bool rear) { return m == SPK_SURROUND || (m == SPK_51 && rear) ? m : SPK_STEREO; }
/* before the card is opened, and only then: how many channels to ask for */
static inline int spk_open(int hz)
{
    spk_ch = spk_mode ? 6 : 2; spk_b = 1 - expf(-6.2832f * 6000 / (float)hz); spk_late = (unsigned)(hz * 15 / 1000);
    memset(spk_past, 0, sizeof spk_past); memset(spk_lz, 0, sizeof spk_lz); memset(spk_soft, 0, sizeof spk_soft);
    for (int k = 0; k < 2; k++) {                                       /* Butterworth: the two sections' Q */
        const double w = 6.283185307 * 120 / hz, al = sin(w) / (2 * (k ? 1.30656296 : 0.54119610)), d = 1 + al, c = (1 - cos(w)) / 2 / d;
        spk_lp[k][0] = spk_lp[k][2] = c; spk_lp[k][1] = 2 * c; spk_lp[k][3] = -2 * cos(w) / d; spk_lp[k][4] = (1 - al) / d;
    }
    return spk_ch;
}
static inline int16_t spk_16(float v) { return (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }
/* frame i of the card's buffer: front left, front right, centre, subwoofer, rear left, rear right (SDL's order) */
static inline void spk_put(int16_t *o, int i, int l, int r, int rl, int rr)
{
    if (spk_ch == 2) { o[2 * i] = (int16_t)l; o[2 * i + 1] = (int16_t)r; return; }
    double low = (l + r + rl + rr) * 0.5;
    for (int k = 0; k < 2; k++) {
        const double *f = spk_lp[k], y = f[0] * low + spk_lz[k][0];
        spk_lz[k][0] = f[1] * low - f[3] * y + spk_lz[k][1]; spk_lz[k][1] = f[2] * low - f[4] * y; low = y;
    }
    float back[2] = { (float)rl, (float)rr };
    if (spk_mode == SPK_SURROUND) {
        const unsigned was = (spk_at - spk_late) & 2047;
        for (int c = 0; c < 2; c++) { spk_soft[c] += spk_b * ((float)spk_past[c][was] - spk_soft[c]); back[c] += 0.5f * spk_soft[c]; }
        spk_past[0][spk_at & 2047] = (int16_t)l; spk_past[1][spk_at & 2047] = (int16_t)r; spk_at++;
    }
    o += 6 * i;
    o[0] = (int16_t)l; o[1] = (int16_t)r; o[2] = 0; o[3] = spk_16((float)low); o[4] = spk_16(back[0]); o[5] = spk_16(back[1]);
}
#endif
