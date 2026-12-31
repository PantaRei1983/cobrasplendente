/*
 * audio_out.h -- the board's stereo output to the sound card (engine/audio_out.c).
 *
 * The board produces 44,100 Hz; the card takes 48 kHz. The game is paced by the display, never exactly by the audio clock, so a resampler trims
 * its ratio by at most 0.4% to hold the ring near its target, and what is more than that is spliced in or out at the same pitch: no underrun crackle, no
 * creeping latency, and slow frames do not make the sound sink. A soft limiter above
 * -6 dBFS rounds off a loud moment instead of clipping. If the card is ever starved the output fades out and back in over 5 ms (no click), and
 * the log says so. ENG_OUTPUT_GAIN=<x> changes the level.
 */
#ifndef ENG_AUDIO_OUT_H
#define ENG_AUDIO_OUT_H
#include <stdint.h>
#include <stdbool.h>

bool eng_audio_open(void);                          /* SDL audio device, stereo 48 kHz; false = silent */
void eng_audio_push(const int16_t *in2, int n);     /* n stereo frames at 44.1 kHz */
void eng_audio_set_volume(int percent);             /* 0..100 */
void eng_audio_set_gain(double gain);               /* this game's speaker gain (before eng_audio_open); <= 0 keeps the default; ENG_OUTPUT_GAIN wins */
void eng_audio_set_speakers(int mode);               /* eng_speakers.h: 0 stereo, 2 5.1 surround */
int  eng_audio_step_speakers(int dir);
const char *eng_audio_speakers(void);
void eng_audio_close(void);
#endif
