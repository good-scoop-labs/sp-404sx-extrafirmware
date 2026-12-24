/* NORM.BIN: normalize the last pad played. Step N1: it measures only and writes nothing to the card.
   Play a pad, SHIFT + RESAMPLE: 0 .. 99 while it reads the sample between its start and end points (RESAMPLE blinks, the
   pads are silent), then the gain it could get in whole dB, G 6 (RESAMPLE steady, the pads play). ---: nothing to measure
   (an empty pad, a chop slice, silence). Err: the card or the memory failed. CANCEL or SHIFT + RESAMPLE closes it.

   python3 sdk/addon_pack.py addons/norm/norm.c -o NORM.BIN          tests: test_norm.c; user's page: docs/NORM.md */
#include "addon.h"
#include "roland107.h"
#include "norm_core.c"

XAD_ADDON("NORM", 1, XAD_BTN_RESAMPLE, XAD_FOCUS | XAD_HOOK(H_TICK));

#define HEAD   512                                   /* a pad file's header; then 16-bit audio */
#define PIECE  16384                                 /* measured on the unit (SPEED.BIN): 3.5 .. 4.4 ms, 11 at worst */
#define BUDGET (40 * 24)                             /* a tick works until this much time is gone (R_CLOCK: 24 a ms) */

enum { BUSY, DONE, FAILED };

/* The page's side (UI task) writes want and pad; the tick writes the rest. A run is a number: what the tick has found
   counts only while it is the run the page wants, so closing and opening again can't mix two samples up. */
static volatile int want, pad;                       /* want: 0 closed, else the run */
static volatile int run, state;                      /* the tick's run and how far it is */
static const char *volatile text;                    /* what the page shows; written whole, then changed over */
static int runs;                                     /* (page) runs so far */
static int fd = -1, pos, from, to, big, peak;        /* (tick) the file, bytes: where it is, the points */
static unsigned char *buf;
static char texts[2][4];

static void show(char c, int v) {                    /* c, and v in two places (0 .. 99) */
    int t = R_DIV(v, 10);
    char *x = texts[text == texts[0]];
    x[0] = c; x[1] = t ? '0' + t : ' '; x[2] = '0' + v - 10 * t;
    __asm__ volatile ("" ::: "memory");              /* (the text before the pointer) */
    text = x;
}

static void stop(void) {                             /* the file and the memory given back */
    if (fd >= 0) { R_LOCK(14); R_CLOSE(fd); R_UNLOCK(14); fd = -1; }
    if (buf) { R_FREE(buf); buf = 0; }
}

static void end(int s, const char *t) { stop(); if (t) text = t; state = s; }

static void start(int p) {
    const int *e;                                    /* the pad's settings: +4 data end, +8 start, +12 end point (bytes) */
    char path[64];
    int frame;
    show(' ', 0);
    if ((unsigned)p >= 120) goto none;
    e = (const int *)PADPTR[p];
    if ((const unsigned char *)e != PADINFO + p * 32) goto none;       /* a chop slice: another pad's file */
    frame = 2 * ((const unsigned char *)e)[22];
    if (frame != 2 && frame != 4) goto none;
    from = e[2] < HEAD ? HEAD : e[2];
    to = e[3] < e[1] ? e[3] : e[1];
    if (to <= from) goto none;
    from = HEAD + ((from - HEAD) & -frame);          /* whole frames */
    to = HEAD + ((to - HEAD + frame - 1) & -frame);
    if (to > e[1]) to -= frame;
    if (to <= from) goto none;
    big = !((const unsigned char *)e)[21];           /* AIFF */
    pos = from; peak = 0;
    R_PADFILE(path, p);
    buf = R_MALLOC(PIECE);
    if (buf) {
        R_LOCK(14);
        if (R_CARDOK()) fd = R_OPEN(path, 1);
        if (fd >= 0 && R_SEEK(fd, from, 0, 0) < 0) { R_CLOSE(fd); fd = -1; }
        R_UNLOCK(14);
    }
    if (fd < 0) end(FAILED, "ERR");
    return;
none:
    end(FAILED, "---");
}

static void measure(void) {
    unsigned t = R_CLOCK;
    do {
        int n = to - pos < PIECE ? to - pos : PIECE, k = -1;
        R_LOCK(14);
        if (R_CARDOK()) k = R_READ(fd, buf, n);
        R_UNLOCK(14);
        if (k != n) { end(FAILED, "ERR"); return; }
        peak = norm_peak(buf, n, big, peak);
        pos += n;
        if (pos >= to) {
            if (!peak) end(FAILED, "---");
            else { show('G', norm_db(peak)); end(DONE, 0); }
            return;
        }
    } while (R_CLOCK - t < BUDGET);
    show(' ', R_DIV(pos - from, R_DIV(to - from, 100) + 1));
}

static void tick(void) {
    int w = want;
    if (w != run) {
        stop();
        state = BUSY;
        if (w) start(pad);
        run = w;                                     /* (last: until now the page shows 0) */
    } else if (w && state == BUSY) measure();
}

static void lights_off(void) { want = 0; R_LED(LED_RSM, 0); }

int addon_main(int hook, long a, long b) {
    (void)a;
    switch (hook) {
    case H_TICK: tick(); return 0;
    case H_OPEN:
        pad = R_GET(P_CURPAD, -1);
        want = ++runs;
        return 1;
    case H_EVENT: {
        const struct event *e = (const struct event *)b;
        if (e->type == 0 && e->id == BTN_CANCEL && e->val) { lights_off(); return -1; }
        return 1;
    }
    case H_REFRESH: {
        int mine = run == want;
        R_SHOWS(mine ? text : "  0", 1);
        R_LED(LED_RSM, mine && state != BUSY ? 1 : 2);
        return 1;
    }
    case H_PAD: return run != want || state == BUSY; /* silent while it measures */
    case H_CLOSE: lights_off(); return -1;
    }
    return 0;
}
