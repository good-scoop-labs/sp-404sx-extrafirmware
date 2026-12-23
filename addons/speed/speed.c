/* SPEED.BIN: how fast an add-on can read the card (a measurement for NORM; reads only, writes nothing).
   Play a pad with a long sample, SHIFT + RESAMPLE. "---" while it reads the pad's file in pieces of 4, 8, 16 and 32 KB,
   PIECES of each; then, over and over: P 4 (the size), the average time of one piece in tenths of a ms, H and the longest
   one in ms; P 8 ... Err: no sample there, or the card failed. CANCEL or SHIFT + RESAMPLE closes it.

   python3 sdk/addon_pack.py addons/speed/speed.c -o SPEED.BIN */
#include "addon.h"
#include "roland107.h"

XAD_ADDON("SPEED", 1, XAD_BTN_RESAMPLE, XAD_FOCUS | XAD_HOOK(H_TICK));

#define SIZES  4
#define PIECES 48
#define BIG    (4096 << (SIZES - 1))
#define BUDGET (40 * 24)                             /* a tick reads until this much time is gone (R_CLOCK: 24 a ms) */
#define HEAD   512                                   /* a pad file's header */

/* The page's side writes want (0: closed, else the run's number); the tick writes the rest. */
static volatile int want, state;                     /* state: 0 reading, 1 done, -1 failed; of run `run` */
static volatile int run;
static int runs, step, wait;                         /* the page's side: runs so far. The tick's: what is shown */
static int fd = -1, size, n;
static char *buf;
static int sum[SIZES], top[SIZES];
static char path[64], texts[2][4];
static const char *volatile text = texts[0];         /* what is shown: written whole in the other one, then changed over */

static void stop(void) {                             /* tick: everything given back */
    if (fd >= 0) { R_LOCK(14); R_CLOSE(fd); R_UNLOCK(14); fd = -1; }
    if (buf) { R_FREE(buf); buf = 0; }
}

static void start(void) {
    int i;
    for (i = 0; i < SIZES; i++) sum[i] = top[i] = 0;
    size = n = step = wait = 0;
    R_PADFILE(path, R_GET(P_CURPAD, 0));
    buf = R_MALLOC(BIG);
    R_LOCK(14);
    if (buf && R_CARDOK()) fd = R_OPEN(path, 1);
    if (fd >= 0) R_SEEK(fd, HEAD, 0, 0);
    R_UNLOCK(14);
    state = fd < 0 ? -1 : 0;
}

static int piece(void) {                             /* one read, timed; at the file's end back to the start. < 0: failed */
    int k, t, bytes = 4096 << size;
    R_LOCK(14);
    t = (int)R_CLOCK;
    k = R_CARDOK() ? R_READ(fd, buf, bytes) : -1;
    t = (int)R_CLOCK - t;
    if (k != bytes) {                                /* (a short piece isn't counted; a file too short for one whole piece: failed) */
        int again = R_SEEK(fd, HEAD, 0, 0);
        R_UNLOCK(14);
        return n < 0 || again < 0 || !R_CARDOK() ? -1 : (n = -1 - n, 0);
    }
    R_UNLOCK(14);
    if (n < 0) n = -1 - n;                           /* (n < 0: just gone back to the start) */
    sum[size] += t;
    if (t > top[size]) top[size] = t;
    if (++n == PIECES) { n = 0; size++; }
    return 0;
}

static void two(char c, int v, char tens0) {         /* c and a number up to 99; tens0: what stands for no tens */
    int t = R_DIV(v > 99 ? 99 : v, 10);
    char *x = texts[text == texts[0]];
    x[0] = c; x[1] = t ? '0' + t : tens0; x[2] = '0' + (v > 99 ? 9 : v - 10 * t);
    __asm__ volatile ("" ::: "memory");              /* (the text before the pointer) */
    text = x;
}

static void tick(void) {
    int w = want;
    if (w != run) { stop(); state = 0; run = w; if (w) start(); return; }
    if (!w) return;
    if (state == 0) {
        unsigned t = R_CLOCK;
        do {
            if (piece() < 0) { state = -1; stop(); return; }
        } while (size < SIZES && R_CLOCK - t < BUDGET);
        if (size == SIZES) { stop(); two('P', 4, ' '); state = 1; }
    } else if (state == 1 && ++wait == 15) {         /* 1.5 s each */
        wait = 0;
        if (++step == 3 * SIZES) step = 0;
        int i = 0, k = step;
        while (k > 2) { k -= 3; i++; }
        if (k == 0) two('P', 4 << i, ' ');
        else if (k == 2) two('H', R_DIV(top[i] + 23, 24), ' ');
        else {                                   /* tenths of a ms, three digits */
            int v = R_DIV(sum[i] * 5, 12 * PIECES), h;
            if (v > 999) v = 999;
            h = R_DIV(v, 100);
            two('0' + h, v - 100 * h, '0');
        }
    }
}

int addon_main(int hook, long a, long b) {
    switch (hook) {
    case H_TICK: tick(); return 0;
    case H_OPEN: want = ++runs; return 1;
    case H_EVENT: {
        const struct event *e = (const struct event *)b;
        if (e->type == 0 && e->id == BTN_CANCEL && e->val) { want = 0; R_LED(LED_RSM, 0); return -1; }
        return 1;
    }
    case H_REFRESH: {
        int s = run == want ? state : 0;
        R_SHOWS(s < 0 ? "ERR" : s ? text : "---", 1);
        R_LED(LED_RSM, s ? 1 : 2);                   /* blinks while it reads */
        return 1;
    }
    case H_PAD: return 1;                            /* no new notes; what sounds goes on */
    case H_CLOSE: want = 0; R_LED(LED_RSM, 0); return -1;
    }
    (void)a;
    return 0;
}
