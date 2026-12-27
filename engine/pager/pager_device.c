// pager_device.c - the Pager itself: panel, buttons, buzzer, lamps and motor
//
// What is known about the hardware comes from the Doom port (doom-pager),
// where it was measured:
//
//   - The panel is /dev/fb0, 222x480 RGB565 behind an SPI bus. What is written
//     only reaches it when the kernel gets round to it, or at once with fsync,
//     which returns when the panel has the picture: 38 ms for a whole one.
//     Through mmap the driver sends no more than the rows between the first
//     and the last that were touched. The game makes a picture every 100 ms.
//   - The buttons are ordinary input events: the D-pad's are the arrow keys',
//     red is BTN_SOUTH, green BTN_EAST, and there is KEY_POWER.
//   - The buzzer is an ALSA device that takes blocking writes; there is no
//     ALSA library on the Pager. A stream fades in over 30 ms when it starts.
//     Every sample is an interrupt, so the stream only runs when there is
//     something to hear.
//   - The lamps, the motor and the battery are files in /sys.
//
//   --fpslog FILE     once a second: pictures made and shown, and what they took
//   --fb, --input, --pcm PATH    other devices than the Pager's
//   --sys DIR         instead of /sys
//                     --fb takes a file and --input a pipe: the tests run
//                     this backend that way
//
// Copyright (C) 2026 Luke Macken
// GNU General Public License version 2 or later; see COPYING.md.

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <linux/kd.h>
#include <sound/asound.h>

#include "pager.h"

static const char *opt_fb = "/dev/fb0", *opt_input, *opt_fpslog;
static const char *opt_pcm = "/dev/snd/pcmC0D0p";
static const char *opt_sys = "/sys";

int backend_args(int argc, char **argv)
{
	static const struct { const char *name; const char **to; } opts[] = {
		{ "--fb", &opt_fb }, { "--input", &opt_input }, { "--pcm", &opt_pcm },
		{ "--sys", &opt_sys }, { "--fpslog", &opt_fpslog },
	};
	int i, j, n = 1;

	for (i = 1; i < argc; i++) {
		for (j = 0; j < 5 && strcmp(argv[i], opts[j].name); j++) { }
		if (j == 5 || i + 1 >= argc) argv[n++] = argv[i];
		else *opts[j].to = argv[++i];
	}
	argv[n] = NULL;
	return n;
}

unsigned backend_seed(void) { return 0; }
int backend_restarts(void) { return 1; }

static int64_t now_ns(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

static void sleep_until(int64_t ns)
{
	struct timespec ts = { ns / 1000000000LL, ns % 1000000000LL };

	while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, NULL) == EINTR)
		;
}

uint64_t backend_usec(void)
{
	static int64_t start;
	int64_t now = now_ns();

	if (!start) start = now;
	return (now - start) / 1000;
}

void backend_sleep(unsigned usec)
{
	sleep_until(now_ns() + usec * 1000LL);
}

// signals are for the main thread
static void no_signals(void)
{
	sigset_t all;

	sigfillset(&all);
	pthread_sigmask(SIG_BLOCK, &all, NULL);
}

// ---- the panel ---------------------------------------------------------------------

#define FRAME_BYTES (PANEL_W * PANEL_H * 2)
#define PAGE        4096

static int fb = -1, tty = -1;
static uint8_t *screen;                 // what the panel is sent, mapped
static panel_image images[3] __attribute__((aligned(32)));
static panel_image *drawing = &images[0], *pending, *spare[2] = { &images[1], &images[2] };
static int spares = 2;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t have = PTHREAD_COND_INITIALIZER;
static int64_t push_sum, push_most, init_time;          // for the log
static unsigned made, pushed, same;
static FILE *fpslog;

// Copies what is new, a page at a time, which is what the driver goes by.
static int show(const panel_image *image)
{
	const uint8_t *src = (const uint8_t *)image;
	int at = 0, any = 0;

	while (at < FRAME_BYTES) {
		int n = FRAME_BYTES - at < PAGE ? FRAME_BYTES - at : PAGE;

		if (memcmp(screen + at, src + at, n)) {
			memcpy(screen + at, src + at, n);
			any = 1;
		}
		at += n;
	}
	if (any && fsync(fb) < 0) usleep(40000);
	return any;
}

static void *presenter(void *arg)
{
	panel_image *f = NULL;
	int64_t start = 0;
	int any = 0;

	(void)arg;
	no_signals();
	for (;;) {
		pthread_mutex_lock(&lock);
		if (f) {
			int64_t took = now_ns() - start;

			spare[spares++] = f;
			if (any) {
				pushed++;
				push_sum += took;
				if (took > push_most) push_most = took;
			} else
				same++;
		}
		while (!pending)
			pthread_cond_wait(&have, &lock);
		f = pending;
		pending = NULL;
		pthread_mutex_unlock(&lock);

		start = now_ns();
		any = show(f);
	}
	return NULL;
}

panel_image *backend_frame(void) { return drawing; }

static void log_fps(void)
{
	static int64_t last, last_sum, last_cpu;
	static unsigned last_made, last_pushed, last_same;
	struct rusage ru;
	int64_t now = now_ns(), cpu;
	unsigned p = pushed - last_pushed;

	if (now - last < 1000000000LL) return;
	getrusage(RUSAGE_SELF, &ru);
	cpu = (ru.ru_utime.tv_sec + ru.ru_stime.tv_sec) * 1000000LL + ru.ru_utime.tv_usec + ru.ru_stime.tv_usec;
	if (!last)
		fprintf(fpslog, "first picture after %.2f s\n", (now - init_time) / 1e9);
	else
		fprintf(fpslog, "%.1f pictures, shown %.1f, unchanged %.1f, push %.1f ms, at most %.1f, cpu %.1f %%: %s\n",
			(made - last_made) * 1e9 / (now - last), p * 1e9 / (now - last),
			(same - last_same) * 1e9 / (now - last), p ? (push_sum - last_sum) / 1e6 / p : 0.0,
			push_most / 1e6, (cpu - last_cpu) * 1e5 / (now - last), pager_state());
	fflush(fpslog);
	push_most = 0;
	last = now;
	last_cpu = cpu;
	last_sum = push_sum;
	last_made = made; last_pushed = pushed; last_same = same;
}

// The game keeps its own time and waits for nobody: a picture that the panel
// has no time for gives way to the next.
void backend_present(void)
{
	pthread_mutex_lock(&lock);
	if (pending) {
		panel_image *stale = pending;

		pending = drawing;
		drawing = stale;
	} else {
		pending = drawing;
		drawing = spare[--spares];
	}
	made++;
	pthread_cond_signal(&have);
	pthread_mutex_unlock(&lock);
	if (fpslog)
		log_fps();
}

// ---- what is in /sys: lamps, battery, motor ----------------------------------------

static int sys_open(int how, const char *form, ...)
{
	char path[300];
	int n = snprintf(path, sizeof(path), "%s/", opt_sys);
	va_list a;

	va_start(a, form);
	vsnprintf(path + n, sizeof(path) - n, form, a);
	va_end(a);
	return open(path, how | O_CLOEXEC);
}

static int sys_number(int fd)
{
	char s[16] = "";

	return fd >= 0 && pread(fd, s, sizeof(s) - 1, 0) > 0 ? atoi(s) : -1;
}

// (also from a signal: nothing but a system call)
static void sys_set(int fd, int v)
{
	char s[4];
	int n = 0;

	if (fd < 0) return;
	if (v >= 100) s[n++] = '0' + v / 100 % 10;
	if (v >= 10) s[n++] = '0' + v / 10 % 10;
	s[n++] = '0' + v % 10;
	if (pwrite(fd, s, n, 0) < 0) { }
}

// The D-pad's four lamps have three colours each; a is by Green, b by Red.
#define LAMPS 14
static int lamps[LAMPS], lamps_were[LAMPS], lamps_are[LAMPS];
static int vib = -1;
static int64_t vib_until;

static void open_sys(void)
{
	static const char *const where[4] = { "up", "down", "left", "right" };
	static const char *const colour[3] = { "red", "green", "blue" };
	int i;

	for (i = 0; i < LAMPS; i++) {
		lamps[i] = i < 12 ? sys_open(O_RDWR, "class/leds/%s-led-%s/brightness", where[i / 3], colour[i % 3])
		                  : sys_open(O_RDWR, "class/leds/%s-button-led/brightness", i == 12 ? "a" : "b");
		lamps_are[i] = lamps_were[i] = sys_number(lamps[i]);
	}
	vib = sys_open(O_WRONLY, "class/gpio/vibrator/value");
}

static void lamp(int i, int on)
{
	if (lamps_are[i] == on) return;
	lamps_are[i] = on;
	sys_set(lamps[i], on);
}

void backend_lights(const uint16_t pad[4], int green, int red)
{
	int i;

	for (i = 0; i < 12; i++) lamp(i, pad[i / 3] >> (8 - 4 * (i % 3)) & 1);
	lamp(12, green);
	lamp(13, red);
}

int backend_battery(void)
{
	static int fd = -2, percent = -1;
	static int64_t read_at;
	int64_t now = now_ns();

	if (fd == -2) fd = sys_open(O_RDONLY, "class/power_supply/bq27546-0/capacity");
	if (!read_at || now - read_at > 10000000000LL) {
		percent = sys_number(fd);
		read_at = now;
	}
	return percent;
}

void backend_vibrate(int ms)
{
	int64_t until = now_ns() + ms * 1000000LL;

	if (vib < 0) return;
	if (pwrite(vib, "1", 1, 0) == 1 && until > vib_until) vib_until = until;
}

// ---- the buttons -------------------------------------------------------------------

static struct { int fd, keyboard; } inputs[16];
static int ninputs;

#define HAS(bits, k) ((bits)[(k) / 8] >> ((k) % 8) & 1)

static void open_input(const char *path)
{
	unsigned char keys[KEY_MAX / 8 + 1] = { 0 };
	int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);

	if (fd < 0) return;
	if (!opt_input) {
		if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys) < 0 ||
		    !(HAS(keys, BTN_SOUTH) || HAS(keys, KEY_UP) || HAS(keys, KEY_A) || HAS(keys, KEY_POWER))) {
			close(fd);
			return;
		}
		ioctl(fd, EVIOCGRAB, 1);
	}
	inputs[ninputs].fd = fd;
	inputs[ninputs++].keyboard = HAS(keys, KEY_A) != 0;
}

static void open_inputs(void)
{
	char path[300];
	struct dirent *e;
	DIR *d;

	if (opt_input) {
		open_input(opt_input);
		return;
	}
	d = opendir("/dev/input");
	if (!d) return;
	while ((e = readdir(d)) && ninputs < 16)
		if (!strncmp(e->d_name, "event", 5)) {
			snprintf(path, sizeof(path), "/dev/input/%s", e->d_name);
			open_input(path);
		}
	closedir(d);
}

void backend_poll(void)
{
	static int64_t last;
	struct input_event ev[16];
	int64_t now = now_ns();
	int i, j, n;

	if (vib_until && now >= vib_until) {
		vib_until = 0;
		if (pwrite(vib, "0", 1, 0) < 0) { }
	}
	if (now - last < 2000000)       // the game asks far more often than fingers move
		return;
	last = now;
	for (i = 0; i < ninputs; i++)
		while ((n = read(inputs[i].fd, ev, sizeof(ev))) > 0)
			for (j = 0; j < n / (int)sizeof(ev[0]); j++) {
				// (the kernel had more of them than it keeps)
				if (ev[j].type == EV_SYN && ev[j].code == SYN_DROPPED) input_lost();
				if (ev[j].type != EV_KEY || ev[j].value > 1) continue;
				pager_event(inputs[i].keyboard, ev[j].code, ev[j].value);
			}
}

// ---- the buzzer --------------------------------------------------------------------

#define PERIODS 4               // 32 ms of sound on its way at the most

static int pcm = -1;
static pthread_t snd_thread;
static volatile int snd_quit;

static void set_interval(struct snd_pcm_hw_params *p, int n, unsigned v)
{
	struct snd_interval *i = &p->intervals[n - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL];

	i->min = i->max = v;
	i->openmin = i->openmax = 0;
	i->integer = 1;
}

static void set_mask(struct snd_pcm_hw_params *p, int n, unsigned bit)
{
	struct snd_mask *m = &p->masks[n - SNDRV_PCM_HW_PARAM_FIRST_MASK];

	memset(m->bits, 0, sizeof(m->bits));
	m->bits[bit >> 5] = 1u << (bit & 31);
}

static int open_pcm(void)
{
	struct snd_pcm_hw_params p;
	struct snd_pcm_sw_params sw;
	int i;

	// Not blocking, for the open only: with something else playing on it the
	// kernel would keep the game waiting here until that is done.
	pcm = open(opt_pcm, O_WRONLY | O_NONBLOCK | O_CLOEXEC);
	if (pcm < 0) {                  // busy, or older firmware
		fprintf(stderr, "sopwith: %s: %s (no sound)\n", opt_pcm, strerror(errno));
		return -1;
	}
	fcntl(pcm, F_SETFL, fcntl(pcm, F_GETFL) & ~O_NONBLOCK);

	memset(&p, 0, sizeof(p));
	for (i = 0; i <= SNDRV_PCM_HW_PARAM_LAST_MASK - SNDRV_PCM_HW_PARAM_FIRST_MASK; i++)
		memset(p.masks[i].bits, 0xff, sizeof(p.masks[i].bits));
	for (i = 0; i <= SNDRV_PCM_HW_PARAM_LAST_INTERVAL - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL; i++)
		p.intervals[i].max = ~0u;
	p.rmask = ~0u;
	p.info = ~0u;
	set_mask(&p, SNDRV_PCM_HW_PARAM_ACCESS, SNDRV_PCM_ACCESS_RW_INTERLEAVED);
	set_mask(&p, SNDRV_PCM_HW_PARAM_FORMAT, SNDRV_PCM_FORMAT_S16_LE);
	set_interval(&p, SNDRV_PCM_HW_PARAM_CHANNELS, 1);
	set_interval(&p, SNDRV_PCM_HW_PARAM_RATE, SND_RATE);
	set_interval(&p, SNDRV_PCM_HW_PARAM_PERIOD_SIZE, SND_PERIOD);
	set_interval(&p, SNDRV_PCM_HW_PARAM_PERIODS, PERIODS);

	memset(&sw, 0, sizeof(sw));
	sw.tstamp_mode = SNDRV_PCM_TSTAMP_NONE;
	sw.period_step = 1;
	sw.avail_min = SND_PERIOD;
	sw.start_threshold = SND_PERIOD;
	sw.stop_threshold = sw.boundary = SND_PERIOD * PERIODS;
	while (sw.boundary * 2 <= 0x7fffffffUL - SND_PERIOD * PERIODS)
		sw.boundary *= 2;

	if (ioctl(pcm, SNDRV_PCM_IOCTL_HW_PARAMS, &p) < 0 ||
	    ioctl(pcm, SNDRV_PCM_IOCTL_SW_PARAMS, &sw) < 0) {
		fprintf(stderr, "sopwith: %s: %s (no sound)\n", opt_pcm, strerror(errno));
		close(pcm);
		pcm = -1;
		return -1;
	}
	return 0;
}

static int snd_write(const int16_t *buf, unsigned n)
{
	while (n) {
		struct snd_xferi x = { 0, (void *)buf, n };

		if (ioctl(pcm, SNDRV_PCM_IOCTL_WRITEI_FRAMES, &x) < 0) {
			if (errno == EINTR) continue;
			// the game kept this thread waiting too long: start again
			if ((errno == EPIPE || errno == ESTRPIPE) &&
			    ioctl(pcm, SNDRV_PCM_IOCTL_PREPARE) == 0) continue;
			return -1;
		}
		buf += x.result;
		n -= x.result;
	}
	return 0;
}

static void *snd_main(void *arg)
{
	static const int16_t silence[SND_PERIOD * PERIODS];
	int16_t out[SND_PERIOD];
	int streaming = 0;

	(void)arg;
	no_signals();
	while (!snd_quit) {
		if (!pager_sound_period(out)) {
			// let it play out, give the device a rest, and sleep
			if (streaming) {
				ioctl(pcm, SNDRV_PCM_IOCTL_DRAIN);
				streaming = 0;
			} else
				pager_sound_wait();
			continue;
		}
		if (!streaming) {
			// the fade at the start is over silence, not over the sound
			if (ioctl(pcm, SNDRV_PCM_IOCTL_PREPARE) < 0 ||
			    snd_write(silence, SND_PERIOD * PERIODS) < 0) break;
			streaming = 1;
		}
		if (snd_write(out, SND_PERIOD) < 0) break;
	}
	if (!snd_quit)
		fprintf(stderr, "sopwith: %s: %s (no more sound)\n", opt_pcm, strerror(errno));
	ioctl(pcm, SNDRV_PCM_IOCTL_DROP);
	return NULL;
}

int backend_sound_init(void)
{
	if (open_pcm() < 0) return -1;
	snd_quit = 0;
	if (pthread_create(&snd_thread, NULL, snd_main, NULL)) return -1;
	return 0;
}

// (the thread may be asleep for good: it is left to end with the program)
void backend_sound_exit(void) { snd_quit = 1; }

// ---- start and end -----------------------------------------------------------------

// The motor is off, the lamps are as they were, the buzzer is silent.
static void give_back(void)
{
	int i;

	// Called from a signal as well: only system calls.
	if (vib >= 0 && pwrite(vib, "0", 1, 0) < 0) { }
	for (i = 0; i < LAMPS; i++)
		if (lamps_were[i] >= 0 && lamps_are[i] != lamps_were[i]) sys_set(lamps[i], lamps_were[i]);
	if (pcm >= 0) ioctl(pcm, SNDRV_PCM_IOCTL_DROP);
}

void backend_exit(void)
{
	give_back();
	if (tty >= 0) ioctl(tty, KDSETMODE, KD_TEXT);
}

// (the screen stays the game's, and the log goes on)
void backend_again(void)
{
	give_back();
	setenv("PAGER_AGAIN", "1", 1);
}

static void killed(int sig)
{
	backend_exit();
	_exit(128 + sig);
}

void backend_init(void)
{
	static const int sigs[] = { SIGINT, SIGTERM, SIGHUP, SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT };
	struct fb_var_screeninfo v;
	pthread_t t;
	unsigned i;

	init_time = now_ns();
	setvbuf(stdout, NULL, _IOLBF, 0);
	fb = open(opt_fb, O_RDWR | O_CLOEXEC);
	if (fb < 0) {
		fprintf(stderr, "sopwith: %s: %s\n", opt_fb, strerror(errno));
		exit(1);
	}
	if (!strncmp(opt_fb, "/dev/", 5)) {
		if (ioctl(fb, FBIOGET_VSCREENINFO, &v) < 0 ||
		    v.xres != PANEL_W || v.yres != PANEL_H || v.bits_per_pixel != 16) {
			fprintf(stderr, "sopwith: %s is not the Pager's panel\n", opt_fb);
			exit(1);
		}
		tty = open("/dev/tty0", O_RDWR | O_CLOEXEC);
		if (tty >= 0) ioctl(tty, KDSETMODE, KD_GRAPHICS);
	}
	screen = mmap(NULL, FRAME_BYTES, PROT_READ | PROT_WRITE, MAP_SHARED, fb, 0);
	if (screen == MAP_FAILED) {
		fprintf(stderr, "sopwith: %s: %s\n", opt_fb, strerror(errno));
		backend_exit();
		exit(1);
	}
	// Black, left and right of what the game draws; and from here on the
	// panel has what this memory has.
	memset(screen, 0, FRAME_BYTES);
	fsync(fb);
	open_inputs();
	if (!ninputs) {
		fprintf(stderr, "sopwith: no buttons\n");
		backend_exit();
		exit(1);
	}
	open_sys();
	if (opt_fpslog) fpslog = fopen(opt_fpslog, getenv("PAGER_AGAIN") ? "a" : "w");
	for (i = 0; i < sizeof(sigs) / sizeof(sigs[0]); i++)
		signal(sigs[i], killed);
	if (pthread_create(&t, NULL, presenter, NULL)) {
		fprintf(stderr, "sopwith: no thread for the panel\n");
		backend_exit();
		exit(1);
	}
}
