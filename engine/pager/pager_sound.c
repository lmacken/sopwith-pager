// pager_sound.c - the PC speaker, for a buzzer (in place of sdl/pcsound.c)
//
// The game's sound is what a PC of 1984 had: a timer that turns the speaker on
// and off, at 1193280 Hz divided by a number that the game chooses. That is a
// square wave, and here it is made as one, a sample being how much of its time
// the wave was high. The engine is such a wave at 20 to 100 Hz, far below
// anything that a buzzer (or that speaker) can do: what is heard of it is the
// click of every edge, which is the sound that it had.
//
// A piezo buzzer has next to nothing below 1 kHz and is loud between 2 and 4.
// The end of the chain is the one that the Doom port found: a high-pass at
// 1 kHz, 12 dB more around 2.7 kHz, and a soft limit. Integers only: the
// processor has no floating point.
//
// Every sample that the buzzer is sent is an interrupt, so there is a stream
// only while there is something to hear.
//
// Copyright (C) 2026 Luke Macken
// GNU General Public License version 2 or later; see COPYING.md.

#include <pthread.h>
#include <string.h>

#include "pcsound.h"
#include "pager.h"

bool snd_tinnyfilter = 1;       // (upstream's setting for how it imitates the speaker; kept in its file)

#define TIMER  1193280u         // the PC's timer, ticks in a second
#define LOUD   6000             // the wave, before the filters
#define HOLD   60               // periods of silence before the stream is let go: half a second

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER;
static int news;
static int ready;
static volatile unsigned divisor;       // what the timer divides by; 0: the speaker is off
static volatile int paused;

static void tell(void)
{
	pthread_mutex_lock(&lock);
	news = 1;
	pthread_cond_signal(&wake);
	pthread_mutex_unlock(&lock);
}

void Speaker_Init(void)
{
	if (!ready) ready = backend_sound_init() == 0;
}

void Speaker_Output(unsigned short count)
{
	divisor = count;
	if (count) tell();
}

void Speaker_Off(void) { divisor = 0; }

void sound_pause(int on)
{
	paused = on;
	if (!on) tell();
}

// ---- shaping ---------------------------------------------------------------------------

#define SHIFT 13                // the filters' coefficients are Q13

typedef struct { int32_t b0, b1, b2, a1, a2, x1, x2, y1, y2; } biquad;

// RBJ cookbook filters for 16 kHz, worked out beforehand:
//   high-pass, 1000 Hz, Q 0.7071
//   peaking,   2700 Hz, Q 1.41, +12 dB
static biquad highpass = { 6202, -12404, 6202, -11913, 4703, 0, 0, 0, 0 };
static biquad boost = { 11470, -6931, 2714, -6931, 5992, 0, 0, 0, 0 };

static inline int32_t run(biquad *q, int32_t x)
{
	int64_t acc = (int64_t)q->b0 * x + (int64_t)q->b1 * q->x1 + (int64_t)q->b2 * q->x2
	            - (int64_t)q->a1 * q->y1 - (int64_t)q->a2 * q->y2;
	int32_t y = (int32_t)(acc >> SHIFT);

	q->x2 = q->x1; q->x1 = x;
	q->y2 = q->y1; q->y1 = y;
	return y;
}

// ---- the wave --------------------------------------------------------------------------

// Time is counted in parts of which a tick of the timer has SND_RATE and a
// sample TIMER: whole numbers for both. A wave is then divisor * SND_RATE long,
// at most 65535 * 16000, which 32 bits hold.
int pager_sound_period(int16_t *out)
{
	static const int levels[4] = { 0, 40, 110, 256 };
	static uint32_t phase, length;          // where in the wave, and how long one is
	static unsigned playing;
	static int quiet = HOLD;
	unsigned now = paused ? 0 : divisor;
	int level = levels[set.volume < 0 ? 0 : set.volume > 3 ? 3 : set.volume], i;

	if (!level) now = 0;
	if (now != playing) {
		uint32_t to = now * SND_RATE;

		// (the speaker's cone does not jump when the pitch changes)
		phase = length && to ? (uint32_t)((uint64_t)phase * to / length) : 0;
		length = to;
		playing = now;
	}
	if (playing) quiet = 0;
	else if (quiet < HOLD) quiet++;
	if (quiet >= HOLD) {
		memset(out, 0, SND_PERIOD * sizeof(*out));
		return 0;
	}
	for (i = 0; i < SND_PERIOD; i++) {
		int32_t x = 0, y;

		// (a wave shorter than two samples is above what can be heard at all)
		if (length >= 2 * TIMER) {
			uint32_t half = length / 2, left = TIMER, high = 0;

			while (left) {
				uint32_t n = (phase < half ? half : length) - phase;

				if (n > left) n = left;
				if (phase < half) high += n;
				phase += n;
				if (phase >= length) phase = 0;
				left -= n;
			}
			x = ((int32_t)(2 * high - TIMER) >> 8) * LOUD / (int32_t)(TIMER >> 8);
		}
		y = run(&boost, run(&highpass, x));
		if (y > 23000) {
			y = 23000 + (y - 23000) / 4;
			if (y > 32767) y = 32767;
		} else if (y < -23000) {
			y = -23000 + (y + 23000) / 4;
			if (y < -32767) y = -32767;
		}
		out[i] = y * level >> 8;
	}
	return 1;
}

void pager_sound_wait(void)
{
	pthread_mutex_lock(&lock);
	while (!news) pthread_cond_wait(&wake, &lock);
	news = 0;
	pthread_mutex_unlock(&lock);
}
